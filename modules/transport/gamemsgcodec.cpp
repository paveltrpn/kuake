module;

#include <vector>
#include <span>
#include <cstdint>
#include <expected>

export module transport : gamemsgcodec;

namespace tire {

export enum class GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3
};

export enum class ParseError : uint8_t {
    //
    Success = 0,
    InsufficientData,
    InvalidMessageType,
    MalformedPayload
};

export struct GameMsgCodec final {
    GameMsgCodec() = delete;

    static auto writeUint32( std::vector<std::byte>& out, uint32_t value ) -> void {
        out.push_back( static_cast<std::byte>( value & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 8U ) & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 16U ) & 0xffU ) );
        out.push_back( static_cast<std::byte>( ( value >> 24U ) & 0xffU ) );
    }

    static auto writeFloat( std::vector<std::byte>& out, float value ) -> void {
        writeUint32( out, std::bit_cast<uint32_t>( value ) );
    }

    static auto readUint32( std::span<const std::byte> in, size_t offset ) -> std::expected<uint32_t, ParseError> {
        if ( ( offset + 4 ) > in.size() ) {
            return std::unexpected( ParseError::InsufficientData );
        }
        const auto value = static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset] ) ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 1] ) ) << 8U ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 2] ) ) << 16U ) |
                           ( static_cast<uint32_t>( std::to_integer<uint32_t>( in[offset + 3] ) ) << 24U );
        return value;
    }

    static auto readFloat( std::span<const std::byte> in, size_t offset ) -> std::expected<float, ParseError> {
        const auto raw = readUint32( in, offset );
        if ( !raw ) {
            return std::unexpected( raw.error() );
        }
        return std::bit_cast<float>( *raw );
    }
};

}  // namespace tire
