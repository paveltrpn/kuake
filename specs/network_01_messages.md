# NetQuake (Ironwail): как вообще идентифицируются сообщения

## 0. Короткий ответ на «заголовков нет, enum нет — как различать?»

Заголовки **есть**, но не там, где ты их ищешь. В Quake строго разделены три сущности, и ты
интуитивно склеил их в одну:

| сущность | что это | есть ли заголовок |
|---|---|---|
| **датаграм** | то, что уходит одним `send()` | да, 8 байт (`net_dgrm.c`) |
| **сообщение** | `clc_move`, `svc_clientdata`, … | нет длины, только тег-байт |
| **команда** | `"prespawn"`, `"say hi"` внутри `clc_stringcmd` | нет, разбирается сравнением строк |

Датаграм — это **контейнер**. Сообщение — элемент потока байт внутри контейнера. Один датаграм
содержит 0, 1 или десяток сообщений; одно сообщение может быть разрезано между несколькими
датаграмами. Поэтому классифицировать надо не пакеты, а сообщения, и делается это в четыре шага:

1. **класс датаграма** — флаги в 8-байтовом заголовке;
2. **направление** — из контекста (кто ты), не из данных;
3. **тег-байт** — первый байт сообщения; в направлении S→C пространство байта ещё и поделено
   пополам по старшему биту;
4. **фаза сессии** — состояние автомата (`cls.signon` / `client->spawned`).

Ниже — каждый шаг подробно, плюс полная таксономия с форматами.

---

## 1. Глоссарий сущностей движка

| сущность | определение |
|---|---|
| `qsocket_t` | абстракция соединения в `net_dgrm.c`. Драйверы: `net_udp.c` (сеть), `net_local.c` (singleplayer, сообщения передаются в памяти). Протокол сообщений при этом **одинаковый** |
| `sizebuf_t` | буфер + `cursize` + `maxsize` + флаг `overflowed`. Всё пишется через `MSG_Write*` |
| `net_message` | глобальный буфер, куда кладётся **одно принятое сообщение целиком** (уже пересобранное). Из него читают `MSG_Read*` |
| `msg_readcount` | курсор чтения внутри `net_message` |
| `msg_badread` | флаг «попытка чтения за границей». Взводится вместо исключения; сервер по нему дропает клиента |
| `MSG_ReadByte()` | возвращает `-1` при исчерпании буфера — это **сигнал конца потока**, а не опкод |
| `cls.message` | reliable-буфер клиента (signon-ответы, консольные команды) |
| `client->message` | reliable-буфер сервера для конкретного клиента |
| `client->datagram` / `sv.datagram` | unreliable-буферы: персональный и широковещательный (звуки, temp entities) |
| `cls.signon` | стадия входа у клиента, `0..4`; `SIGNONS == 4` = «в игре» |
| `client->spawned` | серверный флаг «signon пройден». Пока `false`, принятый `cmd` обнуляется и физика не крутится |
| `client->sendsignon` | сервер ещё шлёт signon-порцию, снапшоты в этот момент не шлются |
| `usercmd_t` | намерение игрока: углы + три скорости. То, что едет в `clc_move` |
| `edict_t` | серверный объект (entity). Поля `v.origin`, `v.angles`, `v.velocity`, `v.view_ofs` — источник состояния камеры |
| `entity_state_t` / baseline | «опорное» состояние entity, от которого считаются дельты |
| `clc_*` | опкоды клиент→сервер. **Пять штук** |
| `svc_*` | опкоды сервер→клиент, диапазон `0..127` |
| `U_*` | флаги дельты entity; живут в байте `128..255`, это не опкоды |
| `SU_*` | флаги «какие поля игрока присутствуют» внутри `svc_clientdata` |
| `DF_*` | то же самое, но **в QuakeWorld**. В NetQuake их нет — частая путаница при чтении чужих разборов |
| `CCREQ_*` / `CCREP_*` | connectionless-команды вне игровой сессии |

---

## 2. Слои

```
L0  UDP-пакет (или in-memory очередь для singleplayer)
     |
L1  Quake-датаграм: [8 байт заголовка][payload]
     |   флаги: CTL / DATA / ACK / NAK / UNRELIABLE (+EOM)
     |   здесь же: sequence, пересборка reliable, отбрасывание устаревших unreliable
     |
L2  Поток игровых сообщений: [tag][поля][tag][поля][tag][поля]...
     |   C→S: пространство clc_*
     |   S→C: 0..127 = svc_*, 128..255 = дельта entity
     |
L3  Автомат сессии: cls.signon / client->spawned
         решает, как трактовать сообщение и что делать дальше
```

Ключевая мысль: **L1 отвечает на вопрос «надёжно ли это и в какой канал», L2 — «что это»,
L3 — «в каком смысле это сейчас»**. Ни один уровень单独 не даёт полного ответа.

---

## 3. L1: заголовок датаграма

```
+0   u32 big-endian:  flags | length     (length = размер payload, младшие 16 бит)
+4   u32 big-endian:  sequence
+8   payload[length]
```

> **Ловушка №1:** заголовок — big-endian (сетевой порядок, `BigLong()` в `net_dgrm.c`).
> Всё остальное в протоколе — little-endian. Люди регулярно ломаются именно здесь.

```c
#define NETFLAG_LENGTH_MASK  0x0000ffff
#define NETFLAG_DATA         0x00010000   // кусок reliable-потока
#define NETFLAG_ACK          0x00020000   // подтверждение; payload = 4 байта sequence
#define NETFLAG_NAK          0x00040000   // запрос повторной отправки
#define NETFLAG_EOM          0x00080000   // end of message: последний кусок reliable
#define NETFLAG_UNRELIABLE   0x00100000   // ненадёжный датаграм
#define NETFLAG_CTL          0x80000000   // connectionless control
```

Размеры: `MAX_DATAGRAM` в ванилле 1024 байта, reliable-сообщение может быть до `MAX_MSGLEN`
(8 КБ в ванилле, порты поднимают). Порты вроде Ironwail увеличивают лимиты — сверяйся с исходниками.

Что это даёт для твоего вопроса — **физическое разделение фаз по каналу**:

| класс датаграма | что внутри | игровой поток? |
|---|---|---|
| `CTL` | handshake, запросы инфы о сервере | нет, свой формат (`CCREQ/CCREP`) |
| `DATA` (+`EOM`) | signon, пресеты, тексты, `stufftext`, lightstyles | да, reliable |
| `UNRELIABLE` | ввод (`clc_move`) и снапшоты (`svc_time` + `clientdata` + дельты) | да, unreliable |
| `ACK` / `NAK` | только sequence | **нет**, парсить как `svc_*` нельзя |

То есть «signon vs ввод» на самом деле видно уже на L1: signon едет по надёжному каналу,
ввод и снапшоты — по ненадёжному. Но полагаться только на это нельзя (см. §8 про буферы).

---

## 4. L2: почему нет общего enum

Потому что это **три независимых пространства имён плюс одно битовое**:

```
C→S:  0..4        clc_*                     (всего пять значений)
S→C:  0..127      svc_*
      128..255    дельта entity: 128 | флаги U_*   ← вообще не опкод
CTL:  0x01..0x04  CCREQ_*
      0x81..0x85  CCREP_*  (= запрос | 0x80)
```

Значения **пересекаются между направлениями**: байт `0x03` от клиента — `clc_move`,
от сервера — `svc_updatestat`. Никакого «общего enum» быть не может by design.

> **Ловушка №2:** направление **не выводится из данных**. Ты знаешь его из роли (ты клиент или
> сервер) или, для сниффера, из адреса/порта. Парсер обязан быть направление-специфичным.

Главный трюк, который снимает половину вопросов: в S→C **старший бит первого байта — это
дискриминатор union**.

```c
cmd = MSG_ReadByte();
if (cmd & 128) {            // U_SIGNAL
    CL_ParseUpdate(cmd & 127);   // младшие 7 бит — флаги дельты
    continue;
}
switch (cmd) { /* svc_* */ }
```

Это буквально `variant<EntityDelta, ServiceMessage>`, закодированный в одном байте.
Никакой отдельной таблицы типов не нужно.

---

## 5. Таксономия сообщений

### 5.1 Класс A. Connectionless control (`NETFLAG_CTL`)

Вне игровой сессии. Общий формат: `[byte command]["QUAKE\0"][byte net_protocol][...]`.

> **Ловушка №3:** здесь своя версия — `NET_PROTOCOL_VERSION = 3` (версия *сетевого* слоя).
> Это **не** игровой протокол 15/666/999. Три разных «version» в одной системе.

| команда | код | направление | payload |
|---|---|---|---|
| `CCREQ_CONNECT` | `0x01` | C→S | `"QUAKE\0"`, net_protocol |
| `CCREQ_SERVER_INFO` | `0x02` | C→S | `"QUAKE\0"`, net_protocol |
| `CCREQ_PLAYER_INFO` | `0x03` | C→S | номер игрока |
| `CCREQ_RULE_INFO` | `0x04` | C→S | имя предыдущего правила (итерация) |
| `CCREP_ACCEPT` | `0x81` | S→C | порт для подключения |
| `CCREP_REJECT` | `0x82` | S→C | строка причины |
| `CCREP_SERVER_INFO` | `0x83` | S→C | адрес, имя, карта, игроки, maxclients, протокол |
| `CCREP_PLAYER_INFO` | `0x84` | S→C | имя, цвета, frags, время, адрес |
| `CCREP_RULE_INFO` | `0x85` | S→C | имя правила, значение |

Ответ = запрос | `0x80`. Ещё один мини-дискриминатор в старшем бите — тот же паттерн, что и `U_SIGNAL`.

### 5.2 Класс B. Клиент → сервер (`clc_*`)

Их **всего пять**. Всё поведение клиента выражается этим набором.

| опкод | имя | формат | назначение |
|---|---|---|---|
| 0 | `clc_bad` | — | невалидно |
| 1 | `clc_nop` | — | padding / keepalive |
| 2 | `clc_disconnect` | — | завершение сессии |
| 3 | `clc_move` | см. ниже | **ввод** |
| 4 | `clc_stringcmd` | `[NUL-terminated string]` | **всё остальное**, включая signon |

Точный формат `clc_move`:

| поле | протокол 15 | протокол 666 | примечание |
|---|---|---|---|
| опкод | u8 = 3 | u8 = 3 | |
| `mtime` | f32 | f32 | эхо времени последнего принятого серверного кадра → сервер считает пинг |
| `viewangles[0..2]` | 3 × u8 | 3 × u16 | pitch, yaw, roll — **абсолютные**, не дельты |
| `forwardmove` | i16 | i16 | «желаемая скорость», units/sec |
| `sidemove` | i16 | i16 | |
| `upmove` | i16 | i16 | |
| `buttons` | u8 | u8 | bit0 = attack, bit1 = jump |
| `impulse` | u8 | u8 | переключение оружия и т.п. |
| **итого** | **16 байт** | **19 байт** | |

В 999 состав тот же, ширины полей зависят от согласованных флагов протокола.

**Ответ на «как отличить signon от ввода» на стороне клиента: у них разные опкоды.**
Signon — это `clc_stringcmd` со строками `"prespawn"`, `"spawn <parms>"`, `"begin"`, `"name …"`,
`"color …"`. Ввод — `clc_move`. Двусмысленности на уровне тегов нет вообще.

Двусмысленность внутри `clc_stringcmd` (signon-команда vs обычная консольная команда)
разрешается **сравнением строк** в `SV_ReadClientMessage` — это уже семантика payload,
четвёртый уровень различения, а не тег.

### 5.3 Класс C. Сервер → клиент, байт `< 128` (`svc_*`)

Группировка по назначению — та самая отсутствующая таксономия.

#### C1. Сессия и фаза

| опкод | имя | формат |
|---|---|---|
| 0 | `svc_bad` | — |
| 1 | `svc_nop` | — |
| 2 | `svc_disconnect` | — |
| 4 | `svc_version` | `[i32]`; в NetQuake практически не используется, версия едет в `serverinfo` |
| 11 | `svc_serverinfo` | `[i32 protocol][u8 maxclients][u8 gametype][str levelname][str* models, ""][str* sounds, ""]` |
| 24 | `svc_setpause` | `[u8]` |
| 25 | `svc_signonnum` | `[u8 stage]` — **единственный явный маркер фазы во всём протоколе** |

#### C2. Пресеты мира (reliable, во время signon)

| опкод | имя | формат (упрощённо) |
|---|---|---|
| 12 | `svc_lightstyle` | `[u8 index][str map]` |
| 20 | `svc_spawnstatic` | модель/кадр/colormap/skin + origin3 + angles3 |
| 21 | — | зарезервировано / не используется |
| 22 | `svc_spawnbaseline` | `[i16 entnum]` + то же, что static |
| 29 | `svc_spawnstaticsound` | `[coord3][u8 sound][u8 vol][u8 atten]` |

#### C3. Персональное состояние — **здесь живёт камера** (unreliable, каждый тик)

| опкод | имя | формат | что даёт камере |
|---|---|---|---|
| 7 | `svc_time` | `[f32]` | база интерполяции и источник `mtime` |
| 5 | `svc_setview` | `[i16 entnum]` | какой entity считать «глазами» (`cl.viewentity`) |
| 15 | `svc_clientdata` | `[u16 SU_bits][поля по маске]` | viewheight, punchangle, velocity, idealpitch, onground/inwater |
| 10 | `svc_setangle` | `[3 × angle]` | жёсткая переустановка `cl.viewangles` |
| 3 | `svc_updatestat` | `[u8 stat][i32 value]` | косвенно: health → мёртвая высота глаз |
| 19 | `svc_damage` | `[u8 armor][u8 blood][coord3 from]` | kick-углы (`v_kicktime/roll/pitch`) |

#### C4. Состояние мира

| «опкод» | имя | формат |
|---|---|---|
| `≥128` | **дельта entity** | класс D ниже — единственный источник `origin` |

#### C5. Эфемерные события (unreliable, «выстрелил и забыл»)

| опкод | имя | формат |
|---|---|---|
| 6 | `svc_sound` | `[u8 mask][u8 vol?][u8 atten?][i16 chan][u8 soundnum][coord3]` |
| 16 | `svc_stopsound` | `[i16 chan]` |
| 18 | `svc_particle` | `[coord3][3 × i8 dir/16][u8 count][u8 color]` |
| 23 | `svc_temp_entity` | `[u8 type][payload зависит от type]` |

#### C6. Мета-информация об игроках

| опкод | имя | формат |
|---|---|---|
| 13 | `svc_updatename` | `[u8 client][str]` |
| 14 | `svc_updatefrags` | `[u8 client][i16]` |
| 17 | `svc_updatecolors` | `[u8 client][u8]` |
| 27 | `svc_killedmonster` | без payload |
| 28 | `svc_foundsecret` | без payload |
| 33 | `svc_sellscreen` | без payload |

#### C7. Текст и удалённое управление консолью

| опкод | имя | формат | эффект |
|---|---|---|---|
| 8 | `svc_print` | `[str]` | печать в консоль |
| 26 | `svc_centerprint` | `[str]` | текст в центре экрана |
| 9 | `svc_stufftext` | `[str]` | **выполняется как команда на клиенте** |

> `svc_stufftext` — это удалённое исполнение команд. Если пишешь свой клиент, decided заранее,
> какие команды ты готов выполнять: сервер历史上 через него шлёт и безобидные вещи, и не очень.

#### C8. Финал уровня

| опкод | имя | формат |
|---|---|---|
| 30 | `svc_intermission` | **без payload в ванилле**; камера берётся из entity игрока, QC сам ставит его в intermission-точку |
| 31 | `svc_finale` | `[str]` |
| 34 | `svc_cutscene` | `[str]` |
| 32 | `svc_cdtrack` | `[u8 track][u8 loop]` |

> Расширения 666/999 (`svc_bf`, `svc_fog`, `svc_spawnbaseline2`, `svc_spawnstatic2`,
> `svc_spawnstaticsound2` и др.) живут в диапазоне 35+. Конкретные номера у портов расходятся —
> сверяйся с `protocol.h` своей ревизии Ironwail, не с чужими статьями.

### 5.4 Класс D. Сервер → клиент, байт `≥ 128`: дельта entity

Это **не опкод**. Первый байт = `U_SIGNAL | флаги`:

```c
U_MOREBITS    1<<0    // есть второй байт флагов
U_ORIGIN1     1<<1
U_ORIGIN2     1<<2
U_ORIGIN3     1<<3
U_ANGLE2      1<<4
U_NOLERP      1<<5    // не интерполировать (телепорт)
U_FRAME       1<<6
U_SIGNAL      1<<7    // маркер «это дельта»

// второй байт (если MOREBITS):
U_ANGLE1      1<<8
U_ANGLE3      1<<9
U_MODEL       1<<10
U_COLORMAP    1<<11
U_SKIN        1<<12
U_EFFECTS     1<<13
U_LONGENTITY  1<<14   // номер entity — i16, иначе u8
```

Порядок чтения (**поля чередуются**, это важно):

```
if MOREBITS: bits |= ReadByte() << 8
num = LONGENTITY ? ReadShort() : ReadByte()
if MODEL:    u8 modelindex
if FRAME:    u8 frame
if COLORMAP: u8 colormap
if SKIN:     u8 skin
if EFFECTS:  u8 effects
if ORIGIN1:  coord origin[0]
if ANGLE1:   angle angles[0]
if ORIGIN2:  coord origin[1]
if ANGLE2:   angle angles[1]
if ORIGIN3:  coord origin[2]
if ANGLE3:   angle angles[2]
```

> **Ловушка №4 — семантика отсутствия различается:**
> * в дельте entity отсутствующий бит = «оставить предыдущее известное значение»;
> * в `svc_clientdata` отсутствующий бит = **ноль** (кроме `viewheight`, там дефолт 22).
>
> Перепутаешь — получишь дёргающуюся камеру или обнулённый punchangle.

В 666 маска расширяется третьим байтом (`U_EXTEND1`) ради `U_ALPHA`, `U_FRAME2`, `U_MODEL2`,
`U_LERPFINISH`. В 999 добавляются 24-битные/float координаты и т.п.

---

## 6. Кодирование чисел

| тип | протокол 15 | протокол 666 | декодирование |
|---|---|---|---|
| angle | u8 | u16 | `raw * 360.0 / 256.0` / `raw * 360.0 / 65536.0` |
| coord | i16 | i16 | `raw / 8.0` (шаг 0.125 юнита, диапазон ±4096) |
| velocity (в clientdata) | i8 | i8 | `raw * 16.0` |
| punchangle (в clientdata) | i8 | i8 | **градусы напрямую**, без масштаба |
| viewheight | i8 | i8 | юниты, дефолт 22 |

Квантование углов:

```
angle8  = u8 (int(deg *   256 / 360) & 0xFF)     // шаг 1.40625°
angle16 = u16(int(deg * 65536 / 360) & 0xFFFF)   // шаг ~0.0055°
```

В 999 ширины выбираются флагами протокола (`PRFL_SHORTANGLE`, `PRFL_FLOATANGLE`,
`PRFL_24BITCOORD`, `PRFL_FLOATCOORD`, …). Практический вывод: **декодер `coord`/`angle` —
это стратегия, выбираемая один раз по версии протокола**, а не `if` в каждом обработчике.

---

## 7. L3: signon vs геймплей — это состояние, а не теги

Одни и те же сообщения используются в обеих фазах. Различает их автомат:

| `cls.signon` | сервер прислал | клиент отвечает (`clc_stringcmd`) |
|---|---|---|
| 0 → 1 | `svc_print`, `svc_serverinfo`, `svc_signonnum 1` | `"prespawn"` |
| 1 → 2 | lightstyles, static entities, static sounds, `svc_signonnum 2` | `"name …"`, `"color …"`, `"spawn <parms>"` |
| 2 → 3 | статистика, baselines, `svc_setview`, `svc_signonnum 3` | `"begin"` |
| 3 → 4 | **первая дельта entity** (не `signonnum`!) | — |

Два места, где чистая «теговая» логика ломается:

1. Переход 3→4 происходит **по факту прихода первой дельты entity**: `CL_ParseUpdate` сам
   проверяет `cls.signon == SIGNONS - 1`. Отдельного сообщения «signon закончен» нет.
2. Серверный гейт: пока `client->spawned == false`, принятый `clc_move` читается, но `cmd`
   обнуляется и `SV_ClientThink` не вызывается. То есть **ввод во время signon не отвергается
   по типу — он игнорируется по состоянию**.

Сводка:

| | клиент → сервер | сервер → клиент |
|---|---|---|
| **signon** | `clc_stringcmd("prespawn"/"spawn"/"begin")`, reliable | `serverinfo`, `signonnum`, baselines, lightstyles, reliable |
| **геймплей** | `clc_move`, unreliable | `time` + `clientdata` + дельты, unreliable |

---

## 8. Буферы: как собирается датаграм

**Сервер, за тик:**

* `client->message` (reliable) — signon-порции, `print`, `stufftext`, lightstyles, персональные
  надёжные события. Флашится отдельным `NET_SendMessage`, фрагментируется на куски с `EOM`.
* `sv.datagram` / `client->datagram` (unreliable) — звуки, temp entities, частицы.
* `SV_SendClientDatagram` собирает **свежий** ненадёжный датаграм:
  `svc_time` → `svc_clientdata` → дельты entity → и, если влезает, дописывает `sv.datagram`.

**Клиент:**

* `CL_SendMove` собирает `clc_move` в маленький буфер (128 байт в ванилле) → unreliable.
* `cls.message` (reliable) уходит отдельным `NET_SendMessage` из `CL_Input`.
  (В QW-подобных схемах его любят пихать в тот же датаграм — проверь свою ревизию.)

Отсюда два следствия:

* **один датаграм = много сообщений** (снапшот — это минимум три: time, clientdata, дельты);
* **одно сообщение может跨越 несколько датаграммов** (reliable-порция больше MTU).

Поэтому парсер сообщений должен получать на вход **уже пересобранный целостный буфер**,
а не сырой UDP-payload.

---

## 9. Разбор на проводе

### 9.1 Клиентский ввод (протокол 666, 19 байт)

Игрок смотрит на yaw = 90°, бежит вперёд со скоростью 400, стреляет; последнее время сервера 12.5.

```
03              clc_move
00 00 48 41     f32 12.5      (mtime)
00 00           angle16 pitch = 0
00 40           angle16 yaw   = 16384 → 90°
00 00           angle16 roll  = 0
90 01           i16 forwardmove = 400
00 00           i16 sidemove    = 0
00 00           i16 upmove      = 0
01              buttons: attack
00              impulse
```

Для протокола 15 то же самое — 16 байт, углы по одному байту (`yaw 90° → 0x40`).

### 9.2 Серверный `svc_clientdata` (17 байт)

`bits = SU_VELOCITY1 | SU_ITEMS | SU_ONGROUND | SU_WEAPON = 0x4620`

```
0F              svc_clientdata
20 46           u16 bits = 0x4620
14              i8 velocity[0] = 20 → 320 u/s
01 00 00 00     i32 items (шлётся ВСЕГДА, даже без бита)
05              u8 weapon modelindex   (SU_WEAPON)
64 00           i16 health = 100
19              u8 currentammo = 25
19 00 00 00     u8 shells/nails/rockets/cells
02              u8 weapon = 2
```

Минимальный размер этого сообщения — 15 байт. Порядок полей критичен:
**punch и velocity чередуются** (`for i in 0..2 { punch_i?; velocity_i? }`), а не идут двумя блоками.

### 9.3 Дельта entity (8 байт)

```
AE              0xAE = 128 | U_ORIGIN1|U_ORIGIN2|U_ORIGIN3|U_NOLERP
01              u8 entnum = 1   (U_LONGENTITY не стоит)
00 04           coord x = 1024  → 128.0
00 FE           coord y = -512  → -64.0
00 01           coord z = 256   → 32.0
```

`U_NOLERP` означает «телепорт, не интерполировать» — клиент выставит `forcelink`.

### 9.4 Клиентский signon (reliable)

```
[hdr: DATA|EOM|len][seq]
04              clc_stringcmd
"prespawn\0"
```

Байт `0x04` здесь — `clc_stringcmd`. В серверном потоке тот же байт означал бы `svc_version`.
Направление из данных не выводится.

---

## 10. Проектирование парсера

### 10.1 Главное правило: **пропустить неизвестное сообщение невозможно**

У сообщений нет длины. Если ты встретил незнакомый опкод, ты **не можешь** перепрыгнуть его и
продолжить — ты не знаешь, где он заканчивается. Весь остаток датаграма становится
нераспарсиваемым. Практический вывод:

> Даже сообщения, которые тебе не нужны (звуки, частицы, temp entities), обязаны быть
> **корректно распарсены**, чтобы просто пройти мимо них. Полная таблица форматов нужна
> в любом случае, даже для клиента, которому интересна только камера.

### 10.2 Диспетчеризация

Таблица на 256 записей буквально реализует разделение пространства байта:

```cpp
using Handler = auto (ServerParser::*)(Reader&, std::uint8_t tag)
    -> std::expected<void, ParseError>;

std::array<Handler, 256> _handlers{};
// записи 0..127   → конкретные svc_*
// записи 128..255 → &_parseEntityDelta (все 128 записей указывают на неё)
```

Либо явный тест старшего бита до `switch` — эквивалентно и читаемее:

```cpp
enum class ParseError : std::uint8_t {
    truncated, unknownOpcode, badProtocol, badState, overflow
};

auto ServerParser::_parseStream(std::span<const std::byte> payload)
    -> std::expected<void, ParseError>
{
    Reader r{payload};
    while (r.remaining() > 0) {
        const auto tag{r.byte()};
        if (tag & 0x80U) {                       // U_SIGNAL: это дельта, не опкод
            TRY(_parseEntityDelta(r, tag & 0x7FU));
            continue;
        }
        switch (static_cast<ServerOp>(tag)) {
            case ServerOp::time:       TRY(_parseTime(r));       break;
            case ServerOp::clientData: TRY(_parseClientData(r)); break;
            // ...
            default: return std::unexpected{ParseError::unknownOpcode};
        }
    }
    return {};
}
```

### 10.3 Остальные правила

1. **Два enum, не один.** `ClientOp` и `ServerOp` — значения пересекаются, общий enum даст баги.
2. **Тест старшего бита — до `switch`**, иначе всё `≥128` уедет в `default`.
3. **Длина буфера и есть фрейминг.** Sentinel `-1` из `MSG_ReadByte` тебе не нужен (у тебя `span`
   с известным размером), но проверка границ обязательна на **каждом** поле.
4. **Стратегия ширин полей** выбирается в конструкторе по версии протокола. Версия приходит
   в `svc_serverinfo`, то есть **до её получения парсить мир нельзя** — это естественная точка
   инициализации парсера.
5. **Автомат фазы — отдельная сущность.** Не размазывай `if (signon == …)` по обработчикам.
   Входы в него: явный `svc_signonnum` и неявный «первая дельта entity».
6. **Ошибка парсинга = потеря синхронизации.** Для unreliable можно выбросить датаграм,
   для reliable — состояние потока уже не восстановить, соединение надо рвать.
7. Пересборку reliable и отбрасывание устаревших unreliable делай **до** парсера сообщений.

---

## 11. Минимальный набор для своего клиента

Если тебе нужна только камера, всё равно придётся обработать (или корректно пропустить):

* **C→S обязательно:** `clc_stringcmd` (signon + команды), `clc_move` (ввод).
* **S→C обязательно для прогресса signon:** `serverinfo`, `signonnum`, `print`, `stufftext`,
  `lightstyle`, `spawnstatic`, `spawnstaticsound`, `spawnbaseline`, `setview`.
* **S→C обязательно для камеры:** `time`, `clientdata`, `setangle`, дельта своей entity.
* **S→C обязательно для корректного пропуска:** `sound`, `stopsound`, `particle`, `temp_entity`,
  `updatestat`, `updatename`, `updatefrags`, `updatecolors`, `damage`, `centerprint`,
  `intermission`, `finale`, `cutscene`, `cdtrack`, `setpause`, `killedmonster`, `foundsecret`,
  `sellscreen`, `nop`.

---

## 12. Чеклист ловушек

- [ ] заголовок датаграма big-endian, payload little-endian
- [ ] байт `0x03` значит разное в разных направлениях
- [ ] тест `& 0x80` **до** `switch` по `svc_*`
- [ ] один датаграм = много сообщений; одно reliable-сообщение может занимать несколько датаграммов
- [ ] `ACK`/`NAK` не содержат игровых сообщений
- [ ] отсутствие поля: дельта → «прошлое значение», clientdata → «ноль» (viewheight → 22)
- [ ] чередование полей: punch/velocity в clientdata, origin/angle в дельте
- [ ] неизвестный опкод = фатальная потеря синхронизации, resync невозможен
- [ ] версия протокола известна только после `svc_serverinfo`
- [ ] `svc_stufftext` исполняет команды — фильтр нужен
- [ ] три разных «version»: net protocol 3, game protocol 15/666/999, `svc_version`

---

## 13. Где смотреть в исходниках Ironwail

| файл | что там |
|---|---|
| `net_dgrm.c` | заголовок датаграма, `NETFLAG_*`, пересборка reliable, `CCREQ/CCREP` |
| `protocol.h` | все опкоды, `U_*`, `SU_*`, ширины полей, версии протоколов |
| `cl_parse.c` | `CL_ParseServerMessage` (диспетчер S→C), `CL_ParseClientdata`, `CL_ParseUpdate` |
| `sv_user.c` | `SV_ReadClientMessage` (диспетчер C→S), `SV_ReadClientMove` |
| `sv_main.c` | `SV_SendServerinfo`, `SV_WriteClientdataToMessage`, `SV_SendClientDatagram` |
| `cl_input.c` | `CL_Input`, `CL_SendMove` — сборка `clc_move` и флаш reliable |
| `cl_demo.c` | формат демо: `[i32 len][3 × f32 angles][len байт S→C-потока]` |

Формат демо — хорошая проверка модели: весь серверный поток самодостаточен и воспроизводим
без клиента. Именно потому, что сообщения самоделимитирующиеся, а пространство имён
направление-специфичное.
