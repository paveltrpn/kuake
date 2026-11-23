module;

#include <cstdint>
#include <vector>

export module transport : netquake;

namespace tire {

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
