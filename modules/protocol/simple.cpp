module;

#include <cstddef>
#include <cstdint>

export module protocol : simple;

import common;

// NOTE: Simple protocol. Exist just to get things work somehow.
namespace tire::sproto {

export constexpr int kSIGNONS{ 4 };

export enum SignonEnum {
    //
    ALONE = 1,
    SPAWNED
};

export uint32_t kSigonSpawnMe{ 1 };
export uint32_t kSigonKickMe{ 2 };
export uint32_t kSigonSpawnAccepted{ 3 };

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    SIGNON = 4,
};

// ============================================================================
// ============== ClientState =================================================
// ============================================================================

export struct ClientState final {
    // Send-once guard for the signon spawn-me request; a non-zero trySend
    // keeps it false and the next frame retries.
    bool _spawnMeSent{ false };

    SignonEnum _signonState{ SignonEnum::ALONE };

    // Time reading of the last keepalive received from the server (cl.mtime[0]
    // parity); only the game loop writes it.
    float _lastKeepaliveTime{};

    // Time reading of the last keepalive sent to the server; the game loop
    // paces the next send against it.
    float _lastKeepaliveSentTime{};

    // Total keepalives received from the server, for the log counter.
    size_t _keepaliveCount{};

    // Guards the one-shot terminal session failure log.
    bool _failureLogged{ false };

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer _sendBuffer{};
};

}  // namespace tire::sproto
