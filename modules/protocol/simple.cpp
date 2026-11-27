module;

#include <cstdint>

export module protocol : simple;

// NOTE: Simple protocol. Exist just to get things work somehow.
namespace tire::sproto {

export constexpr int kSIGNONS{ 4 };

enum SendSignonEnum {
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
