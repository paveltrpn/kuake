
module;

#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>

export module mdl : mdl;

import : structs;

namespace tire {

// NOTE: the ErrorCatalog.
enum class MdlParseErrorCatalog {
    Success = 0,
    DataTooSmall,
    BadMagic,
    UnsupportedVersion,
    NoSkins,
    InvalidSkinDimensions,
    NoVertices,
    NoTriangles,
    NoFrames,
    TruncatedData,
    InvalidSkinGroupCount,
    InvalidFrameGroupCount,
    TrailingBytes
};

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

// Sequential blob reader over mdl byte data, every read is bounds-checked and
// throws std::runtime_error with needed bytes, offset and available count on
// truncation. Reads use std::memcpy with a little-endian host assumption,
// same as the reference LittleLong(x) TODO.
//
// DEAR AGENT: remove all throw from read and parse methods, this methods must return std::expected.
// Intorduce a common data blob parse method, this method propagate a inner methos expected and throws in one single place.
export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData ) {
        if ( mdlData.size() < sizeof( MdlHeader ) ) {
            throw std::runtime_error( std::format( "mdl: data too small: {} bytes, header requires {} bytes",
                                                   mdlData.size(), sizeof( MdlHeader ) ) );
        }

        _data = std::move( mdlData );

        std::memcpy( &_mdlHeader, _data.data(), sizeof( MdlHeader ) );

        if ( _mdlHeader._ident != mdlMagic ) {
            throw std::runtime_error( std::format( "mdl: bad magic, not an MDL file: {}", _mdlHeader._ident ) );
        }

        if ( _mdlHeader._version != 6 ) {
            throw std::runtime_error( std::format( "mdl: unsupported version: {}", _mdlHeader._version ) );
        }

        if ( _mdlHeader._numSkins < 1 ) {
            throw std::runtime_error( "mdl: model has no skins" );
        }

        if ( ( _mdlHeader._skinWidth < 1 ) || ( _mdlHeader._skinHeight < 1 ) ) {
            throw std::runtime_error(
                std::format( "mdl: invalid skin dimensions {}x{}", _mdlHeader._skinWidth, _mdlHeader._skinHeight ) );
        }

        if ( _mdlHeader._numVerts < 1 ) {
            throw std::runtime_error( "mdl: model has no vertices" );
        }

        if ( _mdlHeader._numTris < 1 ) {
            throw std::runtime_error( "mdl: model has no triangles" );
        }

        if ( _mdlHeader._numFrames < 1 ) {
            throw std::runtime_error( "mdl: model has no frames" );
        }

        skip( sizeof( MdlHeader ), "header" );

        _skins = parseSkins( _mdlHeader._numSkins, _mdlHeader._skinWidth, _mdlHeader._skinHeight );
        _texCoords = parseTexCoords( _mdlHeader._numVerts );
        _triangles = parseTriangles( _mdlHeader._numTris );
        _frames = parseFrames( _mdlHeader._numVerts, _mdlHeader._numFrames );

        if ( _offset != _data.size() ) {
            throw std::runtime_error(
                std::format( "mdl: trailing bytes after frames: {} extra", _data.size() - _offset ) );
        }
    }

    Mdl( const Mdl& other ) = delete;
    Mdl( Mdl&& other ) = delete;

    auto operator=( const Mdl& other ) -> Mdl& = delete;
    auto operator=( Mdl&& other ) -> Mdl& = delete;

    ~Mdl() = default;

    [[nodiscard]] auto header() const -> MdlHeader {
        //
        return _mdlHeader;
    }

    [[nodiscard]] auto skins() const -> std::vector<MdlSkin> {
        //
        return _skins;
    }

    [[nodiscard]] auto texCoords() const -> std::vector<MdlTexCoord> {
        //
        return _texCoords;
    }

    [[nodiscard]] auto triangles() const -> std::vector<MdlTriangle> {
        //
        return _triangles;
    }

    [[nodiscard]] auto frames() const -> std::vector<MdlFrame> {
        //
        return _frames;
    }

    auto printHeader() const -> void {
        std::println( "mdl header: ident {} version {}", _mdlHeader._ident, _mdlHeader._version );

        std::println( "scale: {} {} {}", _mdlHeader._scale[0], _mdlHeader._scale[1], _mdlHeader._scale[2] );
        std::println( "translate: {} {} {}", _mdlHeader._translate[0], _mdlHeader._translate[1],
                      _mdlHeader._translate[2] );
        std::println( "boundingRadius: {}", _mdlHeader._boundingRadius );
        std::println( "eyePosition: {} {} {}", _mdlHeader._eyePosition[0], _mdlHeader._eyePosition[1],
                      _mdlHeader._eyePosition[2] );
        std::println( "numSkins: {}", _mdlHeader._numSkins );
        std::println( "skinWidth: {}", _mdlHeader._skinWidth );
        std::println( "skinHeight: {}", _mdlHeader._skinHeight );
        std::println( "numVerts: {}", _mdlHeader._numVerts );
        std::println( "numTris: {}", _mdlHeader._numTris );
        std::println( "numFrames: {}", _mdlHeader._numFrames );
        std::println( "syncType: {}", static_cast<int32_t>( _mdlHeader._syncType ) );
        std::println( "flags: {}", _mdlHeader._flags );
        std::println( "size: {}", _mdlHeader._size );
    }

private:
    // DEAR AGENT: introduce a concept for this.
    template <typename T>
    auto read() -> T {
        require( sizeof( T ), "read" );

        if constexpr ( std::is_same_v<T, int32_t> ) {
            auto value{ int32_t{} };
            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );
            return value;
        } else if constexpr ( std::is_same_v<T, float> ) {
            auto value{ float{} };
            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );
            return value;
        } else if constexpr ( std::is_same_v<T, MdlVertex> ) {
            auto vertex{ MdlVertex{} };
            std::memcpy( &vertex, _data.data() + _offset, sizeof( vertex ) );
            _offset += sizeof( vertex );
            return vertex;
        } else if constexpr ( std::is_same_v<T, std::array<char, mdlNameSize>> ) {
            auto name{ std::array<char, mdlNameSize>{} };
            std::memcpy( name.data(), _data.data() + _offset, mdlNameSize );
            _offset += mdlNameSize;
            return name;
        } else {
            static_assert( false, "mdl read: unsupported type" );
        }
    }

    auto read( size_t count ) -> std::vector<std::byte> {
        require( count, "read" );

        auto bytes{ std::vector<std::byte>( count ) };

        if ( count > 0 ) {
            std::memcpy( bytes.data(), _data.data() + _offset, count );
        }

        _offset += count;

        return bytes;
    }

    auto skip( size_t count, std::string_view section ) -> void {
        require( count, section );
        _offset += count;
    }

    [[nodiscard]]
    auto offset() const -> size_t {
        //
        return _offset;
    }

    auto require( size_t count, std::string_view section ) const -> void {
        if ( ( _offset + count ) > _data.size() ) {
            throw std::runtime_error( std::format( "mdl: truncated {}: {} bytes needed at offset {}, {} available",
                                                   section, count, _offset, _data.size() - _offset ) );
        }
    }

    // Parses numSkins skin entries, each a single skinWidth * skinHeight
    // palette-index image or an animated group of images with cumulative end-time
    // intervals.
    auto parseSkins( int32_t numSkins, int32_t skinWidth, int32_t skinHeight ) -> std::vector<MdlSkin> {
        auto skins{ std::vector<MdlSkin>{} };

        const auto imageSize{ static_cast<size_t>( skinWidth ) * static_cast<size_t>( skinHeight ) };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numSkins ); ++i ) {
            const auto rawType{ read<int32_t>() };

            auto skin{ MdlSkin{} };

            if ( rawType == 0 ) {
                skin._type = MdlSkinType::SINGLE;

                skin._images.push_back( read( imageSize ) );
            } else {
                skin._type = MdlSkinType::GROUP;

                const auto count{ read<int32_t>() };

                if ( count < 1 ) {
                    throw std::runtime_error(
                        std::format( "mdl: skin group {} has {} images, at least 1 required", i, count ) );
                }

                const auto images{ static_cast<size_t>( count ) };

                for ( size_t j{ 0 }; j < images; ++j ) {
                    skin._intervals.push_back( read<float>() );
                }

                for ( size_t j{ 0 }; j < images; ++j ) {
                    skin._images.push_back( read( imageSize ) );
                }
            }

            skins.push_back( std::move( skin ) );
        }

        return skins;
    }

    // Parses numVerts texture coordinates, 12 bytes each.
    auto parseTexCoords( int32_t numVerts ) -> std::vector<MdlTexCoord> {
        auto texCoords{ std::vector<MdlTexCoord>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            auto texCoord{ MdlTexCoord{} };

            texCoord._onseam = read<int32_t>();
            texCoord._s = read<int32_t>();
            texCoord._t = read<int32_t>();

            texCoords.push_back( texCoord );
        }

        return texCoords;
    }

    // Parses numTris triangles, 16 bytes each.
    auto parseTriangles( int32_t numTris ) -> std::vector<MdlTriangle> {
        auto triangles{ std::vector<MdlTriangle>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numTris ); ++i ) {
            auto triangle{ MdlTriangle{} };

            triangle._facesFront = read<int32_t>();
            triangle._vertex[0] = read<int32_t>();
            triangle._vertex[1] = read<int32_t>();
            triangle._vertex[2] = read<int32_t>();

            triangles.push_back( triangle );
        }

        return triangles;
    }

    // Reads one pose: bbox min and max, name and numVerts packed vertices,
    // 4 bytes each.
    auto readPose( int32_t numVerts ) -> MdlSimpleFrame {
        const auto bboxMin{ read<MdlVertex>() };
        const auto bboxMax{ read<MdlVertex>() };
        const auto name{ read<std::array<char, mdlNameSize>>() };

        auto verts{ std::vector<MdlVertex>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            verts.push_back( read<MdlVertex>() );
        }

        return MdlSimpleFrame{ bboxMin, bboxMax, name, std::move( verts ) };
    }

    // Parses numFrames frame entries, each a single pose or an animated group of
    // poses with cumulative end-time intervals, group subframes carry no type
    // field of their own.
    auto parseFrames( int32_t numVerts, int32_t numFrames ) -> std::vector<MdlFrame> {
        auto frames{ std::vector<MdlFrame>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numFrames ); ++i ) {
            const auto rawType{ read<int32_t>() };

            auto frame{ MdlFrame{} };

            if ( rawType == 0 ) {
                frame._type = MdlFrameType::SIMPLE;

                frame._frames.push_back( readPose( numVerts ) );
            } else {
                frame._type = MdlFrameType::GROUP;

                const auto count{ read<int32_t>() };

                if ( count < 1 ) {
                    throw std::runtime_error(
                        std::format( "mdl: frame group {} has {} poses, at least 1 required", i, count ) );
                }

                const auto poses{ static_cast<size_t>( count ) };

                frame._min = read<MdlVertex>();
                frame._max = read<MdlVertex>();

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    frame._intervals.push_back( read<float>() );
                }

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    frame._frames.push_back( readPose( numVerts ) );
                }
            }

            frames.push_back( std::move( frame ) );
        }

        return frames;
    }

private:
    static auto getErrorMessage( MdlParseErrorCatalog error, const MdlHeader& hdr, size_t dataSize, size_t offset )
        -> std::string {
        switch ( error ) {
            case MdlParseErrorCatalog::DataTooSmall:
                return std::format( "mdl: data too small: {} bytes, header requires {} bytes", dataSize,
                                    sizeof( MdlHeader ) );
            case MdlParseErrorCatalog::BadMagic:
                return std::format( "mdl: bad magic, not an MDL file: {}", hdr._ident );
            case MdlParseErrorCatalog::UnsupportedVersion:
                return std::format( "mdl: unsupported version: {}", hdr._version );
            case MdlParseErrorCatalog::NoSkins:
                return "mdl: model has no skins";
            case MdlParseErrorCatalog::InvalidSkinDimensions:
                return std::format( "mdl: invalid skin dimensions {}x{}", hdr._skinWidth, hdr._skinHeight );
            case MdlParseErrorCatalog::NoVertices:
                return "mdl: model has no vertices";
            case MdlParseErrorCatalog::NoTriangles:
                return "mdl: model has no triangles";
            case MdlParseErrorCatalog::NoFrames:
                return "mdl: model has no frames";
            case MdlParseErrorCatalog::TruncatedData:
                return std::format( "mdl: truncated data: needed more bytes at offset {}, {} available", offset,
                                    dataSize );
            case MdlParseErrorCatalog::InvalidSkinGroupCount:
                return "mdl: skin group has < 1 images, at least 1 required";
            case MdlParseErrorCatalog::InvalidFrameGroupCount:
                return "mdl: frame group has < 1 poses, at least 1 required";
            case MdlParseErrorCatalog::TrailingBytes:
                return std::format( "mdl: trailing bytes after frames: {} extra", dataSize - offset );
            default:
                return "mdl: unknown parsing error";
        }
    }

private:
    // NOTE: read related data.
    std::vector<std::byte> _data;
    size_t _offset{};

    // NOTE: model related data.
    MdlHeader _mdlHeader{};

    std::vector<MdlSkin> _skins{};
    std::vector<MdlTexCoord> _texCoords{};
    std::vector<MdlTriangle> _triangles{};
    std::vector<MdlFrame> _frames{};
};

}  // namespace tire
