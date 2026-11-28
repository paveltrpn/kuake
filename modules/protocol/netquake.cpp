module;

#include <cstdint>
#include <vector>

export module protocol : netquake;

namespace tire {

export enum SendSignonEnum {
    PRESPAWN_DONE,        // 0 — ничего не ждём
    PRESPAWN_FLUSH = 1,   // 1 — в client->message лежит готовая порция, слить в сеть
    PRESPAWN_SIGNONBUFS,  // 2 — копировать signon-буферы в client->message
    PRESPAWN_SIGNONMSG,   // 3 — буферы кончились, дописать svc_signonnum 2
};

export struct MsgHeaderCtrlSct {
    int16_t _type;
    int16_t _length;
    std::vector<std::byte> message;
};

export struct MsgHeaderGameSct {
    int16_t _type;
    int16_t _length;
    int32_t _order;
    std::vector<std::byte> message;
};

}  // namespace tire
