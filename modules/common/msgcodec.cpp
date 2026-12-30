module;

#include <bit>
#include <vector>
#include <span>
#include <cstdint>
#include <utility>
#include <string>
#include <string_view>

export module common : msgcodec;

namespace tire::msgcodec {

export auto writeUint32( std::vector<std::byte>& out, uint32_t value ) -> void {
    out.push_back( static_cast<std::byte>( value & 0xffU ) );
    out.push_back( static_cast<std::byte>( ( value >> 8U ) & 0xffU ) );
    out.push_back( static_cast<std::byte>( ( value >> 16U ) & 0xffU ) );
    out.push_back( static_cast<std::byte>( ( value >> 24U ) & 0xffU ) );
}

export auto writeFloat( std::vector<std::byte>& out, float value ) -> void {
    writeUint32( out, std::bit_cast<uint32_t>( value ) );
}

export auto writeByte( std::vector<std::byte>& out, uint8_t value ) -> void {
    out.push_back( static_cast<std::byte>( value ) );
}

export auto readUint32( std::span<const std::byte> in, size_t offset ) -> std::pair<uint32_t, size_t> {
    if ( offset > in.size() || ( in.size() - offset ) < 4 ) {
        return { {}, 0 };
    }

    const auto value = static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset] ) ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 1] ) ) << 8U ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 2] ) ) << 16U ) |
                       ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 3] ) ) << 24U );

    return { value, 4 };
}

export auto readFloat( std::span<const std::byte> in, size_t offset ) -> std::pair<float, size_t> {
    const auto [raw, consumed] = readUint32( in, offset );

    return { std::bit_cast<float>( raw ), consumed };
}

export auto readUint8( std::span<const std::byte> in, size_t offset ) -> std::pair<uint8_t, size_t> {
    if ( offset >= in.size() ) {
        return { {}, 0 };
    }

    return { std::to_integer<uint8_t>( in[offset] ), 1 };
}

export auto writeString( std::vector<std::byte>& out, std::string_view value ) -> void {
    for ( const auto character : value ) {
        out.push_back( static_cast<std::byte>( character ) );
    }

    out.push_back( static_cast<std::byte>( 0 ) );
}

export auto readString( std::span<const std::byte> in, size_t offset ) -> std::pair<std::string, size_t> {
    if ( offset >= in.size() ) {
        return { {}, 0 };
    }

    auto message = std::string{};

    for ( auto index = offset; index < in.size(); ++index ) {
        const auto character = std::to_integer<char>( in[index] );

        if ( character == '\0' ) {
            return { message, index - offset + 1 };
        }

        message.push_back( character );
    }

    return { {}, 0 };
}

}  // namespace tire::msgcodec
