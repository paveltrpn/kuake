
module;

#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>

export module mdl : mdl;

import : structs;

namespace tire {

enum class MdlParseError {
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
// returns std::expected with an MdlParseErrorCatalog code on truncation. Reads
// use std::memcpy with a little-endian host assumption, same as the reference
// LittleLong(x) TODO.
export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData )
        : _data{ std::move( mdlData ) } {
        //
        const auto parsed = parse();

        if ( !parsed.has_value() ) {
            throw std::runtime_error( getErrorMessage( parsed.error(), _mdlHeader, _data.size(), _offset ) );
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
    auto read() -> std::expected<T, MdlParseError> {
        const auto required = require( sizeof( T ) );

        if ( !required.has_value() ) {
            return std::unexpected( required.error() );
        }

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

    auto read( size_t count ) -> std::expected<std::vector<std::byte>, MdlParseError> {
        const auto required{ require( count ) };

        if ( !required.has_value() ) {
            return std::unexpected( required.error() );
        }

        auto bytes{ std::vector<std::byte>( count ) };

        if ( count > 0 ) {
            std::memcpy( bytes.data(), _data.data() + _offset, count );
        }

        _offset += count;

        return bytes;
    }

    auto skip( size_t count ) -> std::expected<void, MdlParseError> {
        const auto required{ require( count ) };

        if ( !required.has_value() ) {
            return std::unexpected( required.error() );
        }

        _offset += count;

        return {};
    }

    [[nodiscard]]
    auto offset() const -> size_t {
        //
        return _offset;
    }

    auto require( size_t count ) const -> std::expected<void, MdlParseError> {
        if ( ( _offset + count ) > _data.size() ) {
            return std::unexpected( MdlParseError::TruncatedData );
        }

        return {};
    }

    // Parses numSkins skin entries, each a single skinWidth * skinHeight
    // palette-index image or an animated group of images with cumulative end-time
    // intervals.
    auto parseSkins( int32_t numSkins, int32_t skinWidth, int32_t skinHeight )
        -> std::expected<std::vector<MdlSkin>, MdlParseError> {
        auto skins = std::vector<MdlSkin>{};

        const auto imageSize = static_cast<size_t>( skinWidth ) * static_cast<size_t>( skinHeight );

        for ( size_t i{ 0 }; i < static_cast<size_t>( numSkins ); ++i ) {
            const auto rawType = read<int32_t>();

            if ( !rawType.has_value() ) {
                return std::unexpected( rawType.error() );
            }

            auto skin{ MdlSkin{} };

            if ( rawType.value() == 0 ) {
                skin._type = MdlSkinType::SINGLE;

                const auto image = read( imageSize );

                if ( !image.has_value() ) {
                    return std::unexpected( image.error() );
                }

                skin._images.push_back( std::move( image.value() ) );
            } else {
                skin._type = MdlSkinType::GROUP;

                const auto count = read<int32_t>();

                if ( !count.has_value() ) {
                    return std::unexpected( count.error() );
                }

                if ( count.value() < 1 ) {
                    return std::unexpected( MdlParseError::InvalidSkinGroupCount );
                }

                const auto images{ static_cast<size_t>( count.value() ) };

                for ( size_t j{ 0 }; j < images; ++j ) {
                    const auto interval{ read<float>() };

                    if ( !interval.has_value() ) {
                        return std::unexpected( interval.error() );
                    }

                    skin._intervals.push_back( interval.value() );
                }

                for ( size_t j{ 0 }; j < images; ++j ) {
                    const auto image = read( imageSize );

                    if ( !image.has_value() ) {
                        return std::unexpected( image.error() );
                    }

                    skin._images.push_back( std::move( image.value() ) );
                }
            }

            skins.push_back( std::move( skin ) );
        }

        return skins;
    }

    // Parses numVerts texture coordinates, 12 bytes each.
    auto parseTexCoords( int32_t numVerts ) -> std::expected<std::vector<MdlTexCoord>, MdlParseError> {
        auto texCoords{ std::vector<MdlTexCoord>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto onseam{ read<int32_t>() };

            if ( !onseam.has_value() ) {
                return std::unexpected( onseam.error() );
            }

            const auto s{ read<int32_t>() };

            if ( !s.has_value() ) {
                return std::unexpected( s.error() );
            }

            const auto t{ read<int32_t>() };

            if ( !t.has_value() ) {
                return std::unexpected( t.error() );
            }

            auto texCoord{ MdlTexCoord{} };

            texCoord._onseam = onseam.value();
            texCoord._s = s.value();
            texCoord._t = t.value();

            texCoords.push_back( texCoord );
        }

        return texCoords;
    }

    // Parses numTris triangles, 16 bytes each.
    auto parseTriangles( int32_t numTris ) -> std::expected<std::vector<MdlTriangle>, MdlParseError> {
        auto triangles{ std::vector<MdlTriangle>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numTris ); ++i ) {
            const auto facesFront = read<int32_t>();

            if ( !facesFront.has_value() ) {
                return std::unexpected( facesFront.error() );
            }

            const auto vertex0 = read<int32_t>();

            if ( !vertex0.has_value() ) {
                return std::unexpected( vertex0.error() );
            }

            const auto vertex1 = read<int32_t>();

            if ( !vertex1.has_value() ) {
                return std::unexpected( vertex1.error() );
            }

            const auto vertex2 = read<int32_t>();

            if ( !vertex2.has_value() ) {
                return std::unexpected( vertex2.error() );
            }

            auto triangle{ MdlTriangle{} };

            triangle._facesFront = facesFront.value();
            triangle._vertex[0] = vertex0.value();
            triangle._vertex[1] = vertex1.value();
            triangle._vertex[2] = vertex2.value();

            triangles.push_back( triangle );
        }

        return triangles;
    }

    // Reads one pose: bbox min and max, name and numVerts packed vertices,
    // 4 bytes each.
    auto readPose( int32_t numVerts ) -> std::expected<MdlSimpleFrame, MdlParseError> {
        const auto bboxMin{ read<MdlVertex>() };

        if ( !bboxMin.has_value() ) {
            return std::unexpected( bboxMin.error() );
        }

        const auto bboxMax{ read<MdlVertex>() };

        if ( !bboxMax.has_value() ) {
            return std::unexpected( bboxMax.error() );
        }

        const auto name{ read<std::array<char, mdlNameSize>>() };

        if ( !name.has_value() ) {
            return std::unexpected( name.error() );
        }

        auto verts{ std::vector<MdlVertex>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto vertex{ read<MdlVertex>() };

            if ( !vertex.has_value() ) {
                return std::unexpected( vertex.error() );
            }

            verts.push_back( vertex.value() );
        }

        return MdlSimpleFrame{ bboxMin.value(), bboxMax.value(), name.value(), std::move( verts ) };
    }

    // Parses numFrames frame entries, each a single pose or an animated group of
    // poses with cumulative end-time intervals, group subframes carry no type
    // field of their own.
    auto parseFrames( int32_t numVerts, int32_t numFrames ) -> std::expected<std::vector<MdlFrame>, MdlParseError> {
        auto frames{ std::vector<MdlFrame>{} };

        for ( size_t i{ 0 }; i < static_cast<size_t>( numFrames ); ++i ) {
            const auto rawType{ read<int32_t>() };

            if ( !rawType.has_value() ) {
                return std::unexpected( rawType.error() );
            }

            auto frame{ MdlFrame{} };

            if ( rawType.value() == 0 ) {
                frame._type = MdlFrameType::SIMPLE;

                const auto pose{ readPose( numVerts ) };

                if ( !pose.has_value() ) {
                    return std::unexpected( pose.error() );
                }

                frame._frames.push_back( std::move( pose.value() ) );
            } else {
                frame._type = MdlFrameType::GROUP;

                const auto count{ read<int32_t>() };

                if ( !count.has_value() ) {
                    return std::unexpected( count.error() );
                }

                if ( count.value() < 1 ) {
                    return std::unexpected( MdlParseError::InvalidFrameGroupCount );
                }

                const auto poses{ static_cast<size_t>( count.value() ) };

                const auto frameMin{ read<MdlVertex>() };

                if ( !frameMin.has_value() ) {
                    return std::unexpected( frameMin.error() );
                }

                const auto frameMax{ read<MdlVertex>() };

                if ( !frameMax.has_value() ) {
                    return std::unexpected( frameMax.error() );
                }

                frame._min = frameMin.value();
                frame._max = frameMax.value();

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    const auto interval{ read<float>() };

                    if ( !interval.has_value() ) {
                        return std::unexpected( interval.error() );
                    }

                    frame._intervals.push_back( interval.value() );
                }

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    const auto pose{ readPose( numVerts ) };

                    if ( !pose.has_value() ) {
                        return std::unexpected( pose.error() );
                    }

                    frame._frames.push_back( std::move( pose.value() ) );
                }
            }

            frames.push_back( std::move( frame ) );
        }

        return frames;
    }

    // Common data blob parse entry: validates the header, runs all sub-parsers
    // and checks for trailing bytes, propagating the first inner error.
    auto parse() -> std::expected<void, MdlParseError> {
        if ( _data.size() < sizeof( MdlHeader ) ) {
            return std::unexpected( MdlParseError::DataTooSmall );
        }

        std::memcpy( &_mdlHeader, _data.data(), sizeof( MdlHeader ) );

        if ( _mdlHeader._ident != mdlMagic ) {
            return std::unexpected( MdlParseError::BadMagic );
        }

        if ( _mdlHeader._version != 6 ) {
            return std::unexpected( MdlParseError::UnsupportedVersion );
        }

        if ( _mdlHeader._numSkins < 1 ) {
            return std::unexpected( MdlParseError::NoSkins );
        }

        if ( ( _mdlHeader._skinWidth < 1 ) || ( _mdlHeader._skinHeight < 1 ) ) {
            return std::unexpected( MdlParseError::InvalidSkinDimensions );
        }

        if ( _mdlHeader._numVerts < 1 ) {
            return std::unexpected( MdlParseError::NoVertices );
        }

        if ( _mdlHeader._numTris < 1 ) {
            return std::unexpected( MdlParseError::NoTriangles );
        }

        if ( _mdlHeader._numFrames < 1 ) {
            return std::unexpected( MdlParseError::NoFrames );
        }

        const auto headerSkipped{ skip( sizeof( MdlHeader ) ) };

        if ( !headerSkipped.has_value() ) {
            return std::unexpected( headerSkipped.error() );
        }

        const auto skins{ parseSkins( _mdlHeader._numSkins, _mdlHeader._skinWidth, _mdlHeader._skinHeight ) };

        if ( !skins.has_value() ) {
            return std::unexpected( skins.error() );
        }

        const auto texCoords{ parseTexCoords( _mdlHeader._numVerts ) };

        if ( !texCoords.has_value() ) {
            return std::unexpected( texCoords.error() );
        }

        const auto triangles{ parseTriangles( _mdlHeader._numTris ) };

        if ( !triangles.has_value() ) {
            return std::unexpected( triangles.error() );
        }

        const auto frames{ parseFrames( _mdlHeader._numVerts, _mdlHeader._numFrames ) };

        if ( !frames.has_value() ) {
            return std::unexpected( frames.error() );
        }

        _skins = std::move( skins.value() );
        _texCoords = std::move( texCoords.value() );
        _triangles = std::move( triangles.value() );
        _frames = std::move( frames.value() );

        if ( _offset != _data.size() ) {
            return std::unexpected( MdlParseError::TrailingBytes );
        }

        return {};
    }

private:
    static auto getErrorMessage( MdlParseError error, const MdlHeader& hdr, size_t dataSize, size_t offset )
        -> std::string {
        switch ( error ) {
            case MdlParseError::DataTooSmall:
                return std::format( "mdl: data too small: {} bytes, header requires {} bytes", dataSize,
                                    sizeof( MdlHeader ) );
            case MdlParseError::BadMagic:
                return std::format( "mdl: bad magic, not an MDL file: {}", hdr._ident );
            case MdlParseError::UnsupportedVersion:
                return std::format( "mdl: unsupported version: {}", hdr._version );
            case MdlParseError::NoSkins:
                return "mdl: model has no skins";
            case MdlParseError::InvalidSkinDimensions:
                return std::format( "mdl: invalid skin dimensions {}x{}", hdr._skinWidth, hdr._skinHeight );
            case MdlParseError::NoVertices:
                return "mdl: model has no vertices";
            case MdlParseError::NoTriangles:
                return "mdl: model has no triangles";
            case MdlParseError::NoFrames:
                return "mdl: model has no frames";
            case MdlParseError::TruncatedData:
                return std::format( "mdl: truncated data: needed more bytes at offset {}, {} available", offset,
                                    dataSize );
            case MdlParseError::InvalidSkinGroupCount:
                return "mdl: skin group has < 1 images, at least 1 required";
            case MdlParseError::InvalidFrameGroupCount:
                return "mdl: frame group has < 1 poses, at least 1 required";
            case MdlParseError::TrailingBytes:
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
