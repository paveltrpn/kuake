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

export enum SendSignonEnum {
    PRESPAWN_DONE,        // 0 — ничего не ждём
    PRESPAWN_FLUSH = 1,   // 1 — в client->message лежит готовая порция, слить в сеть
    PRESPAWN_SIGNONBUFS,  // 2 — копировать signon-буферы в client->message
    PRESPAWN_SIGNONMSG,   // 3 — буферы кончились, дописать svc_signonnum 2
};

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    HANDSHAKE = 4,
};

}  // namespace tire::sproto
