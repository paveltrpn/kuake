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