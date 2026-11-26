module;

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

export module transport : keepalive;

import : gamemsgcodec;

namespace tire {

// Keepalive wire protocol shared by the kc client and the ks server.

// Typed keepalive frame: one GameMsgType byte followed by the sender's time
// reading as a little-endian float (ironwail time echo parity: clc_move sends
// cl.mtime[0] so the server can get ping times).
export auto keepalivePayload( float time ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( 5 );

    payload.push_back( static_cast<std::byte>( GameMsgType::KEEPALIVE ) );
    GameMsgCodec::writeFloat( payload, time );

    return payload;
}

// Parses a typed keepalive frame; anything but [KEEPALIVE][float] is a
// protocol error for the session state that expects it.
export auto parseKeepalive( std::span<const std::byte> payload ) -> std::expected<float, ParseError> {
    if ( payload.empty() ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

    if ( type != GameMsgType::KEEPALIVE ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    return GameMsgCodec::readFloat( payload, 1 );
}

}  // namespace tire
