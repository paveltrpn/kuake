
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
import : reader;

namespace tire {

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData ) {
        if ( mdlData.size() < sizeof( MdlHeader ) ) {
            throw std::runtime_error( std::format( "mdl: data too small: {} bytes, header requires {} bytes",
                                                   mdlData.size(), sizeof( MdlHeader ) ) );
        }

        std::memcpy( &_mdlHeader, mdlData.data(), sizeof( MdlHeader ) );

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

        auto reader{ MdlReader{ mdlData.data(), mdlData.size() } };

        reader.skip( sizeof( MdlHeader ), "header" );

        _skins = parseSkins( reader, _mdlHeader._numSkins, _mdlHeader._skinWidth, _mdlHeader._skinHeight );
        _texCoords = parseTexCoords( reader, _mdlHeader._numVerts );
        _triangles = parseTriangles( reader, _mdlHeader._numTris );
        _frames = parseFrames( reader, _mdlHeader._numVerts, _mdlHeader._numFrames );

        if ( reader.offset() != mdlData.size() ) {
            throw std::runtime_error(
                std::format( "mdl: trailing bytes after frames: {} extra", mdlData.size() - reader.offset() ) );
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
    MdlHeader _mdlHeader{};

    std::vector<MdlSkin> _skins{};
    std::vector<MdlTexCoord> _texCoords{};
    std::vector<MdlTriangle> _triangles{};
    std::vector<MdlFrame> _frames{};
};

}  // namespace tire
