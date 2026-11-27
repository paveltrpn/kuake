module;

#include <cstdint>
#include <string_view>

export module client : sessiondef;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };
constexpr auto kKeepaliveDelayMilliseconds = uint64_t{ 250 };

// Client side of the Ironwail-style control handshake, endpoint owned by
// design: the client sends [HANDSHAKE][CONNECT]["QUAKE" + NUL][version], the
// server answers with either [HANDSHAKE][ACCEPT] or [HANDSHAKE][REJECT]
// [reason + NUL]. Duplicated version constants are intentional, a skew
// between client and server is exactly what the negotiation catches.

constexpr auto kHandshakeMagic = std::string_view{ "QUAKE" };

constexpr auto kHandshakeProtocolVersion = uint8_t{ 3 };

enum class HandshakeCode : uint8_t {
    //
    CONNECT = 0x01,
    ACCEPT = 0x81,
    REJECT = 0x82,
};

}  // namespace tire
