# kuake как транспорт для ironwail

## Что есть в kuake

- **`Scheduler`** (`io/scheduler.cpp`) — собственный поток с `uv_run(UV_RUN_DEFAULT)`, `uv_async_t`-wakeup и очередью задач; корутины (`Task<T>`, C++20) возобновляются на этом же loop'е.
- **`TcpBridge`** (`transport/tcpbridge.cpp`) — односессионный канал: `listen` / `accept` / `connect` (с retry) / `read` / `send` / `close`; один `_connection`, один `_codec`.
- **`TcpFrameCodec`** — фрейминг: 4-байтовый big-endian префикс длины, буферизация частичных чтений, отсечение `OVERSIZED`, `PARTIAL_EOF` при обрыве посреди фрейма.
- Сообщение = `std::vector<std::byte>`, payload до 1 МиБ по умолчанию.

По сути это «TCP + фреймы с сохранением границ сообщений» — т.е. ровно тот контракт, который ironwail'овские `NET_SendMessage` / `NET_GetMessage` дают поверх своей самодельной надёжности.

## Что в ironwail он может заменить

| Файл ironwail | Что там живёт | Судьба |
| --- | --- | --- |
| `net_udp.c`, `net_wins.c`, `net_wipx.c`, `net_bsd.c`, `net_win.c` | `net_landriver_t`-реализации: `sendto` / `recvfrom`, `qsockaddr`, порты | **Заменяется целиком** → `Scheduler` / `TcpConnection` / `TcpListener` из kuake `io` |
| `net_dgrm.c`: `packetBuffer`, `NETFLAG_DATA` / `ACK` / `EOM` / … | Самодельный надёжный протокол: sequence, ACK, ретрансмиссия через 1 с (`ReSendMessage`), фрагментация по `MAX_DATAGRAM` | **Заменяется целиком** → надёжность и порядок даёт TCP, границы сообщений — `TcpFrameCodec` (8-байтовый quake-заголовок ≡ 4-байтовый length-prefix kuake) |
| `net_dgrm.c`: `_Datagram_Connect`, `CCREQ_CONNECT` / `CCREP_ACCEPT` / `CCREP_REJECT`, смена на «персональный порт» | Установка связи | **Заменяется** → `TcpBridge::connect()` (retry-цикл уже есть, семантически эквивалентен `for reps < 3` в `Datagram_Connect`) |
| `net_loop.c` | Loopback для локальной игры | **Остаётся** — тривиален и избавляет от uv-потока в синглплеере (`IS_LOOP_DRIVER(0)` сохраняется) |
| `net_main.c`, API `net.h`, `qsocket_t` | `NET_GetMessage`, `NET_SendMessage`, `NET_SendUnreliableMessage`, `NET_CheckNewConnections`, `NET_Connect`, `NET_Close`, `NET_Poll`, hostcache | **Не заменяется** — это фасад, от которого зависят `host.c`, `sv_main.c`, `sv_user.c`, `cl_main.c`, `cl_demo.c` |
| `sizebuf_t` + `MSG_Write*` / `MSG_Read*` (`msg.c`) | Сериализация игрового протокола | **Не заменяется** — payload фреймов kuake это и есть |

То есть заменяется весь транспортный слой (~половина сетевого кода): landriver-уровень + datagram-драйвер с его ACK-машиной. Игровой протокол (signon `prespawn` / `spawn` / `begin`, datagrams с сущностями, client movement) — уровень выше, не трогается.

## Что нужно дополнить в kuake

### 1. Мультиплексирование соединений на сервере

Сейчас `TcpBridge` держит ровно один `_connection`; `accept()` (`tcpbridge.cpp:277`) выкидывает предыдущего клиента (`_codec.reset()`, `_pendingMessages.clear()`). Quake-серверу нужно `svs.maxclients` независимых потоков.

Нужен серверный менеджер: accept-loop, порождающий по сессии на клиента, каждая со своим codec / очередью / close — иначе `NET_CheckNewConnections` нечем реализовать (он должен возвращать новый `qsocket` на каждого входящего, не ломая старых).

### 2. Неблокирующая выдача сообщений в игровой цикл

`TcpBridge::read()` (`tcpbridge.cpp:399`) — `co_await` до прихода фрейма; `Scheduler` крутит `UV_RUN_DEFAULT` в своём потоке и не имеет NOWAIT-насоса. ironwail же вызывает `NET_GetMessage` per-client per-frame (`sv_user.c:491`, `cl_demo.c:490`) и ожидает, что `0` = «нет данных».

Нужен вариант: reader-корутина на соединение, декодирующая фреймы в потокобезопасную очередь (уже есть `_pendingMessages` + `_sessionMutex` — фактически осталось вынести это в API сессии: `bool tryPop(payload)`, `int status()`), а `NET_GetMessage`-адаптер просто попает:

- пусто → `0`;
- `UV_EOF` / ошибка → `-1`.

### 3. Разделение reliable / unreliable (или осознанный отказ)

API требует различать `NET_SendMessage` (reliable: signon, конфиги) и `NET_SendUnreliableMessage` (per-frame datagrams, client movement); `NET_GetMessage` возвращает `1` или `2`. В Quake unreliable можно дропать при отставании; TCP дропать не умеет → head-of-line blocking.

- **Минимальный вариант** — один поток фреймов, всё «надёжно» (TCP уже принят).
- **Честный вариант** — 1 байт типа в начале payload фрейма: reliable-фреймы в FIFO, unreliable — в «latest-wins» очередь (хранить только самый свежий movement / datagram). Это сохранит анти-флудовое поведение Quake поверх TCP.

### 4. Семантика `canSend` / backpressure

`NET_SendMessage` возвращает `0` = «не могу доставить сейчас, соединение живо» (Quake так держит очередь reliable и хост-кэш `NET_SendToAll`). Сейчас `send()` просто `co_await`-ит запись.

Нужна ограниченная очередь отправки + возврат «занято» при её переполнении — аналог `sock->canSend = false`.

### 5. Keepalive и таймауты

`NET_EOF` → `NET_GetMessage = -1` маппится напрямую, но Quake ещё дропает молчащих клиентов по `lastMessageTime`. TCP сам не детектит half-open: включить `uv_tcp_keepalive` и/или idle-таймаут в сессии.

### 6. Мелочи

- Выровнять `_maximumPayload` (1 МиБ) с `NET_MAXMESSAGE` (65535) или осознанно оставить больше.
- Hello-фрейм после connect / accept (аналог `"QUAKE"` + `NET_PROTOCOL_VERSION` из `CCREQ_CONNECT`), если нужна валидация версии.
- Строка адреса `host:port` из `uv_tcp_getpeername` для `NET_QSocketGetAddressString`.
- slist / LAN-broadcast (`SearchForHosts`, broadcast CTL-пакетов) на TCP не переносится — либо отдельный UDP-discovery, либо подключение по явному адресу и выкидывание hostcache.
- Языковая граница: kuake — C++20 modules / корутины, ironwail — C; нужен тонкий `extern "C"`-шим, реализующий `net_driver_t` над сессиями kuake:
    - `QGetMessage`, `QSendMessage`, `SendUnreliableMessage`, `CanSendMessage`, `Connect`, `CheckNewConnections`, `Close`;
    - по объёму это как раз то, чем был `net_dgrm.c` — новый `net_bridge.c` в ironwail;
    - `qsocket_t` остаётся хэндлом, `driverdata` → сессия kuake.

## Итого

**Заменяется:** `net_dgrm.c` + все landriver-файлы (транспорт, надёжность, handshake).

**Остаётся нетронутым:** API `net.h`, `net_main.c`, `net_loop.c`, `sizebuf_t` / `MSG_*` и весь игровой протокол.

**Дополнить в kuake:**

| Дополнение | Зачем нужно |
| --- | --- |
| Мульти-accept с сессиями | `NET_CheckNewConnections` на `svs.maxclients` клиентов |
| Синхронный pop из очереди фреймов | `NET_GetMessage` per-client per-frame, `0` = «нет данных» |
| Разметка reliable / unreliable | `NET_SendUnreliableMessage`, анти-флуд, latest-wins |
| Backpressure-очередь отправки | `canSend = false`, `NET_SendToAll` |
| Keepalive / idle-таймаут | Half-open соединения, дроп по `lastMessageTime` |

---

## Разбор реализации

### Запись payload под мьютексом — плохая идея?

> Выдача сообщений — это как сейчас, например, в месте `NetSessionState::RECEIVING_PONG`. Запись payload под мьютексом — плохая идея?

**Короткий ответ: нет, в текущем масштабе это нормальная схема.** Разберу, что именно происходит и где реальные риски.

#### Что сейчас защищает мьютекс

В `RECEIVING_PONG` корутина висит на `co_await bridge.read()`. Внутри `read()`:

1. `CHECK_SESSION` — лок, поп из `_pendingMessages` или взятие `_connection`, разлок до await;
2. `AWAITING_DATA` — `co_await _scheduler->read(...)`, блокировка не удерживается;
3. `DECODING` — лок, и вот тут «запись payload под мьютексом»: `_codec.push()` (вставка чанка в `_buffer`, скан фреймов, аллокации векторов) + перенос декодированных сообщений в `_pendingMessages`.

#### Почему это не плохая идея

- **Это стандартный SPSC-handoff.** uv-поток — единственный производитель, сессионная корутина — единственный потребитель. Мьютекс защищает три вещи разом: время жизни `_connection` (`shared_ptr`), состояние `_codec` и очередь. `accept()` реально трогает `_codec.reset()` из другого потока — значит кодек честно общий, лочить обязательно.
- **Время удержания ограничено одним чанком чтения.** libuv выдаёт за один `uv_read` обычно ≤ 64 КиБ; `memcpy` + несколько мелких аллокаций — микросекунды. Конкуренты — `send()` / `close()` / `accept()` с короткими критическими секциями. На фоне 16 мс кадра это шум.
- **Главную мину вы уже обошли:** `std::mutex` не удерживается через `co_await`. Это типовой фатальный паттерн «мьютекс + корутина» (корутина может возобновиться на другом потоке, а другие потоки повиснут на uv-колбэках). В `read()` лок взят и отпущен до каждого suspension — это самое важное свойство текущего кода.

#### Когда это станет проблемой и что тогда делать

1. **Мультиплеер.** Один бридж = один `_sessionMutex` / одна очередь. Как только появится accept N клиентов — делить по сессии: свой codec + очередь + мьютекс на соединение (это и так требуется для `NET_CheckNewConnections`).
2. **Аллокации и `_buffer.erase` под локом.** `insert` может реаллоцировать, каждый декодированный фрейм — новый вектор, а `erase(begin, begin + offset)` — O(n) memmove остатка при каждом проходе. Если профилирование когда-нибудь покажет contention:
    - декодить вне лока (кодек оставить только uv-потоку, а `reset()` при accept постить как job в scheduler вместо прямого вызова из чужого потока) и лочить только перенос готовых фреймов в очередь;
    - либо кольцевой буфер / индекс-offset вместо `erase` — уберёт лишний memmove.
3. **Размер чанка.** Сейчас лимит 1 МиБ на фрейм — теоретический худший случай удержания лока вырастет вместе с payload; для Quake-интеграции всё равно резать до ~65 КиБ.

#### Что важнее мьютекса для ironwail

Сама по себе запись под мьютексом — не узкое место. Узкое место — модель pull через awaitable: `RECEIVING_PONG` — это «корутина спит, пока не придёт pong», т.е. session-логика привязана к потоку приёма.

Для движка нужен обратный вариант: reader-корутина на соединение вечно декодирует и складывает в очередь, а игровой цикл дёргает синхронный `tryPop()` (`0` — пусто, `-1` — мёртв, payload — есть). Мьютекс при этом остаётся тем же, меняется только кто и когда его берёт: не «жду под локом», а «зашёл-забрал-вышел» раз в кадр.

**Итог:** текущую схему сохранять можно, менять стоит не защиту данных, а API выдачи — очередь + неблокирующий pop, и при добавлении сессий — по мьютексу на сессию.

### На каком потоке живёт `runNetSession`?

Тут два потока, и граница проходит ровно по первому «настоящему» suspend:

1. **Старт — main / render thread.** `Task` отложенный (`initial_suspend = suspend_always`, `async.cpp:42`), `_session.start()` (`client.cpp:214`) делает `handle_.resume()` на вызывающем потоке. Первый отрезок тела `runNetSession` (`CONNECTING`) и заход в `bridge.connect` до первого `co_await _scheduler->connect` исполняются на главном потоке.
2. **Дальше — uv-поток `Scheduler`'а.** `TcpConnectAwaitable::await_suspend` постит job через `_scheduler->schedule(...)` и засыпает — main thread возвращается из `start()`. Все последующие пробуждения происходят в uv-колбэках: `completeRead` / `completeWrite` вызывают `coroutine.resume()` прямо на uv-потоке (`tcpconnection.cpp:137-140`), и через symmetric transfer в `Task::FinalAwaiter` (`async.cpp:163-173`) цепочка поднимается наверх: `TcpReadAwaitable` → `bridge.read()` → `runNetSession`. Каждый следующий `co_await bridge.xxx` в сессии тоже возобновляется на uv-потоке.

То есть вся state-machine (`SENDING_HANDSHAKE`, `RECEIVING_PONG`, …) после старта живёт целиком на uv-потоке моста — что и подтверждает комментарий в `client.cpp:512-513`. Main thread только запускает и джойнится.

#### Можно ли отдавать payload в игровой луп — да, при move-семантике

Цепочка владения сейчас корректна:

- вектор рождается на uv-потоке (decode в `_codec.push`);
- move в `_pendingMessages` под `_sessionMutex` (`tcpbridge.cpp:473`);
- move наружу под тем же мьютексом (`result._payload = std::move(_pendingMessages.front())`, `tcpbridge.cpp:420/477`);
- после возврата из `read()` на uv-стороне не остаётся ни ссылок, ни указателей на этот вектор.

Мьютекс даёт happens-before, move — единоличное владение. Правила безопасности:

1. **Только по значению.** Никогда не держать ссылку / итератор внутрь `_pendingMessages` из другого потока: `std::deque` не инвалидирует ссылки при `push_back`, но `accept()` делает `_pendingMessages.clear()` (`tcpbridge.cpp:294`) — вектор будет уничтожен у потребителя под рукой. Move наружу решает это классом.
2. **Игровой луп не трогает корутины.** `read()` / `send()` / `close()` — API uv-потока; для игрового потока expose только синхронный `tryPop()` / `status()` под тем же `_sessionMutex`. Защита данных не меняется — меняется, кто её берёт.
3. **Джойн перед разрушением.** `Task::release()` ассертит `!started || done` (`async.cpp:153`) — уничтожить незавершённый `Task` нельзя. Сейчас порядок корректный: `_bridge->close()` → `read()` вернёт `UV_ECANCELED` → сессия доходит до конца → `_finished` под мьютексом → cv-ждание в `client.cpp:271-276` → только потом деструкторы.
4. **Тяжёлое — на игровом потоке.** `payloadToString` на uv-потоке терпимо для лога, но парсинг game message (`memcpy` в `net_message`) делайте после pop на стороне игрового лупа — uv-поток должен оставаться только декодером кадров.
5. **Один потребитель на фрейм.** Если нужно нескольким — копия явно; неявное разделение по ссылке из очереди — та же мина, что в п. 1.

**Итог:** потоковая модель у вас уже безопасна для передачи payload в игровой луп — хватает существующих `_pendingMessages` + мьютекса, нужно только добавить внешнему потребителю move-выдачу (`tryPop`) и не давать ему трогать остальные методы моста.

### Пример `tryPop`

Ниже — минимальный согласованный набор: `tryPop` + фоновый pump (без него `tryPop` бесполезен — кадры попадают в `_pendingMessages`, только когда кто-то `co_await`-ит `read()`). Стиль — под ваш `tcpbridge.cpp`.

#### 1. Заголовок в классе

```cpp
export struct TcpBridge final {
    // ... существующее ...

    // Synchronous, non-blocking message fetch for external threads (game loop).
    // Returns:
    //   0             — payload holds a complete message (moved out)
    //   UV_EAGAIN     — no data yet, session alive
    //   UV_ECANCELED  — bridge is closing
    //   UV_ENOTCONN   — no connection
    //   other         — session died (UV_EOF, UV_ECONNRESET, UV_EPROTO, ...)
    auto tryPop( std::vector<std::byte>& payload ) -> int;

private:
    // Background reader: co_awaits transport reads on the uv thread and
    // pushes decoded frames into _pendingMessages. One pump per bridge,
    // survives connection replacement in accept().
    auto pump() -> Task<void>;

private:
    // Last read status of the pump: 0 = session alive, otherwise it died.
    int _sessionError{ 0 };

    // Owns the pump coroutine. Declared BEFORE _scheduler: destroyed after
    // it, i.e. once the uv thread has joined and the coroutine is quiescent.
    Task<void> _pump{};
};
```

#### 2. `tryPop` — весь игровой контракт

```cpp
auto TcpBridge::tryPop( std::vector<std::byte>& payload ) -> int {
    std::scoped_lock lock{ _sessionMutex };

    // Сначала дренируем очередь: кадры, декодированные до ошибки, валидны.
    if ( !_pendingMessages.empty() ) {
        payload = std::move( _pendingMessages.front() );
        _pendingMessages.pop_front();
        return 0;
    }

    if ( _closing ) {
        return UV_ECANCELED;
    }

    if ( _connection == nullptr ) {
        return UV_ENOTCONN;
    }

    if ( _sessionError != 0 ) {
        return _sessionError;
    }

    return UV_EAGAIN;
}
```

#### 3. `pump` — вечный reader на uv-потоке

Один на весь бридж, переживает замену соединения в `accept()`: устаревший read завершится (close старого соединения даст `ECANCELED` / `EOF`), pump увидит, что `_connection` сменился, пропустит результат и захватит новый.

```cpp
auto TcpBridge::pump() -> Task<void> {
    while ( true ) {
        // Захват соединения под локом; лок НЕ держим через co_await.
        auto connection = std::shared_ptr<TcpConnection>{};
        {
            std::scoped_lock lock{ _sessionMutex };

            if ( _closing || _connection == nullptr ) {
                co_return;
            }

            connection = _connection;
        }

        const auto readResult = co_await _scheduler->read( connection );

        {
            std::scoped_lock lock{ _sessionMutex };

            // accept() подсунул новое соединение — результат старого не наш.
            if ( _connection != connection ) {
                continue;
            }

            if ( readResult._status == UV_ECANCELED ) {
                co_return;
            }

            if ( readResult._status != 0 ) {
                _sessionError = readResult._status;
                co_return;
            }

            const auto decoded = _codec.push( readResult._bytes );

            if ( decoded._status == FrameStatus::OVERSIZED ) {
                _sessionError = UV_EPROTO;
                co_return;
            }

            for ( auto& decodedMessage : decoded._messages ) {
                _pendingMessages.push_back( std::move( decodedMessage ) );
            }
        }
    }
}
```

#### 4. Точки запуска

В `connect()` и `accept()` после успешной установки соединения (обе корутины в этот момент уже на uv-потоке):

```cpp
{
    std::scoped_lock lock{ _sessionMutex };

    _sessionError = 0;
}

if ( _pump.empty() ) {
    _pump = pump();  // Task<void>: initial_suspend = suspend_never, стартует сразу
}
```

`_pump` присваивается ровно один раз за жизнь бриджа (guard `empty()`), так что `Task<void>::operator=` никогда не дестроит живую корутину. Уничтожение — только в деструкторе, после `~Scheduler()`: благодаря порядку объявления членов uv-поток к тому моменту завершён, корутина висит на `final_suspend` (`suspend_always`), `handle_.destroy()` легален.

#### 5. Игровой цикл — маппинг на `NET_GetMessage`

```cpp
// Аналог NET_GetMessage: 1/2 — сообщение, 0 — пусто, -1 — соединение умерло.
std::vector<std::byte> payload;
const auto status = bridge.tryPop( payload );

if ( status == 0 ) {
    SZ_Clear( &net_message );
    SZ_Write( &net_message, payload.data(), static_cast<int>( payload.size() ) );
    // return 1;  // или 2 — если добавите байт типа reliable/unreliable во фрейм
}
else if ( status == UV_EAGAIN ) {
    // return 0;  // пусто в этом кадре
}
else {
    // return -1; // UV_EOF, UV_ECONNRESET, UV_EPROTO, UV_ECANCELED ...
}
```

#### Важные оговорки

- **`read()` и pump — конкурирующие потребители одной очереди:** оба делают pop из `_pendingMessages`. Когда pump запущен, awaitable `read()` (как в `RECEIVING_PONG`) использовать нельзя — либо уберите его, либо переведите пинг-демо на `tryPop`. Если хочется оставить оба API — заведите флаг `_pumping` и в `read()` под локом возвращайте `UV_EBUSY`.
- **`tryPop` можно звать из любого потока** (мьютекс тот же), но по замыслу — только из игрового; тяжёлую обработку payload (`memcpy` в `net_message`, парсинг) делайте на стороне вызывающего, uv-поток остаётся чистым декодером.
- **Джойн при завершении не меняется:** `close()` → read pump'а получит `ECANCELED` → pump выйдет → `ClientSessionCompletion` / аналог дожидается `_finished` → потом деструкторы.

### Почему out-параметр, а не `std::optional`?

> Нафига в `tryPop` выходной аргумент? Есть же `optional`!

Справедливо — out-параметр я взял только чтобы статус и payload отдать одним атомарным вызовом. С `optional` это тоже работает, потому что оба перехода состояния монотонны (очередь опустошается pop'ом, `_sessionError` / `_closing` только ухудшаются) — гонка между `tryPop()` и проверкой статуса самокорректируется на следующем кадре, потерять сообщение невозможно (pop атомарен под мьютексом).

#### Вариант с `optional`

```cpp
// Returns a message if one is ready; nullopt otherwise. When nullopt,
// sessionStatus() tells why: 0 — alive and just empty, anything else —
// closing or dead. State transitions are monotonic, so a slightly stale
// "alive" answer self-corrects on the next call.
auto tryPop() -> std::optional<std::vector<std::byte>>;

// 0 = session alive; UV_ECANCELED = closing; UV_ENOTCONN = no connection;
// otherwise terminal transport error (UV_EOF, UV_ECONNRESET, UV_EPROTO...).
auto sessionStatus() -> int;
```

```cpp
auto TcpBridge::tryPop() -> std::optional<std::vector<std::byte>> {
    std::scoped_lock lock{ _sessionMutex };

    if ( _pendingMessages.empty() ) {
        return std::nullopt;
    }

    auto payload{ std::move( _pendingMessages.front() ) };
    _pendingMessages.pop_front();
    return payload;
}

auto TcpBridge::sessionStatus() -> int {
    std::scoped_lock lock{ _sessionMutex };

    if ( _closing ) {
        return UV_ECANCELED;
    }

    if ( _connection == nullptr ) {
        return UV_ENOTCONN;
    }

    return _sessionError;
}
```

#### Игровой цикл

```cpp
if ( auto payload = bridge.tryPop() ) {
    SZ_Clear( &net_message );
    SZ_Write( &net_message, payload->data(), static_cast<int>( payload->size() ) );
    // return 1;  // или 2 — при байте типа reliable/unreliable
}
else if ( bridge.sessionStatus() == 0 ) {
    // return 0;   // пусто в этом кадре, соединение живо
}
else {
    // return -1;  // соединение умерло/закрывается
}
```

`pump` не меняется — он по-прежнему кладёт в `_pendingMessages` под тем же мьютексом.

Если же атомарность «статус + данные» в одном вызове принципиальна (не хочется двух локов на кадр) — ближе к вашему стилю не `tuple`, а переиспользование `TcpBridgeMessage`: `_status == 0` → сообщение в `_payload`, `UV_EAGAIN` → пусто и живы, остальное — мертвы. Но два коротких лока на кадр — несущественная цена, а API с `optional` чище.

### Новый слой: `NetSession` — чей это интерфейс

> pump-корутина, очереди, `trySend`/`tryPop`/`status` — чьим интерфейсом это будет?

Отдельным классом `NetSession` в модуле `transport`, поверх `TcpBridge` — не в
`TcpBridge`, не в `io`, не в `kc`. Слои после переделки:

```
io::Scheduler / TcpConnection / TcpListener   — uv-цикл, awaitables, ноль знания о кадрах
        ▲
transport::TcpBridge                          — фрейминг, кодек, корутинный API, свой _sessionMutex
        ▲
transport::NetSession                         ← новый слой: pump, очереди, статус
        ▲  синхронно, неблокирующе
KuakeClient / KuakeServer                     — игровая плоскость
```

Аналогия с ironwail точная: это уровень `net_dgrm.c` / будущего `net_bridge.c` —
драйвер, сидящий НАД голым транспортом, а не внутри него. Почему не иначе:

- **не `TcpBridge`** — бридж это рамка + кодек + корутинный API над uv, им пользуется
  и сервер (accept-путь), и тесты. Влить в него pump, очереди и handshake-логику —
  значит склеить «транспорт» и «политику сессии»; серверный путь (много сессий на
  одном listener) станет кривым: pump нужен на каждое соединение, бридж один;
- **не `io`** — io не знает ни про кадры, ни про протокол и переиспользуется всеми
  (fileio, filewatch);
- **не `kc/client`** — серверу нужен тот же слой; клиентская стейт-машина из
  `runSession` уезжает внутрь pump целиком.

`NetSessionState` из `sessiondef` переезжает в transport как `NetSessionStatus` —
им владеет сессия, а не клиент.

Этот раздел заменяет deque+мьютекс-вариант из «Пример tryPop» / «Вариант с
optional»: API-семантика та же, хранилище — SPSC-кольца, владелец — `NetSession`,
а не `TcpBridge`.

### Контракт NetSession

```cpp
export struct NetSession final {
    // Игровая плоскость — синхронно, неблокирующе, из любого потока:
    auto connect( std::string host, uint16_t port ) -> void;  // fire-and-forget, стартует pump
    auto status() -> NetSessionStatus;  // CONNECTING / CONNECTED / FAILED / CLOSED
    auto trySend( const std::vector<std::byte>& message ) -> int;
    auto tryPop( std::vector<std::byte>& payload ) -> int;
    auto close() -> void;

private:
    // uv-плоскость — единственная корутина слоя, живёт на uv-потоке:
    auto pump() -> Task<void>;

    common::SPSCRingBuffer<std::vector<std::byte>> _incoming{ kIncomingSlots };  // uv -> game
    common::SPSCRingBuffer<std::vector<std::byte>> _outgoing{ kOutgoingSlots };  // game -> uv
    std::atomic<NetSessionStatus> _status{};
    std::atomic<int> _sessionError{};
    TcpBridge _bridge{};
    Task<void> _pump{};  // объявлен ДО _bridge: гаснет раньше его деструкции
};
```

Return-коды `trySend`/`tryPop` — как в наброске `tryPop` выше: `0` — сообщение
ушло/получено, `UV_EAGAIN` — очередь полна/пуста и сессия жива, `UV_ECANCELED` —
закрываемся, `UV_ENOTCONN` — нет соединения, остальное — терминальная ошибка
(`UV_EOF`, `UV_ECONNRESET`, `UV_EPROTO`, ...).

Маппинг на ironwail — один в один:

| ironwail | NetSession |
|---|---|
| `NET_GetMessage` → 0/1/2/-1 | `tryPop` → UV_EAGAIN/0/.../err |
| `NET_SendMessage` → 0/1/-1 | `trySend` → UV_EAGAIN/0/err |
| `NET_CanSendMessage` | `status() == CONNECTED` и очередь не полна |
| `NET_Poll` | не нужен — uv-loop event-driven (единственное честное улучшение) |
| CTL-handshake с resend-таймером | handshake внутри pump, наружу — `status()` |

### pump: вся корутинность в одном месте

Единственная корутина слоя, живёт на uv-потоке. Внутри — всё, что было
`runSession`: connect с retry, handshake, keepalive-цикл, плюс две новые петли:

- reader: вечный `co_await bridge->read()` → push в `_incoming`; кольцо полно →
  читатель останавливается (см. backpressure ниже);
- writer: спит до поста job / uv_async от `trySend`, дренирует `_outgoing` через
  `co_await bridge->send(...)`.

Стейт-машина не исчезает — она уезжает внутрь pump, где ей место. Наружу торчат
только пять синхронных методов и статус.

### Очереди вместо дек с мьютексом

Обе передачи — SPSC по построению:

| Очередь | Продюсер | Консьюмер |
|---|---|---|
| `_incoming` | pump на uv-потоке — один | игровой поток, раз в кадр — один |
| `_outgoing` | `trySend` из игры — один | writer на uv-потоке — один |

Берём `common::SPSCRingBuffer` — атомарные индексы, без мьютекса. MPMC не нужен и
вреден: внутри это всё тот же мьютекс + два семафора, а его блокирующий `pop()`
поллит с 1-мс таймаутом (комментарий в коде сам это признаёт). По спеке
«один потребитель на фрейм» — MPCM оправдан только при нескольких консьюмерах,
которых нет.

Что это даёт: мьютекс уходит с покадрового пути; `tryPop` — два acquire-load,
`trySend` — load + store. `_sessionMutex` в NetSession умирает целиком.

#### Что очередь НЕ заменяет

1. **Статус.** Очередь переносит только payload. `_status` / `_sessionError` —
   отдельные атомики. Правило «сначала дренируем очередь, потом смотрим ошибку»
   сохраняется; порядок публикации: pump — push, затем release-store статуса;
   консьюмер — acquire-load статуса, затем pop. На seq_cst по умолчанию это
   работает само. Окошко «последний кадр перед смертью соединения можно не
   увидеть» — то же монотонное самокорректирующееся рассуждение, что и в
   «Варианте с optional».
2. **Пробуждение uv-стороны.** push будит только ждущего консьюмера
   (`_tail.notify_one()`), а на uv-стороне никто не ждёт — uv-поток парковать
   нельзя. Поэтому `trySend` после push постит job в `Scheduler` (или дёргает
   uv_async). Очередь убирает мьютекс, а не нотификацию. Соответственно
   `pop` / `popBatch` / `shutdown` из SPSCRingBuffer в этой схеме не используются
   вовсе — оба конца живут на try-методах.
3. **Кодек и коннекция.** Остаются собственностью pump (один поток) — потому
   мьютекс и не нужен.

### Мина в SPSCRingBuffer::push: tryPush вместо drop-oldest

Эвикция drop-oldest в lock-free варианте гонится с консьюмером за один слот.
Буфер полон: `tail - head == _capacity`, при этом
`tail % _capacity == head % _capacity` — **один и тот же слот**. Консьюмер в
`tryPopBatch` загрузил `head = H` и пошёл move-ить `_buffer[H % _capacity]`;
продюсер в это время делает CAS `head H→H+1` (успешно — консьюмер ещё не сохранил
новый head) и перезаписывает тот же слот. Два конкурентных move-assignment на
одном `std::vector` — data race; вдобавок консьюмер может унести новое сообщение
вместо старого. Комментарий «bounded, rarely contended» лечит не то: проблема не
в частоте, а в самом окне.

Лечение совпадает с семантикой, которая всё равно нужна: `tryPush(T) -> bool` —
отказ при заполненности. Продюсер никогда не пишет в слот, которым может владеть
консьюмер, — гонка исчезает. И это ровно контракт `trySend` для надёжных данных:
EAGAIN вместо тихого дропа — reliable копится на игровом слое (как `cls.message`
у ironwail), а не выбрасывается. Drop-oldest оставить на будущее для
unreliable-класса: там он совпадает с квейковской семантикой «пришёл более
новый — старый выкинули». Любопытно, что MPMC-версия от этой гонки не страдает —
эвикция у неё под тем же мьютексом, что и pop.

### Политика переполнения входящей очереди

TCP-поток надёжный и один — тихо дропать декодированные кадры нельзя, это потеря
reliable-данных. Варианты:

- (а) щедрая ёмкость кольца + reject — достаточно для текущего keepalive/тестового
  трафика;
- (б) честный backpressure: pump перестаёт `co_await read()`, пока `_incoming`
  полна; ядро забьёт TCP-буфер, пиер затормозится сам; на опустошение кольца
  игровой поток постит job/uv_async, reader просыпается. Консьюмер впервые
  получает легальную роль «будить продюсера» — симметрия с `trySend` полная.

Закладывать (б) на стадию игрового протокола. Ёмкости: слоты кольца — пустые
векторы, preallocation дешёвый; payload-аллокации происходят в момент push.
Размер подбирается под worst case кадра (~64 КиБ) и частоту тиков — точные цифры
при интеграции.

### Жизненный цикл и деструкция

- `connect()` — fire-and-forget: стартует pump, статус уходит в CONNECTING;
  лоадскрин рисует «connecting...», ESC — `close()`.
- `close()` — отменяет pump; reader получит `UV_ECANCELED`, pump доходит до
  конца, статус → CLOSED / FAILED.
- Порядок членов: `_pump` объявлен ДО `_bridge` — корутина гаснет раньше бриджа
  и его scheduler-зависимостей; джойн в деструкторе. `SessionCompletion`
  (mutex + condvar + join) умирает.
- Игровой поток никогда не трогает корутины — только пять синхронных методов.

### Переезд из текущего кода

| Сейчас | Станет |
|---|---|
| `KuakeClient::runSession` (CONNECTING→...→RECEIVING_KEEPALIVE) | внутренности `pump()` |
| `NetSessionState` в `kc/client/sessiondef` | `NetSessionStatus` в transport |
| `SessionCompletion` | умирает: `close()` + статус-поллинг + джойн в деструкторе |
| `bridge->send/read/delay` из клиентской корутины | `co_await` внутри pump; keepalive-таймер — внутреннее дело uv-плоскости |
| `handshake.cpp` / `keepalive.cpp` (строители payload) | остаются в transport, их зовёт pump |
| `hostFrame`: только рендер | + раз в кадр: дренировать `tryPop` → парсинг → `trySend`; EAGAIN → сообщение остаётся в игровом буфере до следующего тика (паттерн `CL_SendCmd`) |

Сервер потом получает ту же фигуру зеркально: listener + accept-корутина, на
каждое соединение — своя `NetSession` (accept вместо connect), и серверная
стейт-машина умирает так же.

# Протокол Quake: что лежит в `data` у `NET_SendMessage`

## Часть 1. Структуры-источники и wire-формат

> `int NET_SendMessage (qsocket_t *sock, sizebuf_t *data)` — `data` это сырые байты структур, которые отправляют между собой клиент и сервер? Дай посмотреть на эти структуры.

**Важное уточнение:** `data` в `NET_SendMessage` — это **не сырые байты C-структур** (никаких `memcpy(&struct, ...)`). Это поток, собранный функциями `MSG_Write*` (`common.c`): little-endian, переменная длина, поля пишутся по одному и только если изменились (delta через битмаски). Структуры существуют в памяти, а на проводе лежит их «уплощённое» представление. Вот и структура-источник, и её wire-формат.

### 1. Клиент → сервер: `usercmd_t` (`protocol.h:270`)

Всего у клиента 5 типов сообщений (`clc_*`, `protocol.h:230`): `nop`, `disconnect`, `move`, `stringcmd`. Движение:

```c
typedef struct
{
    vec3_t  viewangles;      // pitch, yaw, roll
    float   forwardmove;     // желаемые скорости, units/sec
    float   sidemove;
    float   upmove;
} usercmd_t;
```

Собирается в `CL_SendMove` (`cl_input.c:385`) в локальный `sizebuf_t` на 128 байт и уходит через `NET_SendUnreliableMessage`. Wire-формат `clc_move`:

```text
byte    3 (clc_move)
float   cl.mtime[0]              // время команды, для пинга
3 ×     angle                    // viewangles: byte  (f*256/360)   в протоколе 15,
                                 //             short (f*65536/360) в fitzquake 666
short   forwardmove              // little-endian
short   sidemove
short   upmove
byte    buttons                  // bit0 = attack, bit1 = jump
byte    impulse                  // смена оружия
```

Итого 16 байт (протокол 15) или 19 (fitzquake 666). Рулевое управление — только desired velocities, физика трения на сервере. Остальное клиент шлёт строками: `clc_stringcmd` = `byte 4` + C-строка (`"say hi\n"`, `"prespawn"`, `"name x\n"`).

### 2. Сервер → клиент: `entity_state_t` (`protocol.h:257`)

Каждая сущность в кадре передаётся как дельта от baseline — байтмаска `U_*` (`protocol.h:43`), где установлены только изменившиеся поля. Источник:

```c
typedef struct
{
    vec3_t          origin, angles;
    unsigned short  modelindex, frame;   // johnfitz: были int
    unsigned char   colormap, skin, alpha, scale;
    int             effects;
} entity_state_t;
```

Пишется в `SV_WriteEntitiesToClient` (`sv_main.c:692`), только для сущностей в PVS клиента. Wire-формат на каждую сущность:

```text
byte        bits | U_SIGNAL              // U_ORIGIN1..3, U_ANGLE1..3, U_FRAME, U_MODEL,
byte        bits>>8   [если U_MOREBITS]  // U_COLORMAP, U_SKIN, U_EFFECTS, U_LONGENTITY...
byte        bits>>16  [если U_EXTEND1]   // fitzquake: U_ALPHA, U_FRAME2, U_MODEL2...
byte        bits>>24  [если U_EXTEND2]
byte/short  номер сущности               // short при U_LONGENTITY (e >= 256)

[поля строго в порядке номеров битов:]
  U_MODEL         → byte modelindex (+ byte >>8 при U_MODEL2)
  U_FRAME         → byte frame      (+ byte >>8 при U_FRAME2)
  U_COLORMAP      → byte
  U_SKIN          → byte
  U_EFFECTS       → byte
  U_ORIGIN1/2/3   → coord              // 15: short (f*8) LE; RMQ: 24bit/float/int32
  U_ANGLE1/2/3    → angle
  U_ALPHA/U_SCALE → byte
```

Ничего не изменилось → передаётся только `bits|U_SIGNAL` + номер (2–4 байта на сущность).

### 3. Сервер → клиент: `svc_clientdata` (15) — состояние самого игрока

Отдельной C-структуры нет — источник это поля `edict_t` (квейк-си едикт), а «структурой» на проводе служит битмаска `SU_*` (`protocol.h:76`). Пишется в `SV_WriteClientdataToMessage` (`sv_main.c:990`):

```text
byte    15 (svc_clientdata)
short   bits                      // SU_VIEWHEIGHT, SU_VELOCITY1..3, SU_ITEMS,
byte    bits>>16  [SU_EXTEND1]    // SU_ONGROUND (без данных!), SU_WEAPON...
byte    bits>>24  [SU_EXTEND2]

[по битам:]
  SU_VIEWHEIGHT   → char
  SU_IDEALPITCH   → char
  SU_PUNCH1..3    → char
  SU_VELOCITY1..3 → char          // velocity[i]/16, квантование
long    items                     // всегда
  SU_WEAPONFRAME  → byte
  SU_ARMOR        → byte
  SU_WEAPON       → byte          // modelindex оружия
short   health                    // всегда
byte    currentammo, ammo_shells, ammo_nails, ammo_rockets, ammo_cells, weapon
[fitzquake-продолжения при SU_*2 битах]
```

### 4. Остальной серверный поток

Все остальные `svc_*` (`protocol.h:161-225`) — простые TLV:

- `svc_updatestat`: `[byte stat][long value]`;
- `svc_sound`: битмаска `SND_*` (volume / attenuation / looping) + entity + sound index;
- `svc_spawnbaseline`;
- `svc_temp_entity` (взрывы и т.п.);
- `svc_serverinfo`: версия + список precache-моделей/звуков строками.

Полные layouts — в комментариях `protocol.h`; парсер — `CL_ParseServerMessage` (`cl_parse.c`), строки имён — `svc_strings[]`.

### Как это упаковывается в `NET_SendMessage` / `NET_SendUnreliableMessage`

- **Надёжно** (`host_client->message` / `cls.message`): signon-последовательность, `svc_print`, `svc_stufftext`, `svc_updatename` / `frags` / `colors`, серверные команды — уходит `NET_SendMessage`.
- **Ненадёжно, раз в кадр** (`SV_SendClientDatagram`, `sv_main.c:1181`): `svc_time` + `svc_clientdata` + все entity updates + накопленный `sv.datagram` (temp entity события) — одним датаграммом через `NET_SendUnreliableMessage`; лимит `DATAGRAM_MTU` / 40 байт на сущность, при переполнении не влезающие сущности просто отбрасываются (`sv_main.c:814`).

Для kuake-интеграции это значит: в payload фрейма кладётся уже готовый MSG-поток (клиент → `clc_move`-пакет из `CL_SendMove`, сервер → датаграмм из `SV_SendClientDatagram`), ничего переписывать на уровне протокола не нужно — размер `usercmd_t`-пакета (16–19 байт) и типичный datagram (первые сотни байт) в ваш лимит 1 МиБ и даже в `DATAGRAM_MTU` 1400 влезают с запасом.

---

## Часть 2. Все типы сообщений и примеры сериализации

> Поясни подробнее про 5 структур для сообщений клиента, опиши структуры для сообщений сервера, покажи примеры их сериализации для передачи в параметре `data`.

### 1. Пять типов клиент → сервер (`clc_*`, `protocol.h:230`)

Парсинг — `SV_ReadClientMessage` (`sv_user.c:482`): цикл «читаю байт-код, `switch`». Все пять:

#### `clc_bad` (0)

Не отправляется. Если сервер прочитал `0` — протокольное нарушение → клиент убивается (`"unknown command char"`, `sv_user.c:520`).

#### `clc_nop` (1) — keepalive

Пустое сообщение, один байт. Шлётся из `CL_KeepaliveMessage` (`cl_parse.c:275`) во время долгих загрузок карты (чтобы сервер не дропнул молчащего клиента) и сразу после коннекта (`cl_main.c:204`, «NAT Fix»). Сервер просто игнорирует.

#### `clc_disconnect` (2) — прощание

Тоже один байт. `cl_main.c:150`:

```c
SZ_Clear (&cls.message);
MSG_WriteByte (&cls.message, clc_disconnect);
NET_SendUnreliableMessage (cls.netcon, &cls.message);
NET_Close (cls.netcon);
```

Любопытно: уходит **ненадёжно** — если потеряется, сервер выкинет игрока по таймауту, а не по вежливому сообщению. На сервере — `return false` → `SV_DropClient`.

#### `clc_move` (3) — движение, из `usercmd_t`

Сериализация `CL_SendMove` (`cl_input.c:385`), парсинг `SV_ReadClientMove` (`sv_user.c:438`). Полный wire-формат (протокол 15):

| Offset | Size | Поле | Источник / кодирование |
| --- | --- | --- | --- |
| 0 | 1 | `0x03` (`clc_move`) | код сообщения |
| 1 | 4 | `float cl.mtime[0]` (LE) | время команды → сервер считает пинг: `time − mtime` |
| 5 | 3 × 1–2 | `angle` pitch / yaw / roll | протокол 15: `byte Q_rint(f*256/360)`; fitzquake 666: `short Q_rint(f*65536/360)` |
| 8–13 | 6 | 3 × `short` (LE) | `forwardmove` / `sidemove` / `upmove` — desired velocities |
| 14 | 1 | `buttons` | bit0 = attack (`in_attack`), bit1 = jump |
| 15 | 1 | `impulse` | номер оружия (0 = нет) |

Ровно 16 байт (протокол 15) или 19 (666). Дальше на сервере: углы → `edict->v.v_angle`, скорости → `host_client->cmd` → `SV_ClientThink` (физика с трением), кнопки → `v.button0` / `button2`, impulse → `v.impulse`.

#### `clc_stringcmd` (4) — консольная команда

`byte 4` + C-строка с NUL (`MSG_WriteString`). Самый нагруженный тип: `"prespawn"`, `"name \"x\"\n"`, `"color 13 1\n"`, `"spawn"`, `"begin"`, `"say ..."`, `"kill"`, `"status"` — сервер прогоняет через whitelist (`sv_user.c:551-590`) и выполняет `Cmd_ExecuteString (s, src_client)`; неподходящие строки можно перехватить в QC-байткоде через extension `SV_ParseClientCommand` (`sv_user.c:530`).

### 2. Структуры сообщений сервер → клиент (`svc_*`, `protocol.h:161-225`)

C-структур на проводе нет — «структурой» служат битмаски. Семь семейств:

#### A. Signon / состояние уровня

Надёжно, копятся в `sv.signon_buffers` при `SV_SpawnServer`, реплеятся каждому входящему (`sv_main.c:1404-1419`):

- `svc_serverinfo` (11): `long` версия протокола, `long` maxclients, `string` карта, списки precache: строки моделей до пустой, затем звуков до пустой;
- `svc_lightstyle` (12): `byte` индекс + `string` паттерн (`"mknm..."` для flicker);
- `svc_spawnbaseline` (22) / `svc_spawnbaseline2` (42): полная `entity_state_t` сущности (flags `B_LARGEMODEL` / `B_LARGEFRAME` / `B_ALPHA` / `B_SCALE`);
- `svc_spawnstatic` / `svc_spawnstatic2` (20 / 43), `svc_spawnstaticsound` (29 / 44);
- `svc_setview` (5): `short` номер entity — чьи глаза;
- `svc_signonnum` (25): `byte` стадия — триггер следующего шага handshake;
- `svc_cdtrack` (32): `byte` + `byte`.

#### B. Кадровый datagram

Ненадёжно, собирается заново каждый кадр в `SV_SendClientDatagram`:

- `svc_time` (7): `float` серверное время — база для интерполяции;
- `svc_clientdata` (15): битмаска `SU_*` + поля состояния игрока (health, ammo, velocity, items…);
- **entity updates**: `bits|U_SIGNAL` + дельта `entity_state_t` от baseline (`U_ORIGIN1..3`, `U_FRAME`, `U_MODEL`, …);
- `svc_sound` (6): битмаска `SND_VOLUME` / `SND_ATTENUATION` / `SND_LOOPING` / `SND_LARGEENTITY` / `SND_LARGESOUND` + entity + sound index + координата;
- `svc_particle` (18), `svc_damage` (19), `svc_temp_entity` (23, коды `TE_*` — взрывы, молнии);
- `svc_setangle` (10): абсолютные углы камеры (после телепорта).

#### C. Рассылка всем / события

Надёжно, копятся в `sv.reliable_datagram`, в конце кадра копируются в `message` каждого клиента (`sv_main.c:1334`):

- `svc_print` (8): `string` — текст в консоль;
- `svc_centerprint` (26): `string` — текст по центру экрана;
- `svc_updatename` (13) / `svc_updatefrags` (14) / `svc_updatecolors` (17): `byte` игрок + значение — скорборд;
- `svc_updatestat` (3): `byte` индекс + `long` значение (health, ammo как «stats»);
- `svc_stufftext` (9): `string` — команда, которую клиент обязан исполнить в своей консоли (например `//st 20 5\n` для extended stats, `sv_main.c:1248`);
- `svc_setpause` (24), `svc_fog` (41), `svc_intermission` (30), `svc_finale` (31).

#### D. Сервис

`svc_nop` (1) — keepalive; `svc_disconnect` (2) — сервер выгоняет; `svc_bad` (0) — «разъезжаемся, ты сломал протокол».

Клиентский парсер — `CL_ParseServerMessage` (`cl_parse.c`), `switch` по тем же кодам; таблица имён `svc_strings[]` для отладки.

### 3. Примеры сериализации в `data`

#### Паттерн A — одноразовый локальный буфер → `NET_SendUnreliableMessage`

Движение, `cl_input.c:389-451`:

```c
sizebuf_t   buf;
byte        data[128];

buf.data    = data;      // стековый бэкбуфер, без аллокации
buf.maxsize = sizeof(data);
buf.cursize = 0;

MSG_WriteByte  (&buf, clc_move);
MSG_WriteFloat (&buf, cl.mtime[0]);
for (i = 0; i < 3; i++)
    if (cl.protocol == PROTOCOL_NETQUAKE)
        MSG_WriteAngle (&buf, cl.viewangles[i], cl.protocolflags);
    else
        MSG_WriteAngle16 (&buf, cl.viewangles[i], cl.protocolflags);
MSG_WriteShort (&buf, cmd->forwardmove);
MSG_WriteShort (&buf, cmd->sidemove);
MSG_WriteShort (&buf, cmd->upmove);
MSG_WriteByte  (&buf, bits);        // кнопки
MSG_WriteByte  (&buf, in_impulse);

NET_SendUnreliableMessage (cls.netcon, &buf);
```

Конкретный пример в hex: время 1.5, углы (0°, 90°, 0°), вперёд 200, без стрейфа, огонь:

```text
03 | 00 00 C0 3F | 00 40 00 | C8 00 00 00 00 00 | 01 | 00
clc   float 1.5    углы       скорости (LE)      fire  imp
```

90° → `Q_rint(90*256/360)` = 64 = `0x40`; всего 16 байт — это и есть payload `data->data[0..15]`, `data->cursize = 16`.

#### Паттерн B — накопительный надёжный буфер → `NET_SendMessage`

Логические сообщения пишутся в один размер-буфер и уходят одним юнитом. Пример — смена имени/цвета при спавне (`cl_main.c:227-235`):

```c
MSG_WriteByte   (&cls.message, clc_stringcmd);
MSG_WriteString (&cls.message, va("name \"%s\"\n", cl_name.string));
MSG_WriteByte   (&cls.message, clc_stringcmd);
MSG_WriteString (&cls.message, va("color %i %i\n", shirt, pants));
// ... может копиться несколько кадров, уйдёт одним вызовом:
NET_SendMessage (cls.netcon, &cls.message);   // cl_main.c:853
```

То же на сервере: `SV_ClientPrintf` (`host.c:440`) кладёт `svc_print` в `host_client->message`, а флаш — раз в кадр в `SV_SendClientMessages` (`sv_main.c:1453`):

```c
MSG_WriteByte   (&host_client->message, svc_print);
MSG_WriteString (&host_client->message, string);
// ...
if (host_client->message.cursize || host_client->dropasap) {
    if (NET_CanSendMessage (host_client->netconnection)) {
        if (NET_SendMessage (host_client->netconnection, &host_client->message) == -1)
            SV_DropClient (true);
        SZ_Clear (&host_client->message);
    }
}
```

Броадкаст фрагов — три примитива в буфер каждого клиента (`sv_main.c:1319`):

```c
MSG_WriteByte  (&client->message, svc_updatefrags);  // 0x0E
MSG_WriteByte  (&client->message, i);                // номер игрока
MSG_WriteShort (&client->message, frags);
```

#### Паттерн C — полный кадр для одного клиента

`SV_SendClientDatagram`, `sv_main.c:1181`:

```c
byte      buf[MAX_DATAGRAM];
sizebuf_t msg;
msg.data = buf; msg.maxsize = sizeof(buf); msg.cursize = 0;

if (не локальный клиент)
    msg.maxsize = DATAGRAM_MTU;                  // 1400

MSG_WriteByte  (&msg, svc_time);
MSG_WriteFloat (&msg, qcvm->time);
SV_WriteClientdataToMessage (client->edict, &msg);   // svc_clientdata
SV_WriteEntitiesToClient    (client->edict, &msg);   // entity deltas
if (msg.cursize + sv.datagram.cursize < msg.maxsize)
    SZ_Write (&msg, sv.datagram.data, sv.datagram.cursize); // temp events

NET_SendUnreliableMessage (client->netconnection, &msg);
```

#### Паттерн D — микро-сообщение

Keepalive незаспавненному клиенту, `SV_SendNop` (`sv_main.c:1349`) — 1 байт в 4-байтовом буфере, `NET_SendUnreliableMessage`.

### Служебные нюансы сериализации

- `MSG_WriteString` пишет строку вместе с NUL, `SZ_Print` — без (склейка частичных строк);
- координаты квантуются `MSG_WriteCoord` (`short f*8` в протоколе 15, `float` в RMQ — `common.c:780`);
- короткие/длинные поля — строго little-endian.

Для kuake: все эти паттерны — готовые payload'ы. Приём: `tryPop` → `SZ_Write` в `net_message` → `MSG_Read*`; сборка — те же `MSG_Write*` в `sizebuf` → `bridge.send()`.