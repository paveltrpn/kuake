# Quake 1 / Ironwail: signon-протокол и его место в кадре

Ниже — каноническая механика id Quake (которую Ironwail наследует по линии FitzQuake → QuakeSpasm) плюс отличия Ironwail. Раскладку полей даю схематично: ширина/порядок зависят от версии протокола, эталон — `CL_ParseServerInfo`, `CL_SignonReply`, `SV_SendServerinfo`, `SV_PreSpawn_f/Spawn_f/Begin_f`.

---

## 1. Три слоя, которые надо различать

1. **Транспорт (`net_dgrm.c`)** — UDP. Заголовок датаграммы: `[int32 flags|length][int32 sequence]`. Флаги: `DATA`, `ACK`, `NAK`, `EOM`, `UNRELIABLE`, `CTL`.
   * **Reliable**: сообщение режется на куски ≤ размера датаграммы (~1024–1400 байт), последний с `EOM`; каждый кусок ACK-ается, при таймауте (`net_messagetimeout`) — ретрансмит. Одновременно «в полёте» одно reliable-сообщение: `NET_CanSendMessage()` вернёт false, пока предыдущее не подтверждено.
   * **Unreliable**: один пакет, без ACK и ретрансмита, может быть потерян/переупорядочен.
   * **OOB/control**: пакет начинается с `0xFFFFFFFF`, дальше строковая команда (`connect`/`accept`/`reject`/`getinfo`…). В оригинале это были бинарные `CCREQ_CONNECT`/`CCREP_ACCEPT`, Fitz-линия перевела на строки со списком версий протокола.
2. **Поток сообщений** — склеенные из кусков байты: сервер→клиент `svc_*`, клиент→сервер `clc_*`.
3. **Signon** — конечный автомат из 4 шагов поверх reliable-канала, который переводит клиента из «загрузка» в «в игре».

Ключевое: **signon — это не только сеть, это стейт-машина загрузки уровня.** В single player всё то же самое ходит через loopback-драйвер (`net_loop.c`, без UDP), а демо — это просто записанный поток `svc_*`, начинающийся с signon (ответы при playback подавлены).

---

## 2. Handshake и стадии

OOB `connect` (клиент перечисляет поддерживаемые протоколы: 15 / 666 / 999) → сервер выбирает, шлёт `accept` → `cls.state = ca_connected`, `cls.signon = 0`, `SCR_BeginLoadingPlaque()`.

Дальше — четыре стадии. Каждая: сервер кладёт порцию данных в reliable-канал + `svc_signonnum N`; клиент парсит, выставляет `cls.signon = N` и вызывает `CL_SignonReply()`, который дописывает ответ в `cls.message`.

| `cls.signon` | Сервер шлёт | Клиент делает | Ответ клиента (`clc_stringcmd`) |
|---|---|---|---|
| **1** | `svc_print` (баннер версии), `svc_serverdata` (protocol, maxclients, gametype, имя уровня, список precache моделей, список precache звуков), `svc_cdtrack`, `svc_setview`, `svc_signonnum 1` | `CL_ClearState()`, парсит precache, **синхронно грузит модели/звуки** (тот самый hitch под loading plaque), запоминает `cl.viewentity` | `"prespawn"` |
| **2** | signon-буферы: `svc_lightstyle`×N, `svc_spawnstaticsound`×N; затем `svc_spawnbaseline`×N; `svc_signonnum 2` | создаёт `entity_t`, применяет baselines и lightstyles — мир собран | `"name \"…\""`, `"color %i %i"`, `"spawn <parms>"` |
| **3** | `svc_updatename` / `svc_updatefrags` / `svc_updatecolors` по всем слотам, `svc_updatestat` (total secrets/monsters), `svc_setangle`, clientdata, `svc_signonnum 3` | scoreboard, HUD-статы, начальный viewangle | `"begin"` |
| **4** | сервер выполняет QC-спавн игрока (`PutClientInServer`), ставит `client->spawned = true`, шлёт `svc_signonnum 4` | `cls.signon == SIGNONS (4)` → `SCR_EndLoadingPlaque()`, начинается обычная игра | — |

Почему именно так, а не одним блобом:

* **Зависимости по данным**: baselines ссылаются на *индексы* precache → модели обязаны быть загружены до стадии 2. Имя/цвет должны быть на сервере до того, как он рассылает scoreboard и вызывает QC-спавн.
* **Flow control**: reliable-канал однопоточный и ACK-gated; разбиение на стадии даёт естественные точки, где клиент может потратить кадр-другой на загрузку, а сервер — не переполнить `client->message`.
* **Инварианты**: `svc_signonnum` обработчик падает в `Host_Error`, если `N <= cls.signon` («Received signon %i when at %i») — строго монотонно. Пока `cls.signon != SIGNONS`, клиент **не шлёт `clc_move` вообще**; пока `!client->spawned`, сервер **не шлёт ему entity-апдейты**. Никакого «полуготового» состояния в симуляции нет.

Цена: минимум ~4 RTT на вход (в SP через loopback — почти бесплатно, но всё равно размазано по кадрам, см. ниже).

---

## 3. Как это ложится на игровой цикл

Один поток, сервер и клиент в одном `Host_Frame` (listen-server / SP). Схема:

```
Host_Frame(dt)
├─ Host_FilterTime()                 // host_frametime, ограничение host_maxfps
├─ Sys_SendKeyEvents / IN_Commands
├─ Cbuf_Execute()                    // ← здесь исполняется то, что накопил svc_stufftext
├─ NET_Poll()
├─ if (sv.active) Host_ServerFrame():
│   ├─ SV_ClearDatagram()
│   ├─ SV_CheckForNewClients()       // OOB connect → SV_ConnectClient → serverinfo + signonnum 1
│   ├─ SV_RunClients()               // разбор clc_*: "prespawn"/"spawn"/"begin" → стадии 2/3/4
│   ├─ SV_Physics()                  // QC think/move; не-spawned игрок не симулируется
│   └─ SV_SendClientMessages():
│        ├─ client->sendsignon → NET_SendMessage(reliable), как правило один буфер за кадр
│        └─ client->spawned    → снапшот в общий sv.datagram (unreliable)
│                                 + персональный client->message (reliable-события)
├─ CL_ReadFromServer()               // while (NET_GetMessage()) CL_ParseServerMessage()
│   └─ svc_signonnum → cls.signon = N → CL_SignonReply() → запись в cls.message
├─ CL_SendCmd():
│   ├─ if (cls.signon == SIGNONS) CL_SendMove()   // clc_move, UNRELIABLE, каждый кадр
│   └─ NET_SendMessage(cls.message)               // reliable: prespawn/name/color/spawn/begin
├─ CL_RelinkEntities()               // интерполяция между cl.mtime[0] и cl.mtime[1]
├─ SCR_UpdateScreen()                // signon < 4 → loading plaque, 3D-мир не рисуется
└─ S_Update()
```

Три буфера, которые надо держать в голове:

* **`cls.message`** (клиент) — надёжный поток команд. Ответы signon попадают сюда, а флашится он **в конце текущего кадра** в `CL_SendCmd`. Т.е. стадии квантованы кадрами: даже если два `svc_signonnum` пришли в одном пакете, ответы уедут одним сообщением на следующем флаше.
* **`sv.signon` / signon-буферы** (сервер) — то, что накопилось при спавне карты: lightstyles, ambient-звуки. Копируется в `client->message` на стадии prespawn и уезжает reliable.
* **`sv.datagram`** — общий unreliable-снапшот для всех *spawned* клиентов. Signon сюда никогда не попадает: потеря baselines/lightstyles недопустима.

Ещё две тонкости порядка:

* `svc_stufftext` **не исполняется при парсинге** — он кладётся в command buffer и выполняется на `Cbuf_Execute()` следующего кадра. Классический источник гонок у модов: мод шлёт `stufftext "cmd foo"` и ожидает эффект «сразу», а он приходит кадром позже.
* `CL_ReadFromServer` выгребает *все* готовые сообщения за кадр, поэтому парсинг может обогнать отправку ответов. Отсюда и `sendsignon` на сервере: пока флаг стоит, обычные апдейты этому клиенту не строятся, чтобы не перемешать снапшот с ещё не доехавшим signon.

Про тайминги: в ваниле сервер тикал раз в host-кадр, на dedicated — `sys_ticrate` (0.05 → 20 Гц). Порты ограничивают клиентский fps (`host_maxfps`) и интерполируют рендер между двумя последними снапшотами (`cl.mtime[0..1]`), поэтому «плавность» и частота симуляции — независимые вещи. Signon от этого не зависит: он привязан не к времени, а к количеству подтверждённых reliable-сообщений.

---

## 4. Что добавляет Ironwail

* **Протоколы 15 / 666 / 999**, согласование в `connect`/`accept`. 666 (Fitz) даёт `U_EXTEND1`: 16-битные индексы моделей и кадров, alpha, `U_LERPFINISH` (дробь оставшегося времени кадра — то, на чём работает плавная интерполяция анимаций, `r_lerpmodels`/`r_lerpmove`). 999 (RMQ) — float-координаты/углы и 32-битные номера энтити, т.е. снятие ванильных лимитов ±4096 юнитов и 8 бит на модель/кадр.
* **Большие буферы вместо ванильных 8000 байт** (`MAX_MSGLEN` до 64000) и **несколько signon-буферов**, которые отправляются порциями по кадрам. Именно это лечит легендарный signon overflow на Arcane Dimensions и прочих тяжёлых модах: ванильный сервер падал, потому что lightstyles + baselines не влезали в одно сообщение.
* Датаграмма по-прежнему ≤ MTU, поэтому reliable-фрагментация и ACK-логика остаются как в оригинале — увеличение `MAX_MSGLEN` не отменяет «одно сообщение в полёте».
* Как и другие порты, Ironwail фильтрует `svc_stufftext` (сервер не должен иметь возможность исполнять произвольные команды на клиенте) — историческая дыра ванильного протокола.
* Демо-файл = записанный signon + покадровые `svc_*`; playback гоняет тот же `CL_ParseServerMessage`, но `CL_SignonReply`/`CL_SendMove` подавлены (`cls.demoplayback`).

---

## 5. Отладка

* `developer 1` → в консоли видно `Serverinfo packet received.` и `CL_SignonReply: 1..4` — прямая трассировка стадий.
* `cl_shownet 1` — размеры входящих пакетов; `cl_shownet 2` — разбор каждого `svc_*` по именам. Лучший способ увидеть, где именно застрял signon.
* Типовые симптомы: `Received signon N when at M` (нарушена монотонность/дубль), `Illegible server message` / `svc_bad` (рассинхрон кодировки — почти всегда несовпадение версии протокола или битовых флагов апдейта), зависание на loading plaque без ошибок (не доехал reliable-кусок → смотри ретрансмиты/`net_messagetimeout`).

Если хочешь, могу разобрать по байтам конкретный участок — например `svc_spawnbaseline` + битовые флаги `U_*` для 666/999, или точную нарезку signon-буферов в `SV_SendClientMessages` — там как раз начинается расхождение ванилы и Ironwail.
