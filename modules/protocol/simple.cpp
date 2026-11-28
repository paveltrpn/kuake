module;

#include <cstddef>
#include <cstdint>

export module protocol : simple;

import common;

// NOTE: Simple protocol. Exist just to get things work somehow.
namespace tire::sproto {

export constexpr auto d_signOns = int32_t{ 4 };

// Keepalive discriminator inside a SNAPSHOT body, written and read as a
// little-endian uint32, the wire mark bytes are 07 07 06 06.
export constexpr auto d_keepaliveMark = uint32_t{ 0x06060707U };
export constexpr auto d_keepaliveDelayMilliseconds = uint64_t{ 250 };

export enum SignonEnum {
    //
    ALONE = 1,
    SENT,
    SPAWNED
};

export constexpr auto d_sigonSpawnMe = uint32_t{ 1 };
export constexpr auto d_sigonKickMe = uint32_t{ 2 };
export constexpr auto d_sigonSpawnAccepted = uint32_t{ 3 };

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    SIGNON = 4,
};

// ============================================================================
// ============== ClientState =================================================
// ============================================================================

export struct ClientState final {
    // Signon state machine: ALONE before the spawn-me request is queued,
    // SENT while the client waits for the server reply, SPAWNED once the
    // server accepted the spawn; a failed queue attempt stays ALONE and
    // retries on the next frame.
    SignonEnum _signonState{ SignonEnum::ALONE };

    // Time reading of the last keepalive received from the server (cl.mtime[0]
    // parity); only the game loop writes it.
    float _lastKeepaliveTime{};

    // Time reading of the last keepalive sent to the server; the game loop
    // paces the next send against it.
    float _lastKeepaliveSentTime{};

    // Total keepalives received from the server, for the console keepalive
    // billboard counter.
    size_t _keepaliveCount{};

    // Guards the one-shot terminal session failure log.
    bool _failureLogged{ false };

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer _sendBuffer{};
};

}  // namespace tire::sproto
