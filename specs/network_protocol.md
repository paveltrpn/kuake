# Quake 1 Network Protocol (v1.01)

The Quake network protocol governs how clients and servers communicate over UDP (or IPX). It is split into **Control messages** (for connection and server browsing) and **Game messages** (for gameplay, entity updates, and console commands). This spec is based on the 1996 *Unofficial Quake Network Protocol Specs 1.01*, corrected against the actual id Software v1.01 engine sources.

Key points:

- **Strictly Little-Endian**: The original 1996 spec mistakenly called it "Big Endian (Intel order)". Intel is Little-Endian, and Quake's protocol is definitively Little-Endian.
- **Two port phases**: Clients connect to the server's **public port** (default 26000), then the server assigns a **personal port** (typically 1025–1200) for all subsequent game traffic.
- **Reliable vs. Unreliable**: Initialization uses reliable, acknowledged messages. Gameplay uses fast, unacknowledged update messages (0x10).
- **Signon sequence**: A strict 3-state handshake (`prespawn` → `spawn ` → `begin`) is required before the 3D game starts.
- Server-to-client game messages share the exact same format as `.DEM` demo files.

## 1. Generalities & Conventions

When parsing message payloads, the following conventions (borrowed from Uwe Girlich's DEM specs) are used:

| Macro | Meaning |
|---|---|
| `ReadString()` | Read bytes until a NULL (`\0`) terminator is found. |
| `ReadAngle()` | Read 1 byte, multiply by `360.0 / 256.0` to get degrees. |
| `ReadChar()` | Read a signed 8-bit integer (1 byte). |
| `ReadShort()` | Read a signed 16-bit integer (2 bytes), **Little-Endian**. |
| `ReadLong()` | Read a signed 32-bit integer (4 bytes), **Little-Endian**. |
| `ReadFloat()` | Read an IEEE 754 32-bit float (4 bytes), **Little-Endian**. |

> **Correction Note:** The original 1996 document states "Big Endian order (Intel order)" for shorts, longs, and floats. This is a known typo in the historical document. Intel architecture is Little-Endian, and the Quake engine strictly uses Little-Endian byte ordering for all network and file I/O.

## 2. Packet Headers

Every UDP/IPX packet begins with a header. The **Type** field determines whether it is a Control or Game message.

### Control Message Header
Used for connection setup and server browsing. Identified by `(Type & 0x8000) != 0` (bit 15 is set).

```c
typedef struct {
    short Type;               // Little-Endian. Bit 15 is always 1.
    short Length;             // Little-Endian. Total packet length, header included.
    char  message[Length-4];  // Payload: single-byte code + data.
} MSGHEADER_CTRL;
```

### Game Message Header
Used for gameplay. Identified by `(Type & 0x8000) == 0` (bit 15 is clear).

```c
typedef struct {
    short Type;               // Little-Endian. Bit 15 is always 0.
    short Length;             // Little-Endian. Total packet length, header included.
    long  Order;              // Little-Endian. Sequence number for acknowledgments.
    char  message[Length-8];  // Payload: stream of byte codes + data.
} MSGHEADER_GAME;
```

## 3. Control Messages

Control messages contain a single code followed by code-dependent data.

| Code | Message | Data Payload |
|---|---|---|
| `0x01` | Connection Request | `GameName` = `ReadString()` ("QUAKE")<br>`ProtocolVersion` = `ReadChar()` (3) |
| `0x02` | Request Server Info | `GameName` = `ReadString()` ("QUAKE")<br>`ProtocolVersion` = `ReadChar()` (3) |
| `0x03` | Request Player Info | `Player` = `ReadChar()` (0–15) |
| `0x04` | Request Rule Info | `Rule` = `ReadString()` (Start with `""`, repeat with returned name until empty) |
| `0x81` | Accept Connection | `Port` = `ReadLong()` (Client's personal UDP/IPX port) |
| `0x82` | Reject Connection | `Reason` = `ReadString()` |
| `0x83` | Give Server Info | `Address` = `ReadString()`<br>`Hostname` = `ReadString()`<br>`Mapname` = `ReadString()`<br>`Players` = `ReadChar()`<br>`Maximum` = `ReadChar()`<br>`ProtocolVersion` = `ReadChar()` (3) |
| `0x84` | Give Player Info | `Player` = `ReadChar()` (0–15)<br>`Name` = `ReadString()`<br>`Colors` = `ReadChar()` (shirt/pants)<br>`_pad` = `ReadChar()` × 3 (always 0)<br>`frags` = `ReadLong()`<br>`time` = `ReadLong()` (seconds)<br>`Address` = `ReadString()` |
| `0x85` | Give Rule Info | `Rule` = `ReadString()` (Empty = no more rules)<br>`Value` = `ReadString()` |

## 4. Game Message Types

Game messages are fragmented and tracked using the `Order` field.

| Type | Meaning | Explanation |
|---|---|---|
| `0x01` | Part of Reliable Message | Must be acknowledged (`0x02`). Large messages are split into multiple `0x01` parts. |
| `0x02` | Acknowledge | Confirms receipt of a `0x01` or `0x09` message. |
| `0x09` | End of Reliable Message | Must be acknowledged. Marks the final part of a fragmented reliable message. If a message fits in one packet, it is sent solely as `0x09`. |
| `0x10` | Update Message | **Unacknowledged.** Used exclusively during gameplay for entity movements, player input, and time updates. Short (20–200 bytes). |

> **Critical:** If a client fails to acknowledge `0x01` or `0x09` messages with `0x02`, the server will retransmit them indefinitely, halting all further progress.

## 5. Client-to-Server Messages

The `message` payload of a client game packet is an unstructured stream of byte codes. Read one byte (the code), then read its specific data, then repeat until the packet ends. Stop at the first unrecognized code.

| Code | Message | Data Payload |
|---|---|---|
| `0x00` | No Operation / Error | *None* |
| `0x01` | Keep Alive | *None* (Sent when idle to prevent timeout) |
| `0x02` | Disconnect | *None* (Last message sent by a client) |
| `0x03` | Client Movement | See detailed breakdown below |
| `0x04` | Console Order | `Command` = `ReadString()` (e.g., `"say hello\n"`) |

### 5.1 Client Movement (`0x03`)
Sent whenever the player attempts to move or act.

```c
ActionTime = ReadFloat();   // Time in the near past when command was issued
TiltAngle  = ReadAngle();   // Pitch (up/down)
YawAngle   = ReadAngle();   // Yaw (left/right)
FlipAngle  = ReadAngle();   // Roll (always 0 in Quake)
SpeedFront = ReadShort();   // Desired forward speed (units/sec)
SpeedRight = ReadShort();   // Desired strafe speed (units/sec)
SpeedUp    = ReadShort();   // Desired vertical speed (units/sec)
Flag       = ReadChar();    // Bit 0: fire, Bit 1: jump
Impulse    = ReadChar();    // Impulse command (e.g., weapon change)
```
- Speeds are desired velocities, not accelerations. Friction is simulated server-side.
- Repeated movement messages with the same `ActionTime` are coalesced by the server into a single update.

## 6. Server-to-Client Messages

Server game messages are **identical** to the blocks stored in `.DEM` demo files. Refer to DEM specifications for the full entity update bitmask logic. Key codes include:

| Code | Message | Data Payload |
|---|---|---|
| `0x19` | Set Signon State | `state` = `ReadChar()` (1 = PRESPAWN, 2 = INIT LIGHT EFFECTS, 3 = START 3D RENDERING) |
| `0x80`–`0xFF` | Entity Update | Complex bitmask-driven payload updating position, angles, frame, and model of a specific entity. |

## 7. Network Session Flow

### 7.1 Connection & Port Assignment
1. Client sends `0x01` (Connection Request) to server's **public port** (default 26000).
2. Server replies with `0x81` (Accept), containing a **personal port** number.
3. Client switches all subsequent traffic to this personal port. The public port is now only for new, unconnected clients.

### 7.2 Signon Sequence (The Handshake)
The server drives the client through three signon states. The client must respond with exact console commands.

1. **State 1 (PRESPAWN)**
   - Server sends banner, map info, precached models/sounds, and `0x19` with `state = 1`.
   - Client sends `0x04` (Console Order): `"prespawn"` *(no trailing newline)*.
   - Server sends static entity and static sound spawn commands.

2. **State 2 (INIT LIGHT EFFECTS)**
   - Server sends `0x19` with `state = 2`.
   - Client sends three `0x04` Console Orders:
     - `"name PLAYER\n"` *(with newline)*
     - `"color 0 0\n"` *(with newline, shirt/pants)*
     - `"spawn "` *(must include a trailing space!)*

3. **State 3 (START 3D RENDERING)**
   - Server sends player names/frags/colors, 64 light styles, monster/secret counts, `SET ANGLE`, `CLIENT DATA`, and `0x19` with `state = 3`.
   - Client sends `0x04` Console Order: `"begin"` *(no trailing newline)*.

### 7.3 Gameplay Loop
- **Every ~50ms**: Server sends an `0x10` (Update) message containing game time, client data, and entity updates for visible entities.
- **On player input**: Client sends an `0x10` message containing an `0x03` (Movement) code.

### 7.4 Disconnection
- Client cleanly sends an `0x02` (Disconnect) code.
- If a client hangs, the server will drop it after a few minutes, but sending `0x02` is the polite and safe method.

## 8. Gotchas

1. **The Endianness Typo**: Ignore the 1996 spec's claim of "Big Endian (Intel order)". Quake is strictly **Little-Endian**.
2. **Trailing Space in `spawn `**: The `"spawn "` console command *must* have a trailing space. `"spawn"` without the space will be rejected or misparsed by the v1.01 server.
3. **Newlines matter**: `"prespawn"` and `"begin"` have **no** newline. `"name"` and `"color"` **require** a `\n` terminator.
4. **Reliable Message Deadlock**: If your fake client/bot fails to send `0x02` acknowledgments for `0x01` and `0x09` packets, the server will infinitely retransmit the same packet, freezing the connection.
5. **Port Switching**: After the `0x81` Accept message, the client *must* send all future packets to the assigned personal port. Sending to the public port will be ignored.
6. **No Radar**: The server only sends entity updates for entities in the client's Potentially Visible Set (PVS). You cannot parse the network stream to build a full-map radar; you must load the `.BSP` file locally to know the geometry.
7. **Flip Angle is Dead**: The `FlipAngle` (roll) in the movement packet is always 0. Quake is not *Descent*; player roll is not supported.

## Sources

- A. Oliver, *Unofficial Quake Network Protocol Specs 1.01* (the primary source of this document, including the control message codes).
- Uwe Girlich, *Quake DEM File Specifications* (server-to-client game messages are identical to DEM blocks).
- id Software, *Quake v1.01 Source Code* ([net.h][neth], [net_dgrm.c][netdgrm], [cl_main.c][clmain], [sv_main.c][svmain]) — used to verify Little-Endian ordering, signon states, and the exact string formatting of the handshake.

[neth]: https://github.com/id-Software/Quake/blob/master/WinQuake/net.h
[netdgrm]: https://github.com/id-Software/Quake/blob/master/WinQuake/net_dgrm.c
[clmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/cl_main.c
[svmain]: https://github.com/id-Software/Quake/blob/master/WinQuake/sv_main.c
