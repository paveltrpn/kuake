
module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

export module pak : pakcollection;

import : pak;

namespace tire {

// Quake palette lump: entry path inside the paks and its fixed byte size.
constexpr auto d_paletteLumpSize = size_t{ 768 };

constexpr auto d_paletteLumpPath = std::string_view{ "gfx/palette.lmp" };

// ============================================================================
// ============== PakCollection ===============================================
// ============================================================================

export struct PakCollection final {
public:
    explicit PakCollection( const std::filesystem::path& idDir )
        : _path{ idDir }
        , _paks{}
        , _palette{} {
        if ( !std::filesystem::exists( _path ) || !std::filesystem::is_directory( _path ) ) {
            throw std::runtime_error(
                std::format( "pak: id directory does not exist or is not a directory: {}", _path.string() ) );
        }

        auto pakPaths = std::vector<std::filesystem::path>{};

        for ( const auto& dirEntry : std::filesystem::directory_iterator( _path ) ) {
            if ( !dirEntry.is_regular_file() ) {
                continue;
            }

            if ( dirEntry.path().extension() != ".pak" ) {
                continue;
            }

            pakPaths.push_back( dirEntry.path() );
        }

        std::ranges::sort( pakPaths, []( const std::filesystem::path& lhs, const std::filesystem::path& rhs ) -> bool {
            //
            return lhs.filename().string() < rhs.filename().string();
        } );

        if ( pakPaths.empty() ) {
            throw std::runtime_error( std::format( "pak: no *.pak files found in {}", _path.string() ) );
        }

        _paks.reserve( pakPaths.size() );

        for ( const auto& pakPath : pakPaths ) {
            _paks.push_back( std::make_shared<Pak>( pakPath ) );
        }

        const auto paletteData{ get( d_paletteLumpPath ) };

        if ( !paletteData.has_value() ) {
            throw std::runtime_error(
                std::format( "pak: palette entry {} not found in {}", d_paletteLumpPath, _path.string() ) );
        }

        if ( paletteData->size() != d_paletteLumpSize ) {
            throw std::runtime_error( std::format( "pak: palette entry {} has size {} bytes, expected {}", d_paletteLumpPath,
                                                   paletteData->size(), d_paletteLumpSize ) );
        }

        std::memcpy( _palette.data(), paletteData->data(), _palette.size() );
    }

    PakCollection( const PakCollection& rhs ) = delete;
    PakCollection( PakCollection&& rhs ) = default;
    auto operator=( const PakCollection& rhs ) -> PakCollection& = delete;
    auto operator=( PakCollection&& rhs ) -> PakCollection& = default;

    ~PakCollection() = default;

    [[nodiscard]]
    auto path() const -> std::filesystem::path {
        //
        return _path;
    }

    [[nodiscard]]
    auto paks() const -> std::vector<std::shared_ptr<Pak>> {
        //
        return _paks;
    }

    [[nodiscard]]
    auto get( std::string_view name ) const -> std::optional<std::vector<std::byte>> {
        // Later pak files override earlier ones, matching Quake's prepended
        // search path, so the lookup walks the load order in reverse and the
        // first hit wins.
        for ( auto it{ _paks.rbegin() }; it != _paks.rend(); ++it ) {
            const auto data{ ( *it )->get( name ) };

            if ( data.has_value() ) {
                return data;
            }
        }

        return std::nullopt;
    }

    [[nodiscard]]
    auto palette() const -> std::array<std::byte, d_paletteLumpSize> {
        //
        return _palette;
    }

private:
    std::filesystem::path _path{};

    std::vector<std::shared_ptr<Pak>> _paks{};

    std::array<std::byte, d_paletteLumpSize> _palette{};
};

}  // namespace tire
