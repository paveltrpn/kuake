module;

#include <cstdint>
#include <fstream>
#include <format>
#include <array>
#include <string_view>

#define TGA_HEADER_SIZE 18

/* sections */
#define TGA_IMAGE_ID 0x01
#define TGA_IMAGE_INFO 0x02
#define TGA_IMAGE_DATA 0x04
#define TGA_COLOR_MAP 0x08

/* color format */
#define TGA_RGB 0x20
#define TGA_BGR 0x40

/* orientation */
#define TGA_BOTTOM 0x0
#define TGA_TOP 0x1
#define TGA_LEFT 0x0
#define TGA_RIGHT 0x1

/* image types */
#define TGA_IMGTYPE_NOIMAGE 0
#define TGA_IMGTYPE_UNCOMP_CMAP 1
#define TGA_IMGTYPE_UNCOMP_TRUEC 2
#define TGA_IMGTYPE_UNCOMP_BW 3
#define TGA_IMGTYPE_RLE_CMAP 9
#define TGA_IMGTYPE_RLE_TRUEC 10
#define TGA_IMGTYPE_RLE_BW 11

#define TGA_IMGTYPE_CMAP_FLAG 0x1
#define TGA_IMGTYPE_TRUEC_FLAG 0x2
#define TGA_IMGTYPE_BW_FLAG 0x3

export module image : tga;

import : image;
import log;

namespace tire {

export enum class TgaCompress { NONE = 2, RLE = 10 };

export struct STGAHeader {
    uint8_t identsize;
    uint8_t colorMapType;
    uint8_t imageType;
    uint16_t colorMapStart;
    uint16_t colorMapLength;
    uint8_t colorMapBits;
    uint16_t xstart;
    uint16_t ystart;
    uint16_t width;
    uint16_t height;
    // NOTE: bit per pixel, not channels count.
    uint8_t bits;
    uint8_t descriptor;
};

// ============================================================================
// ======================= Tga ================================================
// ============================================================================

export struct Tga final : Image {
    Tga( std::string_view fname );
};

Tga::Tga( std::string_view fname ) {
    uint8_t color[4] = { 0, 0, 0, 255 };

    uint8_t blockInfo{}, isPacked{};
    uint32_t numPixels{};

    size_t i{};
    size_t k{};

    // Open file.
    std::ifstream _fileStream;
    _fileStream.open( std::string{ fname }, std::ifstream::binary );
    if ( !_fileStream ) {
        throw std::runtime_error( std::format( "tga file \"{}\" not found", std::string{ fname } ) );
    }

    // Read header.
    STGAHeader header{};
    std::array<std::byte, TGA_HEADER_SIZE> headerRaw{};
    _fileStream.read( reinterpret_cast<char*>( &headerRaw ), TGA_HEADER_SIZE );
    header.identsize = static_cast<uint8_t>( headerRaw[0] );
    header.colorMapType = static_cast<uint8_t>( headerRaw[1] );
    header.imageType = static_cast<uint8_t>( headerRaw[2] );
    header.colorMapStart = static_cast<uint8_t>( headerRaw[3] ) + static_cast<uint16_t>( headerRaw[4] ) * 256;
    header.colorMapLength = static_cast<uint8_t>( headerRaw[5] ) + static_cast<uint16_t>( headerRaw[6] ) * 256;
    header.colorMapBits = static_cast<uint8_t>( headerRaw[7] );
    header.xstart = static_cast<uint8_t>( headerRaw[8] ) + static_cast<uint16_t>( headerRaw[9] ) * 256;
    header.ystart = static_cast<uint8_t>( headerRaw[10] ) + static_cast<uint16_t>( headerRaw[11] ) * 256;
    header.width = static_cast<uint8_t>( headerRaw[12] ) + static_cast<uint16_t>( headerRaw[13] ) * 256;
    header.height = static_cast<uint8_t>( headerRaw[14] ) + static_cast<uint16_t>( headerRaw[15] ) * 256;
    header.bits = static_cast<uint8_t>( headerRaw[16] );
    header.descriptor = static_cast<uint8_t>( headerRaw[17] );

    if ( ( header.bits != 24 ) && ( header.bits != 32 ) ) {
        throw std::runtime_error(
            std::format( "error read tga file it must be RGB or RGBA but have {} bpp!", header.bits ) );
    }

    // Only uncompressed or RLE compressed truecolor images are supported,
    // colormap and grayscale images are rejected.
    if ( ( header.imageType != static_cast<decltype( header.imageType )>( TgaCompress::NONE ) ) &&
         ( header.imageType != static_cast<decltype( header.imageType )>( TgaCompress::RLE ) ) ) {
        throw std::runtime_error(
            std::format( "tga file \"{}\" has unsupported image type {}, must be uncompressed or RLE truecolor",
                         std::string{ fname }, header.imageType ) );
    }

    // Read file body.
    _width = header.width;
    _height = header.height;

    // Actual image format.
    const auto availableComponents = header.bits / 8;

    // Always expand to RGBA image data, 24-bit files get alpha byte set
    // to 255 by the color array initializer above.
    _data = new uint8_t[header.width * header.height * components()];

    auto getByte = [&_fileStream, availableComponents]( uint8_t* c ) {
        // availableComponents can be == 3 or 4. Hence we read 4 bytes in 4-bytes array
        // or read 3 bytes and leave 4-th byte unused.
        _fileStream.read( reinterpret_cast<char*>( c ), availableComponents );
    };

    auto setByte = [this]( size_t i, uint8_t c[4] ) -> void {
        // TGA store pixel as BGRA, write it to decompressed
        // array as RGBA.
        _data[i * components() + 0] = c[2];
        _data[i * components() + 1] = c[1];
        _data[i * components() + 2] = c[0];
        _data[i * components() + 3] = c[3];
    };

    // Read TGA as non compressed data.
    if ( header.imageType == static_cast<decltype( header.imageType )>( TgaCompress::NONE ) ) {
        for ( i = 0; i < header.width * header.height; i++ ) {
            getByte( color );
            setByte( i, color );
        }
    }

    // Read RLE compressed TGA.
    if ( header.imageType == static_cast<decltype( header.imageType )>( TgaCompress::RLE ) ) {
        for ( i = 0; i < header.width * header.height; ) {
            _fileStream.read( reinterpret_cast<char*>( &blockInfo ), 1 );

            isPacked = blockInfo & 128;
            numPixels = blockInfo & 127;

            if ( isPacked ) {
                getByte( color );

                for ( k = 0; k < numPixels + 1; ++k ) {
                    setByte( i, color );
                    ++i;
                }
            } else {
                for ( k = 0; k < numPixels + 1; ++k ) {
                    getByte( color );
                    setByte( i, color );
                    ++i;
                }
            }
        }
    }

    _fileStream.close();
}

}  // namespace tire
