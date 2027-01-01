module;

#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <utility>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>
#include <span>

export module protocol : simple;

import common;
import algebra;

// NOTE: Simple protocol. Exist just to get things work somehow.
namespace tire::sproto {

using namespace algebra;

export constexpr auto d_keepaliveDelayMilliseconds = uint64_t{ 500 };

// Movement constatns.
export constexpr auto d_forwardSpeed = float{ 400.0f };
export constexpr auto d_backSpeed = float{ 400.0f };
export constexpr auto d_sideSpeed = float{ 350.0f };
export constexpr auto d_speedKeyFactor = float{ 0.5f };
export constexpr auto d_maxSpeed = float{ 320.0f };

// Usercmd buttons byte bits (Quake button parity): bit0 attack, bit1 jump.
export constexpr auto d_buttonAttack = uint8_t{ 1 };
export constexpr auto d_buttonJump = uint8_t{ 2 };

// Default map entry loaded from the paks by the server and the client
// test scene.
export constexpr auto d_defaultMap = std::string_view{ "maps/e3m1.bsp" };

export constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
export constexpr auto d_serverPort = uint16_t{ 45454 };

export constexpr auto d_serverTickMilliseconds = double{ 16.0 };
export constexpr auto d_serverKeepaliveTimeoutSeconds = double{ 5.0 };

// Long live server. For debug.
export constexpr auto d_serverKeepaliveTimeoutSecondsDEBUG = double{ 60.0 };

export struct MoveIntentSct {
    bool _forward{ false };
    bool _back{ false };
    bool _moveLeft{ false };
    bool _moveRight{ false };
    bool _speedKey{ false };
    bool _jump{ false };
    vector3f _viewAngles{};
};

export enum SignonEnum {
    // Conection established but no handhske done.
    // Client is alone, no server connected.
    ALONE = 1,
    // Lobby, server connected but no map loaded.
    LOBBY,
    // Player spawned at some map.
    SPAWNED,
    // Ssome signon update sent.
    SENT = 16
};

// ========== TODO: protocol.h ===============
// //
// // client to server
// //
// #define clc_bad 0
// #define clc_nop 1
// #define clc_disconnect 2
// #define clc_move 3       // [usercmd_t]
// #define clc_stringcmd 4  // [string] message
// ========== TODO: protocol.h ===============

export constexpr auto d_sigonSpawnMe = uint32_t{ 1 };
export constexpr auto d_sigonKickMe = uint32_t{ 2 };
export constexpr auto d_sigonSpawnAccepted = uint32_t{ 3 };

export constexpr auto d_sigonSpawnMap = uint32_t{ 4 };
export constexpr auto d_sigonDropMap = uint32_t{ 5 };

//
// client to server
//
export constexpr auto d_clcBad = uint8_t{ 0 };
export constexpr auto d_clcNop = uint8_t{ 1 };
export constexpr auto d_clcDisconnect = uint8_t{ 2 };
export constexpr auto d_clcMove = uint8_t{ 3 };       // [usercmd_t]
export constexpr auto d_clcStringCmd = uint8_t{ 4 };  // [string] message

//
// client to server (simple protocol)
//
export constexpr auto d_clcSignon = uint8_t{ 255 - 1 };
export constexpr auto d_clcKeepalive = uint8_t{ 255 - 2 };

//
// server to client (simple protocol)
//
export constexpr auto d_svcSignon = uint8_t{ 255 - 1 };
export constexpr auto d_svcKeepalive = uint8_t{ 255 - 2 };
export constexpr auto d_svcSnapshot = uint8_t{ 255 - 3 };
export constexpr auto d_svcSpawnStatic = uint8_t{ 255 - 4 };
export constexpr auto d_svcModelPrecache = uint8_t{ 255 - 5 };
export constexpr auto d_svcSpawnBaseline = uint8_t{ 255 - 6 };
export constexpr auto d_svcEntityUpdate = uint8_t{ 255 - 7 };

constexpr auto d_staticModelMaxLength = size_t{ 255 };
constexpr auto d_entityStatePayloadSize = size_t{ 38 };

export struct EntityStateSct {
    uint32_t _entityNumber{};
    uint32_t _modelIndex{};
    uint32_t _frame{};
    vector3f _origin{};
    vector3f _angles{};
    uint8_t _colormap{};
    uint8_t _skin{};
};

export struct StaticEntitySct {
    std::string _model{};
    vector3f _origin{};
    vector3f _angles{};
    uint8_t _frame{};
    uint8_t _colormap{};
    uint8_t _skin{};
};

// User movement command payload of the clc_move message.
export struct UserCmdSct {
    vector3f _viewAngles{};

    // Intended velocities.
    float _forwardMove{};
    float _sideMove{};
    float _upMove{};

    // Held-level button bits (Quake button parity), bit1 = jump; the
    // server owns the jump edge via its jump-released flag.
    uint8_t _buttons{};

    // Monotonic per-session command index, echoed by the snapshot.
    uint32_t _sequence{};

    // Client time reading when the command was built, echoed for ping
    // measurement (cl.mtime[0] / SV_ReadClientMove parity).
    float _clientTime{};
};

// Authoritative player state snapshot payload, server to client.
export struct SnapshotSct {
    vector3f _origin{};
    vector3f _velocity{};
    vector3f _viewAngles{};

    uint32_t _sequence{};  // Last applied usercmd sequence.
    float _serverTime{};
};

export auto buildUserCmd( const MoveIntentSct& intent, uint32_t sequence ) -> UserCmdSct {
    auto cmd = UserCmdSct{};
    cmd._viewAngles = intent._viewAngles;
    cmd._sequence = sequence;

    if ( intent._forward ) {
        cmd._forwardMove += d_forwardSpeed;
    }
    if ( intent._back ) {
        cmd._forwardMove -= d_backSpeed;
    }
    if ( intent._moveRight ) {
        cmd._sideMove += d_sideSpeed;
    }
    if ( intent._moveLeft ) {
        cmd._sideMove -= d_sideSpeed;
    }

    if ( intent._speedKey ) {
        cmd._forwardMove *= d_speedKeyFactor;
        cmd._sideMove *= d_speedKeyFactor;
    }

    if ( intent._jump ) {
        cmd._buttons |= d_buttonJump;
    }

    // Courtesy clamp (server is authoritative and will clamp again).
    cmd._forwardMove = std::clamp( cmd._forwardMove, -d_maxSpeed, d_maxSpeed );
    cmd._sideMove = std::clamp( cmd._sideMove, -d_maxSpeed, d_maxSpeed );

    return cmd;
}

// Build MOVE: [MOVE][uint32 sequence][float clientTime][pitch][yaw][roll]
//             [forwardMove][sideMove][upMove][buttons]  — 34 bytes total.
export auto encodeUserCmd( const UserCmdSct& cmd, float clientTime ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 34 );

    msgcodec::writeByte( payload, d_clcMove );
    msgcodec::writeUint32( payload, cmd._sequence );
    msgcodec::writeFloat( payload, clientTime );
    msgcodec::writeFloat( payload, cmd._viewAngles[0] );
    msgcodec::writeFloat( payload, cmd._viewAngles[1] );
    msgcodec::writeFloat( payload, cmd._viewAngles[2] );
    msgcodec::writeFloat( payload, cmd._forwardMove );
    msgcodec::writeFloat( payload, cmd._sideMove );
    msgcodec::writeFloat( payload, cmd._upMove );
    msgcodec::writeByte( payload, cmd._buttons );

    return payload;
}

export auto decodeUserCmd( std::span<const std::byte> payload ) -> std::pair<UserCmdSct, size_t> {
    if ( payload.size() < 34 ) {
        return { {}, 0 };
    }

    const auto type = std::to_integer<uint8_t>( payload.front() );

    if ( type != d_clcMove ) {
        return { {}, 0 };
    }

    auto cmd = UserCmdSct{};

    const auto [sequence, _] = msgcodec::readUint32( payload, 1 );
    cmd._sequence = sequence;

    const auto [clientTime, _] = msgcodec::readFloat( payload, 5 );
    cmd._clientTime = clientTime;

    const auto [pitch, _] = msgcodec::readFloat( payload, 9 );
    const auto [yaw, _] = msgcodec::readFloat( payload, 13 );
    const auto [roll, _] = msgcodec::readFloat( payload, 17 );
    const auto [forward, _] = msgcodec::readFloat( payload, 21 );
    const auto [side, _] = msgcodec::readFloat( payload, 25 );
    const auto [up, _] = msgcodec::readFloat( payload, 29 );
    const auto [buttons, _] = msgcodec::readUint8( payload, 33 );

    cmd._viewAngles = { pitch, yaw, roll };
    cmd._forwardMove = forward;
    cmd._sideMove = side;
    cmd._upMove = up;
    cmd._buttons = buttons;

    return { cmd, 34 };
}

// Build SNAPSHOT: [SNAPSHOT][uint32 sequence][float serverTime]
//                 [origin x3][velocity x3][angles x3]  — 45 bytes total.
export auto encodeSnapshot( const SnapshotSct& snapshot ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 45 );

    msgcodec::writeByte( payload, d_svcSnapshot );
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

export auto decodeSnapshot( std::span<const std::byte> payload ) -> std::pair<SnapshotSct, size_t> {
    if ( payload.size() < 45 ) {
        return { {}, 0 };
    }

    const auto type = std::to_integer<uint8_t>( payload.front() );

    if ( type != d_svcSnapshot ) {
        return { {}, 0 };
    }

    auto snapshot = SnapshotSct{};

    const auto [sequence, _] = msgcodec::readUint32( payload, 1 );
    snapshot._sequence = sequence;

    const auto [serverTime, _] = msgcodec::readFloat( payload, 5 );
    snapshot._serverTime = serverTime;

    auto readVec3 = [&]( size_t offset ) -> std::pair<vector3f, size_t> {
        const auto [x, _] = msgcodec::readFloat( payload, offset );
        const auto [y, _] = msgcodec::readFloat( payload, offset + 4 );
        const auto [z, _] = msgcodec::readFloat( payload, offset + 8 );

        return { vector3f{ x, y, z }, 12 };
    };

    const auto [origin, _] = readVec3( 9 );
    const auto [velocity, _] = readVec3( 21 );
    const auto [angles, _] = readVec3( 33 );

    snapshot._origin = origin;
    snapshot._velocity = velocity;
    snapshot._viewAngles = angles;

    return { snapshot, 45 };
}

// Build STATIC: [SPAWN_STATIC][model NUL][origin x3][angles x3][frame][colormap][skin].
export auto encodeStaticEntity( const StaticEntitySct& entity ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 29 + entity._model.size() );

    msgcodec::writeByte( payload, d_svcSpawnStatic );
    msgcodec::writeString( payload, entity._model );
    for ( size_t i{}; i < vector3f::size; ++i ) {
        msgcodec::writeFloat( payload, entity._origin[i] );
    }
    for ( size_t i{}; i < vector3f::size; ++i ) {
        msgcodec::writeFloat( payload, entity._angles[i] );
    }
    msgcodec::writeByte( payload, entity._frame );
    msgcodec::writeByte( payload, entity._colormap );
    msgcodec::writeByte( payload, entity._skin );

    return payload;
}

export auto decodeStaticEntity( std::span<const std::byte> payload ) -> std::optional<StaticEntitySct> {
    if ( payload.size() < 30 || std::to_integer<uint8_t>( payload.front() ) != d_svcSpawnStatic ) {
        return std::nullopt;
    }

    auto entity = StaticEntitySct{};
    auto cursor = size_t{ 1 };

    auto [model, modelConsumed] = msgcodec::readString( payload, cursor );
    if ( modelConsumed == 0 || model.empty() || model.size() > d_staticModelMaxLength ) {
        return std::nullopt;
    }

    entity._model = std::move( model );
    cursor += modelConsumed;

    for ( size_t i{}; i < vector3f::size; ++i ) {
        const auto [value, consumed] = msgcodec::readFloat( payload, cursor );
        if ( consumed == 0 ) {
            return std::nullopt;
        }

        entity._origin[i] = value;
        cursor += consumed;
    }
    if ( !entity._origin.isFinite() ) {
        return std::nullopt;
    }

    for ( size_t i{}; i < vector3f::size; ++i ) {
        const auto [value, consumed] = msgcodec::readFloat( payload, cursor );
        if ( consumed == 0 ) {
            return std::nullopt;
        }

        entity._angles[i] = value;
        cursor += consumed;
    }
    if ( !entity._angles.isFinite() ) {
        return std::nullopt;
    }

    const auto [frame, frameConsumed] = msgcodec::readUint8( payload, cursor );
    if ( frameConsumed == 0 ) {
        return std::nullopt;
    }
    cursor += frameConsumed;

    const auto [colormap, colormapConsumed] = msgcodec::readUint8( payload, cursor );
    if ( colormapConsumed == 0 ) {
        return std::nullopt;
    }
    cursor += colormapConsumed;

    const auto [skin, skinConsumed] = msgcodec::readUint8( payload, cursor );
    if ( skinConsumed == 0 || cursor + skinConsumed != payload.size() ) {
        return std::nullopt;
    }

    entity._frame = frame;
    entity._colormap = colormap;
    entity._skin = skin;

    return entity;
}

auto writeEntityState( std::vector<std::byte>& payload, const EntityStateSct& state ) -> void {
    msgcodec::writeUint32( payload, state._entityNumber );
    msgcodec::writeUint32( payload, state._modelIndex );
    msgcodec::writeUint32( payload, state._frame );
    for ( size_t i{}; i < vector3f::size; ++i ) {
        msgcodec::writeFloat( payload, state._origin[i] );
    }
    for ( size_t i{}; i < vector3f::size; ++i ) {
        msgcodec::writeFloat( payload, state._angles[i] );
    }
    msgcodec::writeByte( payload, state._colormap );
    msgcodec::writeByte( payload, state._skin );
}

auto readEntityState( std::span<const std::byte> payload, size_t offset )
    -> std::optional<std::pair<EntityStateSct, size_t>> {
    if ( offset > payload.size() || payload.size() - offset < d_entityStatePayloadSize ) {
        return std::nullopt;
    }

    auto state = EntityStateSct{};
    auto cursor = offset;

    const auto [entityNumber, entityNumberConsumed] = msgcodec::readUint32( payload, cursor );
    if ( entityNumberConsumed == 0 ) {
        return std::nullopt;
    }
    state._entityNumber = entityNumber;
    cursor += entityNumberConsumed;

    const auto [modelIndex, modelIndexConsumed] = msgcodec::readUint32( payload, cursor );
    if ( modelIndexConsumed == 0 ) {
        return std::nullopt;
    }
    state._modelIndex = modelIndex;
    cursor += modelIndexConsumed;

    const auto [frame, frameConsumed] = msgcodec::readUint32( payload, cursor );
    if ( frameConsumed == 0 ) {
        return std::nullopt;
    }
    state._frame = frame;
    cursor += frameConsumed;

    for ( size_t i{}; i < vector3f::size; ++i ) {
        const auto [value, consumed] = msgcodec::readFloat( payload, cursor );
        if ( consumed == 0 ) {
            return std::nullopt;
        }
        state._origin[i] = value;
        cursor += consumed;
    }
    if ( !state._origin.isFinite() ) {
        return std::nullopt;
    }

    for ( size_t i{}; i < vector3f::size; ++i ) {
        const auto [value, consumed] = msgcodec::readFloat( payload, cursor );
        if ( consumed == 0 ) {
            return std::nullopt;
        }
        state._angles[i] = value;
        cursor += consumed;
    }
    if ( !state._angles.isFinite() ) {
        return std::nullopt;
    }

    const auto [colormap, colormapConsumed] = msgcodec::readUint8( payload, cursor );
    if ( colormapConsumed == 0 ) {
        return std::nullopt;
    }
    state._colormap = colormap;
    cursor += colormapConsumed;

    const auto [skin, skinConsumed] = msgcodec::readUint8( payload, cursor );
    if ( skinConsumed == 0 ) {
        return std::nullopt;
    }
    state._skin = skin;
    cursor += skinConsumed;

    return std::pair{ state, cursor - offset };
}

// Build MODEL_PRECACHE: [MODEL_PRECACHE][uint32 count][model NUL]...
export auto encodeModelPrecaches( std::span<const std::string> models ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    msgcodec::writeByte( payload, d_svcModelPrecache );
    msgcodec::writeUint32( payload, static_cast<uint32_t>( models.size() ) );
    for ( const auto& model : models ) {
        msgcodec::writeString( payload, model );
    }
    return payload;
}

export auto decodeModelPrecaches( std::span<const std::byte> payload ) -> std::optional<std::vector<std::string>> {
    if ( payload.size() < 5 || std::to_integer<uint8_t>( payload.front() ) != d_svcModelPrecache ) {
        return std::nullopt;
    }

    const auto [count, countConsumed] = msgcodec::readUint32( payload, 1 );
    if ( countConsumed == 0 ) {
        return std::nullopt;
    }

    auto cursor = size_t{ 1 } + countConsumed;
    if ( count > payload.size() - cursor ) {
        return std::nullopt;
    }

    auto models = std::vector<std::string>{};
    models.reserve( count );
    for ( size_t i{}; i < count; ++i ) {
        auto [model, consumed] = msgcodec::readString( payload, cursor );
        if ( consumed == 0 || model.size() > d_staticModelMaxLength ) {
            return std::nullopt;
        }
        models.push_back( std::move( model ) );
        cursor += consumed;
    }

    if ( cursor != payload.size() ) {
        return std::nullopt;
    }

    return models;
}

// Build BASELINE: [SPAWN_BASELINE][EntityStateSct].
export auto encodeBaseline( const EntityStateSct& baseline ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 1 + d_entityStatePayloadSize );
    msgcodec::writeByte( payload, d_svcSpawnBaseline );
    writeEntityState( payload, baseline );
    return payload;
}

export auto decodeBaseline( std::span<const std::byte> payload ) -> std::optional<EntityStateSct> {
    if ( payload.size() != 1 + d_entityStatePayloadSize ||
         std::to_integer<uint8_t>( payload.front() ) != d_svcSpawnBaseline ) {
        return std::nullopt;
    }

    const auto decoded = readEntityState( payload, 1 );
    if ( !decoded.has_value() || decoded->second + 1 != payload.size() ) {
        return std::nullopt;
    }
    return decoded->first;
}

// Build ENTITY_UPDATE: [ENTITY_UPDATE][uint32 count][EntityStateSct]...
export auto encodeEntityUpdate( std::span<const EntityStateSct> states ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 5 + states.size() * d_entityStatePayloadSize );
    msgcodec::writeByte( payload, d_svcEntityUpdate );
    msgcodec::writeUint32( payload, static_cast<uint32_t>( states.size() ) );
    for ( const auto& state : states ) {
        writeEntityState( payload, state );
    }
    return payload;
}

export auto decodeEntityUpdate( std::span<const std::byte> payload ) -> std::optional<std::vector<EntityStateSct>> {
    if ( payload.size() < 5 || std::to_integer<uint8_t>( payload.front() ) != d_svcEntityUpdate ) {
        return std::nullopt;
    }

    const auto [count, countConsumed] = msgcodec::readUint32( payload, 1 );
    if ( countConsumed == 0 ) {
        return std::nullopt;
    }

    auto cursor = size_t{ 1 } + countConsumed;
    if ( count > ( payload.size() - cursor ) / d_entityStatePayloadSize ) {
        return std::nullopt;
    }

    auto states = std::vector<EntityStateSct>{};
    auto entityNumbers = std::unordered_set<uint32_t>{};
    states.reserve( count );
    entityNumbers.reserve( count );
    for ( size_t i{}; i < count; ++i ) {
        const auto decoded = readEntityState( payload, cursor );
        if ( !decoded.has_value() || !entityNumbers.insert( decoded->first._entityNumber ).second ) {
            return std::nullopt;
        }
        cursor += decoded->second;
        states.push_back( decoded->first );
    }

    if ( cursor != payload.size() ) {
        return std::nullopt;
    }

    return states;
}

export struct ClientState final {
    SignonEnum _signonState{ SignonEnum::ALONE };

    float _lastKeepaliveTime{};
    float _lastKeepaliveSentTime{};

    size_t _keepaliveCount{};

    bool _failureLogged{ false };

    // Guards the one-shot spawn angle latch: the first SNAPSHOT after the
    // signon carries the map spawn angles, the local input latches them
    // once (fixangle parity) so the spawn yaw sticks.
    bool _anglesLatched{ false };

    // Per-session monotonic usercmd index: bumped only when a command
    // queues successfully, so a failed send retries with the same
    // sequence next frame.
    uint32_t _nextUserCmdSequence{ 0 };

    // Last GLFW cursor position and tracking flag for the mouse-look delta:
    // the first cursor callback initializes the tracked position instead of
    // feeding a spurious jump delta.
    double _lastCursorX{};
    double _lastCursorY{};
    bool _cursorTracked{ false };

    // Latest snapshot received from the server, latest-wins; empty until
    // the first SNAPSHOT message is decoded.
    std::optional<SnapshotSct> _lastSnapshot{ std::nullopt };

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer<1024> _sendBuffer{};
};

export struct PeerToPeerState final {
    std::string _host{};
    uint16_t _port{};
    uint64_t _sum{};
};

}  // namespace tire::sproto
