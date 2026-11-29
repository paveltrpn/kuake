module;

#include <atomic>
#include <cstdint>
#include <coroutine>
#include <cstddef>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <uv.h>

export module transport : tcpframe;

namespace tire {

export enum class FrameStatus {
    //
    OK,
    OVERSIZED,
    PARTIAL_EOF
};

export struct FrameDecodeResult {
    FrameStatus _status{ FrameStatus::OK };
    std::vector<std::vector<std::byte>> _messages{};
};

// ======================================================================================
// ==================== TcpFrameCodec ===================================================
// ======================================================================================

// Encodes payloads with a 32-bit big-endian length prefix and decodes complete frames
// from a TCP byte stream, buffering partial input and rejecting oversized payloads.
export struct TcpFrameCodec {
    explicit TcpFrameCodec( size_t maximumPayload = _defaultMaximumPayload );

    auto push( const std::byte* data, size_t size ) -> FrameDecodeResult;
    auto push( const std::vector<std::byte>& data ) -> FrameDecodeResult;

    [[nodiscard]]
    auto endOfStream() const noexcept -> FrameStatus;

    auto reset() -> void;

    static auto encode( const std::vector<std::byte>& payload ) -> std::vector<std::byte>;

public:
    static constexpr size_t _defaultMaximumPayload{ 1024 * 1024 };
    static constexpr size_t _prefixSize{ 4 };

private:
    size_t _maximumPayload;
    std::vector<std::byte> _buffer{};
};

TcpFrameCodec::TcpFrameCodec( size_t maximumPayload )
    : _maximumPayload{ maximumPayload } {
}

auto TcpFrameCodec::push( const std::byte* data, size_t size ) -> FrameDecodeResult {
    FrameDecodeResult result{};

    if ( size != 0 ) {
        _buffer.insert( _buffer.cend(), data, data + size );
    }

    size_t offset{ 0 };
    while ( _buffer.size() - offset >= _prefixSize ) {
        const auto payloadSize{ ( std::to_integer<uint32_t>( _buffer[offset] ) << 24U ) |
                                ( std::to_integer<uint32_t>( _buffer[offset + 1] ) << 16U ) |
                                ( std::to_integer<uint32_t>( _buffer[offset + 2] ) << 8U ) |
                                std::to_integer<uint32_t>( _buffer[offset + 3] ) };

        if ( payloadSize > _maximumPayload ) {
            reset();
            result._status = FrameStatus::OVERSIZED;
            return result;
        }

        const auto available{ _buffer.size() - offset - _prefixSize };
        if ( payloadSize > available ) {
            break;
        }

        const auto* payloadBegin{ _buffer.data() + offset + _prefixSize };
        result._messages.emplace_back( payloadBegin, payloadBegin + payloadSize );
        offset += _prefixSize + payloadSize;
    }

    if ( offset != 0 ) {
        _buffer.erase( _buffer.cbegin(), _buffer.cbegin() + static_cast<std::ptrdiff_t>( offset ) );
    }

    return result;
}

auto TcpFrameCodec::push( const std::vector<std::byte>& data ) -> FrameDecodeResult {
    return push( data.data(), data.size() );
}

auto TcpFrameCodec::endOfStream() const noexcept -> FrameStatus {
    if ( _buffer.empty() ) {
        return FrameStatus::OK;
    }

    return FrameStatus::PARTIAL_EOF;
}

auto TcpFrameCodec::reset() -> void {
    _buffer.clear();
}

auto TcpFrameCodec::encode( const std::vector<std::byte>& payload ) -> std::vector<std::byte> {
    if ( payload.size() > std::numeric_limits<uint32_t>::max() ) {
        throw std::length_error{ "Frame payload exceeds 32-bit length prefix" };
    }

    const auto payloadSize{ static_cast<uint32_t>( payload.size() ) };

    std::vector<std::byte> encoded{ static_cast<std::byte>( ( payloadSize >> 24U ) & 0xffU ),
                                    static_cast<std::byte>( ( payloadSize >> 16U ) & 0xffU ),
                                    static_cast<std::byte>( ( payloadSize >> 8U ) & 0xffU ),
                                    static_cast<std::byte>( payloadSize & 0xffU ) };

    encoded.insert( encoded.cend(), payload.cbegin(), payload.cend() );

    return encoded;
}

}  // namespace tire
