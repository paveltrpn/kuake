# Сетевая коммуникация Quake 1: разбор на примере Ironwail

> База разбора: `andrei-drexler/ironwail`, ветка `master`, `IRONWAIL_VER_STRING = 0.8.3-dev`
> (наследник QuakeSpasm 0.96.3 / FitzQuake 0.85 / id Quake 1.09).
> Все имена функций, констант и полей — реальные имена из исходников. Номера строк не приводятся
> намеренно: они плывут между ревизиями, имена — нет.

---

## 0. Главная идея архитектуры

Quake — это **server-authoritative симуляция без предсказания на клиенте**. Клиент не считает
физику; он отправляет «намерения» (`usercmd_t`) и рисует интерполированные снапшоты. Даже в
одиночной игре клиент и сервер — два независимых модуля, которые общаются **сообщениями через
драйверный слой**, а не прямыми вызовами. В SP этот драйвер — `net_loop.c` (кольцевой буфер в
памяти), в MP — `net_dgrm.c` + `net_udp.c` (UDP + собственный ARQ).

Из этого следуют три важных свойства:

1. **Один и тот же код** обслуживает SP, listen-server и dedicated — меняется только драйвер.
2. **Демка = запись сетевого потока** сервер→клиент. Playback подменяет драйвер чтением файла.
3. **Локальный игрок в мультиплеере тоже ходит через loop-драйвер** (адрес сокета `"LOCAL"`),
   а не через捷径 «напрямую в эдикт».

Слои:

```
┌───────────────────────── КЛИЕНТ ─────────────────────────┐   ┌──────────────────────── СЕРВЕР ────────────────────────┐
│ cl_input.c   CL_AdjustAngles / IN_Move / CL_BaseMove      │   │ sv_user.c   SV_ReadClientMessage / SV_ReadClientMove   │
│ cl_main.c    CL_AccumulateCmd / CL_SendCmd / CL_SendMove   │   │             SV_ClientThink (применение cmd)            │
│ cl_parse.c   CL_ParseServerMessage / CL_ParseUpdate        │   │ sv_phys.c   SV_Physics (мир)                           │
│ cl_main.c    CL_RelinkEntities (интерполяция)              │   │ sv_main.c   SV_WriteEntitiesToClient / ...Datagram     │
└───────────────────────────┬──────────────────────────────┘   └───────────────────────────┬────────────────────────────┘
                            │  clc_*  ▲ svc_*                                          │  svc_*  ▲ clc_*
                            ▼         │                                                ▼         │
                  ┌─────────────────────────────────────────────────────────────────────────────────┐
                  │ net_main.c: NET_SendMessage / NET_SendUnreliableMessage / NET_GetMessage         │
                  │             NET_Connect / NET_CheckNewConnections / NET_Poll / NET_Close         │
                  │             единственный глобальный приёмный буфер net_message                   │
                  └───────────────────────────────┬─────────────────────────────────────────────────┘
                          sfunc = net_drivers[sock->driver]
                  ┌───────────────────────────────┴─────────────────────────────────────────────────┐
                  │ driver 0: Loopback (net_loop.c)      │ driver 1: Datagram (net_dgrm.c)           │
                  │ memcpy в receiveMessage соседа       │ ARQ: seq/ACK/retransmit/фрагментация      │
                  │                                      │        └─ net_landrivers[0] = UDP        │
                  └──────────────────────────────────────┴─────────────────────────────────────────┘
```

---

## 1. Что в «классической» схеме обычно указано неточно

| Утверждение | Как на самом деле в Ironwail |
|---|---|
| `NET_Poll()` опрашивает сокеты | Нет. Это **планировщик отложенных процедур** (`pollProcedureList`, `SchedulePollProcedure`): рассылка `slist`, `test`/`test2`. Реальный `recvfrom` происходит внутри `QGetMessage` / `CheckNewConnections`. |
| `CL_AccumulateCmd` в `cl_input.c` | Он в **`cl_main.c`** (комментарий «Spike: split from CL_SendCmd»), а `CL_AdjustAngles`/`CL_BaseMove`/`CL_SendMove` — в `cl_input.c`. |
| `host_netinterval` — cvar | Это **обычный `float`** в `host.c`, вычисляемый колбэком `Max_Fps_f` из cvar `host_maxfps`. Напрямую его не задать. |
| Таблица `net_drivers[]` в `net_main.c` | Она в **`net_bsd.c`** (и `net_wins.c` на Windows). Драйверов ровно **2**: `Loopback` (индекс 0) и `Datagram` (индекс 1). IPX выпилен. `IS_LOOP_DRIVER(p) == ((p) == 0)`. |
| `CL_SendCmd` вызывается до сервера только у listen-сервера | В Ironwail `CL_SendCmd()` вызывается **всегда** в тик-блоке, до `Host_ServerFrame()`, и для local, и для remote. В vanilla порядок для remote был другим (после чтения). |
| «Loop — только одиночная игра» | Loop используется **для любого локального клиента**, включая хоста listen-сервера в мультиплеере. |
| `Datagram_SendMessage` — «просто UDP» | Это **stop-and-wait ARQ**: одно надёжное сообщение «в полёте», ACK, ретрансмит по таймауту 1 с, фрагментация. Ненадёжный поток — отдельная нумерация. |

---

## 2. Структуры данных и буферы (кто где живёт)

### 2.1 Клиент

| Сущность | Файл | Смысл |
|---|---|---|
| `cls` (`client_static_t`) | `client.h` | переживает смены карты: `state` (`ca_disconnected`/`ca_connected`/`ca_dedicated`), `netcon`, `signon` (0..4), `message` (накопительный **надёжный** буфер), demo-состояние |
| `cl` (`client_state_t`) | `client.h` | обнуляется при каждом signon: `cmd` (последний отправленный), **`pendingcmd`** (накопленный ввод), `mtime[2]`, `time`, `oldtime`, `viewangles`, `mvelocity[2]`, `punchangle`, `stats[]`, `protocol`, `protocolflags`, `qcvm` (CSQC) |
| `cl_entities[]` | `cl_main.c` | динамический массив на hunk, `cl_max_edicts = CLAMP(MIN_EDICTS, max_edicts, MAX_EDICTS)` |
| `ent->msg_origins[0..1]`, `msg_angles[0..1]`, `msgtime`, `lerpflags` | `render.h` | два последних снапшота энтити для интерполяции |

### 2.2 Сервер

| Сущность | Смысл |
|---|---|
| `svs` (`server_static_t`) | `maxclients`, `maxclientslimit`, массив `clients[]`, `serverflags` |
| `sv` (`server_t`) | `datagram` (**ненадёжный broadcast**: звуки, партиклы, temp entities), `reliable_datagram` (надёжный broadcast), `signon_buffers[]`, `protocol`, `protocolflags`, `qcvm` |
| `client_t` | `netconnection`, `cmd` (последний принятый usercmd), `message` + `msgbuf[MAX_MSGLEN]`, `sendsignon`, `signonidx`, `ping_times[16]`, `num_pings`, `old_frags`, `oldstats_i/f/s[]`, `spawned`, `dropasap` |
| `host_client` | глобальный «текущий клиент» — ставится в циклах `SV_RunClients` / `SV_SendClientMessages`. Весь `SV_ClientPrintf`/`Host_ClientCommands` пишут в `host_client->message`. |

### 2.3 Размеры (Ironwail vs vanilla)

```c
// quakedef.h
#define MAX_MSGLEN      64000   // надёжное сообщение (vanilla 8192, QS 32000)
#define MAX_DATAGRAM    64000   // ненадёжное сообщение (vanilla 1024)
#define DATAGRAM_MTU    1400    // реальный лимит для НЕлокальных клиентов
#define MAX_EDICTS      32000
#define MAX_MODELS      4096
#define MAX_SOUNDS      2048
#define MAX_SCOREBOARD  16

// net.h
#define NET_MAXMESSAGE  65535   // ёмкость net_message и qsocket-буферов
#define NET_NAMELEN     64

// net_defs.h
#define NET_HEADERSIZE      8            // 2 * uint32: length|flags, sequence
#define NET_DATAGRAMSIZE    (MAX_DATAGRAM + NET_HEADERSIZE)
#define NET_PROTOCOL_VERSION 3           // транспортный протокол (НЕ 15/666/999!)

// server.h
#define MAX_SIGNON_BUFFERS 256
#define NUM_PING_TIMES     16
#define SIGNON_SIZE        31500         // размер одного signon-буфера (sv_main.c)

// client.h
#define SIGNONS 4
```

`cls.message` аллоцируется в `CL_Init`: `SZ_Alloc (&cls.message, 1024)` — да, **надёжный буфер
клиента всего 1 КБ** (серверный `msgbuf` — 64000). Поэтому клиентские `clc_stringcmd` должны быть
короткими, а `spawn`-параметры передаются один раз.

`net_message` (`SZ_Alloc(&net_message, NET_MAXMESSAGE)` в `NET_Init`) — **один глобальный буфер на
весь процесс**. Любое `NET_GetMessage` перезаписывает его. Отсюда железное правило: получил
сообщение → сразу распарсил; никаких «сохраню указатель на потом».

---

## 3. Время: три разных темпа в одном процессе

Это самое важное отличие Ironwail от vanilla, и его надо понять до чтения цикла.

### 3.1 Как получается `host_netinterval`

```c
// host.c
cvar_t host_maxfps = {"host_maxfps", "250", CVAR_ARCHIVE};
float  host_netinterval;

static void Max_Fps_f (cvar_t *var)
{
    if (var->value > 72 || var->value <= 0)
    {
        if (!host_netinterval) Con_Printf ("Using renderer/network isolation.\n");
        host_netinterval = 1.0/72;
    }
    else
    {
        if (host_netinterval) Con_Printf ("Disabling renderer/network isolation.\n");
        host_netinterval = 0;
        if (var->value > 72) Con_Warning ("host_maxfps above 72 breaks physics.\n");
    }
}
```

* `host_maxfps <= 72` (и > 0) → `host_netinterval = 0` → **симуляция и сеть тикают каждый кадр рендера**.
* `host_maxfps > 72` или `= 0` → `host_netinterval = 1/72` → **renderer/network isolation**: рендер
  бежит быстрее, сеть+сервер — не чаще 72 Гц.
* Дефолт 250 ⇒ изоляция включена «из коробки».

Зачем: физика Quake (`SV_AirAccelerate`, `SV_UserFriction`, прыжки) настроена под ≤72 Гц; при
большем темпе меняются высота прыжка и разгон. Изоляция позволяет иметь 250+ fps в рендере и
корректную физику.

### 3.2 Как считается dt

```c
// _Host_Frame, host.c
accumtime += host_netinterval ? CLAMP(0.0, time, 0.2) : 0.0;
Host_AdvanceTime (time);     // realtime/host_frametime для КЛИЕНТА: CLAMP(0.0001, dt, 0.1)
...
if (accumtime >= host_netinterval)
{
    float realframetime = host_frametime;
    if (host_netinterval)
    {
        host_frametime = q_max(accumtime, (double)host_netinterval);
        accumtime     -= host_frametime;          // <-- обнуление, а не вычет netinterval!
        ...
    }
    else
        accumtime -= host_netinterval;            // 0 -= 0

    CL_SendCmd ();
    if (sv.active) { PR_SwitchQCVM(&sv.qcvm); Host_ServerFrame (); PR_SwitchQCVM(NULL); }

    host_frametime = realframetime;
    Cbuf_Waited();
    ranserver = true;
}
```

Тонкость: `accumtime -= host_frametime` (а не `-= netinterval`) **не переносит остаток**. Значит
серверный тик квантуется по кадрам рендера:

```
server_dt = ceil(host_netinterval / render_dt) * render_dt      (при стабильном render_dt)
server_hz <= 72
```

Примеры (арифметика из кода, не замеры):

| режим | render_dt | тик каждые N кадров | server_dt | server_hz |
|---|---|---|---|---|
| `host_maxfps 250`, без vsync | 4.0 мс | 4 | 16.0 мс | 62.5 |
| `host_maxfps 250`, vsync 60 | 16.7 мс | 1 | 16.7 мс | 60 |
| `host_maxfps 144` | 6.94 мс | 2 | 13.9 мс | 72 |
| `host_maxfps 1000` | 1.0 мс | 14 | 14.0 мс | 71.4 |
| `host_maxfps 72` (изоляции нет) | 13.9 мс | 1 | 13.9 мс | 72 |
| `host_maxfps 60` (изоляции нет) | 16.7 мс | 1 | 16.7 мс | 60 |

Побочный эффект: при 250 fps сервер тикает **реже**, чем при 144. Это не баг, а следствие
отсутствия аккумулятора с переносом; на глаз незаметно, но объясняет, почему `cl.mtime[0] -
cl.mtime[1]` в снапшотах обычно ~16 мс, а не 13.9.

### 3.3 Троттлинг и dedicated

```c
// main_sdl.c
static double Sys_Throttle (double oldtime) { return Sys_WaitUntil (oldtime + Host_GetFrameInterval ()); }
```

`Sys_WaitUntil` — адаптивный сон: `SDL_Delay(1)` пока запас велик (длительность сна оценивается
алгоритмом Уэлфорда, `estimate = mean + 1.5*stddev`, не более 2 мс), затем busy-wait с `_mm_pause`.
`Host_GetFrameInterval()` возвращает `1/host_maxfps` (в консоли — по refresh rate), либо 0.

Dedicated-ветка отдельно ждёт `sys_ticrate` (`{"sys_ticrate","0.05"}` ⇒ 20 Гц) и только потом
вызывает `Host_Frame`.

### 3.4 Клиентское время

```c
// cl_demo.c
void CL_AdvanceTime (void)
{
    cl.oldtime = cl.time;
    if (cls.demoplayback) { CL_UpdateDemoSpeed(); cl.time += cls.demospeed * host_frametime; ... }
    else                    cl.time += host_frametime;     // рендерный dt!
}
```

Итого три времени: `realtime` (сырое), `cl.time` (клиентское, для интерполяции/эффектов),
`qcvm->time` (серверное, растёт на серверный dt). `cl.mtime[0/1]` — метки последних двух
снапшотов **в серверном времени**.

---

## 4. Главный цикл: `_Host_Frame` целиком

```
_Host_Frame (host.c)
 ├── setjmp(host_abortserver)            — точка возврата после Host_Error/Host_EndGame
 ├── accumtime += ...; Host_AdvanceTime()
 ├── AsyncQueue_Drain(&async_queue)      — APC главного потока (Host_InvokeOnMainThread):
 │                                         загрузки/установка модов, curl и т.п.
 ├── Key_UpdateForDest / IN_UpdateInputMode / Sys_SendKeyEvents / IN_Commands
 ├── Host_GetConsoleCommands()           — stdin для dedicated
 ├── Cbuf_Execute()                      — консольные команды (в т.ч. connect/map)
 ├── NET_Poll()                          — ТОЛЬКО отложенные процедуры (slist/test/test2)
 ├── if (cl.sendprespawn) { CL_LoadCSProgs(); clc_stringcmd "prespawn" → cls.message; }
 ├── CL_AccumulateCmd()                  — КАЖДЫЙ кадр рендера: углы + мышь/джойстик
 ├── if (accumtime >= host_netinterval)  — ТИК СЕТИ+СЕРВЕРА (≤72 Гц)
 │    ├── host_frametime = max(accumtime, netinterval)
 │    ├── CL_SendCmd()                   ── КЛИЕНТ → СЕРВЕР (move + reliable)
 │    ├── if (sv.active) Host_ServerFrame()
 │    │    ├── SV_ClearDatagram()
 │    │    ├── SV_CheckForNewClients()
 │    │    ├── SV_RunClients()           — приём clc_* + SV_ClientThink
 │    │    ├── SV_Physics()              — если !sv.paused && (maxclients>1 || key_dest==key_game)
 │    │    ├── devstats (подсчёт активных эдиктов)
 │    │    ├── SV_SendClientMessages()   ── СЕРВЕР → КЛИЕНТЫ
 │    │    └── Host_CheckAutosave()
 │    ├── host_frametime = realframetime
 │    └── Cbuf_Waited()                  — «wait» в консоли считается серверными тиками
 ├── if (cls.state == ca_connected) CL_ReadFromServer()   ── СЕРВЕР → КЛИЕНТ (каждый кадр)
 ├── SCR_UpdateScreen(); CL_RunParticles()
 ├── BGM_Update(); S_Update(r_origin, vpn, vright, vup); CL_DecayLights(); CDAudio_Update()
 ├── UpdateWindowTitle()                 — в т.ч. Steam rich presence
 └── host_speeds: усреднение server/gfx/snd, печать раз в ~0.375*host_speeds секунд
```

Обратите внимание на асимметрию: **отправка — в тик-блоке, чтение — каждый кадр рендера**. Это
правильно: читать чаще, чем приходят пакеты, дешево (`QGetMessage` вернёт 0), а лишний `clc_move`
серверу не нужен.

---

## 5. Ветка 1: клиент → сервер

### 5.1 `CL_AccumulateCmd` — каждый кадр рендера

```c
// cl_main.c
void CL_AccumulateCmd (void)
{
    if (cls.signon == SIGNONS)
    {
        CL_AdjustAngles ();          // клавиатурный look, clamps cl_maxpitch/cl_minpitch, wheel_pitch
        IN_Move (&cl.pendingcmd);    // мышь/джойстик: правит cl.viewangles и добавляет move в pendingcmd
    }
}
```

Это и есть «изоляция»: **углы обзора обновляются с частотой рендера** (мышь отзывчива на 250 fps),
а в сеть уходят только на тике. `cl.pendingcmd` накапливает `forwardmove/sidemove/upmove` между
тиками и обнуляется после отправки.

### 5.2 `CL_SendCmd` — на тике

```c
// cl_main.c
void CL_SendCmd (void)
{
    usercmd_t cmd;
    if (cls.state != ca_connected) return;

    if (cls.signon == SIGNONS)
    {
        CL_BaseMove (&cmd);                       // клавиатура → намерения (cl_forwardspeed и др.)
        cmd.forwardmove += cl.pendingcmd.forwardmove;
        cmd.sidemove    += cl.pendingcmd.sidemove;
        cmd.upmove      += cl.pendingcmd.upmove;
        CL_SendMove (&cmd);                       // НЕНАДЁЖНО
    }
    else
        CL_SendMove (NULL);                       // пустой unreliable-пакет: keepalive/NAT

    memset(&cl.pendingcmd, 0, sizeof(cl.pendingcmd));

    if (cls.demoplayback) { SZ_Clear (&cls.message); return; }

    if (!cls.message.cursize) return;
    if (!NET_CanSendMessage (cls.netcon)) { Con_DPrintf ("CL_SendCmd: can't send\n"); return; }
    if (NET_SendMessage (cls.netcon, &cls.message) == -1)
        Host_Error ("CL_SendCmd: lost server connection");
    SZ_Clear (&cls.message);
}
```

Два принципиально разных канала:

* **ненадёжный** — `clc_move`, шлётся каждый тик, потеря не страшна (придёт следующий);
* **надёжный** — `cls.message`, копится сколько угодно кадров и уходит **целиком одним
  сообщением**, когда `NET_CanSendMessage` разрешает (у Datagram это «предыдущее надёжное
  сообщение подтверждено ACK»). Пока не разрешает — буфер продолжает накапливаться.

`CL_KeyState` даёт дробные значения нажатия: `1.0` держали весь кадр, `0.5` нажали и держат,
`0.25` нажали и отпустили, `0.75` отпустили и снова нажали. Биты импульсов сбрасываются при
чтении. А `in_attack`/`in_jump` пакуются как `state & 3` (текущее ИЛИ фронт нажатия), поэтому
**клик короче тика не теряется**.

### 5.3 `CL_SendMove` — байтовая раскладка `clc_move`

```c
// cl_input.c
MSG_WriteByte (&buf, clc_move);
MSG_WriteFloat (&buf, cl.mtime[0]);          // ЭХО серверного времени → сервер считает ping
for (i=0;i<3;i++)
    if (cl.protocol == PROTOCOL_NETQUAKE) MSG_WriteAngle   (&buf, cl.viewangles[i], cl.protocolflags);
    else                                  MSG_WriteAngle16(&buf, cl.viewangles[i], cl.protocolflags);
MSG_WriteShort (&buf, cmd->forwardmove);
MSG_WriteShort (&buf, cmd->sidemove);
MSG_WriteShort (&buf, cmd->upmove);
bits = (in_attack.state & 3 ? 1:0) | (in_jump.state & 3 ? 2:0);
MSG_WriteByte (&buf, bits);
MSG_WriteByte (&buf, in_impulse); in_impulse = 0;
...
if (++cl.movemessages <= 2) return;          // первые два пакета выбрасываются (мусор с прошлой карты)
NET_SendUnreliableMessage (cls.netcon, &buf);
```

| смещение | размер | поле |
|---|---|---|
| 0 | 1 | `clc_move` = 3 |
| 1 | 4 | float `cl.mtime[0]` (эхо) |
| 5 | 2×3 = 6 | pitch, yaw, roll — `angle16` (`round(f*65536/360) & 0xFFFF`) при 666/999 |
| 11 | 2×3 = 6 | forwardmove, sidemove, upmove (short, «пикселей в секунду») |
| 17 | 1 | buttons: bit0 = attack → `button0`, bit1 = jump → `button2` |
| 18 | 1 | impulse |
| **итого** | **19 байт** | (для протокола 15 — 16 байт, углы по 1 байту) |

Буфер — стек `byte data[128]`. Кнопка `use` в пакет **не входит** (в `cl_input.c` есть `in_use`,
но `CL_SendMove` его не пакует). Углы передаются абсолютные, не дельты — поэтому «мышь» не
накапливает рассинхрон.

### 5.4 Что ещё уходит клиентом

| сообщение | когда | канал |
|---|---|---|
| `clc_nop` (1) | сразу после `NET_Connect` — «NAT Fix from ProQuake» | надёжный (`cls.message`) |
| `clc_stringcmd` (4) `"prespawn"` | signon 1, отложенно через `cl.sendprespawn` | надёжный |
| `clc_stringcmd` `"name"`, `"color"`, `"spawn <parms>"` | signon 2 | надёжный |
| `clc_stringcmd` `"begin"` | signon 3 | надёжный |
| `clc_stringcmd` — всё, что не распознано локально (`say`, `god`, `noclip`, …) | `Cmd_ForwardToServer` | надёжный |
| `clc_disconnect` (2) | `CL_Disconnect` | **ненадёжный** (одноразовый, без ретраев) |

---

## 6. Транспортный слой: `net_main.c`

### 6.1 Таблицы драйверов (в `net_bsd.c` / `net_wins.c`)

```c
net_driver_t net_drivers[] = {
  { "Loopback", false, Loop_Init, Loop_Listen, Loop_SearchForHosts, Loop_Connect,
    Loop_CheckNewConnections, Loop_GetMessage, Loop_SendMessage, Loop_SendUnreliableMessage,
    Loop_CanSendMessage, Loop_CanSendUnreliableMessage, Loop_Close, Loop_Shutdown },
  { "Datagram", false, Datagram_Init, ..., Datagram_Shutdown }
};
const int net_numdrivers = Q_COUNTOF(net_drivers);

net_landriver_t net_landrivers[] = { { "UDP", false, 0, UDP_Init, UDP_Shutdown, UDP_Listen,
    UDP_OpenSocket, UDP_CloseSocket, UDP_Connect, UDP_CheckNewConnections, UDP_Read, UDP_Write,
    UDP_Broadcast, UDP_AddrToString, ..., UDP_SetSocketPort } };
const int net_numlandrivers = Q_COUNTOF(net_landrivers);
```

Двухуровневая диспетчеризация:

```c
// net_main.c
#define sfunc net_drivers[sock->driver]        // драйвер конкретного сокета
#define dfunc net_drivers[net_driverlevel]     // драйвер текущей итерации цикла
// net_dgrm.c — своя пара макросов на LAN-уровень:
#define sfunc net_landrivers[sock->landriver]
#define dfunc net_landrivers[net_landriverlevel]
```

`net_driverlevel` — **глобальная переменная цикла**, а не свойство соединения. Каждый
`NET_Connect`/`NET_CheckNewConnections`/`Slist_*` её перезаписывает. Поэтому `sfunc` (по сокету)
безопасен, а `dfunc` — только внутри своего цикла. Классическая ловушка при чтении кода.

### 6.2 Семантика API (запомнить наизусть)

```
NET_GetMessage(sock)          → 0 нет данных | 1 надёжное | 2 ненадёжное | -1 соединение мертво
NET_SendMessage(sock,data)    → 0 нельзя отправить сейчас (живо) | 1 ок | -1 мертво
NET_SendUnreliableMessage     → 1 ок | -1 мертво   (0 у Loop при переполнении)
NET_CanSendMessage(sock)      → можно ли слать следующее НАДЁЖНОЕ (у Datagram ещё и двигает очередь)
```

Данные всегда возвращаются в **глобальном** `net_message`. `NET_GetMessage` additionally:

```c
if (ret == 0 && !IS_LOOP_DRIVER(sock->driver))
    if (net_time - sock->lastMessageTime > net_messagetimeout.value)   // cvar, дефолт 300 секунд
        { NET_Close(sock); return -1; }
```

То есть таймаут соединения — **5 минут** (не 30 секунд, как многие думают). Счётчики
`messagesSent/Received`, `unreliableMessagesSent/Received` не учитывают loop.

### 6.3 Пул сокетов

`NET_Init`: `net_numsockets = svs.maxclientslimit (+1, если не dedicated)`, все `qsocket_t`
аллоцируются на hunk и лежат в `net_freeSockets`. `NET_NewQSocket` отказывает, если
`net_activeconnections >= svs.maxclients`. Каждый `qsocket_t` тащит **два буфера по 65535 байт**
(`sendMessage[]`, `receiveMessage[]`) — вот почему `maxclientslimit` минимум 4, а память считается
заранее.

### 6.4 `NET_Poll`

```c
void NET_Poll(void)
{
    SetNetTime();
    for (pp = pollProcedureList; pp; pp = pp->next) {
        if (pp->nextTime > net_time) break;
        pollProcedureList = pp->next;
        pp->procedure(pp->arg);
    }
}
```

Односвязный список, отсортированный по времени. Пользователи: `slistSendProcedure`,
`slistPollProcedure`, `testPollProcedure`, `test2PollProcedure`. Никакого `select`/`poll` — сокеты
неблокирующие, читаются напрямую в драйверах.

---

## 7. Loop-драйвер: «сеть» через memcpy

Два статических сокета: `loop_client` и `loop_server`, saling-ссылки через `driverdata`.
`Loop_Connect("local")` создаёт оба и ставит `localconnectpending = true`;
`Loop_CheckNewConnections` (вызывается сервером в том же кадре!) забирает `loop_server`.

Формат кадра в кольцевом буфере `receiveMessage`:

```
[0]      тип: 1 = надёжное, 2 = ненадёжное
[1..2]   длина (little-endian uint16)
[3]      выравнивание (пропуск)
[4..]    payload
итого запись выравнивается IntAlign(len + 4)
```

```c
int Loop_SendMessage (qsocket_t *sock, sizebuf_t *data)   // надёжно
{
    if ((*bufferLength + data->cursize + 4) > NET_MAXMESSAGE) Sys_Error("Loop_SendMessage: overflow");
    ... memcpy ...
    sock->canSend = false;                 // <- эмуляция «окна» ARQ даже в памяти!
    return 1;
}
int Loop_GetMessage (qsocket_t *sock)
{
    ret = sock->receiveMessage[0]; ...
    if (sock->driverdata && ret == 1) ((qsocket_t*)sock->driverdata)->canSend = true;   // «ACK»
    return ret;
}
```

Важные следствия:

* Надёжное сообщение в loop **тоже блокирует** отправителя до вычитки получателем. Именно поэтому
  `SV_SendClientMessages` проверяет `NET_CanSendMessage` даже в SP.
* Переполнение надёжного loop-буфера — `Sys_Error` (фатально), ненадёжного — тихий `return 0`.
* Никаких seq/ACK/таймеров: `net_messagetimeout` к loop не применяется (`IS_LOOP_DRIVER`).
* `Loop_Init` возвращает -1 для dedicated ⇒ в dedicated-сборке драйвер 0 не инициализирован.

---

## 8. Datagram-драйвер: ARQ поверх UDP

### 8.1 Заголовок

```
0..3   BigLong: (length | flags)     length = payload + 8, младшие 16 бит (NETFLAG_LENGTH_MASK)
4..7   BigLong: sequence
8..    payload
```

```c
#define NETFLAG_DATA        0x00010000
#define NETFLAG_ACK         0x00020000
#define NETFLAG_NAK         0x00040000   // объявлен, но не используется
#define NETFLAG_EOM         0x00080000   // end of message (последний фрагмент)
#define NETFLAG_UNRELIABLE  0x00100000
#define NETFLAG_CTL         0x80000000   // управляющий пакет (connect/info), вне игрового потока
```

### 8.2 Ненадёжный поток

```c
int Datagram_SendUnreliableMessage (qsocket_t *sock, sizebuf_t *data)
{
    packetBuffer.length   = BigLong(packetLen | NETFLAG_UNRELIABLE);
    packetBuffer.sequence = BigLong(sock->unreliableSendSequence++);
    memcpy(...); sfunc.Write(...);
}
```

Приём:

```c
if (sequence <  sock->unreliableReceiveSequence) { "Got a stale datagram"; ret = 0; break; }
if (sequence != sock->unreliableReceiveSequence) { droppedDatagrams += sequence - recv; ... }
sock->unreliableReceiveSequence = sequence + 1;
SZ_Clear(&net_message); SZ_Write(&net_message, packetBuffer.data, length);
ret = 2;
```

Никакого реордеринга: пришёл более новый — приняли, старый — выкинули. Ровно то, что нужно
снапшотам.

### 8.3 Надёжный поток: stop-and-wait

Состояние в `qsocket_t`: `canSend`, `sendNext`, `sendSequence`, `ackSequence`,
`sendMessage[NET_MAXMESSAGE]`, `sendMessageLength`, `lastSendTime`.

```
Отправитель                                  Получатель
Datagram_SendMessage(data)
  copy → sendMessage[]
  первый кусок (≤MAX_DATAGRAM), flags DATA|EOM?
  sendSequence++, canSend = false
  lastSendTime = net_time
        ── DATA(seq=N) ─────────────────────►  сразу отвечает ACK(seq=N)
                                               if (seq != receiveSequence) → duplicate, ACK ещё раз,丢弃
                                               receiveSequence++
                                               если !EOM → копит в receiveMessage[]
                                               если  EOM → net_message = receiveMessage[] + payload; ret=1
        ◄───────────── ACK(seq=N) ──────────
  ACK валиден только если seq == sendSequence-1
  sendMessageLength -= MAX_DATAGRAM
  если осталось > 0: memmove окна, sendNext = true
  иначе: sendMessageLength = 0, canSend = true
  sendNext → SendMessageNext() (в CanSendMessage или в конце GetMessage)
```

Ретрансмит — в начале `Datagram_GetMessage`:

```c
if (!sock->canSend)
    if ((net_time - sock->lastSendTime) > 1.0)
        ReSendMessage (sock);      // тот же seq = sendSequence - 1, packetsReSent++
```

То есть **RTO фиксированный, 1 секунда**, без экспоненциального backoff и без оценки RTT. Окно = 1
сообщение. Именно поэтому «надёжный» канал Quake плохо переносит потери: каждая потерянная
reliable-посылка стоит до секунды stalls (в это время `cls.message`/`host_client->message`
продолжают копиться).

Фрагментация: `MAX_DATAGRAM = 64000`, `NET_MAXMESSAGE = 65535` ⇒ сообщение максимального размера
делится на 2 пакета. Приёмная сторона собирает в `receiveMessage[]` и отдаёт целиком только по
`EOM` — то есть **частично доставленное надёжное сообщение не видно上一层 вообще**.

### 8.4 Прочее в драйвере

* `AddrCompare` — проверка «пакет с того же адреса», иначе `"Forged packet received"`.
* `BAN_TEST`: команда `ban <ip> [mask|off]`, отказ `CCREP_REJECT "You have been banned.\n"`.
* Счётчики для `net_stats`: `packetsSent`, `packetsReSent`, `packetsReceived`,
  `receivedDuplicateCount`, `shortPacketCount`, `droppedDatagrams`.
* В `Datagram_GetMessage` есть закомментированный генератор потерь — удобно для экспериментов:
  ```c
  //	if ((rand() & 255) > 220)
  //		continue;
  ```
* `packetBuffer` — **один статический буфер на драйвер**, ещё один аргумент в пользу «обработал
  сразу».

---

## 9. Установка соединения

### 9.1 Два разных «протокола»

| уровень | значение | где |
|---|---|---|
| транспортный (netcode) | `NET_PROTOCOL_VERSION = 3` | `net_defs.h`, проверяется при `CCREQ_CONNECT` |
| игровой (game protocol) | 15 / 666 / 999 | `protocol.h`, передаётся в `svc_serverinfo` |

`sv_protocol` в Ironwail: **`int sv_protocol = PROTOCOL_RMQ;` — дефолт 999**, а не 666.
При `SV_SpawnServer`:

```c
sv.protocol = sv_protocol;
if (sv.protocol == PROTOCOL_RMQ) sv.protocolflags = PRFL_INT32COORD | PRFL_SHORTANGLE;
else                             sv.protocolflags = 0;
```

⇒ по умолчанию координаты int32 (повышенная точность вместо классических `short = round(f*8)`),
углы 16-битные. Переключить: команда `sv_protocol 15|666|999` (эффект со следующей карты) или
`-protocol 666` в командной строке.

### 9.2 Поиск серверов и handshake

```
КЛИЕНТ                                          СЕРВЕР (control socket, порт 26000)
NET_Connect("ip:port" | "local" | имя из slist)
  Strip_Port() → net_hostport
  если имя не адрес → NET_Slist_f() + крутим NET_Poll() до конца
  Datagram_Connect:
    Open_Socket(0), NET_NewQSocket()
    ── CTL | CCREQ_CONNECT("QUAKE", 3) ───────►  _Datagram_CheckNewConnections:
    повторы: 3 попытки по 2.5 с                    версия != 3 → CCREP_REJECT "Incompatible version."
                                                   ban → CCREP_REJECT "You have been banned."
                                                   тот же адрес, connecttime < 2 с → повторный CCREP_ACCEPT
                                                   тот же адрес, старше → NET_Close (переподключение после краша)
                                                   нет свободных сокетов → CCREP_REJECT "Server is full."
                                                   Open_Socket(0) + Connect(новый сокет к клиенту)
    ◄── CTL | CCREP_ACCEPT(port нового сокета) ──
    SetSocketPort(&sock->addr, port); Connect(newsock, &sock->addr)
    "Connection accepted"
CL_EstablishConnection:
  cls.state = ca_connected; CL_ClearSignons();
  MSG_WriteByte(&cls.message, clc_nop);        // NAT fix
```

Порт по умолчанию `DEFAULTnet_hostport = 26000`, меняется `-port/-udpport`, командой `port`,
или суффиксом `ip:port` в `connect`. Дальше весь игровой обмен идёт **на новом порту**, а 26000
остаётся для `CCREQ_SERVER_INFO` / `CCREQ_PLAYER_INFO` / `CCREQ_RULE_INFO` (это то, чем пользуются
`slist`, `test`, `test2` и сервер-браузеры).

### 9.3 Signon: 4 стадии + пейсинг сервера

```
СЕРВЕР                                            КЛИЕНТ
SV_CheckForNewClients → SV_ConnectClient(i)
  client->message = msgbuf (allowoverflow = true)
  SetNewParms (QC) → spawn_parms
  SV_SendServerinfo:
    svc_print "FITZQUAKE 0.85 SERVER (crc)"
    svc_serverinfo: long protocol [+ long protocolflags, если 999]
                    byte maxclients, byte gametype, string levelname
                    model_precache[]…0, sound_precache[]…0
    svc_cdtrack, svc_setview(short entnum)
    svc_signonnum 1
    sendsignon = PRESPAWN_FLUSH
                                                  cls.signon = 1 → CL_SignonReply:
                                                    cl.sendprespawn = true
                                                  (следующий _Host_Frame):
                                                    CL_LoadCSProgs()   ← CSQC грузится тут, в main thread
                                                    clc_stringcmd "prespawn" ─────►
SV_RunClients → SV_ReadClientMessage → Cmd_ExecuteString("prespawn", src_client)
  QC: SetChangeParms/Prespawn → precache'и → SV_CreateBaseline уже готов
  sendsignon = PRESPAWN_SIGNONBUFS
SV_SendClientMessages:
  пока signonidx < num_signon_buffers и влезает в message:
    SZ_Write(signon_buffers[signonidx++])
    если клиент НЕ локальный → break (один буфер за раз!)
  все буферы ушли → PRESPAWN_SIGNONMSG → svc_signonnum 2 → PRESPAWN_FLUSH
                                                  cls.signon = 2 → clc_stringcmd:
                                                    name "…", color …, spawn <parms> ─────►
                                                  QC: PutClientInServer → svc_signonnum 3
                                                  cls.signon = 3 → clc_stringcmd "begin" ──►
                                                  QC: Begin → клиент spawned = true
                                                  первый fast-update в снапшоте:
                                                    cls.signon == SIGNONS-1 → cls.signon = SIGNONS(4)
                                                    CL_SignonReply case 4: cl.spawntime = cl.mtime[0];
                                                    SCR_EndLoadingPlaque()
```

Signon-буферы: `SIGNON_SIZE = 31500`, до `MAX_SIGNON_BUFFERS = 256` штук, выделяются на hunk по
мере надобности (`SV_ReserveSignonSpace`). Комментарий в коде прямо объясняет выбор: «QS has a
MAX_DATAGRAM of 32000, try to play nice». Для не-локальных клиентов буферы отправляются **по
одному за тик**, чтобы не переполнить приёмный буфер более старого engine. Для локального —
все сразу (`SV_IsLocalClient` сравнивает адрес с `"LOCAL"`).

Пока клиент не `spawned`, сервер не шлёт ему снапшоты; вместо них — `SV_SendNop` раз в 5 секунд
(`realtime - last_message > 5`), чтобы соединение не считалось мёртвым.

---

## 10. Ветка 2: серверный тик

### 10.1 `SV_RunClients` / приём

```c
// sv_user.c
for each active client:
    host_client = &svs.clients[i]; sv_player = host_client->edict;
    if (!SV_ReadClientMessage()) { SV_DropClient(false); continue; }
    if (!host_client->spawned) { memset(&host_client->cmd, 0, sizeof(cmd)); continue; }
    if (!sv.paused && (svs.maxclients > 1 || key_dest == key_game)) SV_ClientThink();
```

`SV_ReadClientMessage` — цикл `do { NET_GetMessage … while(1){ ccmd = MSG_ReadChar(); … } } while (ret == 1)`:

* `-1` (конец сообщения) → `goto nextmsg`, т.е. **вычитываются все накопленные сообщения**, и
  надёжные (1), и ненадёжные (2);
* `clc_move` → `SV_ReadClientMove(&host_client->cmd)`;
* `clc_disconnect` → `return false` ⇒ `SV_DropClient`;
* неизвестный байт / `msg_badread` → `return false` (кик);
* `clc_stringcmd` → сначала попытка отдать в QC-расширение `SV_ParseClientCommand`
  (`KRIMZON_SV_PARSECLIENTCOMMAND`, кроме `spawn`/`begin`/`prespawn`), иначе — **белый список**:
  `status, god, notarget, fly, name, noclip, setpos, say, say_team, tell, color, kill, pause,
  spawn, begin, prespawn, kick, ping, give, ban`. Всё остальное: `"%s tried to %s"` в лог.
  Это, кстати, базовая защита от «клиент выполнит команду на сервере».

### 10.2 `SV_ReadClientMove` и ping

```c
host_client->ping_times[host_client->num_pings % NUM_PING_TIMES] = qcvm->time - MSG_ReadFloat();
host_client->num_pings++;
for (i=0;i<3;i++) angle[i] = (sv.protocol == PROTOCOL_NETQUAKE) ? MSG_ReadAngle(...) : MSG_ReadAngle16(...);
VectorCopy (angle, host_client->edict->v.v_angle);
move->forwardmove/sidemove/upmove = MSG_ReadShort();
bits = MSG_ReadByte(); v.button0 = bits & 1; v.button2 = (bits & 2) >> 1;
i = MSG_ReadByte(); if (i) v.impulse = i;
```

Пинг — это **возраст эха**: `sv.time − (метка снапшота, которую клиент вернул)`. Не RTT/2, не
делится на два; усредняется по 16 сэмплам и печатается командой `ping` в миллисекундах. При
редких тиках клиента значение систематически завышено на величину его тика.

### 10.3 `SV_ClientThink`

```c
if (v.movetype == MOVETYPE_NONE) return;
onground = v.flags & FL_ONGROUND; origin = v.origin; velocity = v.velocity;
DropPunchAngle();
if (v.health <= 0) return;
cmd = host_client->cmd;                       // <-- ПОСЛЕДНИЙ принятый usercmd, без очереди
angles[ROLL] = V_CalcRoll(...) * 4;
if (!v.fixangle) { angles[PITCH] = -v_angle[PITCH]/3; angles[YAW] = v_angle[YAW]; }
if (FL_WATERJUMP) SV_WaterJump();
else if (movetype == NOCLIP && sv_altnoclip) SV_NoclipMove();
else if (waterlevel >= 2 && movetype != NOCLIP) SV_WaterMove();
else SV_AirMove();                            // SV_UserFriction + SV_Accelerate / SV_AirAccelerate
```

Ключевой архитектурный факт: **у сервера нет очереди usercmd с таймстемпами**. Он берёт самый
свежий `cmd` и применяет его ко всему серверному dt. Значит:

* невозможно «догнать» пропущенные тики клиента (нет sub-tick reconstruction);
* невозможен server-side lag compensation в стиле QW/Source;
* при 72 Гц ввода и 62.5 Гц симуляции часть команд просто не используется, а часть применяется
  дважды. Это нормально для Quake: `cmd` — это *скорость*, а не *событие*.

Далее `SV_Physics()` двигает мир, QC-`think`'и, `MOVETYPE_PUSH` и т.д.

---

## 11. Как собирается снапшот (`SV_SendClientMessages`)

```
SV_SendClientMessages
 ├── SV_UpdateToReliableMessages()
 │    ├── изменение frags → всем клиентам svc_updatefrags (byte slot, short frags)
 │    ├── для каждого: SV_WriteStats(client)      — дельты по oldstats_i/f/s
 │    │      базовые (<32) → svc_updatestat; остальные/дробные → svc_stufftext "//st i v"
 │    │      строковые → svc_stufftext "//sts i \"…\""
 │    ├── SV_WriteUnderwaterOverride → svc_stufftext "//v_water N"  (Alkaline и др.)
 │    └── SZ_Write(client->message, sv.reliable_datagram)   → потом SZ_Clear(reliable_datagram)
 ├── для каждого активного клиента:
 │    ├── spawned → SV_SendClientDatagram(client)
 │    ├── !spawned → пейсинг signon (PRESPAWN_*) либо SV_SendNop раз в 5 с
 │    ├── message.overflowed → SV_DropClient(true)
 │    └── message.cursize || dropasap →
 │           NET_CanSendMessage? нет → continue (копится дальше)
 │           да → NET_SendMessage(...) / SV_DropClient(false) при dropasap
 │           SZ_Clear; last_message = realtime; PRESPAWN_FLUSH → PRESPAWN_DONE
 └── SV_CleanupEnts()   — снимает EF_MUZZLEFLASH со всех эдиктов
```

### 11.1 `SV_SendClientDatagram`

```c
byte buf[MAX_DATAGRAM];  sizebuf_t msg = { .data = buf, .maxsize = sizeof(buf), .cursize = 0 };
if (strcmp(NET_QSocketGetAddressString(client->netconnection), "LOCAL") != 0)
    msg.maxsize = DATAGRAM_MTU;                 // 1400 для удалённых, 64000 для локального
MSG_WriteByte (&msg, svc_time);
MSG_WriteFloat (&msg, qcvm->time);
SV_WriteClientdataToMessage (client->edict, &msg);
SV_WriteEntitiesToClient (client->edict, &msg);
if (msg.cursize + sv.datagram.cursize < msg.maxsize)
    SZ_Write (&msg, sv.datagram.data, sv.datagram.cursize);
NET_SendUnreliableMessage (client->netconnection, &msg);
```

Порядок в пакете: `svc_time` → `svc_clientdata` → поток fast-update'ов → общий broadcast
(`svc_sound`, `svc_particle`, `svc_temp_entity`, …). Если broadcast не влезает — **он молча
выбрасывается целиком** для этого клиента. Отсюда классическое «в мультиплеере иногда пропадают
звуки/искры на больших картах».

`sv.datagram` и `sv.reliable_datagram` — по `MAX_DATAGRAM` байт; `SV_StartSound` и
`SV_StartParticle` сами отбрасывают события, если `cursize > MAX_DATAGRAM-21/-18`.

### 11.2 `SV_WriteClientdataToMessage` (`svc_clientdata`)

Биты `SU_*` (16 базовых + расширения через `SU_EXTEND1/2`):

```
byte svc_clientdata(15) | short bits | [byte bits>>16] | [byte bits>>24]
опционально: viewheight(char), idealpitch(char), punch1..3(char), velocity1..3(char = v/16)
всегда:      items(long)
опционально: weaponframe(byte), armor(byte), weaponmodel(byte)
всегда:      health(short), currentammo, shells, nails, rockets, cells (byte), weapon(byte)
666/999:     weapon2, armor2, ammo2, shells2, nails2, rockets2, cells2, weaponframe2, weaponalpha
хак:         если (byte)v.weapon != (int)v.weapon → доп. svc_updatestat STAT_ACTIVEWEAPON (long)
```

`SU_ONGROUND`/`SU_INWATER` — биты без данных. Всё, что не изменилось, не шлётся: клиент
подставляет дефолты (`DEFAULT_VIEWHEIGHT = 22`, нули и т.п.).

### 11.3 `SV_WriteEntitiesToClient` — самое интересное

Шаги:

1. **FatPVS**: `SV_FatPVS(org = origin + view_ofs)` — OR всех PVS-листьев в радиусе 8 юнитов
   (`d > 8 / d < -8` в `SV_AddToFatPVS`), чтобы боб камеры не «мигал» энтити.
2. Отбор: только с `modelindex` и непустым `model`; проверка `ent->leafnums[]` против PVS;
   если `num_leafs == MAX_ENT_LEAFS` — **не куллить** (гигантские bbox ротаторов/лифтов).
   Для протокола 15 отсекаются `modelindex & 0xFF00`.
3. **Сортировка (`sv_netsort`, дефолт 1 — фишка Ironwail)**: ключ
   `dist = 8 * sqrt(sqrt(distance²/bbox_size²))`, зажатый в 0..255, плюс `|128` если энтити
   позади игрока (по forward-оси). Counting sort по 256 корзинам (`net_edict_bins`), клиентский
   эдикт всегда первым. Смысл: если пакет переполнится и обрежется, **потеряется дальнее и
   неважное, а не близкое**.
4. Дельта **относительно baseline**, а не относительно прошлого отправленного кадра:
   ```c
   miss = ent->v.origin[i] - ent->baseline.origin[i];  if (miss < -0.1 || miss > 0.1) bits |= U_ORIGIN1<<i;
   if (ent->v.angles[i] != ent->baseline.angles[i]) bits |= U_ANGLE1/2/3;
   if (ent->v.movetype == MOVETYPE_STEP) bits |= U_STEP;
   ... colormap/skin/frame/effects(через qcvm->effects_mask)/modelindex ...
   ```
   Это делает каждый снапшот **самодостаточным** (не нужна история доставки), но означает, что
   постоянно движущаяся энтити шлёт полные координаты каждый тик.
5. Alpha/scale: `ENTALPHA_ENCODE`, `ENTSCALE_ENCODE` (`ENTSCALE_DEFAULT = 16` ⇔ 1.0);
   невидимые (`ENTALPHA_ZERO`) без effects не шлются вовсе.
6. Бюджет: `if (msg->cursize + 40 > msg->maxsize) { "Packet overflow!"; goto stats; }` —
   консервативные 40 байт на худший случай (float coord/angle).
7. Порядок байтов:
   ```
   byte (bits | U_SIGNAL)
   [byte bits>>8   если U_MOREBITS]
   [byte bits>>16  если U_EXTEND1]     // 666/999
   [byte bits>>24  если U_EXTEND2]
   entity: byte, или short если U_LONGENTITY (e >= 256)
   [model byte][frame byte][colormap byte][skin byte][effects byte]
   [originX coord][angleX angle] [originY][angleY] [originZ][angleZ]
   [alpha byte][scale byte][frame>>8][modelindex>>8][lerpfinish byte]
   ```
   `U_LERPFINISH` = `(byte)rint((v.nextthink - qcvm->time)*255)` — подсказка клиенту, когда
   закончится текущий анимационный переход (для `r_lerpmodels`).

Биты (`protocol.h`): `U_MOREBITS(0) U_ORIGIN1..3(1..3) U_ANGLE2(4) U_STEP(5) U_FRAME(6)
U_SIGNAL(7) U_ANGLE1(8) U_ANGLE3(9) U_MODEL(10) U_COLORMAP(11) U_SKIN(12) U_EFFECTS(13)
U_LONGENTITY(14) U_EXTEND1(15) U_ALPHA(16) U_FRAME2(17) U_MODEL2(18) U_LERPFINISH(19)
U_SCALE(20) U_EXTEND2(23)`.

---

## 12. Ветка 3: сервер → клиент

### 12.1 `CL_ReadFromServer` (каждый кадр рендера)

```c
CL_AdvanceTime ();                       // cl.oldtime = cl.time; cl.time += host_frametime
do {
    ret = CL_GetMessage ();
    if (ret == -1) Host_Error ("CL_ReadFromServer: lost server connection");
    if (!ret) break;
    cl.last_received_message = realtime;  // для иконки «net trouble»
    CL_ParseServerMessage ();
} while (ret && cls.state == ca_connected);
CL_RelinkEntities ();
CL_UpdateTEnts ();
+ devstats (visedicts/tempents/beams/dlights)
```

`CL_GetMessage` (`cl_demo.c`) — тонкая обёртка:

```c
if (cls.demoplayback) return CL_GetDemoMessage ();
while (1) {
    r = NET_GetMessage (cls.netcon);
    if (r != 1 && r != 2) return r;
    if (net_message.cursize == 1 && net_message.data[0] == svc_nop)
        Con_Printf ("<-- server to client keepalive\n");     // keepalive не парсим
    else break;
}
if (cls.demorecording) CL_WriteDemoMessage ();
if (cls.signon < 2) { Vec_Append(demo_head, ...); }            // чтобы record можно было начать позже
```

### 12.2 `CL_ParseServerMessage`

```c
MSG_BeginReading ();
while (1) {
    if (msg_badread) Host_Error ("CL_ParseServerMessage: Bad server message");
    cmd = MSG_ReadByte ();
    if (cmd == -1) { …flush cl.stuffcmdbuf если мод забыл "\n"…; CL_FinishDemoFrame (); return; }
    if (cmd & U_SIGNAL) { CL_ParseUpdate (cmd & 127); continue; }    // FAST UPDATE, старший бит
    switch (cmd) { … svc_* … }
}
```

`svc_time`:

```c
cl.mtime[1] = cl.mtime[0];
cl.mtime[0] = MSG_ReadFloat ();
cl.fixangle = false;
```

Это **единственное место**, где сдвигается «окно интерполяции». Всё остальное в пакете
(clientdata, энтити) относится к новому `cl.mtime[0]`.

Прочее по мелочи: `svc_stufftext` идёт в `cl.stuffcmdbuf`/cbuf (так работают `//st`, `//sts`,
`reconnect`, `bf`), `svc_setangle` ставит `cl.fixangle`, `svc_signonnum` двигает `cls.signon` +
`CL_SignonReply`, `svc_intermission/finale/cutscene` ставят `cl.intermission = 1/2/3`,
`svc_achievement` дергает Steam (в демке игнорируется), `svc_localsound`, `svc_fog`, `svc_skybox`,
`svc_spawnbaseline2/static2/staticsound2` — расширенные варианты 666/999.

`cl_shownet 1` печатает размер пакета, `cl_shownet 2` — построчный лог с оффсетами
(`SHOWNET` макрос: `"%3i:%s\n", msg_readcount-1, svc_strings[cmd]`).

### 12.3 `CL_ParseUpdate`

```c
if (cls.signon == SIGNONS - 1) { cls.signon = SIGNONS; CL_SignonReply (); }   // 4-я стадия
bits |=_MOREBITS/EXTEND1/EXTEND2 …
num = (bits & U_LONGENTITY) ? MSG_ReadShort() : MSG_ReadByte();
ent = CL_EntityNum (num);                       // при необходимости поднимает cl.num_entities
forcelink = (ent->msgtime != cl.mtime[1]);      // не было в предыдущем пакете → лерпить нечего
if (ent->msgtime + 0.2 < cl.mtime[0]) ent->lerpflags |= LERP_RESETANIM;   // пропущен think
ent->msgtime = cl.mtime[0];
… читаем поля, сдвигая msg_origins[1] = msg_origins[0] перед записью нового …
if (forcelink) { msg_origins[1] = msg_origins[0]; origin = msg_origins[0]; ent->forcelink = true; … }
```

### 12.4 Интерполяция: `CL_LerpPoint` + `CL_RelinkEntities`

```c
float CL_LerpPoint (void)
{
    f = cl.mtime[0] - cl.mtime[1];
    if (!f || cls.timedemo || (sv.active && !host_netinterval)) { cl.time = cl.mtime[0]; return 1; }
    if (f > 0.1) { cl.mtime[1] = cl.mtime[0] - 0.1; f = 0.1; }   // потеря пакета → окно максимум 100 мс
    frac = (cl.time - cl.mtime[1]) / f;
    if (frac < 0) { if (frac < -0.01) cl.time = cl.mtime[1]; frac = 0; }
    else if (frac > 1) { if (frac > 1.01) cl.time = cl.mtime[0]; frac = 1; }
    if (cl_nolerp.value) return 1;
    return frac;
}
```

Обратите внимание на условие `sv.active && !host_netinterval`: **в одиночной игре при
`host_maxfps <= 72` интерполяция выключена полностью** (нулевая латентность, всё в одном кадре).
При дефолтных 250 fps изоляция включена ⇒ интерполяция работает даже в SP, и локальный игрок
тоже рисуется «на один тик назад». Углы обзора при этом остаются локальными (`CL_AdjustAngles`
на частоте рендера) — поэтому мышь не «плавает».

`CL_RelinkEntities`:

* `cl.velocity[i] = mvelocity[1] + frac*(mvelocity[0]-mvelocity[1])` — для боба/крена камеры;
* `ent->msgtime != cl.mtime[0]` ⇒ `ent->model = NULL` + `LERP_RESETMOVE|LERP_RESETANIM`:
  **энтити, отсутствующая в последнем пакете, исчезает** (так работает PVS-куллинг на клиенте);
* если `|Δorigin| > 100` по любой оси — считаем телепортом, `f = 1`, `LERP_RESETMOVE`;
* `r_lerpmove` + `LERP_MOVESTEP` ⇒ `f = 1` (движение `MOVETYPE_STEP` сглаживается в рендере, не тут);
* углы лерпятся с нормализацией через ±180;
* `EF_ROTATE` крутится локально (`anglemod(100*cl.time)`), `EF_MUZZLEFLASH/BRIGHTLIGHT/DIMLIGHT/
  QEX_QUADLIGHT/PENTALIGHT` создают dlight'ы, трейлы ракет/гибов ограничены по частоте
  (`CL_RocketTrail`, `traildelay = 1/72`) — чтобы 250 fps не размножали партиклы;
* `cl_visedicts[]` собирается здесь же; эдикт камеры пропускается, если не `chase_active`.

---

## 13. Сквозной таймлайн одного тика (listen server, MP)

```
t0  рендер-кадр N: accumtime перевалил за 1/72
    ├─ CL_AccumulateCmd уже отработал (углы обновлены, pendingcmd накоплен за 3-4 кадра)
    ├─ CL_SendCmd:
    │    clc_move (19 Б) → NET_SendUnreliableMessage → Loop_SendUnreliableMessage
    │       (memcpy в loop_server.receiveMessage; для удалённых клиентов — UDP)
    │    cls.message (если есть) → NET_SendMessage → Loop_SendMessage (canSend = false)
    ├─ Host_ServerFrame:
    │    SV_ClearDatagram
    │    SV_CheckForNewClients → NET_CheckNewConnections → Loop_CheckNewConnections / Datagram_…
    │    SV_RunClients:
    │       для ЛОКАЛЬНОГО клиента: NET_GetMessage(loop_server) читает то, что записали выше
    │          → SV_ReadClientMove → host_client->cmd; ping_times[…] = sv.time − echo
    │       для УДАЛЁННЫХ: читаются пакеты, пришедшие с сети за прошлые ~16 мс
    │       SV_ClientThink применяет cmd к эдикту
    │    SV_Physics: мир, QC think, коллизии; sv.time += host_frametime (=16 мс)
    │    SV_SendClientMessages:
    │       svc_time + clientdata + entities(+broadcast) → Loop/UDP каждому
    │       reliable (frags/stats/signon) → NET_SendMessage, если canSend
    └─ host_frametime восстановлен на рендерный dt
t0+ε CL_ReadFromServer:
    CL_AdvanceTime (cl.time += 4 мс)
    CL_GetMessage → Loop_GetMessage(loop_client) — забирает снапшот, ЭТОТ ЖЕ кадр
    CL_ParseServerMessage → mtime[1]=mtime[0], mtime[0]=sv.time; энтити в msg_origins[0]
    CL_RelinkEntities → frac из (cl.time − mtime[1]) / (mtime[0] − mtime[1])
t0+… SCR_UpdateScreen: рисуем мир между двумя последними снапшотами
```

Для локального клиента «сеть» занимает **ноль кадров** (запись и чтение в одном тике), но
интерполяция всё равно отодвигает картинку на один снапшот назад, если включена изоляция. Для
удалённого клиента к этому добавляются реальные one-way delay, джиттер и потери.

---

## 14. Демо: та же сеть, но из файла

* Запись: `CL_WriteDemoMessage` пишет `[long len][3 float viewangles][payload net_message]` —
  то есть **ровно входящий серверный поток**, ничего клиентского. Поэтому демка не содержит
  ввода и не может быть «переиграна» с другим вводом.
* Playback: `CL_GetMessage` → `CL_GetDemoMessage` читает следующий блок только когда
  `cl.time > cl.mtime[0]` (или в timedemo — один блок на кадр), подставляет `cl.mviewangles[0]`
  из файла; `CL_RelinkEntities` лерпит **углы** между `mviewangles[1]` и `[0]` (в живой игре
  углы локальные и не лерпятся).
* `cls.demospeed` (<0 — rewind) масштабирует `cl.time`; `demo_head` хранит пакеты до signon 2,
  чтобы `record` можно было начать уже после подключения.
* `CL_SendMove` при `cls.demoplayback` возвращается до отправки, `CL_SendCmd` чистит `cls.message`.

---

## 15. Отличия Ironwail от vanilla Quake (сводно)

| область | vanilla 1.09 | Ironwail 0.8.x |
|---|---|---|
| темп | всё в одном цикле, `CL_SendCmd` до/после сервера в зависимости от local/remote | `host_maxfps 250` + `host_netinterval = 1/72`, `CL_AccumulateCmd` каждый кадр, тик-блок с `CL_SendCmd` всегда до сервера |
| ввод | `cmd` собирается и отправляется в одном месте | `cl.pendingcmd` накапливается на частоте рендера, углы локальные |
| протокол | 15 | **999 (RMQ) по умолчанию**, `PRFL_INT32COORD\|PRFL_SHORTANGLE`; 666 и 15 доступны |
| углы в `clc_move` | 1 байт | 2 байта (`MSG_WriteAngle16`) |
| буферы | `MAX_DATAGRAM 1024`, `MAX_MSGLEN 8192` | 64000/64000/65535 + `DATAGRAM_MTU 1400` для удалённых |
| signon | один буфер ~8 КБ | до 256 буферов по 31500, по одному за тик для удалённых |
| порядок энтити | порядок эдиктов | `sv_netsort`: counting sort по dist/size + штраф «позади камеры» |
| keepalive | — | `clc_nop` при connect (ProQuake NAT fix), `CL_SendMove(NULL)` до signon |
| QC | только ssqc | + CSQC (`cl.qcvm`, `CL_LoadCSProgs` на prespawn), `SV_ParseClientCommand`, кастомные статы `//st`/`//sts` |
| 2021 rerelease | — | `svc_localsound`, `svc_achievement`, `svc_setviews`…, `EF_QEX_*`, `v_water` |
| лерп | `cl_nolerp`, простая схема | `LERP_RESETMOVE/ANIM/ANIM2`, `U_LERPFINISH`, `r_lerpmodels/r_lerpmove`, трейлы ограничены 1/72 |
| прочее | — | `net_stats`, `ban`, `test/test2`, curl-загрузки модов (отдельно от игрового netcode), `Sys_WaitUntil` с адаптивным сном, `Host_InvokeOnMainThread` |

---

## 16. Практика: посмотреть своими глазами

```
# лог входящего потока
cl_shownet 1            # размеры пакетов
cl_shownet 2            # построчно: оффсет + имя svc_*

# статистика транспорта
net_stats               # packetsSent/ReSent/Received, droppedDatagrams, duplicate…
net_stats *             # canSend/sendSeq/recvSeq по всем сокетам
net_stats <address>     # по конкретному

# тайминги
host_speeds 1           # server | gfx | snd (мс), усреднение
host_maxfps 72          # выключить изоляцию → в SP лерп отключается, тик = кадр
host_maxfps 250         # включить изоляцию (дефолт)
developer 1 ; devstats 1 # предупреждения о превышении стандартных лимитов (в т.ч. packetsize)

# протокол
sv_protocol             # показать текущий
sv_protocol 666         # применить со следующей карты
ironwail -protocol 15   # то же из командной строки

# сервер/клиент на одной машине
ironwail -listen 4 -port 26000 +map dm4
ironwail +connect 127.0.0.1:26000        # Strip_Port понимает ip:port
ironwail +connect local                  # loop-драйвер (то же, что одиночная игра)

# браузер/диагностика
slist                   # broadcast CCREQ_SERVER_INFO
test <host>             # CCREQ_PLAYER_INFO по всем слотам
test2 <host>            # CCREQ_RULE_INFO (cvar'ы с CVAR_SERVERINFO)
listen 1 ; maxplayers 8 ; port 26001 ; ban 10.0.0.5 255.255.255.255
ping                    # серверный ответ: усреднённые ping_times * 1000
```

Wireshark: `udp.port == 26000` — управляющие пакеты (`NETFLAG_CTL`, старший бит первого uint32 =
1). Игровой поток сидит на отдельном, динамически выданном порту из `CCREP_ACCEPT`.

Симуляция потерь: раскомментировать в `Datagram_GetMessage`
`if ((rand() & 255) > 220) continue;` — получите ~14% дропа и увидите `droppedDatagrams`,
`packetsReSent` и знаменитые секундные stalls надёжного канала.

---

## 17. Ограничения архитектуры (и почему они именно такие)

1. **Нет client-side prediction.** Локальный игрок рисуется из снапшотов. В SP это незаметно
   (loop + один кадр), в MP — это те самые «квэйковские» ощущения. QuakeWorld добавил prediction
   отдельно; в NetQuake-ветке (и в Ironwail) его нет.
2. **Нет очереди usercmd с таймстемпами.** `host_client->cmd` — один, последний. Отсюда: невозможен
   tick-perfect ввод, невозможен lag compensation, а `mtime` в `clc_move` используется **только**
   для пинга.
3. **Дельта от baseline, не от last-acked.** Плюс: любой снапшот самодостаточен, потеря пакета не
   ломает состояние. Минус: трафик не минимален — движущиеся энтити шлют координаты всегда.
4. **Один глобальный `net_message`.** Нет per-socket очередей сообщений: получил → обработал.
   Это упрощает код, но запрещает «отложенную» обработку и делает парсер строго синхронным.
5. **Stop-and-wait ARQ с RTO = 1 с.** Надёжный канал — узкое место при потерях; поэтому всё
   частое (движение, снапшоты) сделано ненадёжным, а надёжным оставлено только то, что нельзя
   потерять (signon, смена карты, чат, статы).
6. **Бюджет пакета 1400 байт на клиента.** Нет per-client rate limiting; вместо него —
   приоритизация (`sv_netsort`) и обрезка с сообщением `Packet overflow!`. Побочный эффект:
   `sv.datagram` (звуки/эффекты) может быть выброшен целиком.
7. **Квантование тика по кадрам рендера** (см. §3.2): фактическая частота симуляции ≤ 72 Гц и
   зависит от fps. Хотите ровно 72 — ставьте `host_maxfps 72` (тогда изоляции нет) или fps,
   кратный 72.
8. **`cl.time` может отставать/убегать** относительно `mtime`: `CL_LerpPoint` мягко
   подтягивает его (порог ±0.01), жёстко — при выходе за окно; окно ограничено 100 мс.

---

## 18. Шпаргалка

```
Коды возврата: NET_GetMessage 0/1/2/-1 ; NET_SendMessage 0/1/-1
Каналы:        cls.message (1 КБ, reliable)  |  clc_move (19 Б, unreliable, каждый тик)
               host_client->message (64000)  |  sv.datagram (broadcast unreliable)
               sv.reliable_datagram (broadcast reliable) | sv.signon_buffers[] (256 × 31500)
Ключевые биты: U_SIGNAL = 0x80 → fast update ; SU_EXTEND1/2 ; U_MOREBITS/EXTEND1/EXTEND2
Константы:     SIGNONS 4 ; NUM_PING_TIMES 16 ; DATAGRAM_MTU 1400 ; NET_MAXMESSAGE 65535
               NET_HEADERSIZE 8 ; NET_PROTOCOL_VERSION 3 ; net_messagetimeout 300
Драйверы:      net_drivers[0] = Loopback (IS_LOOP_DRIVER) ; [1] = Datagram → net_landrivers[0] = UDP
Точки старта:  CL_SendCmd (тик) → SV_RunClients (тик) → SV_SendClientMessages (тик)
               → CL_ReadFromServer (каждый кадр рендера)
```

---

## 19. Файлы для самостоятельного чтения

```
Quake/host.c        _Host_Frame, Host_ServerFrame, Max_Fps_f, Host_AdvanceTime, Host_GetFrameInterval
Quake/cl_main.c     CL_AccumulateCmd, CL_SendCmd, CL_ReadFromServer, CL_LerpPoint, CL_RelinkEntities,
                    CL_EstablishConnection, CL_SignonReply
Quake/cl_input.c    CL_AdjustAngles, CL_BaseMove, CL_SendMove, CL_KeyState
Quake/cl_parse.c    CL_ParseServerMessage, CL_ParseUpdate, CL_ParseClientdata
Quake/cl_demo.c     CL_GetMessage, CL_GetDemoMessage, CL_WriteDemoMessage, CL_AdvanceTime
Quake/sv_main.c     SV_SendClientMessages, SV_SendClientDatagram, SV_WriteEntitiesToClient,
                    SV_UpdateToReliableMessages, SV_ConnectClient, SV_SendServerinfo, SV_CreateBaseline
Quake/sv_user.c     SV_RunClients, SV_ReadClientMessage, SV_ReadClientMove, SV_ClientThink
Quake/net_main.c    NET_* обёртки, sfunc/dfunc, NET_Poll, пул qsocket
Quake/net_dgrm.c    ARQ, handshake, slist, ban, net_stats
Quake/net_loop.c    loop-«сеть» в памяти
Quake/net_bsd.c     net_drivers[] / net_landrivers[]  (Windows: net_wins.c)
Quake/net_udp.c     UDP_* — сокеты, broadcast, адресация
Quake/net_defs.h    qsocket_t, NETFLAG_*, CCREQ/CCREP, IS_LOOP_DRIVER
Quake/protocol.h    PROTOCOL_*, PRFL_*, U_*, SU_*, svc_*, clc_*, ENTALPHA_*, ENTSCALE_*
Quake/quakedef.h    MAX_MSGLEN, MAX_DATAGRAM, DATAGRAM_MTU, лимиты
Quake/server.h      server_t, client_t, sendsignon_e, NUM_PING_TIMES
Quake/client.h      client_static_t, client_state_t, SIGNONS
Quake/main_sdl.c    главный цикл, Sys_WaitUntil/Sys_Throttle, dedicated-ветка
```

Онлайн: `https://github.com/andrei-drexler/ironwail/tree/master/Quake`
Raw-файл: `https://raw.githubusercontent.com/andrei-drexler/ironwail/master/Quake/<имя>`
