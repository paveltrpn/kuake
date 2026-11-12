
module;

#include <vector>
#include <array>
#include <cstddef>
#include <cstring>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>

export module mdl : mdl;

import : structs;

namespace tire {

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData )
        : _mdlData{ std::move( mdlData ) } {
        if ( _mdlData.size() < sizeof( MdlHeader ) ) {
            throw std::runtime_error( std::format( "mdl: data too small: {} bytes, header requires {} bytes",
                                                   _mdlData.size(), sizeof( MdlHeader ) ) );
        }

        std::memcpy( &_mdlHeader, _mdlData.data(), sizeof( MdlHeader ) );

        if ( _mdlHeader._ident != mdlMagic ) {
            throw std::runtime_error( std::format( "mdl: bad magic, not an MDL file: {}", _mdlHeader._ident ) );
        }

        if ( _mdlHeader._version != 6 ) {
            throw std::runtime_error( std::format( "mdl: unsupported version: {}", _mdlHeader._version ) );
        }
    }

    Mdl( const Mdl& other ) = delete;
    Mdl( Mdl&& other ) = delete;

    auto operator=( const Mdl& other ) -> Mdl& = delete;
    auto operator=( Mdl&& other ) -> Mdl& = delete;

    ~Mdl() = default;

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
    std::vector<std::byte> _mdlData{};

    MdlHeader _mdlHeader{};
};

}  // namespace tire
