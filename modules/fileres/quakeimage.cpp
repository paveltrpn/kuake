module;

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

export module fileres : quakeimage;

import image;

import : palette;

namespace tire {

// ============================================================================
// ======================= QuakeImage =============================================
// ============================================================================

// Quake 1 palette-indexed image, name refers to "Quake Image", not a Qt
// related class.
//
// Expands palette-indexed bytes to RGBA through a shared Palette. The palette
// holds 256 RGB triplets, 3 bytes per entry.
//
// Two source formats are accepted:
//
// - ".lmp" blob: 8-byte header holding two little-endian int32 width and
// height values followed by width * height palette indices.
//
//    - Raw pixels with explicit dimensions: bare palette indices, the BSP
// miptex level 0 and mdl skin format.
export struct QuakeImage : public Image {
    // Construct from a ".lmp" blob: 8-byte header holding two little-endian
    // int32 width and height values followed by exactly width * height
    // palette indices. Truncated lumps are rejected, no silent truncation.
    //
    // Masked textures (Quake '{' prefixed ones) map palette index 255 to
    // transparent (alpha 0), all other indices expand to alpha 255.
    QuakeImage( std::vector<std::byte> data, std::shared_ptr<Palette> palette, bool masked = false );

    // Construct from raw palette indices with explicit dimensions, the BSP
    // miptex level 0 and mdl skin format. Trailing bytes beyond width *
    // height are ignored.
    //
    // Masked textures (Quake '{' prefixed ones) map palette index 255 to
    // transparent (alpha 0), all other indices expand to alpha 255.
    QuakeImage( int32_t width, int32_t height, std::vector<std::byte> pixels, std::shared_ptr<Palette> palette,
            bool masked = false );

    QuakeImage( const QuakeImage& other ) = default;
    QuakeImage( QuakeImage&& other ) noexcept = default;

    auto operator=( const QuakeImage& other ) -> QuakeImage& = default;
    auto operator=( QuakeImage&& other ) noexcept -> QuakeImage& = default;

    ~QuakeImage() = default;

private:
    // Expand palette indices to RGBA image data, per pixel the index selects
    // an RGB triplet from the palette and alpha is set to 255, or to 0 for
    // index 255 on masked textures.
    auto expand( int32_t width, int32_t height, const std::byte* pixels, bool masked ) -> void;

private:
    std::shared_ptr<Palette> _palette{};
};

QuakeImage::QuakeImage( std::vector<std::byte> data, std::shared_ptr<Palette> palette, bool masked )
    : _palette{ std::move( palette ) } {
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

    expand( w, h, data.data() + lmpHeaderSize, masked );
}

QuakeImage::QuakeImage( int32_t width, int32_t height, std::vector<std::byte> pixels, std::shared_ptr<Palette> palette,
                        bool masked )
    : _palette{ std::move( palette ) } {
    if ( ( width <= 0 ) || ( height <= 0 ) ) {
        throw std::runtime_error( std::format( "qimage: non-positive dimensions {}x{}", width, height ) );
    }

    const auto pixelCount = static_cast<size_t>( width ) * static_cast<size_t>( height );

    if ( pixels.size() < pixelCount ) {
        throw std::runtime_error( std::format( "qimage: truncated pixel data: {} bytes, {}x{} image requires {} bytes",
                                               pixels.size(), width, height, pixelCount ) );
    }

    expand( width, height, pixels.data(), masked );
}

auto QuakeImage::expand( int32_t width, int32_t height, const std::byte* pixels, bool masked ) -> void {
    _width = width;
    _height = height;

    const auto pixelCount = static_cast<size_t>( width ) * static_cast<size_t>( height );
    const auto palette = _palette->data();
    const auto opaqueAlpha = std::numeric_limits<uint8_t>::max();

    _data.resize( pixelCount * components() );

    for ( size_t i = 0; i < pixelCount; ++i ) {
        const auto index = static_cast<size_t>( pixels[i] );
        const auto base = i * components();

        _data[base + 0] = static_cast<uint8_t>( palette[index * 3 + 0] );
        _data[base + 1] = static_cast<uint8_t>( palette[index * 3 + 1] );
        _data[base + 2] = static_cast<uint8_t>( palette[index * 3 + 2] );

        if ( masked && ( index == d_transparentPaletteIndex ) ) {
            _data[base + 3] = 0;
        } else {
            _data[base + 3] = opaqueAlpha;
        }
    }
}

}  // namespace tire
