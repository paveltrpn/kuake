module;

#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

export module common : converters;

import algebra;

namespace tire {

export auto toLittle16( uint16_t n ) -> uint16_t {
    if constexpr ( std::endian::native == std::endian::big ) {
        return std::byteswap( n );
    } else {
        return n;
    }
}

export auto toLittle32( uint32_t n ) -> uint32_t {
    if constexpr ( std::endian::native == std::endian::big ) {
        return std::byteswap( n );
    } else {
        return n;
    }
}

export auto toHexString( uint8_t value ) -> std::string {
    //
    return std::format( "0x{:02x}", static_cast<uint32_t>( value ) );
}

export auto toHexString( uint16_t value ) -> std::string {
    //
    return std::format( "0x{:04x}", value );
}

export auto toHexString( uint32_t value ) -> std::string {
    //
    return std::format( "0x{:08x}", value );
}

export auto toHexString( uint64_t value ) -> std::string {
    //
    return std::format( "0x{:016x}", value );
}

export auto toHexString( std::span<const std::byte> data ) -> std::string {
    auto result = std::string{};
    result.reserve( data.size() * 2U );

    for ( const auto element : data ) {
        result += std::format( "{:02x}", std::to_integer<uint8_t>( element ) );
    }

    return result;
}

export [[nodiscard]] auto unsignedValue( float value, double maximum ) -> std::optional<uint32_t> {
    const auto wideValue = static_cast<double>( value );
    if ( !std::isfinite( value ) || std::trunc( wideValue ) != wideValue || wideValue < 0.0 ||
         wideValue > maximum ) {
        return std::nullopt;
    }
    return static_cast<uint32_t>( wideValue );
}

export [[nodiscard]] auto int32Value( float value ) -> std::optional<int32_t> {
    const auto wideValue = static_cast<double>( value );
    if ( !std::isfinite( value ) || wideValue < static_cast<double>( std::numeric_limits<int32_t>::lowest() ) ||
         wideValue > static_cast<double>( std::numeric_limits<int32_t>::max() ) ) {
        return std::nullopt;
    }

    return static_cast<int32_t>( value );
}

export [[nodiscard]] auto parseFloatValue( std::string_view text ) -> std::optional<float> {
    while ( !text.empty() && std::isspace( static_cast<unsigned char>( text.front() ) ) != 0 ) {
        text.remove_prefix( 1 );
    }
    while ( !text.empty() && std::isspace( static_cast<unsigned char>( text.back() ) ) != 0 ) {
        text.remove_suffix( 1 );
    }

    if ( text.empty() ) {
        return std::nullopt;
    }

    auto value = 0.0f;
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto result = std::from_chars( begin, end, value, std::chars_format::general );
    if ( result.ec != std::errc{} || result.ptr != end || !std::isfinite( value ) ) {
        return std::nullopt;
    }

    return value;
}

export [[nodiscard]] auto parseVectorValue( std::string_view text ) -> std::optional<algebra::vector3f> {
    auto value = algebra::vector3f{};
    auto cursor = size_t{};

    const auto skipWhitespace = [&text, &cursor]() -> void {
        while ( cursor < text.size() && std::isspace( static_cast<unsigned char>( text[cursor] ) ) != 0 ) {
            ++cursor;
        }
    };

    for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
        skipWhitespace();
        if ( cursor >= text.size() ) {
            return std::nullopt;
        }

        const auto* begin = text.data() + cursor;
        const auto* end = text.data() + text.size();
        const auto result = std::from_chars( begin, end, value[i], std::chars_format::general );
        if ( result.ec != std::errc{} || result.ptr == begin || !std::isfinite( value[i] ) ) {
            return std::nullopt;
        }

        cursor = static_cast<size_t>( result.ptr - text.data() );
    }

    skipWhitespace();
    if ( cursor != text.size() ) {
        return std::nullopt;
    }

    return value;
}

}  // namespace tire
