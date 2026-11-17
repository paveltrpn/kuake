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