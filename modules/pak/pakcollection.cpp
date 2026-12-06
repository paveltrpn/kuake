
module;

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
#include <unordered_map>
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
        : _paks{} {
        if ( !std::filesystem::exists( idDir ) || !std::filesystem::is_directory( idDir ) ) {
            throw std::runtime_error(
                std::format( "pak: id directory does not exist or is not a directory: {}", idDir.string() ) );
        }

        auto pakPaths = std::vector<std::filesystem::path>{};

        for ( const auto& dirEntry : std::filesystem::directory_iterator( idDir ) ) {
            if ( !dirEntry.is_regular_file() ) {
                continue;
            }

            if ( dirEntry.path().extension() != ".pak" ) {
                continue;
            }

            pakPaths.push_back( dirEntry.path() );
        }

        if ( pakPaths.empty() ) {
            throw std::runtime_error( std::format( "pak: no *.pak files found in {}", idDir.string() ) );
        }

        _paks.reserve( pakPaths.size() );

        for ( const auto& pakPath : pakPaths ) {
            _paks.emplace( pakPath.stem().string(), std::make_shared<Pak>( pakPath ) );
        }

        const auto paletteData = getLump( d_paletteLumpPath );

        if ( !paletteData.has_value() ) {
            throw std::runtime_error(
                std::format( "pak: palette entry {} not found in {}", d_paletteLumpPath, idDir.string() ) );
        }

        if ( paletteData->size() != d_paletteLumpSize ) {
            throw std::runtime_error( std::format( "pak: palette entry {} has size {} bytes, expected {}",
                                                   d_paletteLumpPath, paletteData->size(), d_paletteLumpSize ) );
        }

        std::memcpy( _palette.data(), paletteData->data(), _palette.size() );
    }

    PakCollection( const PakCollection& rhs ) = delete;
    PakCollection( PakCollection&& rhs ) = default;
    auto operator=( const PakCollection& rhs ) -> PakCollection& = delete;
    auto operator=( PakCollection&& rhs ) -> PakCollection& = default;

    ~PakCollection() = default;

    [[nodiscard]]
    auto paks() const -> std::unordered_map<std::string, std::shared_ptr<Pak>> {
        //
        return _paks;
    }

    // Lookup by exact pak name, e.g. "pak0".
    [[nodiscard]]
    auto pak( std::string_view name ) const -> std::optional<std::shared_ptr<Pak>> {
        const auto it = _paks.find( std::string{ name } );

        if ( it == _paks.end() ) {
            return std::nullopt;
        }

        return it->second;
    }

    // Entry names of a particular pak in pak directory order, nullopt when
    // the pak is not loaded.
    [[nodiscard]]
    auto entries( std::string_view pakName ) const -> std::optional<std::vector<std::string>> {
        const auto found = pak( pakName );

        if ( !found.has_value() ) {
            return std::nullopt;
        }

        auto names = std::vector<std::string>{};

        for ( const auto& entry : ( *found )->entries() ) {
            names.push_back( entry._name );
        }

        return names;
    }

    [[nodiscard]]
    auto getLump( std::string_view name ) const -> std::optional<std::vector<std::byte>> {
        for ( const auto& loaded : _paks ) {
            const auto data = loaded.second->getLump( name );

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
    std::unordered_map<std::string, std::shared_ptr<Pak>> _paks{};
    std::array<std::byte, d_paletteLumpSize> _palette{};
};

}  // namespace tire
