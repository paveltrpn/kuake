module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <stdexcept>
#include <vector>

export module fileres : quakeimage;

import image;

namespace tire {

// Palette lump file size in bytes.
constexpr auto d_maxPaletteLumpSize = int32_t{ 768 };

//
using paletteLumpType = std::array<std::byte, d_maxPaletteLumpSize>;

// Palette indices >= fullbrightStart ignore lighting (fullbright colors),
// mirrors FULLBRIGHT_START in the reference. Reserved for future mdl skin
// lighting work.
export constexpr auto d_fullbrightStart = uint8_t{ 224 };

// ============================================================================
// ======================= QuakeImage =============================================
// ============================================================================

// Quake 1 palette-indexed image, name refers to "Quake Image", not a Qt
// related class.
//
// Expands 768-byte palette indexed bytes to RGBA. The palette holds 256 RGB
// triplets, 3 bytes per entry, and is consumed by the expansion, not stored:
// QuakeImage is a pure expansion, consumers needing the palette at runtime (mdl
// skin remaps) pass it separately.
//
// Two source formats are accepted:
//
// - ".lmp" blob: 8-byte header holding two little-endian int32 width and
// height values followed by width * height palette indices.
//
//    - Raw pixels with explicit dimensions: bare palette indices, the BSP
// miptex level 0 and mdl skin format.
//
// Mandatory palette sanity check: indices 0-15 must be the standard Quake
// gray ramp, entry i must be (ramp[i], ramp[i], ramp[i]) from black at 0 up
// to (235, 235, 235) at 15. Malformed palettes and malformed or truncated
// lumps throw std::runtime_error.
export struct QuakeImage : public Image {
    // Construct from a ".lmp" blob: 8-byte header holding two little-endian
    // int32 width and height values followed by exactly width * height
    // palette indices. Truncated lumps are rejected, no silent truncation.
    //
    // Masked textures (Quake '{' prefixed ones) map palette index 255 to
    // transparent (alpha 0), all other indices expand to alpha 255.
    QuakeImage( std::vector<std::byte> data, const paletteLumpType& palette, bool masked = false );

    // Construct from raw palette indices with explicit dimensions, the BSP
    // miptex level 0 and mdl skin format. Trailing bytes beyond width *
    // height are ignored.
    //
    // Masked textures (Quake '{' prefixed ones) map palette index 255 to
    // transparent (alpha 0), all other indices expand to alpha 255.
    QuakeImage( int32_t width, int32_t height, std::vector<std::byte> pixels, const paletteLumpType& palette,
            bool masked = false );

    QuakeImage( const QuakeImage& other ) = default;
    QuakeImage( QuakeImage&& other ) noexcept = default;

    auto operator=( const QuakeImage& other ) -> QuakeImage& = default;
    auto operator=( QuakeImage&& other ) noexcept -> QuakeImage& = default;

    ~QuakeImage() = default;

private:
    // Palette sanity check: indices 0-15 must be the standard Quake gray
    // ramp, entry i is (ramp[i], ramp[i], ramp[i]). Throws
    // std::runtime_error naming the failing index with expected and actual
    // values.
    static auto checkPalette( const paletteLumpType& palette ) -> void {
        // Indices 0-15 must be the standard Quake gray ramp, entry i is
        // (ramp[i], ramp[i], ramp[i]).
        const auto ramp =
            std::array<uint8_t, 16>{ 0, 15, 31, 47, 63, 75, 91, 107, 123, 139, 155, 171, 187, 203, 219, 235 };

        for ( size_t i = 0; i < 16; ++i ) {
            const auto expected = ramp[i];
            const auto r = static_cast<uint8_t>( palette[i * 3 + 0] );
            const auto g = static_cast<uint8_t>( palette[i * 3 + 1] );
            const auto b = static_cast<uint8_t>( palette[i * 3 + 2] );

            if ( ( r != expected ) || ( g != expected ) || ( b != expected ) ) {
                throw std::runtime_error(
                    std::format( "qimage: bad palette, index {} must be ({}, {}, {}) but is ({}, {}, {})", i, expected,
                                 expected, expected, r, g, b ) );
            }
        }
    }

    // Expand palette indices to RGBA image data, per pixel the index selects
    // an RGB triplet from the palette and alpha is set to 255, or to 0 for
    // index 255 on masked textures.
    auto expand( int32_t width, int32_t height, const std::byte* pixels, const paletteLumpType& palette, bool masked )
        -> void;
};

QuakeImage::QuakeImage( std::vector<std::byte> data, const paletteLumpType& palette, bool masked ) {
    checkPalette( palette );

    constexpr size_t lmpHeaderSize{ 8 };

    if ( data.size() < lmpHeaderSize ) {
        throw std::runtime_error( std::format( "qimage: truncated lump header: {} bytes, header requires {} bytes",
                                               data.size(), lmpHeaderSize ) );
    }

    // Little-endian host assumption, same as the reference LittleLong(x) TODO.
    int32_t w{};
    int32_t h{};

    std::memcpy( &w, data.data(), sizeof( w ) );
    std::memcpy( &h, data.data() + sizeof( w ), sizeof( h ) );

    if ( ( w <= 0 ) || ( h <= 0 ) ) {
        throw std::runtime_error( std::format( "qimage: lump has non-positive dimensions {}x{}", w, h ) );
    }

    const auto pixelCount = static_cast<size_t>( w ) * static_cast<size_t>( h );

    if ( data.size() != lmpHeaderSize + pixelCount ) {
        throw std::runtime_error( std::format( "qimage: lump size {} does not match {}x{} image, expected {} bytes",
                                               data.size(), w, h, lmpHeaderSize + pixelCount ) );
    }

    expand( w, h, data.data() + lmpHeaderSize, palette, masked );
}

QuakeImage::QuakeImage( int32_t width, int32_t height, std::vector<std::byte> pixels, const paletteLumpType& palette,
                bool masked ) {
    checkPalette( palette );

    if ( ( width <= 0 ) || ( height <= 0 ) ) {
        throw std::runtime_error( std::format( "qimage: non-positive dimensions {}x{}", width, height ) );
    }

    const auto pixelCount = static_cast<size_t>( width ) * static_cast<size_t>( height );

    if ( pixels.size() < pixelCount ) {
        throw std::runtime_error( std::format( "qimage: truncated pixel data: {} bytes, {}x{} image requires {} bytes",
                                               pixels.size(), width, height, pixelCount ) );
    }

    expand( width, height, pixels.data(), palette, masked );
}

auto QuakeImage::expand( int32_t width, int32_t height, const std::byte* pixels, const paletteLumpType& palette,
                     bool masked ) -> void {
    _width = width;
    _height = height;

    const auto pixelCount = static_cast<size_t>( width ) * static_cast<size_t>( height );
    const auto transparentIndex = std::numeric_limits<uint8_t>::max();
    const auto opaqueAlpha = std::numeric_limits<uint8_t>::max();

    _data.resize( pixelCount * components() );

    for ( size_t i = 0; i < pixelCount; ++i ) {
        const auto index = static_cast<size_t>( pixels[i] );
        const auto base = i * components();

        _data[base + 0] = static_cast<uint8_t>( palette[index * 3 + 0] );
        _data[base + 1] = static_cast<uint8_t>( palette[index * 3 + 1] );
        _data[base + 2] = static_cast<uint8_t>( palette[index * 3 + 2] );

        if ( masked && ( index == transparentIndex ) ) {
            _data[base + 3] = 0;
        } else {
            _data[base + 3] = opaqueAlpha;
        }
    }
}

}  // namespace tire
