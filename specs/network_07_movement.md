# Quake movement: input → usercmd → server physics → snapshot

> Revision note. Drafted against an early transport sketch (`runNetSession`
> coroutine in the client, a `transport : msgcodec` partition,
> `tire::log::SPSCRingBuffer`). The transport layer has since been implemented
> differently; this revision pins the movement pipeline onto the real modules:
> `transport::NetSession` over `transport::TcpBridge` over `io::Scheduler`,
> `sproto` game messages from the `protocol` module, and `common::msgcodec` /
> `common::SendBuffer` / `common::SPSCRingBuffer`. Sections 0-1 describe the
> code as it exists today; the Set 1-3 code blocks are the remaining design
> work, mapped onto the real integration points in the wiring checklist.

---

## 🏗️ 0. Transport reality (what exists today)

### 0.1 Layering

```
kc/client KuakeClient                          ks/server KuakeServer
  game loop, main thread                        16 ms tick loop, main thread
      │ connect / status / trySend / tryPop / close      │ listen / drain
      ▼                                       ▼
transport::NetSession (:netsession)
  _outgoing SPSC ring (game → uv), _incoming SPSC ring (uv → game), 8192 slots each,
  atomic status / sessionError; pump + writer coroutines on the Scheduler uv thread
      ▼
transport::TcpBridge (:tcpbridge)
  TcpFrameCodec framing, coroutine API, _sessionMutex around codec/connection/queue
      ▼
io::Scheduler / TcpConnection / TcpListener        (single libuv thread)
```

Every frame on the wire is `[4-byte big-endian length][payload]`, payload cap
1 MiB by default; a message payload starts with one `sproto::GameMsgType` byte.

### 0.2 NetSession contract (as implemented)

| Call | Semantics |
|---|---|
| `connect(host, port)` / `listen(host, port)` | Fire-and-forget, single shot; status → `CONNECTING`. |
| `status()` | `IDLE → CONNECTING → CONNECTED → (FAILED \| CLOSED)`. `CONNECTED` means transport only; the app-level signon belongs to the game plane. |
| `trySend(span)` | 0 queued; `UV_EMSGSIZE` over 1 MiB; `UV_ECANCELED` closing/closed; session error when `FAILED`; `UV_ENOTCONN` otherwise. A full `_outgoing` ring silently evicts the oldest payload (accepted by design). |
| `tryPop()` | Drains `_incoming` first, then reports: 0 + payload; `UV_EAGAIN` alive and empty (also while `CONNECTING`); `UV_ECANCELED` closed; `UV_ENOTCONN` never connected; otherwise the terminal session error. |
| `close()` | Rejects new work, closes the bridge; status transitions happen in the coroutines. |

Server pump accepts clients one after another: on client departure
(`UV_EOF` or read error) it flips the status back to `CONNECTING`, drains
`_outgoing` of the departed client (a `trySend` in the window is rejected with
`UV_ENOTCONN`), resets codec/queues in `TcpBridge::accept()` and serves the
next client. The incoming ring is not drained across clients (a stale
keepalive is harmless). Client pump connects with retry
(`TcpBridgeRetryOptions`: 16 attempts, 100 ms) and reads forever.

Lifecycle: `~NetSession` joins the uv-thread coroutines by spinning on done
flags; a `NetSession` must be destroyed before `Scheduler::shutdown()`. Both
`KuakeClient` and `KuakeServer` die before `finalize()` in their `main`s.

### 0.3 Threading model

- `io::Scheduler` runs `uv_run` on its own thread, started by
  `Scheduler::init()` in both `kc/main.cpp` and `ks/main.cpp`.
- Coroutine prologues run on the calling thread until the first suspension;
  everything after resumes on the uv thread. All `NetSession` coroutines
  (client/server pump, writer) live entirely on the uv thread.
- The game plane is the main thread in both processes. It touches only the
  five synchronous methods; the only cross-thread queues are the two SPSC
  rings inside `NetSession`.
- GLFW callbacks (`eventWithKeycode`) fire on the main thread inside
  `pollEvents()`; there is no net-side input consumer.

---

## 🏗️ 1. Current message plane (signon / keepalive)

Endpoints: `127.0.0.1:45454`, duplicated in `kc/client/sessiondef.cpp` and
`ks/server/server.cpp`. Message builders use the reused per-side
`common::SendBuffer` (1024 bytes, `flush()`/`data()`), parsers use
`common::msgcodec` (`std::expected` + `ParseError`).

| Message | Layout |
|---|---|
| Spawn-me request c→s | `[SIGNON=4][SPAWN_ME=1]` |
| Spawn accepted s→c | `[SIGNON][SPAWN_ACCEPTED=3]` |
| Kick s→c | `[SIGNON][KICK_ME=2]` |
| Keepalive c→s | `[SNAPSHOT=2][mark 07 07 06 06][float client now]`, paced 250 ms |
| Keepalive s→c | `[SNAPSHOT][mark][float server now]` (echo age ≈ full round trip) |

Keepalives no longer have a dedicated `GameMsgType`: a `SNAPSHOT` body that
starts with the little-endian `0x06060707` mark (`07 07 06 06` on the wire) is
a keepalive, otherwise it is a game snapshot.

Signon codes and the `sproto::SignonEnum {ALONE, SENT, SPAWNED}` gating state
live in `modules/protocol/simple.cpp` and are shared by both sides; there is no
version negotiation.

Client per-frame order (`KuakeClient::loop`): `pollEvents` → `sendKeyEvents`
→ `EngControl::execute` → `Time::hostAdvanceTime(frameDt)` → `readFromServer`
→ `sendSpawnMe` → `sendKeepAlive` → `updateScreen`. Signon state is the
game-plane `SignonEnum {ALONE, SENT, SPAWNED}` in `ClientState::_signonState`,
where SENT replaced the old send-once guard: the request is queued only while
ALONE and a failed queue attempt stays ALONE and retries on the next frame;
game traffic stays ignored until the signon reaches `SPAWNED`.

Server (`KuakeServer::run`): `listen` once, then an infinite 16 ms tick
(`Time::sysSleep`) that drains `tryPop` and dispatches: `SIGNON` handled
regardless of state (a status poll can miss a fast disconnect/re-accept swap
between ticks); other traffic only after the signon; a short payload or an
unknown signon code is logged and dropped, no reject reply and no session
teardown either way.

Warts to keep in mind while wiring movement:

- `readFromServer` checks `status() == CONNECTED` **before** each `tryPop`,
  so frames queued before a terminal error are skipped. `tryPop`'s contract
  drains first (the server loop already does). Align the client to drain-first
  when MOVE traffic lands.
- `UV_EAGAIN` as the "alive and empty" signal is marked `NOTE ... change it`
  in both the client and server drain loops.
- `_outgoing` is drop-oldest on full: fine for keepalives, lossy for reliable
  game data. See `kuake_vs_ironwail_net.md` (the `tryPush` section) before
  MOVE/SNAPSHOT traffic relies on delivery.
- The server serves one client at a time; a new client replaces the previous
  one (codec reset, queue clear).

---

## 🏗️ 2. Target movement pipeline (keystroke → rendered frame)

Ironwail mapping (`CL_BaseMove` → `SV_ClientThink` → `SV_AirMove`) on top of
the real transport:

1. **Client: input accumulation** (main thread, GLFW callbacks).
   `MoveInputState::onKey()` / `onMouseMotion()` push raw `InputEventSct`
   records into a fixed-capacity `common::SPSCRingBuffer` (drop-oldest, never
   blocks). Same-thread event queue à la Quake's `com_eventQueue`: producer
   and consumer are both the main thread; the uv thread never sees raw input.
2. **Client: command building** (main thread, game loop, inside
   `sendKeyEvents()` — the `CL_BaseMove` + `CL_SendCmd` slot).
   `collect()` drains one batch per frame → in-order replay into latched key
   flags + per-event clamped view angles → `UserCmdBuilder::build()` →
   deterministic `UserCmdSct`.
3. **Client: encode & send** (main thread). `msgcodec` little-endian payload
   → `[MOVE][sequence][clientTime][angles][moves]` → `_session.trySend()`;
   the uv-side writer coroutine flushes the `_outgoing` ring to TCP.
4. **Server: receive** (uv reader pump decodes frames into `_incoming`; the
   16 ms server tick drains `tryPop`) → `decodeUserCmd()`.
5. **Server: physics** (server tick). `playerApplyUserCmd()` runs the Quake
   order: wish velocity → friction (stub) → accelerate → collide & slide
   (stub) → integrate (X-Y plane lock). Server updates the authoritative
   `PlayerStateSct`, angles copied from the cmd.
6. **Server: snapshot** (server tick). `[SNAPSHOT][sequence echo][serverTime]
   [origin][velocity][angles]` → `trySend()`.
7. **Client: receive snapshot** (main-thread drain in `readFromServer` →
   `updateState`) → latest-wins `std::optional<SnapshotSct>`.
8. **Client: render application** (main thread, `updateScreen()`). Applies
   `origin` + `viewAngles` to the camera. No locks: `updateState` and
   `updateScreen` share the main thread, unlike the earlier cross-thread
   draft.

---

## 📦 Set 1: Client input & command building (design)

### `kuake/kc/client/inputstate.cpp`
*Lock-free input event queue. GLFW callbacks push raw events, the game loop
drains and replays them per frame.*

```cpp
module;

#include <array>
#include <cstdint>

export module client : inputstate;

import common;

import : keys;

namespace tire {

export enum class InputEventType : uint8_t { KEY, MOUSE_MOTION };

export struct InputEventSct {
    InputEventType _type{ InputEventType::KEY };
    KeyCode _key{ KeyCode{ 0 } };
    bool _down{ false };
    float _dx{ 0.0f };
    float _dy{ 0.0f };
};

export struct MoveIntentSct {
    bool _forward{ false };
    bool _back{ false };
    bool _moveLeft{ false };
    bool _moveRight{ false };
    bool _speedKey{ false };
    std::array<float, 3> _viewAngles{};
};

export struct MoveInputState final {
    MoveInputState() = default;
    MoveInputState( const MoveInputState& ) = delete;
    auto operator=( const MoveInputState& ) -> MoveInputState& = delete;
    ~MoveInputState() = default;

    // ============ Producer side (GLFW callbacks, main thread) ============

    // Raw event push only: no sensitivity math, no clamping, no locking.
    auto onKey( KeyCode key, bool down ) -> void {
        _events.push( InputEventSct{ ._type = InputEventType::KEY, ._key = key, ._down = down } );
    }

    auto onMouseMotion( float dx, float dy ) -> void {
        _events.push( InputEventSct{ ._type = InputEventType::MOUSE_MOTION, ._dx = dx, ._dy = dy } );
    }

    // ============ Consumer side (game loop, main thread) ============

    auto collect() -> MoveIntentSct {
        const auto events = _events.tryPopBatch( _eventCapacity );

        for ( const auto& event : events ) {
            if ( event._type == InputEventType::KEY ) {
                if ( event._key == KeyCode{ 'w' } ) { _forward = event._down; }
                if ( event._key == KeyCode{ 's' } ) { _back = event._down; }
                if ( event._key == KeyCode{ 'a' } ) { _moveLeft = event._down; }
                if ( event._key == KeyCode{ 'd' } ) { _moveRight = event._down; }
                if ( event._key == KeyCode::SHIFT ) { _speedKey = event._down; }
                // Untracked keys (console/UI concerns) are silently ignored.
            } else {
                _yaw -= event._dx * _mouseSensitivity;
                _pitch -= event._dy * _mouseSensitivity;

                // Clamp per event: batch-level clamping would differ when
                // intermediate sums overshoot and return.
                if ( _pitch > _maxPitch ) { _pitch = _maxPitch; }
                if ( _pitch < _minPitch ) { _pitch = _minPitch; }
            }
        }

        const auto intent = MoveIntentSct{
            ._forward = _forward,
            ._back = _back,
            ._moveLeft = _moveLeft,
            ._moveRight = _moveRight,
            ._speedKey = _speedKey,
            ._viewAngles = { _pitch, _yaw, 0.0f }
        };
        return intent;
    }

private:
    static constexpr size_t _eventCapacity{ 256 };
    static constexpr float _mouseSensitivity{ 0.022f };
    static constexpr float _maxPitch{ 80.0f };
    static constexpr float _minPitch{ -80.0f };

    common::SPSCRingBuffer<InputEventSct> _events{ _eventCapacity };

    // Consumer-only latched state: touched by exactly one thread.
    bool _forward{ false };
    bool _back{ false };
    bool _moveLeft{ false };
    bool _moveRight{ false };
    bool _speedKey{ false };
    float _pitch{ 0.0f };
    float _yaw{ 0.0f };
};

}  // namespace tire
```

#### Concurrency notes (corrected)

- **SPSC contract, today**: producer = GLFW callbacks (`onKey()` /
  `onMouseMotion()` from `eventWithKeycode` inside `pollEvents()`); consumer
  = the game loop calling `collect()` in `sendKeyEvents()`. Both run on the
  **main thread** — the ring is Quake's `com_eventQueue` pattern (batch and
  decouple callback-time input from loop-time processing), not a cross-thread
  handoff. The earlier "consumer is the libuv net-session thread" claim is
  gone: no game coroutine exists, the uv thread only runs `NetSession`'s
  pump/writer behind `trySend`/`tryPop`.
- **Drop-oldest on overflow**: capacity 256 events; overflow only when the
  game loop stalls across many input events. Dropping the *oldest* keeps the
  final latched state closest to truth (mirror image of Quake3's
  `com_eventQueue`, which drops the newest with a warning).
- **Producer never blocks**: `push()` is lock-free and drop-oldest.
- **One small allocation per collect**: `tryPopBatch()` returns a
  `std::vector`; one allocation per frame is accepted. The queue is
  `common::SPSCRingBuffer` (`modules/common/queue.cpp`), not `log`.
- **Wiring gap**: the `Input` interface already declares `mouseMotion(dx, dy)`
  but no GLFW cursor-position callback feeds it yet (cursor grab code is
  commented out in `loop.cpp`). Movement wiring must add the callback.

### `kuake/kc/client/usercmd.cpp`
*Mirrors `CL_BaseMove`. Converts boolean intent into scaled, clamped movement
values.*

```cpp
module;

#include <array>
#include <cstdint>
#include <algorithm>

export module client : usercmd;

import protocol;

import : inputstate;

namespace tire {

export constexpr float _forwardSpeed{ 400.0f };
export constexpr float _backSpeed{ 400.0f };
export constexpr float _sideSpeed{ 350.0f };
export constexpr float _speedKeyFactor{ 0.5f };
export constexpr float _maxSpeed{ 320.0f };

export struct UserCmdBuilder final {
    UserCmdBuilder() = default;
    UserCmdBuilder( const UserCmdBuilder& ) = delete;
    auto operator=( const UserCmdBuilder& ) -> UserCmdBuilder& = delete;
    ~UserCmdBuilder() = default;

    auto build( const MoveIntentSct& intent, uint32_t sequence ) const -> UserCmdSct {
        auto cmd = UserCmdSct{};
        cmd._viewAngles = intent._viewAngles;
        cmd._sequence = sequence;

        if ( intent._forward ) { cmd._forwardMove += _forwardSpeed; }
        if ( intent._back ) { cmd._forwardMove -= _backSpeed; }
        if ( intent._moveRight ) { cmd._sideMove += _sideSpeed; }
        if ( intent._moveLeft ) { cmd._sideMove -= _sideSpeed; }

        if ( intent._speedKey ) {
            cmd._forwardMove *= _speedKeyFactor;
            cmd._sideMove *= _speedKeyFactor;
        }

        // Courtesy clamp (server is authoritative and will clamp again).
        cmd._forwardMove = std::clamp( cmd._forwardMove, -_maxSpeed, _maxSpeed );
        cmd._sideMove = std::clamp( cmd._sideMove, -_maxSpeed, _maxSpeed );

        return cmd;
    }
};

}  // namespace tire
```

---

## 📦 Set 2: Wire encoding with the existing modules (design)

No new transport partition. `sproto::GameMsgType` already reserves `MOVE`
and `SNAPSHOT`; codec helpers belong to the `protocol` module (both `kc` and
`ks` link it), built on `common::msgcodec` writers/readers.

### 2.1 Protocol struct extension — `modules/protocol/protocol.cpp`

`UserCmdSct` gains the prediction-ready fields; a snapshot struct is added
next to it:

```cpp
/* User movement command payload of the clc_move message */
export struct UserCmdSct {
    std::array<float, 3> _viewAngles{};

    // Intended velocities.
    float _forwardMove{};
    float _sideMove{};
    float _upMove{};

    // Monotonic per-session command index, echoed by the snapshot.
    uint32_t _sequence{};

    // Client time reading when the command was built, echoed for ping
    // measurement (cl.mtime[0] / SV_ReadClientMove parity).
    float _clientTime{};
};

/* Authoritative player state snapshot payload, server to client */
export struct SnapshotSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    std::array<float, 3> _viewAngles{};

    uint32_t _sequence{};  // Last applied usercmd sequence.
    float _serverTime{};
};
```

### 2.2 `modules/protocol/gamemsg.cpp` (new partition, exported by `interface.cpp`)

Note for the future implementation: `protocol` currently has no module
dependencies in CMakeLists, so this partition's `import common;` requires
adding `common` to `kuake_module(protocol ...)` DEPS (one CMakeLists line +
`cmake ..`).

```cpp
module;

#include <bit>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

export module protocol : gamemsg;

import common;

import : protocol;
import : simple;

namespace tire {

// Build MOVE: [MOVE][uint32 sequence][float clientTime][pitch][yaw][roll]
//             [forwardMove][sideMove][upMove]  — 33 bytes total.
export auto encodeUserCmd( const UserCmdSct& cmd, float clientTime ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 33 );

    msgcodec::writeByte( payload, static_cast<uint8_t>( sproto::GameMsgType::MOVE ) );
    msgcodec::writeUint32( payload, cmd._sequence );
    msgcodec::writeFloat( payload, clientTime );
    msgcodec::writeFloat( payload, cmd._viewAngles[0] );
    msgcodec::writeFloat( payload, cmd._viewAngles[1] );
    msgcodec::writeFloat( payload, cmd._viewAngles[2] );
    msgcodec::writeFloat( payload, cmd._forwardMove );
    msgcodec::writeFloat( payload, cmd._sideMove );
    msgcodec::writeFloat( payload, cmd._upMove );

    return payload;
}

export auto decodeUserCmd( std::span<const std::byte> payload )
    -> std::expected<UserCmdSct, ParseError> {
    if ( payload.size() < 33 ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = std::to_integer<uint8_t>( payload.front() );

    if ( type != static_cast<uint8_t>( sproto::GameMsgType::MOVE ) ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    auto cmd = UserCmdSct{};

    const auto sequence = msgcodec::readUint32( payload, 1 );
    if ( !sequence ) { return std::unexpected( sequence.error() ); }
    cmd._sequence = *sequence;

    const auto clientTime = msgcodec::readFloat( payload, 5 );
    if ( !clientTime ) { return std::unexpected( clientTime.error() ); }
    cmd._clientTime = *clientTime;

    const auto pitch = msgcodec::readFloat( payload, 9 );
    const auto yaw = msgcodec::readFloat( payload, 13 );
    const auto roll = msgcodec::readFloat( payload, 17 );
    const auto forward = msgcodec::readFloat( payload, 21 );
    const auto side = msgcodec::readFloat( payload, 25 );
    const auto up = msgcodec::readFloat( payload, 29 );

    if ( !pitch || !yaw || !roll || !forward || !side || !up ) {
        return std::unexpected( ParseError::MalformedPayload );
    }

    cmd._viewAngles = { *pitch, *yaw, *roll };
    cmd._forwardMove = *forward;
    cmd._sideMove = *side;
    cmd._upMove = *up;

    return cmd;
}

// Build SNAPSHOT: [SNAPSHOT][uint32 sequence][float serverTime]
//                 [origin x3][velocity x3][angles x3]  — 45 bytes total.
export auto encodeSnapshot( const SnapshotSct& snapshot ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 45 );

    msgcodec::writeByte( payload, static_cast<uint8_t>( sproto::GameMsgType::SNAPSHOT ) );
    msgcodec::writeUint32( payload, snapshot._sequence );
    msgcodec::writeFloat( payload, snapshot._serverTime );
    msgcodec::writeFloat( payload, snapshot._origin[0] );
    msgcodec::writeFloat( payload, snapshot._origin[1] );
    msgcodec::writeFloat( payload, snapshot._origin[2] );
    msgcodec::writeFloat( payload, snapshot._velocity[0] );
    msgcodec::writeFloat( payload, snapshot._velocity[1] );
    msgcodec::writeFloat( payload, snapshot._velocity[2] );
    msgcodec::writeFloat( payload, snapshot._viewAngles[0] );
    msgcodec::writeFloat( payload, snapshot._viewAngles[1] );
    msgcodec::writeFloat( payload, snapshot._viewAngles[2] );

    return payload;
}

export auto decodeSnapshot( std::span<const std::byte> payload )
    -> std::expected<SnapshotSct, ParseError> {
    if ( payload.size() < 45 ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = std::to_integer<uint8_t>( payload.front() );

    if ( type != static_cast<uint8_t>( sproto::GameMsgType::SNAPSHOT ) ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    auto snapshot = SnapshotSct{};

    const auto sequence = msgcodec::readUint32( payload, 1 );
    if ( !sequence ) { return std::unexpected( sequence.error() ); }
    snapshot._sequence = *sequence;

    const auto serverTime = msgcodec::readFloat( payload, 5 );
    if ( !serverTime ) { return std::unexpected( serverTime.error() ); }
    snapshot._serverTime = *serverTime;

    auto readVec3 = [&]( size_t offset ) -> std::expected<std::array<float, 3>, ParseError> {
        const auto x = msgcodec::readFloat( payload, offset );
        const auto y = msgcodec::readFloat( payload, offset + 4 );
        const auto z = msgcodec::readFloat( payload, offset + 8 );

        if ( !x || !y || !z ) {
            return std::unexpected( ParseError::MalformedPayload );
        }

        return std::array<float, 3>{ *x, *y, *z };
    };

    const auto origin = readVec3( 9 );
    const auto velocity = readVec3( 21 );
    const auto angles = readVec3( 33 );

    if ( !origin || !velocity || !angles ) {
        return std::unexpected( ParseError::MalformedPayload );
    }

    snapshot._origin = *origin;
    snapshot._velocity = *velocity;
    snapshot._viewAngles = *angles;

    return snapshot;
}

}  // namespace tire
```

Both frame builders keep the `[1-byte GameMsgType][body]` convention the
handshake and keepalive messages already use; `TcpFrameCodec` wraps the
result in the `[4-byte BE length]` transport frame. All multi-byte fields are
little-endian, matching `msgcodec` and the handshake payloads.

---

## 📦 Set 3: Server authoritative physics (design)

Mirrors `sv_user.c` (`SV_ClientThink` → `SV_AirMove`). Stubs are explicitly
marked for future Quake brush collision and friction implementation. New
partition `ks/server/phys.cpp`.

```cpp
module;

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

export module server : phys;

import protocol;

namespace tire {

export struct PlayerStateSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    std::array<float, 3> _viewAngles{};
};

// Tunables mirroring sv_ cvars.
export constexpr float _maxSpeed{ 320.0f };
export constexpr float _accelerate{ 10.0f };
export constexpr float _friction{ 6.0f };
export constexpr float _stopSpeed{ 100.0f };
export constexpr float _planeZ{ 0.0f };

export auto playerSpawn() -> PlayerStateSct {
    auto state = PlayerStateSct{};
    state._origin = { 0.0f, 0.0f, _planeZ };
    state._viewAngles = { 0.0f, 0.0f, 0.0f };
    return state;
}

// 1. Calculate planar wish velocity (mirrors SV_AirMove wishvel calculation).
export auto playerWishVelocity( const PlayerStateSct& state, const UserCmdSct& cmd ) -> std::array<float, 3> {
    const auto yawRad = cmd._viewAngles[1] * ( 3.14159265358979323846f / 180.0f );
    const auto forwardX = std::cos( yawRad );
    const auto forwardY = std::sin( yawRad );
    const auto rightX = std::sin( yawRad );
    const auto rightY = -std::cos( yawRad );

    const auto wishX = forwardX * cmd._forwardMove + rightX * cmd._sideMove;
    const auto wishY = forwardY * cmd._forwardMove + rightY * cmd._sideMove;

    return { wishX, wishY, 0.0f };
}

// 2. Friction stub (Future: SV_UserFriction).
export auto playerApplyFriction( PlayerStateSct& state, float dt ) -> void {
    (void)state;
    (void)dt;
}

// 3. Acceleration (Exact match for SV_Accelerate).
export auto playerAccelerate( PlayerStateSct& state, const std::array<float, 3>& wishDir, float wishSpeed, float dt ) -> void {
    const auto currentSpeed = state._velocity[0] * wishDir[0] + state._velocity[1] * wishDir[1];
    const auto addSpeed = wishSpeed - currentSpeed;

    if ( addSpeed <= 0.0f ) { return; }

    const auto accelSpeed = std::fmin( _accelerate * wishSpeed * dt, addSpeed );

    state._velocity[0] += accelSpeed * wishDir[0];
    state._velocity[1] += accelSpeed * wishDir[1];
}

// 4. Collision stub (Future: SV_ClipMoveToEntity / SV_FlyMove).
export auto playerCollideAndSlide( PlayerStateSct& state, float dt ) -> void {
    (void)state;
    (void)dt;
}

// 5. Integration (Locks movement to X-Y plane for now).
export auto playerIntegrate( PlayerStateSct& state, float dt ) -> void {
    state._origin[0] += state._velocity[0] * dt;
    state._origin[1] += state._velocity[1] * dt;
    state._origin[2] = _planeZ;
    state._velocity[2] = 0.0f;
}

// Master pipeline: SV_ClientThink equivalent.
export auto playerApplyUserCmd( PlayerStateSct& state, const UserCmdSct& cmd, float dt ) -> void {
    const auto wish = playerWishVelocity( state, cmd );

    // Normalize wish direction and clamp wish speed.
    auto wishSpeed = std::hypot( wish[0], wish[1] );
    auto wishDir = std::array<float, 3>{ 0.0f, 0.0f, 0.0f };

    if ( wishSpeed > 0.0f ) {
        const auto invWishSpeed = 1.0f / wishSpeed;
        wishDir[0] = wish[0] * invWishSpeed;
        wishDir[1] = wish[1] * invWishSpeed;
    }

    if ( wishSpeed > _maxSpeed ) {
        wishSpeed = _maxSpeed;
    }

    // Execute physics pipeline in Quake's exact order.
    playerApplyFriction( state, dt );
    playerAccelerate( state, wishDir, wishSpeed, dt );
    playerCollideAndSlide( state, dt );
    playerIntegrate( state, dt );

    // Server is authoritative on angles (prevents client desync accumulation).
    state._viewAngles = cmd._viewAngles;
}

}  // namespace tire
```

**dt policy (corrected from the earlier draft).** Quake's server has no
usercmd queue with timestamps: `SV_ClientThink` applies the latest cmd to the
whole server dt. The ks tick is fixed at 16 ms (`kServerTickMilliseconds`),
so physics dt = the server tick dt (`Time`-measured between ticks, clamped
like `Host_AdvanceTime`), **not** the interval between MOVE decodes. At one
cmd per 16 ms tick this is equivalent to Ironwail's ≤72 Hz simulation rate.

---

## 🔌 Wiring checklist (real integration points)

1. **Protocol**: extend `UserCmdSct`, add `SnapshotSct`
   (`modules/protocol/protocol.cpp`); add the `: gamemsg` partition
   (`modules/protocol/gamemsg.cpp`) and `export import : gamemsg;` to
   `modules/protocol/interface.cpp`; add `common` to the protocol module
   DEPS in `CMakeLists.txt` and run `cmake ..`.
2. **Client input**: add `inputstate.cpp` + `usercmd.cpp` partitions to
   `kc/client`; wire `KuakeClient::mouseMotion` to a GLFW cursor-position
   callback (currently unimplemented) and route `eventWithKeycode` game-mode
   keys into `MoveInputState::onKey`.
3. **Client send**: `sendKeyEvents()` becomes the `CL_BaseMove` + `CL_SendCmd`
   slot — collect, build with a per-session `nextSequence`, encode, then
   `_session.trySend(...)` when `status() == CONNECTED && _networkState ==
   HANDHAKE_DONE`. A non-zero trySend stays silent and retries next frame
   (same guard pattern as `sendHandshake`).
4. **Client receive**: `readFromServer` drains first, then checks status
   (align with the `tryPop` contract); `updateState` gains a `MOVE`-message
   no-op and a `SNAPSHOT` case that stores the decoded snapshot into a
   plain `std::optional<SnapshotSct>` member — no locks, both it and
   `updateScreen` run on the main thread.
5. **Client render**: `updateScreen()` applies the latest snapshot
   (`origin` + eye height, `viewAngles` yaw/pitch) to the camera.
6. **Server**: add the `: phys` partition; in `KuakeServer::respond()` fill
   the `MOVE` case — `decodeUserCmd` → `playerApplyUserCmd(playerState, cmd,
   tickDt)` → `encodeSnapshot` with the echoed `_sequence` and the server
   time → `trySend`. Keep the existing `UV_ENOTCONN`-silent send policy.
7. **Build**: CMake collects sources via `file(GLOB_RECURSE ...
   CONFIGURE_DEPENDS)`, so new `.cpp` files are picked up after a
   `cmake ..` in the build directory (per COMMANDMENTS; no CMakeLists edit
   needed for new files inside existing module dirs).

---

### Why this mirrors Ironwail

- **No position in client commands**: the client sends only intent
  (`_forwardMove`, `_sideMove`, absolute `_viewAngles`); the server owns the
  truth. `UserCmdSct` keeps the `usercmd_t` shape (angles + three moves),
  with `_sequence`/`_clientTime` added for prediction and ping parity
  (`cl.mtime[0]` echo / `SV_ReadClientMove`).
- **Absolute angles**: prevents floating-point desync accumulation.
- **`std::expected` parsing**: malformed payloads fail with a `ParseError`
  enum, no exceptions on the parse path; the uv thread stays a pure frame
  decoder and all game parsing happens on the game plane after `tryPop`.
- **Lock-free input event queue**: same-thread `com_eventQueue` pattern; the
  only cross-thread hops are `NetSession`'s two SPSC rings.
- **Stub seams**: `playerApplyFriction` and `playerCollideAndSlide` are
  isolated; dropping in real Quake brush collision (`SV_ClipVelocity`) touches
  only those two functions.

### Known gaps / follow-ups (cross-references)

- Single-client server: one connection at a time, new clients replace old
  ones (`kuake_vs_ironwail_net.md`, «Мультиплексирование соединений»).
- `_outgoing` drop-oldest vs reliable game data: consider `tryPush`
  rejection semantics before MOVE/SNAPSHOT volume grows
  (`kuake_vs_ironwail_net.md`, «Мина в SPSCRingBuffer::push»).
- `UV_EAGAIN` as the empty-queue signal is flagged `NOTE ... change it` in
  both drain loops.
- Keepalive echo currently measures full round-trip age; once MOVE carries
  `_clientTime`, the server can compute Quake-style ping
  (`qcvm->time − echoed client time`).
