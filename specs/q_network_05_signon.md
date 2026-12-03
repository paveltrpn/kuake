# Quake 1 / Ironwail: signon-протокол и его место в кадре

Ниже — каноническая механика id Quake (которую Ironwail наследует по линии FitzQuake → QuakeSpasm) плюс отличия Ironwail. Раскладку полей даю схематично: ширина/порядок зависят от версии протокола, эталон — `CL_ParseServerInfo`, `CL_SignonReply`, `SV_SendServerinfo`, `Host_PreSpawn_f`/`Host_Spawn_f`/`Host_Begin_f` (`host_cmd.c`). Все утверждения сверены с локальными исходниками Ironwail (`/mnt/main/sources/ironwail/Quake`).

---

## 1. Три слоя, которые надо различать

1. **Транспорт (`net_dgrm.c`)** — UDP. Заголовок датаграммы: `[int32 flags|length][int32 sequence]`. Флаги: `DATA`, `ACK`, `NAK`, `EOM`, `UNRELIABLE`, `CTL`.
   * **Reliable**: сообщение режется на куски ≤ размера датаграммы (~1024–1400 байт), последний с `EOM`; каждый кусок ACK-ается, при таймауте (`net_messagetimeout`) — ретрансмит. Одновременно «в полёте» одно reliable-сообщение: `NET_CanSendMessage()` вернёт false, пока предыдущее не подтверждено.
   * **Unreliable**: один пакет, без ACK и ретрансмита, может быть потерян/переупорядочен.
   * **OOB/control**: в заголовке датаграммы выставлен бит `NETFLAG_CTL` (0x80000000), дальше — бинарные опкоды `CCREQ_*`/`CCREP_*` (`net_defs.h`): `CCREQ_CONNECT` (0x01: строка `"QUAKE"` + байт `NET_PROTOCOL_VERSION`), `CCREQ_SERVER/PLAYER/RULE_INFO` (0x02–0x04), ответы `CCREP_ACCEPT` (0x81: long-порт) / `CCREP_REJECT` (0x82: строка-причина) / `CCREP_*_INFO` (0x83–0x85). Игровой разбор (`net_dgrm.c`) молча пропускает CTL-пакеты, пришедшие на игровой сокет. Строковый OOB с ведущим `0xFFFFFFFF` (`connect`/`getinfo`…) — это конвенция QuakeWorld, в NQ/Ironwail её нет; loopback-драйвер (`net_loop.c`) OOB-слоя не имеет вообще.
2. **Поток сообщений** — склеенные из кусков байты: сервер→клиент `svc_*`, клиент→сервер `clc_*`.
3. **Signon** — конечный автомат из 4 шагов поверх reliable-канала, который переводит клиента из «загрузка» в «в игре».

Ключевое: **signon — это не только сеть, это стейт-машина загрузки уровня.** В single player всё то же самое ходит через loopback-драйвер (`net_loop.c`, без UDP), а демо — это просто записанный поток `svc_*`, начинающийся с signon (ответы при playback подавлены).

---

## 2. Handshake и стадии

OOB-хендшейк — бинарный CTL-обмен: клиент шлёт `CCREQ_CONNECT` (`"QUAKE"` + байт `NET_PROTOCOL_VERSION` = 3 — это только транспортный уровень; выбор игрового протокола 15 / 666 / 999 происходит позже, в `svc_serverinfo`), сервер отвечает `CCREP_ACCEPT` (порт) или `CCREP_REJECT` (причина). После accept клиент ставит `cls.state = ca_connected` и `CL_ClearSignons()` → `cls.signon = 0`, включает loading plaque. Отдельного состояния «ca_active» в Ironwail нет — «в игре» определяется как `cls.signon == SIGNONS`.

Дальше — четыре стадии. Стадии 1–3 устроены одинаково: сервер кладёт порцию данных в reliable-канал + `svc_signonnum N`; клиент парсит, выставляет `cls.signon = N` и вызывает `CL_SignonReply()`, который дописывает ответ в `cls.message`. Стадия 4 — исключение: серверного `svc_signonnum 4` не существует (см. таблицу).

| `cls.signon` | Сервер шлёт | Клиент делает | Ответ клиента (`clc_stringcmd`) |
|---|---|---|---|
| **1** | `svc_print` (баннер «FITZQUAKE %1.2f SERVER»), `svc_serverinfo` (protocol, maxclients, gametype, имя уровня, список precache моделей, список precache звуков), `svc_cdtrack`, `svc_setview`, `svc_signonnum 1` | `CL_ClearState()`, парсит precache, **синхронно грузит модели/звуки** (тот самый hitch под loading plaque), запоминает `cl.viewentity` | `"prespawn"` — **не сразу**: `CL_SignonReply(1)` только ставит `cl.sendprespawn`, а сама команда пишется в `cls.message` из `_Host_Frame` следующего кадра, после `CL_LoadCSProgs` |
| **2** | signon-буферы: `svc_spawnstatic`/`svc_spawnstatic2` (QC `makestatic`), `svc_spawnstaticsound`/`svc_spawnstaticsound2` (`ambientsound`), затем `svc_spawnbaseline`/`svc_spawnbaseline2` (`SV_CreateBaseline`); `svc_signonnum 2` | создаёт static-энтити и звуки, применяет baselines — мир собран | `"name \"…\""`, `"color %i %i"`, `"spawn <parms>"` |
| **3** | пересобирается вручную `Host_Spawn_f`: `svc_lightstyle` (все 64 стиля), `svc_updatename` / `svc_updatefrags` / `svc_updatecolors` по всем слотам, `svc_updatestat` (total secrets/monsters и счётчики игрока), `svc_setangle`, clientdata, `svc_signonnum 3` | scoreboard, HUD-статы, начальный viewangle | `"begin"` |
| **4** | **ничего** — `svc_signonnum 4` сервер не шлёт; на `"begin"` `Host_Begin_f` лишь ставит `client->spawned = true` | первый fast-update после `begin`: `CL_ParseUpdate` сам ставит `cls.signon = SIGNONS (4)` → `SCR_EndLoadingPlaque()`, начинается обычная игра | — |

Суффикс «2» (`svc_spawnstatic2`, `svc_spawnbaseline2`, `svc_spawnstaticsound2`) — это вариант Fitz-666 с 16-битными индексами моделей/звуков (плюс alpha/scale), а не «второе сообщение»; сервер выбирает вариант по согласованному протоколу. При `sv.loadgame` `Host_Spawn_f` пропускает `ClientConnect`/`PutClientInServer` (мир уже восстановлен из сохранения), а `svc_setangle` берёт углы из `v_angle` и не шлёт roll.

Почему именно так, а не одним блобом:

* **Зависимости по данным**: baselines ссылаются на *индексы* precache → модели обязаны быть загружены до стадии 2. Имя/цвет должны быть на сервере до того, как он рассылает scoreboard и вызывает QC-спавн.
* **Flow control**: reliable-канал однопоточный и ACK-gated; разбиение на стадии даёт естественные точки, где клиент может потратить кадр-другой на загрузку, а сервер — не переполнить `client->message`.
* **Инварианты**: `svc_signonnum` обработчик падает в `Host_Error`, если `N <= cls.signon` («Received signon %i when at %i») — строго монотонно. Пока `cls.signon != SIGNONS`, клиент **не шлёт `clc_move` вообще**; пока `!client->spawned`, сервер **не шлёт ему entity-апдейты**. Никакого «полуготового» состояния в симуляции нет.

Цена: минимум ~4 RTT на вход (в SP через loopback — почти бесплатно, но всё равно размазано по кадрам, см. ниже).

### Signon-буферы на сервере

Что накопилось при спавне карты, живёт не в одном буфере, а в цепочке до 256 штук:

* Константы: `MAX_SIGNON_BUFFERS 256` (`server.h`), `SIGNON_SIZE 31500` на буфер (`sv_main.c`). `sv.signon` — указатель на *текущий* буфер в массиве `signon_buffers[]`.
* Наполнение — во время загрузки карты, из QC через `WriteDest(MSG_INIT)` (`pr_cmds.c`), который возвращает `sv.signon`: `PF_makestatic` пишет `svc_spawnstatic`/`svc_spawnstatic2`, `PF_ambientsound` — `svc_spawnstaticsound`/`svc_spawnstaticsound2`; после QC-спавна `SV_CreateBaseline` дописывает `svc_spawnbaseline`/`svc_spawnbaseline2` для всех энтити. Lightstyles в signon-буферы **не пишутся** — они целиком уходят в `Host_Spawn_f` (стадия 3), а `PF_lightstyle` при живом сервере шлёт изменения прямо в `client->message`.
* Переполнения нет: `SV_ReserveSignonSpace()` перед записью проверяет место и при нехватке заводит новый буфер (`SV_AddSignonBuffer`). `SV_SpawnServer` в конце предупреждает (`Con_DWarning`), если суммарный signon превысил 63998 байт — лимит QuakeSpasm-совместимых клиентов.
* Расходует буферы конечный автомат `client->sendsignon` (`sendsignon_e`): `PRESPAWN_DONE` (0) = «ничего не ждёт». На `"prespawn"` `Host_PreSpawn_f` **только выставляет** `PRESPAWN_SIGNONBUFS` и `signonidx = 0` — само копирование происходит в `SV_SendClientMessages`: удалённым клиентам — один буфер за тик (защита от переполнения датаграммы у клиентов с лимитом 32000), локальному — все сразу. Когда всё скопировано → `PRESPAWN_SIGNONMSG` → дописывается `svc_signonnum 2` → `PRESPAWN_FLUSH`; после успешной отправки → `PRESPAWN_DONE`.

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
│   ├─ SV_RunClients()               // разбор clc_*: "prespawn"/"spawn" → стадии 2/3, "begin" → spawned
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
* **`sv.signon` / signon-буферы** (сервер) — то, что накопилось при спавне карты: static-энтити, ambient-звуки, baselines. Копируются в `client->message` на стадии prespawn и уезжают reliable (см. «Signon-буферы на сервере» выше).
* **`sv.datagram`** — общий unreliable-снапшот для всех *spawned* клиентов. Signon сюда никогда не попадает: потеря baselines/lightstyles недопустима.

Ещё две тонкости порядка:

* `svc_stufftext` **не исполняется при парсинге** — он кладётся в command buffer и выполняется на `Cbuf_Execute()` следующего кадра. Классический источник гонок у модов: мод шлёт `stufftext "cmd foo"` и ожидает эффект «сразу», а он приходит кадром позже.
* `CL_ReadFromServer` выгребает *все* готовые сообщения за кадр, поэтому парсинг может обогнать отправку ответов. Отсюда и `sendsignon` на сервере: пока флаг стоит, обычные апдейты этому клиенту не строятся, чтобы не перемешать снапшот с ещё не доехавшим signon.

Про тайминги: в ваниле сервер тикал раз в host-кадр, на dedicated — `sys_ticrate` (0.05 → 20 Гц). Порты ограничивают клиентский fps (`host_maxfps`) и интерполируют рендер между двумя последними снапшотами (`cl.mtime[0..1]`), поэтому «плавность» и частота симуляции — независимые вещи. Signon от этого не зависит: он привязан не к времени, а к количеству подтверждённых reliable-сообщений.

---

## 4. Что добавляет Ironwail

* **Протоколы 15 / 666 / 999**, согласование в `connect`/`accept`. 666 (Fitz) даёт `U_EXTEND1`: 16-битные индексы моделей и кадров, alpha, `U_LERPFINISH` (дробь оставшегося времени кадра — то, на чём работает плавная интерполяция анимаций, `r_lerpmodels`/`r_lerpmove`). 999 (RMQ) — float-координаты/углы и 32-битные номера энтити, т.е. снятие ванильных лимитов ±4096 юнитов и 8 бит на модель/кадр.
* **Большие буферы вместо ванильных 8000 байт** (`MAX_MSGLEN` до 64000) и **несколько signon-буферов** (до 256 по 31500 байт), которые отправляются порциями по кадрам. Именно это лечит легендарный signon overflow на Arcane Dimensions и прочих тяжёлых модах: ванильный сервер падал, потому что static-энтити + baselines не влезали в одно сообщение.
* Датаграмма по-прежнему ≤ MTU, поэтому reliable-фрагментация и ACK-логика остаются как в оригинале — увеличение `MAX_MSGLEN` не отменяет «одно сообщение в полёте».
* **Нет `ca_active` в `cactive_t`** — только `ca_dedicated` / `ca_disconnected` / `ca_connected`; «в игре» определяется не состоянием, а `cls.signon == SIGNONS`.
* **Стадия 4 ставится клиентом**: `CL_ParseUpdate` при первом fast-update после `begin` сам выставляет `cls.signon = SIGNONS`; серверного `svc_signonnum 4` не существует.
* **`Host_Reconnect_f` игнорируется при `cls.demoplayback`** (fix от Baker) — cross-map demo playback не срывается на `reconnect` от смены уровня.
* **`cls.message` на клиенте крошечный** — `SZ_Alloc(&cls.message, 1024)` в `CL_Init`; ответные команды signon обязаны флашиться каждый кадр (`CL_SendCmd`), копить их дольше кадра негде.
* Как и другие порты, Ironwail фильтрует `svc_stufftext` (сервер не должен иметь возможность исполнять произвольные команды на клиенте) — историческая дыра ванильного протокола.
* Демо-файл = записанный signon + покадровые `svc_*`; playback гоняет тот же `CL_ParseServerMessage`, но `CL_SignonReply`/`CL_SendMove` подавлены (`cls.demoplayback`).

---

## 5. Жизненный цикл signon

Где `cls.signon` сбрасывается и почему это важно для changelevel и демо:

* **connect**: `Host_Connect_f` → `CL_EstablishConnection` ставит `cls.state = ca_connected` и вызывает `CL_ClearSignons()`; следом `Host_Connect_f` вызывает `Host_Reconnect_f`, который включает loading plaque и зовёт `CL_ClearSignons` ещё раз.
* **changelevel**: перед выгрузкой карты сервер шлёт `SV_SendReconnect` — `svc_stufftext "reconnect"` всем клиентам (локальному команда исполняется сразу). На клиенте `Host_Reconnect_f` (с guard-ом `cls.demoplayback`) делает plaque + `CL_ClearSignons`. Сервер же в `SV_SpawnServer` через `Host_ClearMemory` делает голое `cls.signon = 0` — именно голое присваивание, не `CL_ClearSignons`: тот определён в `cl_demo.c` и чистит ещё и `demo_head`. После спавна новой карты `SV_SpawnServer` перевыполняет `SV_SendServerinfo` всем активным клиентам — т.е. changelevel это полный повторный signon 1..N.
* **disconnect**: `CL_Disconnect` шлёт `clc_disconnect` (unreliable), зовёт `NET_Close`, ставит `cls.state = ca_disconnected` и `CL_ClearSignons`.
* **демо**: `CL_ClearSignons` живёт в `cl_demo.c` — сбрасывает `cls.signon` и чистит `demo_head` (буфер «шапки»). `CL_GetDemoMessage` гейтится `cls.signon == SIGNONS`. При записи с середины игры (в момент `cls.signon < 2` все входящие сообщения копятся в `demo_head`) демо открывается replay-ом `demo_head` плюс синтетическим усечённым signon текущего состояния (имена/цвета/фраги, lightstyles, статы, `svc_setview`), оканчивающимся `svc_signonnum 3`. При playback ответы клиента подавлены: `CL_SendCmd` просто очищает `cls.message` и выходит.
* **keepalive**: пока клиент активен, но не spawned и ничего не ждёт (`sendsignon == PRESPAWN_DONE`), сервер шлёт `SV_SendNop` раз в 5 секунд, чтобы reliable-канал не считался мёртвым.
* Итого, `cls.signon` меняют только: `CL_ClearSignons` (connect/reconnect/disconnect/демо), голое присваивание в `Host_ClearMemory` (путь смены карты) и клиентская установка в `SIGNONS` в `CL_ParseUpdate`. `CL_ParseServerInfo` сам его не трогает — но вызываемый им `CL_ClearState` в конце зовёт `CL_ClearSignons`.

---

## 6. Отладка

* `developer 1` → в консоли видно `Serverinfo packet received.` и `CL_SignonReply: 1..4` — прямая трассировка стадий.
* `cl_shownet 1` — размеры входящих пакетов; `cl_shownet 2` — разбор каждого `svc_*` по именам. Лучший способ увидеть, где именно застрял signon.
* Типовые симптомы: `Received signon N when at M` (нарушена монотонность/дубль), `Illegible server message` / `svc_bad` (рассинхрон кодировки — почти всегда несовпадение версии протокола или битовых флагов апдейта), зависание на loading plaque без ошибок (не доехал reliable-кусок → смотри ретрансмиты/`net_messagetimeout`).
* Зависание на plaque **после** `"begin"` — сервер уже поставил `spawned`, но до клиента не доехал первый fast-update: стадию 4 ставит только `CL_ParseUpdate`, серверного `signonnum 4` нет. Смотри unreliable-канал.
* Гонки на changelevel — смотри пару `svc_stufftext "reconnect"` → `Host_Reconnect_f` на клиенте и голое `cls.signon = 0` в `Host_ClearMemory` на сервере: сброс на клиенте и на сервере не атомарны относительно друг друга.
