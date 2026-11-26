module;

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

export module client : sessiondef;

import io;
import transport;
import log;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };
constexpr auto kPingDelayMilliseconds = uint64_t{ 250 };

constexpr auto kHandshakeFromKc = std::string_view{ "handshake_from_kc" };
constexpr auto kHelloFromKs = std::string_view{ "hello_from_ks" };
constexpr auto kPong = std::string_view{ "pong" };

auto toPayload( std::string_view message ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( message.size() );

    for ( const auto character : message ) {
        payload.push_back( static_cast<std::byte>( character ) );
    }

    return payload;
}

// Typed keepalive frame: one GameMsgType byte followed by the client's
// sysDoubleTime() reading as a little-endian float (ironwail clc_move time
// echo parity, so the server can get ping times).
auto keepalivePayload( float time ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 5 );

    payload.push_back( static_cast<std::byte>( GameMsgType::KEEPALIVE ) );
    GameMsgCodec::writeFloat( payload, time );

    return payload;
}

auto payloadToString( const std::vector<std::byte>& payload ) -> std::string {
    auto message = std::string{};
    message.reserve( payload.size() );

    for ( const auto byte : payload ) {
        message.push_back( static_cast<char>( byte ) );
    }

    return message;
}

struct ClientSessionCompletion {
    std::mutex _mutex{};
    std::condition_variable _condition{};
    bool _finished{ false };
};

enum class NetSessionState {
    CONNECTING,
    SENDING_HANDSHAKE,
    RECEIVING_HANDSHAKE,
    PING_DELAY,
    SENDING_PING,
    RECEIVING_PONG,
    COMPLETE,
    FAILED,
    TRANSPORT_FAILED
};

}  // namespace tire
