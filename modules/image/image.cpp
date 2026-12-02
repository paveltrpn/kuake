module;

#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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

export module image : image;

import log;

import : rgbaimage;
import : color;

namespace tire {

enum class TgaCompress { NONE = 2, RLE = 10 };

struct STGAHeader {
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
// ======================= Image ==============================================
// ============================================================================

export struct Image : public RGBAImage {
    Image() = default;

    // Init width*height*4 bitfield and fill it neutral grey.
    Image( int32_t width, int32_t height );

    // Init width*height*4 bitfield and fill it with color.
    Image( int32_t width, int32_t height, const Colori& dc );

    // Grab a "pixels" array and init a RGBA image by it. Accepted sizes are
    // width*height*4 (RGBA as is), width*height (monochrome, expanded) and
    // width*height*3 (RGB, expanded), any other size silently fills with
    // neutral grey.
    Image( int32_t width, int32_t height, std::vector<uint8_t> pixels );

    // Load image from file (expand it ot RGBA i needed).
    explicit Image( const std::string& fname );

    Image( const Image& other ) = default;
    Image( Image&& other ) noexcept = default;

    auto operator=( const Image& other ) -> Image& = default;
    auto operator=( Image&& other ) noexcept -> Image& = default;

    [[nodiscard]]
    auto width() const -> int override;

    [[nodiscard]]
    auto height() const -> int override;

    [[nodiscard]]
    auto data() const -> const uint8_t* override;

    [[nodiscard]]
    auto asPPM() const -> std::string;

    [[nodiscard]]
    auto asTGA() const -> std::string;

    auto writeToFile( const std::string& path ) const -> void;

    ~Image() = default;

private:
    auto readPpm( const std::string& path ) -> void;
    auto readTga( const std::string& path ) -> void;

    [[nodiscard]]
    auto fileExtension( const std::string& path ) const -> std::string;

protected:
    int _width{};
    int _height{};

    std::vector<uint8_t> _data{};
};

Image::Image( int32_t width, int32_t height, const Colori& dc )
    : _width{ width }
    , _height{ height } {
    _data.resize( _width * _height * components() );

    // Fill with provided default color.
    for ( int j = 0; j < _width * _height; j++ ) {
        size_t base = j * components();
        _data[base + 0] = dc.r();
        _data[base + 1] = dc.g();
        _data[base + 2] = dc.b();
        _data[base + 3] = dc.a();
    }
};

Image::Image( int32_t width, int32_t height, std::vector<uint8_t> pixels )
    : _width{ width }
    , _height{ height } {
    const auto pixelCount = static_cast<size_t>( _width ) * static_cast<size_t>( _height );

    if ( pixels.size() == pixelCount * components() ) {
        _data = std::move( pixels );
        return;
    }

    constexpr auto opaqueAlpha = uint8_t{ 255 };
    constexpr auto neutralGrey = uint8_t{ 128 };

    // Monochrome source, expand every byte to an opaque grey RGBA pixel.
    if ( pixels.size() == pixelCount ) {
        auto expanded = std::vector<uint8_t>{};
        expanded.reserve( pixelCount * components() );

        for ( size_t i = 0; i < pixelCount; ++i ) {
            const auto value = pixels[i];
            expanded.push_back( value );
            expanded.push_back( value );
            expanded.push_back( value );
            expanded.push_back( opaqueAlpha );
        }

        _data = std::move( expanded );

        return;
    }

    // RGB source, expand to RGBA with opaque alpha channel.
    if ( pixels.size() == pixelCount * 3 ) {
        auto expanded = std::vector<uint8_t>{};
        expanded.reserve( pixelCount * components() );

        for ( size_t i = 0; i < pixelCount; ++i ) {
            const auto base = i * 3;
            expanded.push_back( pixels[base + 0] );
            expanded.push_back( pixels[base + 1] );
            expanded.push_back( pixels[base + 2] );
            expanded.push_back( opaqueAlpha );
        }

        _data = std::move( expanded );

        return;
    }

    // Unexpected pixels size, silently fill the RGBA storage with neutral grey
    // and ignore pixels data.
    _data.resize( pixelCount * components() );

    for ( size_t i = 0; i < pixelCount; ++i ) {
        const auto base = i * components();
        _data[base + 0] = neutralGrey;
        _data[base + 1] = neutralGrey;
        _data[base + 2] = neutralGrey;
        _data[base + 3] = opaqueAlpha;
    }
};

Image::Image( const std::string& fname ) {
    const auto ext = fileExtension( fname );

    if ( ext == ".tga" ) {
        readTga( fname );
    } else if ( ext == ".ppm" ) {
        readPpm( fname );
    } else {
        throw std::runtime_error( std::format(
            "unsupported image file extension \"{}\" of file \"{}\", must be \".ppm\" or \".tga\"", ext, fname ) );
    }
}

auto Image::width() const -> int {
    //
    return _width;
};

auto Image::height() const -> int {
    //
    return _height;
};

auto Image::data() const -> const uint8_t* {
    //
    return _data.data();
};

auto Image::asPPM() const -> std::string {
    auto stream = std::stringstream{};

    // Write header.
    stream << "P3\n" << _width << ' ' << _height << "\n255\n";

    // Write body.
    for ( int j = 0; j < _width * _height; j++ ) {
        size_t base = j * components();
        const auto ir = static_cast<int>( _data[base + 0] );
        const auto ig = static_cast<int>( _data[base + 1] );
        const auto ib = static_cast<int>( _data[base + 2] );

        stream << ir << ' ' << ig << ' ' << ib << '\n';
    }

    stream.flush();

    return stream.str();
}

auto Image::asTGA() const -> std::string {
    auto stream = std::stringstream{};

    // Header fields, uncompressed truecolor image.
    const auto imageType = static_cast<uint8_t>( TgaCompress::NONE );
    const auto widthLow = static_cast<uint8_t>( _width & 0xFF );
    const auto widthHigh = static_cast<uint8_t>( ( _width >> 8 ) & 0xFF );
    const auto heightLow = static_cast<uint8_t>( _height & 0xFF );
    const auto heightHigh = static_cast<uint8_t>( ( _height >> 8 ) & 0xFF );
    const auto bits = static_cast<uint8_t>( bpp() );

    const auto header = std::array<uint8_t, TGA_HEADER_SIZE>{
        //
        0,                      // ident size
        0,                      // color map type
        imageType,              // image type
        0,         0,           // color map start
        0,         0,           // color map length
        0,                      // color map bits
        0,         0,           // x start
        0,         0,           // y start
        widthLow,  widthHigh,   // width
        heightLow, heightHigh,  // height
        bits,                   // bits per pixel
        0x28,                   // descriptor, top-to-bottom origin + 8 alpha bits
    };

    stream.write( reinterpret_cast<const char*>( header.data() ), TGA_HEADER_SIZE );

    // Write body, image data is stored as RGBA, TGA stores pixels as BGRA.
    const auto pixelCount = static_cast<size_t>( _width ) * static_cast<size_t>( _height );

    for ( size_t i = 0; i < pixelCount; ++i ) {
        const auto base = i * components();

        stream.put( static_cast<char>( _data[base + 2] ) );  // b
        stream.put( static_cast<char>( _data[base + 1] ) );  // g
        stream.put( static_cast<char>( _data[base + 0] ) );  // r
        stream.put( static_cast<char>( _data[base + 3] ) );  // a
    }

    stream.flush();

    return stream.str();
}

auto Image::writeToFile( const std::string& path ) const -> void {
    const auto filePath = std::filesystem::path{ path };
    const auto ext = fileExtension( path );

    if ( ( ext != ".ppm" ) && ( ext != ".tga" ) ) {
        throw std::runtime_error( std::format(
            "unsupported image file extension \"{}\" of file \"{}\", must be \".ppm\" or \".tga\"", ext, path ) );
    }

    if ( std::filesystem::exists( filePath ) ) {
        log::info( "trying to overwrite existing file \"{}\"", filePath.filename().string() );
    }

    std::ofstream file{ filePath.string(), std::ios::binary | std::ios::trunc };

    if ( ext == ".tga" ) {
        file << asTGA();
    } else {
        file << asPPM();
    }

    file.close();
}

auto Image::readPpm( const std::string& path ) -> void {
    // Open file.
    std::ifstream fileStream{ path };
    if ( !fileStream ) {
        throw std::runtime_error( std::format( "ppm file \"{}\" not found", path ) );
    }

    // Reads next whitespace separated token, '#' starts a comment
    // which spans until the end of line. Stream failures (end of file
    // included) manifest as empty token.
    auto nextToken = [&fileStream]() -> std::string {
        auto token = std::string{};
        char c{};

        while ( fileStream.get( c ) ) {
            if ( c == '#' ) {
                if ( !token.empty() ) {
                    // Do not swallow the comment start, next token
                    // read must skip the rest of the comment.
                    fileStream.unget();
                    break;
                }

                while ( fileStream.get( c ) ) {
                    if ( c == '\n' ) {
                        break;
                    }
                }
            } else if ( std::isspace( static_cast<unsigned char>( c ) ) ) {
                if ( !token.empty() ) {
                    break;
                }
            } else {
                token += c;
            }
        }

        return token;
    };

    // Reads next token and converts it to an integer value, empty
    // optional means malformed or truncated file.
    auto nextValue = [&nextToken]() -> std::optional<int> {
        const auto token = nextToken();
        if ( token.empty() ) {
            return std::nullopt;
        }

        auto value = int{};
        const auto [last, err] = std::from_chars( token.data(), token.data() + token.size(), value );

        if ( ( err != std::errc{} ) || ( last != token.data() + token.size() ) ) {
            return std::nullopt;
        }

        return value;
    };

    // Parse header.
    const auto magic = nextToken();

    if ( magic != "P3" ) {
        throw std::runtime_error(
            std::format( "ppm file \"{}\" must be ASCII P3 but have magic \"{}\"", path, magic ) );
    }

    const auto width = nextValue();
    const auto height = nextValue();
    const auto maxval = nextValue();

    if ( !width || !height || !maxval ) {
        throw std::runtime_error( std::format( "ppm file \"{}\" has malformed header", path ) );
    }

    const auto maxValue = std::numeric_limits<uint8_t>::max();

    if ( *maxval != maxValue ) {
        throw std::runtime_error(
            std::format( "ppm file \"{}\" must have maxval {} but have {}", path, maxValue, *maxval ) );
    }

    _width = *width;
    _height = *height;

    if ( ( _width <= 0 ) || ( _height <= 0 ) ) {
        throw std::runtime_error( std::format( "ppm file \"{}\" has non-positive dimensions", path ) );
    }

    // Parse body, always expand to RGBA image data.
    const auto pixelCount = static_cast<size_t>( _width ) * static_cast<size_t>( _height );

    _data.resize( pixelCount * components() );

    for ( size_t i = 0; i < pixelCount; ++i ) {
        const auto r = nextValue();
        const auto g = nextValue();
        const auto b = nextValue();

        if ( !r || !g || !b ) {
            throw std::runtime_error( std::format( "ppm file \"{}\" has truncated body", path ) );
        }

        if ( ( *r < 0 ) || ( *r > maxValue ) || ( *g < 0 ) || ( *g > maxValue ) || ( *b < 0 ) || ( *b > maxValue ) ) {
            throw std::runtime_error( std::format( "ppm file \"{}\" has out of range pixel value", path ) );
        }

        const auto base = i * components();

        _data[base + 0] = static_cast<uint8_t>( *r );
        _data[base + 1] = static_cast<uint8_t>( *g );
        _data[base + 2] = static_cast<uint8_t>( *b );
        _data[base + 3] = static_cast<uint8_t>( maxValue );
    }
}

auto Image::readTga( const std::string& path ) -> void {
    uint8_t color[4] = { 0, 0, 0, 255 };

    uint8_t blockInfo{};
    uint8_t isPacked{};

    uint32_t numPixels{};

    size_t i{};
    size_t k{};

    // Open file.
    auto fileStream = std::ifstream{};

    fileStream.open( path, std::ifstream::binary );

    if ( !fileStream ) {
        throw std::runtime_error( std::format( "tga file \"{}\" not found", path ) );
    }

    // Read header.
    auto header = STGAHeader{};
    auto headerRaw = std::array<std::byte, TGA_HEADER_SIZE>{};

    fileStream.read( reinterpret_cast<char*>( &headerRaw ), TGA_HEADER_SIZE );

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
            std::format( "tga file \"{}\" has unsupported image type {}, must be uncompressed or RLE truecolor", path,
                         header.imageType ) );
    }

    // Read file body.
    _width = header.width;
    _height = header.height;

    // Actual image format.
    const auto availableComponents = header.bits / 8;

    // Always expand to RGBA image data, 24-bit files get alpha byte set
    // to 255 by the color array initializer above.
    _data.resize( header.width * header.height * components() );

    auto getByte = [&fileStream, availableComponents]( uint8_t* c ) -> void {
        // availableComponents can be == 3 or 4. Hence we read 4 bytes in 4-bytes array
        // or read 3 bytes and leave 4-th byte unused.
        fileStream.read( reinterpret_cast<char*>( c ), availableComponents );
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
            fileStream.read( reinterpret_cast<char*>( &blockInfo ), 1 );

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

    fileStream.close();
}

auto Image::fileExtension( const std::string& path ) const -> std::string {
    const auto filePath = std::filesystem::path{ path };
    auto ext = filePath.extension().string();

    for ( auto& c : ext ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }

    return ext;
}

}  // namespace tire
