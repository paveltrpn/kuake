module;

#include <cstdint>
#include <string_view>

export module protocol : simple;

// NOTE: Simple protocol. Exist just to get things work somehow.
namespace tire::sproto {

export constexpr int kSIGNONS{ 4 };

export constexpr auto kHandshakeMagic = std::string_view{ "QUAKE" };
export constexpr auto kHandshakeProtocolVersion = uint8_t{ 3 };
export constexpr auto kHandshakeVersionMismatchReason = std::string_view{ "Incompatible version." };

export enum class HandshakeCode : uint8_t {
    //
    CONNECT = 0x01,
    ACCEPT = 0x81,
    REJECT = 0x82,
};

export enum SignonEnum {
    //
    ALONE = 1,
    SPAWNED
};

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    HANDSHAKE = 4,
};

// ============================================================================
// ============== ClientState =================================================
// ============================================================================

struct ClientState final {
    int _signonState{};
};

}  // namespace tire::sproto
