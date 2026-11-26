module;

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string_view>

export module client : sessiondef;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };
constexpr auto kKeepaliveDelayMilliseconds = uint64_t{ 250 };

struct ClientSessionCompletion {
    std::mutex _mutex{};
    std::condition_variable _condition{};
    bool _finished{ false };
};

enum class NetSessionState {
    CONNECTING,
    SENDING_HANDSHAKE,
    RECEIVING_HANDSHAKE,
    KEEPALIVE_DELAY,
    SENDING_KEEPALIVE,
    RECEIVING_KEEPALIVE,
    COMPLETE,
    FAILED,
    TRANSPORT_FAILED
};

}  // namespace tire
