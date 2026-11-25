Here is the extended, structurally refined solution. It strictly adheres to your C++23 preferences (`std::expected`, `std::span`, trailing return types, brace initialization, `_camelCase` private members) and mirrors the Ironwail/Quake architecture (`CL_BaseMove` → `SV_ClientThink` → `SV_AirMove`).

---

## 🏗️ Overall Structural Pipeline (Ironwail Model)

This is the exact data flow from keystroke to rendered frame, designed for authoritative server physics and client-side prediction readiness.

1. **Client: Input Accumulation** (Main Thread)  
   `GLFW` callbacks → `MoveInputState::onKey()` / `onMouseMotion()` → Lock-free push of raw `InputEventSct` records into the fixed-capacity `SPSCRingBuffer` (drop-oldest on overflow, never blocks the input thread).
2. **Client: Command Building** (Net Thread, pre-send)  
   `MoveInputState::collect()` → `tryPopBatch()` drain → In-order replay into latched key flags + accumulated, per-event clamped view angles → `UserCmdBuilder::build()` → Converts replayed intent into a deterministic `UserCmdSct` (absolute angles, scaled move values, monotonically increasing `_sequence`).
3. **Client: Encode & Send** (Net Thread)  
   `GameMsgCodec` serializes `UserCmdSct` into a little-endian binary payload → Wrapped in `GameMsgType::MOVE` frame → Sent via `libuv` TCP bridge.
4. **Server: Receive & Decode** (Net Thread)  
   `libuv` read callback → `decodeUserCmd()` parses the frame using `std::expected` for zero-cost, exception-free error handling.
5. **Server: Compute Physics** (Net/Server Thread)  
   `playerApplyUserCmd()` executes the Quake movement pipeline:  
   `Wish Velocity` → `Friction (stub)` → `Accelerate (SV_AirMove logic)` → `Collide & Slide (stub)` → `Integrate (X-Y plane lock)`.  
   *Server updates authoritative `PlayerStateSct`.*
6. **Server: Encode & Send Snapshot** (Net Thread)  
   Authoritative state + echoed `_sequence` + `serverTime` → Serialized into `GameMsgType::SNAPSHOT` frame → Sent back to client.
7. **Client: Receive & Decode Snapshot** (Net Thread)  
   `libuv` read callback → `decodeSnapshot()` parses frame → Stored thread-safely in `UserCmdSnapshot`.
8. **Client: Render Application** (Main Thread)  
   `hostFrame()` → `UserCmdSnapshot::load()` → Applies `origin` to camera position and `viewAngles` to camera azimuth/elevation. Renderer never blocks on network I/O.

---

## 📦 Set 1: Client Input & Command Building

### `kuake/kc/client/inputstate.cpp`
*Lock-free input event queue. Main thread pushes raw events, net thread drains and replays them.*

```cpp
module;

#include <array>
#include <cstdint>

export module client : inputstate;

import log;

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

    // ============ Producer thread only (main thread GLFW callbacks) ============

    // Raw event push only: no sensitivity math, no clamping, no locking.
    auto onKey( KeyCode key, bool down ) -> void {
        _events.push( InputEventSct{ ._type = InputEventType::KEY, ._key = key, ._down = down } );
    }

    auto onMouseMotion( float dx, float dy ) -> void {
        _events.push( InputEventSct{ ._type = InputEventType::MOUSE_MOTION, ._dx = dx, ._dy = dy } );
    }

    // ============ Consumer thread only (libuv net-session thread) ============

    auto collect() -> MoveIntentSct {
        // Drain everything pending (up to capacity) in one batch per net tick.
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

                // Clamp per event: batch-level clamping would differ when intermediate sums overshoot and return.
                if ( _pitch > _maxPitch ) { _pitch = _maxPitch; }
                if ( _pitch < _minPitch ) { _pitch = _minPitch; }
            }
        }

        auto intent = MoveIntentSct{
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

    tire::log::SPSCRingBuffer<InputEventSct> _events{ _eventCapacity };

    // Consumer-only latched state: touched by exactly one thread, no locking.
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

#### Concurrency notes

- **SPSC contract**: Exactly one producer — the main thread (GLFW callbacks `onKey()` / `onMouseMotion()`); exactly one consumer — the libuv net-session thread that runs `runNetSession` (the network session lives on the bridge's own libuv thread). `collect()` must be called from exactly that one thread; the latched key flags and accumulated angles then need no locking at all.
- **Drop-oldest on overflow**: With a fixed capacity of 256 events (~4 KB), overflow is only possible when the net thread stalls across many input events; the oldest events are then evicted. This is the mirror image of Quake3's `com_eventQueue` (`MAX_QUED_EVENTS = 128`, drops the *newest* with a warning): dropping the *oldest* is safer for latch semantics, since the last event per key is more likely retained and the final latched state stays closest to truth.
- **Producer never blocks**: `push()` is lock-free and drop-oldest, so a stalled net thread can never stall the input thread — the same guarantee Quake's event queue gives the frame thread.
- **One small allocation per collect**: `tryPopBatch()` returns a `std::vector` — one small allocation per net tick (20-60 Hz) is accepted; the existing `tire::log::SPSCRingBuffer` (`modules/log/queue.cpp`, re-exported by `import log;`) is reused as-is, no queue API changes.
- **Fixes the previous draft's latent bug**: `collect()` used to read `_mouseDx` / `_mouseDy` that `onMouseMotion()` never wrote, and `viewAngles()` re-acquired the mutex a second time. Both are gone — the intent now carries absolute `_viewAngles` computed during replay.

### `kuake/kc/client/usercmd.cpp`
*Mirrors `CL_BaseMove`. Converts boolean intent into scaled, clamped movement values.*

```cpp
module;

#include <array>
#include <cstdint>
#include <algorithm>

export module client : usercmd;

import transport;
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

        // Courtesy clamp (server is authoritative and will clamp again)
        cmd._forwardMove = std::clamp( cmd._forwardMove, -_maxSpeed, _maxSpeed );
        cmd._sideMove = std::clamp( cmd._sideMove, -_maxSpeed, _maxSpeed );

        return cmd;
    }
};

}  // namespace tire
```

---

## 📦 Set 2: Transport & Serialization (Net Interaction)

*Upgraded to use C++23 `std::expected` and `std::span` for robust, zero-allocation parsing.*

### `modules/transport/gamemsg.cpp`

```cpp
module;

#include <bit>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

export module transport : gamemsg;

import : protocol;

namespace tire {

export enum class GameMsgType : uint8_t {
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3
};

export enum class ParseError : uint8_t {
    Success = 0,
    InsufficientData,
    InvalidMessageType,
    MalformedPayload
};

export struct GameMsgCodec final {
    GameMsgCodec() = delete;

    static auto writeUint32( std::vector<std::byte>& out, uint32_t value ) -> void {
        out.push_back( static_cast<std::byte>( value & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 8U ) & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 16U ) & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 24U ) & 0xffU ) );
    }

    static auto writeFloat( std::vector<std::byte>& out, float value ) -> void {
        writeUint32( out, std::bit_cast<uint32_t>( value ) );
    }

    static auto readUint32( std::span<const std::byte> in, size_t offset ) -> std::expected<uint32_t, ParseError> {
        if ( ( offset + 4 ) > in.size() ) {
            return std::unexpected( ParseError::InsufficientData );
        }
        const auto value = static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset] ) ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 1] ) ) << 8U ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 2] ) ) << 16U ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 3] ) ) << 24U );
        return value;
    }

    static auto readFloat( std::span<const std::byte> in, size_t offset ) -> std::expected<float, ParseError> {
        const auto raw = readUint32( in, offset );
        if ( !raw ) { return std::unexpected( raw.error() ); }
        return std::bit_cast<float>( *raw );
    }
};

export auto encodeUserCmd( const UserCmdSct& cmd, float clientTime ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 32 );

    GameMsgCodec::writeUint32( payload, cmd._sequence );
    GameMsgCodec::writeFloat( payload, clientTime );
    GameMsgCodec::writeFloat( payload, cmd._viewAngles[0] );
    GameMsgCodec::writeFloat( payload, cmd._viewAngles[1] );
    GameMsgCodec::writeFloat( payload, cmd._viewAngles[2] );
    GameMsgCodec::writeFloat( payload, cmd._forwardMove );
    GameMsgCodec::writeFloat( payload, cmd._sideMove );
    GameMsgCodec::writeFloat( payload, cmd._upMove );

    auto frame = std::vector<std::byte>{};
    frame.reserve( payload.size() + 1 );
    frame.push_back( static_cast<std::byte>( GameMsgType::MOVE ) );
    frame.insert( frame.cend(), payload.cbegin(), payload.cend() );
    return frame;
}

export auto decodeUserCmd( std::span<const std::byte> frame ) -> std::expected<UserCmdSct, ParseError> {
    if ( frame.empty() ) { return std::unexpected( ParseError::InsufficientData ); }

    const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( frame.front() ) );
    if ( type != GameMsgType::MOVE ) { return std::unexpected( ParseError::InvalidMessageType ); }

    const auto payload = frame.subspan( 1 );
    if ( payload.size() < 32 ) { return std::unexpected( ParseError::InsufficientData ); }

    auto cmd = UserCmdSct{};

    const auto seq = GameMsgCodec::readUint32( payload, 0 );
    if ( !seq ) { return std::unexpected( seq.error() ); }
    cmd._sequence = *seq;

    const auto cTime = GameMsgCodec::readFloat( payload, 4 );
    if ( !cTime ) { return std::unexpected( cTime.error() ); }
    cmd._clientTime = *cTime;

    const auto pitch = GameMsgCodec::readFloat( payload, 8 );
    const auto yaw = GameMsgCodec::readFloat( payload, 12 );
    const auto roll = GameMsgCodec::readFloat( payload, 16 );
    const auto forward = GameMsgCodec::readFloat( payload, 20 );
    const auto side = GameMsgCodec::readFloat( payload, 24 );
    const auto up = GameMsgCodec::readFloat( payload, 28 );

    if ( !pitch || !yaw || !roll || !forward || !side || !up ) {
        return std::unexpected( ParseError::MalformedPayload );
    }

    cmd._viewAngles = { *pitch, *yaw, *roll };
    cmd._forwardMove = *forward;
    cmd._sideMove = *side;
    cmd._upMove = *up;

    return cmd;
}

}  // namespace tire
```

---

## 📦 Set 3: Server Authoritative Physics

*Mirrors `sv_user.c` (`SV_ClientThink` → `SV_AirMove`). Stubs are explicitly marked for future Quake brush collision and friction implementation.*

### `kuake/ks/server/phys.cpp`

```cpp
module;

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

export module server : phys;

import transport;

namespace tire {

export struct PlayerStateSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    std::array<float, 3> _viewAngles{};
};

// Tunables mirroring sv_ cvars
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

// 1. Calculate planar wish velocity (mirrors SV_AirMove wishvel calculation)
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

// 2. Friction stub (Future: SV_UserFriction)
export auto playerApplyFriction( PlayerStateSct& state, float dt ) -> void {
    (void)state;
    (void)dt;
}

// 3. Acceleration (Exact match for SV_Accelerate)
export auto playerAccelerate( PlayerStateSct& state, const std::array<float, 3>& wishDir, float wishSpeed, float dt ) -> void {
    const auto currentSpeed = state._velocity[0] * wishDir[0] + state._velocity[1] * wishDir[1];
    const auto addSpeed = wishSpeed - currentSpeed;

    if ( addSpeed <= 0.0f ) { return; }

    const auto accelSpeed = std::fmin( _accelerate * wishSpeed * dt, addSpeed );

    state._velocity[0] += accelSpeed * wishDir[0];
    state._velocity[1] += accelSpeed * wishDir[1];
}

// 4. Collision stub (Future: SV_ClipMoveToEntity / SV_FlyMove)
export auto playerCollideAndSlide( PlayerStateSct& state, float dt ) -> void {
    (void)state;
    (void)dt;
}

// 5. Integration (Locks movement to X-Y plane for now)
export auto playerIntegrate( PlayerStateSct& state, float dt ) -> void {
    state._origin[0] += state._velocity[0] * dt;
    state._origin[1] += state._velocity[1] * dt;
    state._origin[2] = _planeZ;      // Hard lock to plane
    state._velocity[2] = 0.0f;       // Discard vertical velocity
}

// Master pipeline: SV_ClientThink equivalent
export auto playerApplyUserCmd( PlayerStateSct& state, const UserCmdSct& cmd, float dt ) -> void {
    const auto wish = playerWishVelocity( state, cmd );

    // Normalize wish direction and clamp wish speed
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

    // Execute physics pipeline in Quake's exact order
    playerApplyFriction( state, dt );
    playerAccelerate( state, wishDir, wishSpeed, dt );
    playerCollideAndSlide( state, dt );
    playerIntegrate( state, dt );

    // Server is authoritative on angles (prevents client desync accumulation)
    state._viewAngles = cmd._viewAngles;
}

}  // namespace tire
```

---

## 🔌 Wiring Checklist & Integration

1. **Update Protocol Struct**: In `modules/transport/protocol.cpp`, ensure `UserCmdSct` contains:
   ```cpp
   uint32_t _sequence{};
   float _clientTime{};
   ```
2. **Module Exports**: Add `export import : gamemsg;` to `modules/transport/interface.cpp`. Ensure CMake globs the new `.cpp` files (`inputstate.cpp`, `usercmd.cpp`, `gamemsg.cpp`, `phys.cpp`).
3. **Client `KuakeClient` Setup**:
   ```cpp
   // In loop() before runNetSession starts:
   auto moveInput = std::make_shared<MoveInputState>();
   auto latestSnapshot = std::make_shared<UserCmdSnapshot>(); // Define this as in your prompt
   
   // Pass raw pointers to the net session coroutine
   co_await runNetSession( bridge, moveInput.get(), latestSnapshot.get() );
   ```

   **SPSC contract**: producer = main thread only (GLFW callbacks `onKey()` / `onMouseMotion()`); consumer = the libuv net-session thread only; `collect()` must be called from exactly that one thread. Net-thread pre-send stage:
   ```cpp
   const auto intent = moveInput->collect();
   const auto cmd = UserCmdBuilder{}.build( intent, nextSequence++ );
   co_await bridge->send( encodeUserCmd( cmd, clientTime ) );
   ```
4. **Client `hostFrame()` Application**:
   ```cpp
   if ( const auto snapshot = _latestSnapshot->load(); snapshot.has_value() ) {
       const auto& s = *snapshot;
       camera->setEye( algebra::vector3f{ s._origin[0], s._origin[1], s._origin[2] + kEyeHeight } );
       camera->setAzimuth( s._viewAngles[1] );
       camera->setElevation( s._viewAngles[0] );
   }
   ```
5. **Server `runClientSession` Loop**:
   - Measure `dt` using `std::chrono::steady_clock::now()` between successive `MOVE` decodes.
   - On successful `decodeUserCmd`, call `playerApplyUserCmd( playerState, cmd, dt )`.
   - Immediately follow with `co_await bridge->send( encodeSnapshot( playerState, cmd._sequence, serverTime ) )`.

### Why this mirrors Ironwail perfectly:
- **No position in client commands**: The client only sends *intent* (`_forwardMove`, `_sideMove`, absolute `_viewAngles`). The server owns the truth.
- **Absolute angles**: Prevents floating-point desync accumulation over long sessions.
- **`std::expected` parsing**: Guarantees that malformed network packets fail gracefully with an enum error code, without throwing exceptions or crashing the libuv event loop.
- **Lock-free input event queue**: Input events flow through a fixed-capacity lock-free SPSC queue exactly like Quake's `com_eventQueue` / the SDL event queue — the main thread never blocks on push (drop-oldest on overflow), and the net thread drains and latches key state per tick.
- **Stub seams**: `playerApplyFriction` and `playerCollideAndSlide` are isolated. When you are ready to drop in real Quake brush collision (`SV_ClipVelocity`), you only touch those two functions, leaving the `UserCmd` → `Snapshot` pipeline completely untouched.
