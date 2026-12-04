module;

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

export module common : converters;

namespace tire {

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

}  // namespace tire
