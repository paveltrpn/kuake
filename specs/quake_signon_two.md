# Quake (ironwail): транспорт vs игровой протокол. Signon во всех деталях

База: схема `Host_Frame` → `CL_SendCmd` / `Host_ServerFrame` / `CL_ReadFromServer`.
Здесь она расширена: чёткая граница слоёв, полный разбор signon-рукопожатия,
таблица значений `cls.signon` и устройство серверного signon-буфера.
Все ссылки проверены по исходникам ironwail (master).

---

## 1. Карта слоёв: что относится к транспорту, а что к протоколу

```
┌──────────────────────────────────────────────────────────────────────┐
│ ИГРОВОЙ ПРОТОКОЛ (знает про мир, эдикты, стадии подключения)          │
│  protocol.h: clc_*/svc_*, U_*/SU_*, версии 15/666/999                 │
│  sv_main.c / sv_user.c / host_cmd.c   — серверная логика протокола    │
│  cl_main.c / cl_parse.c / cl_input.c  — клиентская логика протокола   │
│  common.c: sizebuf_t + MSG_Write*/MSG_Read* — сериализация            │
│  signon: cls.signon, sv.signon_buffers[], client->sendsignon          │
├──────────────────────────────────────────────────────────────────────┤
│ ТРАНСПОРТ (НЕ знает, что внутри сообщений; возит непрозрачные байты)  │
│  net_main.c: фасад NET_*, таблица net_drivers[], qsocket_t, hostcache │
│  net_loop.c: loopback (одиночная игра)                                │
│  net_dgrm.c: надёжность поверх UDP (ARQ, sequence, ACK, ретрансмит)   │
│  net_udp.c + net_bsd.c/net_wins.c: сырые UDP-сокеты, broadcast        │
└──────────────────────────────────────────────────────────────────────┘
```

### 1.1 Разграничение ответственности

| Вопрос | Кто отвечает |
|---|---|
| Доставка байтов, порядок, дедупликация, ретрансмит | транспорт (`net_dgrm.c`) |
| Установка соединения (CCREQ_CONNECT → CCREP_ACCEPT, смена порта) | транспорт (`net_dgrm.c`) |
| Поиск серверов (broadcast, hostcache) | транспорт (`net_dgrm.c` + `net_main.c`) |
| Разбиение на reliable/unreliable (механизм) | транспорт |
| **Выбор**, что слать reliable, а что unreliable (политика) | игровой протокол (`sv_main.c`, `cl_input.c`) |
| Формат сообщений (`svc_*`, `clc_*`, координаты, биты U_*/SU_*) | игровой протокол (`protocol.h`, `MSG_*`) |
| Рукопожатие входа в игру (serverinfo → prespawn → spawn → begin) | игровой протокол (signon) |
| Смысл `svc_signonnum`, `svc_spawnbaseline`, `clc_move` | игровой протокол |
| Версии протокола 15/666/999 и их флаги | игровой протокол (`sv_protocol`, `cl.protocol`) |

Ключевой критерий: **транспорт можно целиком заменить (на TCP, как в kuake),
не тронув ни одного `svc_*`/`clc_*` и ни одной стадии signon.**
`NET_GetMessage()` возвращает `sizebuf_t net_message` — что внутри, транспорт не смотрит.
Единственное «протекание» протокола в транспорт — control-пакеты handshake
(`"QUAKE"` + `NET_PROTOCOL_VERSION = 3`), но это версия *транспорта*, не игрового протокола
(игровая версия — 15/666/999 — передаётся позже внутри `svc_serverinfo`).

### 1.2 Файлы транспорта

| Файл | Содержимое |
|---|---|
| `net_main.c` | `NET_Connect/CheckNewConnections/GetMessage/SendMessage/SendUnreliableMessage/CanSendMessage/Close/Poll`, таблица `net_drivers[]` (`sfunc`/`dfunc`), пул `qsocket_t`, hostcache |
| `net_loop.c` | `Loop_*`: memcpy в кольцевые буферы; `canSend=false` до вычитки получателем (backpressure даже в SP) |
| `net_dgrm.c` | вся ARQ-машина + control-канал (см. §2) |
| `net_udp.c`, `net_bsd.c`, `net_wins.c` | landriver: `Open_Socket/Read/Write/Broadcast/Connect`, неблокирующие сокеты |
| `net.h` | публичный API и `NET_MAXMESSAGE` |

### 1.3 Файлы игрового протокола

| Файл | Содержимое |
|---|---|
| `protocol.h` | номера `clc_*`/`svc_*`, биты fast-update `U_*`, биты `SU_*`, `PROTOCOL_NETQUAKE=15`, `PROTOCOL_FITZQUAKE=666`, `PROTOCOL_RMQ=999`, `PRFL_*` |
| `common.c` | `sizebuf_t`, `MSG_WriteByte/Short/Long/Float/Coord/Angle/String`, `SZ_Write/SZ_Clear` |
| `sv_main.c` | `SV_SendServerinfo`, `SV_ConnectClient`, `SV_SendClientMessages` (в т.ч. signon-насос), `SV_SendClientDatagram`, `SV_CreateBaseline`, `sv.signon_buffers` |
| `host_cmd.c` | `Host_PreSpawn_f`, `Host_Spawn_f`, `Host_Begin_f` — обработчики signon-команд клиента |
| `sv_user.c` | `SV_ReadClientMessage` (разбор `clc_*`), `SV_ReadClientMove`, `SV_RunClients` |
| `cl_parse.c` | `CL_ParseServerMessage` (разбор `svc_*`), `CL_ParseServerInfo`, `CL_ParseUpdate` (финальный переход signon→4) |
| `cl_main.c` | `CL_EstablishConnection`, `CL_SignonReply`, `CL_Disconnect` |
| `cl_input.c` | `CL_SendCmd`, `CL_BaseMove` (гейт `cls.signon == SIGNONS`), `CL_SendMove` |
| `host.c` | `_Host_Frame`: отправка `prespawn` по флагу `cl.sendprespawn`, порядок веток кадра |

---

## 2. Транспортный уровень подробно

### 2.1 Проводной формат (net_dgrm.c)

Каждый UDP-пакет — 8-байтовый заголовок + payload:

```
[4 байта BigLong] length | flags   (младшие 16 бит — длина всего пакета, старшие — флаги)
[4 байта BigLong] sequence
[payload ≤ MAX_DATAGRAM]
```

Флаги (стандартные quake-значения, `NETFLAG_LENGTH_MASK = 0x0000ffff`):

| Флаг | Значение | Смысл |
|---|---|---|
| `NETFLAG_DATA` | `0x00010000` | фрагмент надёжного сообщения |
| `NETFLAG_ACK` | `0x00020000` | подтверждение (пакет без payload, sequence = полученный) |
| `NETFLAG_EOM` | `0x00080000` | end of message — последний фрагмент |
| `NETFLAG_UNRELIABLE` | `0x00100000` | ненадёжная датаграмма (своя нумерация) |
| `NETFLAG_CTL` | `0x80000000` | control-канал (handshake, slist) |

### 2.2 Надёжный канал: stop-and-wait ARQ, окно = 1

Состояние в `qsocket_t`: `canSend`, `sendSequence`, `ackSequence`, `receiveSequence`,
`sendMessage[NET_MAXMESSAGE]`, `sendMessageLength`, `sendNext`, `lastSendTime`,
`receiveMessage`, `receiveMessageLength`.

Отправка (`Datagram_SendMessage`, проверено по коду):
1. `memcpy` всего сообщения в `sock->sendMessage`;
2. отправка **только первого фрагмента** (`≤ MAX_DATAGRAM`), `canSend = false`;
3. если сообщение длиннее `MAX_DATAGRAM` — флаг `EOM` не ставится, остаток уйдёт позже.

Приём (`Datagram_GetMessage`):
- в начале: `if (!canSend && net_time - lastSendTime > 1.0) ReSendMessage()` —
  фиксированный RTO 1 с, без backoff;
- на каждый `NETFLAG_DATA` немедленно шлётся ACK (даже на дубликат);
- дубликаты (`sequence != receiveSequence`) отбрасываются после ACK;
- фрагменты копятся в `receiveMessage`, по `EOM` собирается полное сообщение → `ret = 1`;
- ACK принимается только если `sequence == sendSequence - 1` (иначе «Stale ACK»);
  по ACK: `sendMessageLength -= MAX_DATAGRAM`; есть остаток → `sendNext = true`
  (следующий фрагмент уйдёт из `CanSendMessage`/конца `GetMessage`), нет → `canSend = true`;
- пакет с чужого адреса — «Forged packet received», отбрасывается.

Ненадёжный канал (`Datagram_SendUnreliableMessage` / приём):
- отдельная нумерация `unreliableSendSequence` / `unreliableReceiveSequence`;
- `sequence < expected` → «stale datagram», дроп; пропуск вперёд → считается потерей
  (`droppedDatagrams`), но сообщение принимается; никаких ACK и ретрансмитов;
- `NET_GetMessage` возвращает **2** для unreliable, **1** для reliable, **0** — пусто,
  **−1** — соединение мертво.

### 2.3 Control-канал и транспортный handshake (это НЕ signon)

`_Datagram_Connect` (клиент): до 3 попыток, каждая ждёт ответ 2.5 с:
```
CCREQ_CONNECT: "QUAKE" + NET_PROTOCOL_VERSION(=3)   → на порт 26000 (net_hostport)
CCREP_ACCEPT:  [long] номер «персонального» порта   → клиент делает dfunc.Connect на новый порт
CCREP_REJECT:  строка причины ("Incompatible version", "Server is full", "You have been banned")
```
`_Datagram_CheckNewConnections` (сервер) дополнительно обслуживает
`CCREQ_SERVER_INFO / CCREQ_PLAYER_INFO / CCREQ_RULE_INFO` (браузер серверов),
повторный connect от того же адреса < 2 с → повторный ACCEPT (потерянный ответ),
возврат после краша → `NET_Close` старого сокета. Broadcast-поиск (`SearchForHosts`)
шлёт `CCREQ_SERVER_INFO` широковещательно и наполняет hostcache.

После ACCEPT транспорт считает соединение установленным. Всё, что дальше
(serverinfo, prespawn, spawn, begin) — уже игровой протокол.

### 2.4 Константы (проверено: quakedef.h, net.h, sv_main.c)

```c
#define MAX_MSGLEN      64000   // max length of a reliable message   // ericw -- was 32000
#define MAX_DATAGRAM    64000   // max length of unreliable message   // johnfitz -- was 1024
#define DATAGRAM_MTU    1400    // лимит unreliable для НЕлокальных клиентов (анти-IP-фрагментация)
#define NET_MAXMESSAGE  65535   // net.h, размер приёмного net_message // ericw -- was 32000
```

Нюанс ironwail: `MAX_MSGLEN == MAX_DATAGRAM == 64000`, поэтому фрагментация reliable
на практике **не срабатывает** (сообщение всегда влезает в один фрагмент) — механизм
оставлен, но спит. У QS `MAX_DATAGRAM = 32000`, у vanilla — 8000-байтовые буферы;
именно ради них сервер до сих пор режет signon на чанки (см. §5).
`SV_SendClientDatagram` для нелокального клиента ограничивает датаграмму
`DATAGRAM_MTU = 1400`, для LOCAL — полные 64000.

### 2.5 Keepalive и таймауты

- Сервер → незаспавненный клиент: `SV_SendNop()` — `svc_nop` по **unreliable**,
  если `realtime - last_message > 5` (вызывается из `SV_SendClientMessages`).
- Клиент → сервер во время signon: `CL_SendMove(NULL)` шлёт **пустой** unreliable-пакет
  (8 байт заголовка) — тоже keepalive; первые два `movemessages` вообще дропаются
  («leftover inputs from the last level»).
- Ретрансмит надёжного — 1 с внутри драйвера.
- В vanilla был `net_messagetimeout` (дроп молчащих); в текущем `Datagram_GetMessage`
  ironwail этой проверки нет — живость поддерживается keepalive с обеих сторон.

---

## 3. Игровой протокол подробно

### 3.1 Сообщения (protocol.h, проверено)

Клиент → сервер (`clc_*`): `bad=0, nop=1, disconnect=2, move=3, stringcmd=4`.
Разбор — `SV_ReadClientMessage` (sv_user.c): `clc_move → SV_ReadClientMove`,
`clc_stringcmd →` белый список команд (`status/name/color/say/.../spawn/begin/prespawn`)
→ `Cmd_ExecuteString(s, src_client)`.

Сервер → клиент (`svc_*`, выборка): 
`nop=1, disconnect=2, updatestat=3, setview=5, sound=6, time=7, print=8, stufftext=9,
setangle=10, serverinfo=11, lightstyle=12, updatename=13, updatefrags=14, clientdata=15,
updatecolors=17, particle=18, damage=19, spawnstatic=20, spawnbaseline=22,
temp_entity=23, setpause=24, `**`signonnum=25`**`, centerprint=26, spawnstaticsound=29,
intermission=30, finale=31, cdtrack=32, cutscene=34`;
FitzQuake-добавки: `skybox=37, bf=40, fog=41, spawnbaseline2=42, spawnstatic2=43,
spawnstaticsound2=44`. Байт со старшим битом (`U_SIGNAL=0x80`) — fast update эдикта.

Версии: `sv_protocol` в ironwail по умолчанию **999 (RMQ)**; клиент принимает 15/666/999
(`CL_ParseServerInfo`), флаги `PRFL_*` (int32-координаты и т.п.) читаются только для 999.

### 3.2 Буферы протокола (кто что аккумулирует)

| Буфер | Где | Канал | Содержимое |
|---|---|---|---|
| `cls.message` | клиент | reliable | `clc_stringcmd` (prespawn/name/color/spawn/begin, say, impulse-команды) |
| `buf[128]` в `CL_SendMove` | клиент | unreliable | `clc_move` (углы, move, кнопки) — сразу в сеть |
| `client->message` (`msgbuf[MAX_MSGLEN]`) | сервер, на клиента | reliable | signon-порции, scoreboard, lightstyles, stats, `svc_print/stufftext` |
| `sv.datagram` | сервер, общий | unreliable | события кадра: `svc_sound`, `svc_particle`, `svc_temp_entity` — копируется в датаграмму каждому, если влезает |
| `sv.reliable_datagram` | сервер, общий | reliable | рассылка всем: смена имён/цветов/паузы — в конце кадра копируется в `client->message` каждого |
| `sv.signon_buffers[]` | сервер, общий | reliable | записанный снапшот уровня для новичков (§5) |

Политика: всё, что нельзя потерять (снапшот мира, счёт, конфиги), — reliable;
всё, что устаревает за кадр (позиции эдиктов, ввод), — unreliable.
**Выбор канала делает протокол, доставку гарантирует транспорт.**

---

## 4. Signon: что это, кто участвует, полный таймлайн

### 4.1 Определение

**Signon — прикладное рукопожатие входа в игру поверх уже установленного транспорта.**
Клиент должен получить снапшот мира (precache-списки, статические сущности, baseline
всех эдиктов, lightstyles, счёт, своё состояние) и подтвердить каждую стадию, прежде
чем сервер начнёт слать ему игровые датаграммы. Всё signon-общение идёт **только по
reliable-каналу** (`NET_SendMessage`): потеря baseline невосполнима датаграммами.

Зачем стадии, а не один большой пакет:
1. клиент не может разобрать baseline, пока не загрузил модели/звуки по precache-списку;
2. сервер не может вызвать `PutClientInServer`, пока клиент не увидел мир;
3. каждая стадия — явная квитанция (`clc_stringcmd`), т.е. прикладной stop-and-wait
   поверх транспортного stop-and-wait.

### 4.2 Четыре сущности с именем «signon»

| Сущность | Где | Тип | Смысл |
|---|---|---|---|
| `cls.signon` | client.h | `int`, 0..`SIGNONS`(=4) | стадия клиента: «сколько signon-шагов пройдено» |
| `sv.signon` / `sv.signon_buffers[]` | server.h | цепочка `sizebuf_t*` | записанный снапшот уровня (signonbuf, §5) |
| `client->sendsignon` + `client->signonidx` | server.h | `enum sendsignon_e` + индекс | серверный насос: что и куда дослать этому клиенту |
| `cl.sendprespawn` | client.h | `qboolean` | отложенная отправка "prespawn" (сначала загрузка CSQC) |

```c
// client.h
#define SIGNONS 4   // signon messages to receive before connected
int signon;         // 0 to SIGNONS

// server.h
enum sendsignon_e {
    PRESPAWN_DONE,          // 0 — ничего не ждём
    PRESPAWN_FLUSH = 1,     // 1 — в client->message лежит готовая порция, слить в сеть
    PRESPAWN_SIGNONBUFS,    // 2 — копировать signon-буферы в client->message
    PRESPAWN_SIGNONMSG,     // 3 — буферы кончились, дописать svc_signonnum 2
};
```

### 4.3 Полный таймлайн

```
ТРАНСПОРТ:  CCREQ_CONNECT → CCREP_ACCEPT → персональный порт        (net_dgrm.c)
─────────────────────────────────────────────────────────────────────────────
СЕРВЕР: SV_CheckForNewClients → NET_CheckNewConnections → SV_ConnectClient
        client->active=true, spawned=false, name="unconnected",
        SetNewParms → spawn_parms; затем SV_SendServerinfo:
          svc_print("FITZQUAKE 0.85 SERVER (crc)")
          svc_serverinfo: protocol(999) [+protocolflags], maxclients,
                          gametype, levelname, model_precache[], sound_precache[]
          svc_cdtrack, svc_setview(номер эдикта игрока)
          svc_signonnum 1
          client->sendsignon = PRESPAWN_FLUSH
        → SV_SendClientMessages: NET_SendMessage (reliable)

КЛИЕНТ: CL_ParseServerMessage:
          svc_serverinfo → CL_ParseServerInfo: CL_ClearState, парс протокола,
            загрузка ВСЕХ моделей/звуков (долго; CL_KeepaliveMessage качает сеть)
          svc_signonnum 1 → cls.signon: 0→1 → CL_SignonReply:
            case 1: cl.sendprespawn = true   (ничего не шлём прямо сейчас!)

КЛИЕНТ: _Host_Frame (host.c), следующий тик:
          if (cl.sendprespawn) { CL_LoadCSProgs(); cl.sendprespawn=false;
            MSG_WriteByte(&cls.message, clc_stringcmd);
            MSG_WriteString(&cls.message, "prespawn"); }
          → CL_SendCmd: NET_SendMessage(cls.message)   // "prespawn" ушёл

СЕРВЕР: clc_stringcmd "prespawn" → Host_PreSpawn_f (host_cmd.c):
          client->sendsignon = PRESPAWN_SIGNONBUFS; client->signonidx = 0;
        → SV_SendClientMessages порциями копирует sv.signon_buffers[]
          в client->message, в конце дописывает svc_signonnum 2 (§5.4)

КЛИЕНТ: разбирает снапшот: svc_spawnstatic(2) → статические сущности,
          svc_spawnstaticsound(2) → эмбиенты, svc_spawnbaseline(2) → baseline эдиктов
          svc_signonnum 2 → cls.signon: 1→2 (проверка statics/efrags) → CL_SignonReply:
            case 2: clc_stringcmd 'name "…"' + 'color N N' + 'spawn <spawnparms>'

СЕРВЕР: "spawn" → Host_Spawn_f:
          QC: ClientConnect + PutClientInServer (игрок появляется в мире!)
          SZ_Clear(client->message); svc_time;
          всем слотам: svc_updatename/updatefrags/updatecolors;
          все 64 lightstyle; svc_updatestat ×4 (секреты/монстры);
          svc_setangle; SV_WriteClientdataToMessage (здоровье/оружие/…);
          svc_signonnum 3; sendsignon = PRESPAWN_FLUSH

КЛИЕНТ: svc_signonnum 3 → cls.signon: 2→3 → CL_SignonReply:
            case 3: clc_stringcmd "begin"; Cache_Report()

СЕРВЕР: "begin" → Host_Begin_f:  client->spawned = true;
        с этого кадра SV_SendClientDatagram шлёт ему UNRELIABLE-датаграммы:
          svc_time + clientdata + fast-updates эдиктов + sv.datagram

КЛИЕНТ: первый fast-update → CL_ParseUpdate:
          if (cls.signon == SIGNONS-1) { cls.signon = SIGNONS; CL_SignonReply(); }
            case 4: cl.spawntime = cl.mtime[0]; SCR_EndLoadingPlaque();
        cls.signon == 4 → CL_BaseMove начинает собирать ввод → полные clc_move
─────────────────────────────────────────────────────────────────────────────
ИГРА: обычные датаграммы + reliable-события, signon завершён
```

### 4.4 Код ключевых узлов (проверено дословно)

Приём стадии клиентом — `cl_parse.c`, `CL_ParseServerMessage`:
```c
case svc_signonnum:
    i = MSG_ReadByte ();
    if (i <= cls.signon)
        Host_Error ("Received signon %i when at %i", i, cls.signon);
    cls.signon = i;
    if (i == 2)   // снапшот разобран целиком — проверка лимитов
    {
        if (cl.num_statics > 128)
            Con_DWarning ("%i static entities exceeds standard limit of 128 ...");
        R_CheckEfrags ();
    }
    CL_SignonReply ();
    break;
```

Ответ клиента — `cl_main.c`:
```c
void CL_SignonReply (void)
{
    switch (cls.signon)
    {
    case 1:
        cl.sendprespawn = true;          // отложено до _Host_Frame (сначала CSQC)
        break;
    case 2:
        MSG_WriteByte (&cls.message, clc_stringcmd);
        MSG_WriteString (&cls.message, va("name \"%s\"\n", cl_name.string));
        MSG_WriteByte (&cls.message, clc_stringcmd);
        MSG_WriteString (&cls.message, va("color %i %i\n", ...));
        MSG_WriteByte (&cls.message, clc_stringcmd);
        sprintf (str, "spawn %s", cls.spawnparms);   // перенос spawnparms между уровнями
        MSG_WriteString (&cls.message, str);
        break;
    case 3:
        MSG_WriteByte (&cls.message, clc_stringcmd);
        MSG_WriteString (&cls.message, "begin");
        Cache_Report ();
        break;
    case 4:
        cl.spawntime = cl.mtime[0];
        SCR_EndLoadingPlaque ();         // снять загрузочную плашку
        break;
    }
}
```

Отправка prespawn — `host.c`, `_Host_Frame` (сразу после `NET_Poll()`):
```c
if (cl.sendprespawn)
{
    CL_LoadCSProgs();                    // загрузить csprogs.dat ДО prespawn
    cl.sendprespawn = false;
    MSG_WriteByte (&cls.message, clc_stringcmd);
    MSG_WriteString (&cls.message, "prespawn");
    vid.recalc_refdef = true;
}
```
Дальше в том же кадре `CL_SendCmd()` сливает `cls.message` через `NET_SendMessage`
(если `NET_CanSendMessage`), т.е. prespawn уходит в тот же тик.

Финальный переход — `cl_parse.c`, начало `CL_ParseUpdate`:
```c
if (cls.signon == SIGNONS - 1)
{   // first update is the final signon stage
    cls.signon = SIGNONS;
    CL_SignonReply ();
}
```
**Сервер никогда не шлёт signonnum 4** — четвёрку клиент присваивает себе сам,
когда после "begin" получил первую настоящую игровую датуграмму (fast-update эдикта).

Серверные обработчики — `host_cmd.c` (регистрация: `Cmd_AddCommand_ClientCommand
("prespawn"/"spawn"/"begin", ...)` в `Host_InitCommands`):
```c
static void Host_PreSpawn_f (void)
{
    ...
    if (host_client->spawned) { Con_Printf ("prespawn not valid -- already spawned\n"); return; }
    host_client->sendsignon = PRESPAWN_SIGNONBUFS;
    host_client->signonidx = 0;
}

static void Host_Spawn_f (void)
{
    ...
    // QC: ClientConnect, затем PutClientInServer (или unpause при loadgame)
    SZ_Clear (&host_client->message);
    MSG_WriteByte (&host_client->message, svc_time); ...
    // updatename/updatefrags/updatecolors всем слотам, все lightstyles,
    // updatestat: TOTALSECRETS/TOTALMONSTERS/SECRETS/MONSTERS, setangle, clientdata
    MSG_WriteByte (&host_client->message, svc_signonnum);
    MSG_WriteByte (&host_client->message, 3);
    host_client->sendsignon = PRESPAWN_FLUSH;
}

static void Host_Begin_f (void)
{
    ...
    host_client->spawned = true;   // всё; с этого момента — датаграммы
}
```

### 4.5 Таблица значений cls.signon: кто, когда, что дальше

| Значение | Кто и когда ставит | Что клиент отправляет | Что ещё происходит / запрещено |
|---|---|---|---|
| **0** | `CL_ClearSignons()` из `CL_EstablishConnection` (сразу после `NET_Connect`, `cls.state=ca_connected`) и из `CL_Disconnect`; `Host_ClearMemory` тоже обнуляет | `clc_nop` (NAT-фикс из ProQuake, сразу при connect) | мир ещё не получен; `CL_BaseMove` возвращает пустой cmd |
| **1** | обработчик `svc_signonnum 1` (приходит в одном reliable-пакете с `svc_serverinfo`, уже ПОСЛЕ загрузки всех precache) | `"prespawn"` — не сразу, а в следующем `_Host_Frame` через `cl.sendprespawn` (сначала `CL_LoadCSProgs`) | модели/звуки загружены, `cl.worldmodel` установлен; статики/baseline ещё нет |
| **2** | обработчик `svc_signonnum 2` (в конце снапшота из signon-буферов) | `"name …"`, `"color …"`, `"spawn <parms>"` | все статики и baseline разобраны; проверка лимитов statics/efrags |
| **3** | обработчик `svc_signonnum 3` (после `Host_Spawn_f`: scoreboard, lightstyles, stats, clientdata) | `"begin"` | игрок уже создан QC на сервере, но сервер ещё не шлёт датаграммы (`spawned=false`) |
| **4 = SIGNONS** | сам клиент в `CL_ParseUpdate` при первом fast-update после begin | полные `clc_move` каждый тик (`CL_BaseMove` перестаёт возвращать пусто) | `SCR_EndLoadingPlaque`, `cl.spawntime`; в `_Host_Frame` только теперь полноценный `S_Update`/`CL_DecayLights`; на сервере `spawned=true` |

Защита от рассинхрона: `if (i <= cls.signon) Host_Error(...)` — стадии строго
монотонны, повторный/устаревший signonnum роняет клиента (защита от дублей и кривых серверов).
Пока `spawned=false`, сервер в `SV_RunClients` зануляет `host_client->cmd` и не вызывает
`SV_ClientThink` — незаспавненный игрок не двигается, что бы он ни прислал.

Смена уровня: `SV_SendReconnect` шлёт всем `svc_stufftext "reconnect\n"` →
клиент переподключается (транспорт заново) → signon с нуля; `spawnparms`
(руны/эпизод) переносятся через строку `spawn %s` на стадии 2.
Демо: signon записывается в начало .dem и при playback воспроизводится теми же
парсерами (`CL_GetMessage` в cl_demo.c), транспорт не участвует.

---

## 5. signonbuf: серверный снапшот уровня

### 5.1 Что это и зачем

`sv.signon` — **запись один раз, воспроизведение многим**: во время `SV_SpawnServer`
сервер прогоняет spawn-функции карты, и всё, что из них попадает «в сеть для новичков»,
дописывается в signon-буфер. Каждый подключающийся (и каждый reconnect после смены
уровня) получает байт-в-байт одну и ту же запись — сервер не переигрывает спавн карты.

### 5.2 Эволюция

- **Vanilla**: `sizebuf_t signon; byte signon_buf[8192];` — один фиксированный буфер.
  Большая карта → переполнение («overflowed signon») → сервер не стартует.
- **QS**: буфер увеличен, `MAX_DATAGRAM = 32000`.
- **ironwail** (проверено, server.h / sv_main.c): **цепочка чанков**:

```c
#define MAX_SIGNON_BUFFERS 256

// server_t:
sizebuf_t *signon;                              // текущий (последний) чанк
int        num_signon_buffers;
sizebuf_t *signon_buffers[MAX_SIGNON_BUFFERS];

#define SIGNON_SIZE 31500  // "QS has a MAX_DATAGRAM of 32000, try to play nice"

static void SV_AddSignonBuffer (void)
{
    sizebuf_t *sb;
    if (sv.num_signon_buffers >= MAX_SIGNON_BUFFERS)
        Host_Error ("SV_AddSignonBuffer overflow\n");
    sb = (sizebuf_t *) Hunk_AllocName (sizeof (sizebuf_t) + SIGNON_SIZE, "signon");
    sb->data = (byte *)(sb + 1);       // данные сразу за заголовком, одним блоком
    sb->maxsize = SIGNON_SIZE;
    sv.signon_buffers[sv.num_signon_buffers++] = sb;
    sv.signon = sb;
}

void SV_ReserveSignonSpace (int numbytes)
{
    if (sv.signon->cursize + numbytes > sv.signon->maxsize)
        SV_AddSignonBuffer ();
}
```

Итого до 256 × 31500 ≈ 8 МиБ снапшота; память — на hunk, живёт ровно до конца уровня
(`Host_ClearMemory`). Первый чанк создаётся в начале `SV_SpawnServer`.

### 5.3 Кто пишет в signonbuf (во время загрузки карты)

| Писатель | Сообщения | Когда |
|---|---|---|
| `PF_makestatic` (pr_cmds.c) | `svc_spawnstatic` / `svc_spawnstatic2` (666/999: большие modelindex/frame, alpha, scale) | QuakeC `makestatic(self)` в spawn-функциях: факелы, декор — сущность удаляется с сервера, но клиент рисует её весь уровень |
| `PF_ambientsound` | `svc_spawnstaticsound` / `svc_spawnstaticsound2` | QuakeC `ambientsound(...)`: зацикленные эмбиенты |
| `SV_CreateBaseline` (sv_main.c) | `svc_spawnbaseline` / `svc_spawnbaseline2` | после двух прогревочных `SV_Physics(0.1)`: baseline для каждого не-free эдикта с моделью (и всех клиентских слотов) |

Фрагмент `SV_CreateBaseline` (проверено):
```c
SV_ReserveSignonSpace (35);                       // максимум на один baseline
if (bits) MSG_WriteByte (sv.signon, svc_spawnbaseline2);
else      MSG_WriteByte (sv.signon, svc_spawnbaseline);
MSG_WriteShort (sv.signon, entnum);
if (bits) MSG_WriteByte (sv.signon, bits);        // B_LARGEMODEL/B_LARGEFRAME/B_ALPHA/B_SCALE
// modelindex (byte/short), frame (byte/short), colormap, skin,
// 3 × (coord origin + angle), [alpha], [scale]
```
Baseline — «нулевое состояние» эдикта: дальше в датаграммах сервер шлёт только
**дельту относительно baseline** (биты `U_*` ставятся лишь на изменившиеся поля).

Чего в signonbuf **нет**: serverinfo/precache (шлётся персонально в `SV_SendServerinfo`),
scoreboard/lightstyles/stats/clientdata (шлёт `Host_Spawn_f` на стадии spawn),
динамические обновления (датаграммы). Порядок внутри буфера: статики и эмбиенты
(в порядке выполнения spawn-функций), затем все baseline.

Совместимость проверяется при спавне (проверено):
```c
if (signonsize > 64000-2)
    Con_DWarning ("%i byte signon buffer exceeds QS limit of 63998.\n", signonsize);
else if (signonsize > 8000-2)
    Con_DWarning ("%i byte signon buffer exceeds standard limit of 7998.\n", signonsize);
```

### 5.4 Кто читает: насос sendsignon в SV_SendClientMessages

`Host_PreSpawn_f` лишь ставит `sendsignon = PRESPAWN_SIGNONBUFS; signonidx = 0`.
Дальше каждый серверный кадр (проверено дословно, сокращено):

```c
if (!host_client->sendsignon)            // PRESPAWN_DONE: ждём команду клиента
{
    if (realtime - host_client->last_message > 5)
        SV_SendNop (host_client);        // keepalive, svc_nop по unreliable
    continue;                            // прочие сообщения копятся, не шлются
}
if (host_client->sendsignon == PRESPAWN_SIGNONBUFS)
{
    qboolean local = SV_IsLocalClient (host_client);
    while (host_client->signonidx < sv.num_signon_buffers)
    {
        sizebuf_t *signon = sv.signon_buffers[host_client->signonidx];
        if (host_client->message.cursize + signon->cursize > host_client->message.maxsize)
            break;
        SZ_Write (&host_client->message, signon->data, signon->cursize);
        host_client->signonidx++;
        if (!local)
            break;   // удалённому — ОДИН чанк на сообщение (у QS лимит 32000, у vanilla 8000)
    }
    if (host_client->signonidx == sv.num_signon_buffers)
        host_client->sendsignon = PRESPAWN_SIGNONMSG;
}
if (host_client->sendsignon == PRESPAWN_SIGNONMSG)
{
    if (host_client->message.cursize + 2 < host_client->message.maxsize)
    {
        MSG_WriteByte (&host_client->message, svc_signonnum);
        MSG_WriteByte (&host_client->message, 2);
        host_client->sendsignon = PRESPAWN_FLUSH;
    }
}
...
if (host_client->message.cursize || host_client->dropasap)
{
    if (!NET_CanSendMessage (host_client->netconnection))
        continue;                        // backpressure транспорта: копим дальше
    if (NET_SendMessage (host_client->netconnection, &host_client->message) == -1)
        SV_DropClient (true);
    SZ_Clear (&host_client->message);
    host_client->last_message = realtime;
    if (host_client->sendsignon == PRESPAWN_FLUSH)
        host_client->sendsignon = PRESPAWN_DONE;   // ждём "spawn" от клиента
}
```

Свойства насоса:
- **LOCAL** (одиночная игра): все чанки склеиваются в одно сообщение — цикл без break;
- **удалённый клиент**: один чанк (≤31500) = одно reliable-сообщение; между чанками
  клиент шлёт пустые unreliable-keepalive, сервер при паузе >5 с — `svc_nop`;
  `svc_signonnum 2` дописывается только после последнего чанка;
- переполнение `client->message` (`allowoverflow=true`) → `SV_DropClient`;
- `PRESPAWN_FLUSH=1` совместим со старым `sendsignon=true`: `SV_SendServerinfo`
  и `Host_Spawn_f` просто ставят FLUSH и ждут слива.

### 5.5 signonbuf и demos / kuake

- При записи демо signon-сообщения — первые сообщения файла; playback проигрывает
  их через тот же `CL_ParseServerMessage`, поэтому стадии 0→4 проходятся идентично.
- Для замены транспорта на TCP (kuake): signonbuf — непрозрачный payload reliable-фрейма.
  Чанкование можно сохранить как есть (оно теперь часть прикладного протокола и нужно
  для совместимости с клиентами с меньшими лимитами), а `NET_CanSendMessage`-гейт
  маппится на backpressure очереди отправки. Менять сам формат `svc_spawnbaseline2`
  и порядок стадий не требуется.

---

## 6. Шпаргалка

| Что | Уровень | Файл:функция |
|---|---|---|
| CCREQ_CONNECT / CCREP_ACCEPT, порт 26000 → персональный | транспорт | net_dgrm.c: `_Datagram_Connect` / `_Datagram_CheckNewConnections` |
| sequence/ACK/RTO 1s/фрагменты/EOM | транспорт | net_dgrm.c: `Datagram_SendMessage` / `Datagram_GetMessage` |
| NET_MAXMESSAGE 65535, MAX_DATAGRAM 64000, MTU 1400 | транспорт | net.h / quakedef.h / sv_main.c |
| `svc_*` / `clc_*`, MSG_*, протоколы 15/666/999 | протокол | protocol.h, common.c |
| `cls.signon` 0→1→2→3→4 | протокол | cl_parse.c (`svc_signonnum`, `CL_ParseUpdate`), cl_main.c (`CL_SignonReply`) |
| "prespawn" (отложенный, после CSQC) | протокол | host.c: `_Host_Frame` + `cl.sendprespawn` |
| "spawn"/"begin" обработчики | протокол | host_cmd.c: `Host_Spawn_f` / `Host_Begin_f` |
| signonbuf (цепочка 256×31500) | протокол | server.h, sv_main.c: `SV_AddSignonBuffer` / `SV_ReserveSignonSpace` / `SV_CreateBaseline` |
| насос чанков + signonnum 2 | протокол | sv_main.c: `SV_SendClientMessages` (`PRESPAWN_SIGNONBUFS/SIGNONMSG/FLUSH`) |
| keepalive при signon | оба | сервер `SV_SendNop` (unreliable), клиент `CL_SendMove(NULL)` |

Главное правило: **транспорт отвечает за «доставить байты», протокол — за «что эти
байты значат».** Signon целиком принадлежит протоколу: транспорт лишь видит серию
reliable-сообщений, а стадии, снапшот и квитанции prespawn/spawn/begin живут уровнем выше.
