module;

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

export module transport : keepalive;

import : msgcodec;

namespace tire {

// Keepalive wire protocol shared by the kc client and the ks server.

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

    return msgcodec::readFloat( payload, 1 );
}

}  // namespace tire
