module;

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

export module common : sendbuffer;

namespace tire::common {

// ============================================================================
// ============= SendBuffer ===================================================
// ============================================================================

// Persistent fixed-capacity send buffer for the game plane: writes append
// in place, an overflown write is silently dropped and check() reports the
// overflow with a single call, data() exposes the written region as a span
// and flush() resets the write index for the next message. Wire encoding
// parity with the old msgcodec writers is required: little-endian uint32,
// float via bit_cast and strings with one trailing NUL byte.

export struct SendBuffer final {
    SendBuffer() = default;

    SendBuffer( const SendBuffer& ) = default;
    SendBuffer( SendBuffer&& ) = default;

    auto operator=( const SendBuffer& ) -> SendBuffer& = default;
    auto operator=( SendBuffer&& ) -> SendBuffer& = default;

    ~SendBuffer() = default;

    // Appends one byte, an overflown write is silently dropped.
    auto writeByte( uint8_t value ) -> void {
        if ( fits( 1 ) ) {
            _buffer[_index] = static_cast<std::byte>( value );
        }

        _index += 1;
    }

    // Appends a little-endian uint32, an overflown write is silently
    // dropped.
    auto writeUint32( uint32_t value ) -> void {
        if ( fits( 4 ) ) {
            _buffer[_index] = static_cast<std::byte>( value & 0xffU );
            _buffer[_index + 1] = static_cast<std::byte>( ( value >> 8U ) & 0xffU );
            _buffer[_index + 2] = static_cast<std::byte>( ( value >> 16U ) & 0xffU );
            _buffer[_index + 3] = static_cast<std::byte>( ( value >> 24U ) & 0xffU );
        }

        _index += 4;
    }

    // Appends a float as a little-endian uint32 bit pattern, same wire
    // layout as the old msgcodec writers.
    auto writeFloat( float value ) -> void {
        //
        writeUint32( std::bit_cast<uint32_t>( value ) );
    }

    // Appends the string characters plus one trailing NUL byte, an
    // overflown write is silently dropped as a whole.
    auto writeString( std::string_view value ) -> void {
        if ( fits( value.size() + 1 ) ) {
            for ( const auto character : value ) {
                _buffer[_index] = static_cast<std::byte>( character );
                ++_index;
            }

            _buffer[_index] = static_cast<std::byte>( 0 );
            ++_index;
        } else {
            _index += value.size() + 1;
        }
    }

    // True while the write index did not overflow the capacity.
    [[nodiscard]]
    auto check() const -> bool {
        //
        return _index <= _capacity;
    }

    // Span over the bytes written since the last flush, clamped to the
    // capacity when the write index has overflown.
    [[nodiscard]]
    auto data() const -> std::span<const std::byte> {
        //
        return std::span<const std::byte>{ _buffer.data(), std::min( _index, _capacity ) };
    }

    // Number of bytes available in data() since the last flush.
    [[nodiscard]]
    auto size() const -> size_t {
        //
        return std::min( _index, _capacity );
    }

    // Resets the write index, the buffer content stays untouched.
    auto flush() -> void {
        //
        _index = 0;
    }

private:
    // True when the buffer can hold the given number of extra bytes.
    [[nodiscard]]
    auto fits( size_t bytes ) const noexcept -> bool {
        //
        return ( _index + bytes ) <= _capacity;
    }

private:
    static constexpr size_t _capacity{ 1024 };

    std::array<std::byte, _capacity> _buffer{};

    // Write cursor after the last written byte, it may exceed the capacity
    // after an overflown write.
    size_t _index{ 0 };
};

}  // namespace tire::common
