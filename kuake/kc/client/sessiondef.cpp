module;

#include <cstdint>
#include <string_view>

export module client : sessiondef;

namespace tire {

constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
constexpr auto d_serverPort = uint16_t{ 45454 };
constexpr auto d_keepaliveDelayMilliseconds = uint64_t{ 250 };

}  // namespace tire
