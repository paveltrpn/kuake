module;

#include <cstdint>
#include <string_view>

export module client : sessiondef;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };
constexpr auto kKeepaliveDelayMilliseconds = uint64_t{ 250 };

}  // namespace tire
