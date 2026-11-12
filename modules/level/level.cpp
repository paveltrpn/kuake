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

export module level : level;

import : bspheader;

namespace tire {

// ============================================================================
// ============== Level =======================================================
// ============================================================================

export struct Level final {
public:
    Level() = delete;

    Level( std::vector<std::byte> bspData )
        : _bspData{ std::move( bspData ) } {
        if ( _bspData.size() < sizeof( DHeader ) ) {
            throw std::runtime_error( std::format( "level: bsp data too small: {} bytes, header requires {} bytes",
                                                   _bspData.size(), sizeof( DHeader ) ) );
        }

        // Little-endian host assumption, same as Pak's LittleLong(x) TODO.
        std::memcpy( &_bspHeader, _bspData.data(), sizeof( DHeader ) );
    }

    Level( const Level& other ) = delete;
    Level( Level&& other ) = delete;
    auto operator=( const Level& other ) -> Level& = delete;
    auto operator=( Level&& other ) -> Level& = delete;

    ~Level() = default;

    auto printHeader() const -> void {
        std::println( "bsp header: version {}", _bspHeader._version );

        const auto entries = std::array{
            std::pair{ std::string_view{ "entities" }, &_bspHeader._entities },
            std::pair{ std::string_view{ "planes" }, &_bspHeader._planes },
            std::pair{ std::string_view{ "miptex" }, &_bspHeader._miptex },
            std::pair{ std::string_view{ "vertices" }, &_bspHeader._vertices },
            std::pair{ std::string_view{ "visilist" }, &_bspHeader._visilist },
            std::pair{ std::string_view{ "nodes" }, &_bspHeader._nodes },
            std::pair{ std::string_view{ "texinfo" }, &_bspHeader._texinfo },
            std::pair{ std::string_view{ "faces" }, &_bspHeader._faces },
            std::pair{ std::string_view{ "lightmaps" }, &_bspHeader._lightmaps },
            std::pair{ std::string_view{ "clipnodes" }, &_bspHeader._clipnodes },
            std::pair{ std::string_view{ "leaves" }, &_bspHeader._leaves },
            std::pair{ std::string_view{ "lface" }, &_bspHeader._lface },
            std::pair{ std::string_view{ "edges" }, &_bspHeader._edges },
            std::pair{ std::string_view{ "ledges" }, &_bspHeader._ledges },
            std::pair{ std::string_view{ "models" }, &_bspHeader._models },
        };

        for ( const auto& entry : entries ) {
            std::println( "{}: offset {} size {}", entry.first, entry.second->_offset, entry.second->_size );
        }
    }

private:
    std::vector<std::byte> _bspData{};

    DHeader _bspHeader{};
};

}  // namespace tire
