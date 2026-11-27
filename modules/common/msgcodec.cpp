module;

#include <bit>
#include <span>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

export module common : msgcodec;

namespace tire {

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    HANDSHAKE = 4,
};

export enum class ParseError : uint8_t {
    //
    Success = 0,
    InsufficientData,
    InvalidMessageType,
    MalformedPayload
};

}  // namespace tire

namespace tire::msgcodec {

export auto readUint32( std::span<const std::byte> in, size_t offset ) -> std::expected<uint32_t, ParseError> {
    if ( ( offset + 4 ) > in.size() ) {
        return std::unexpected( ParseError::InsufficientData );
    }
    const auto value = static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset] ) ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 1] ) ) << 8U ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 2] ) ) << 16U ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 3] ) ) << 24U );
    return value;
}

export auto readFloat( std::span<const std::byte> in, size_t offset ) -> std::expected<float, ParseError> {
    const auto raw = readUint32( in, offset );
    if ( !raw ) {
        return std::unexpected( raw.error() );
    }
    return std::bit_cast<float>( *raw );
}

export auto readUint8( std::span<const std::byte> in, size_t offset ) -> std::expected<uint8_t, ParseError> {
    if ( ( offset + 1 ) > in.size() ) {
        return std::unexpected( ParseError::InsufficientData );
    }
    return std::to_integer<uint8_t>( in[offset] );
}

export auto readString( std::span<const std::byte> in, size_t offset ) -> std::expected<std::string, ParseError> {
    if ( offset > in.size() ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    auto message = std::string{};

    for ( auto index = offset; index < in.size(); ++index ) {
        const auto character = std::to_integer<char>( in[index] );

        if ( character == '\0' ) {
            return message;
        }

        message.push_back( character );
    }

    return std::unexpected( ParseError::MalformedPayload );
}

}  // namespace tire::msgcodec
