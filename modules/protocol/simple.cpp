module;

#include <cstdint>
#include <vector>

export module protocol : simple;

namespace tire {

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    HANDSHAKE = 4,
};

}  // namespace tire
