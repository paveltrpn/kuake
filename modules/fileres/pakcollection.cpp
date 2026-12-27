
module;

#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module fileres : pakcollection;

import common;
import log;
import progdat;

import : pak;

namespace tire {

// ============================================================================
// ============== PakCollection ===============================================
// ============================================================================

export struct PakCollection final {
public:
    explicit PakCollection( const std::filesystem::path& idDir )
        : _paks{} {
        //
        if ( !std::filesystem::exists( idDir ) || !std::filesystem::is_directory( idDir ) ) {
            throw std::runtime_error(
                std::format( "Id directory does not exist or is not a directory: {}", idDir.string() ) );
        }

        for ( size_t i{ 0 };; ++i ) {
            const auto pakPath = idDir / std::format( "pak{}.pak", i );

            if ( !std::filesystem::exists( pakPath ) ) {
                break;
            }

            _paks.push_back( std::make_shared<Pak>( pakPath ) );

            log::info( "Added packfile {}", pakPath );
        }

        if ( _paks.empty() ) {
            throw std::runtime_error( std::format( "No pak0.pak found in {}", idDir.string() ) );
        }

        auto progsBytes = getLump( "progs.dat" );
        if ( !progsBytes.has_value() ) {
            throw exception::fatal{ "progs.dat not found in loaded paks" };
        }

        try {
            _progData = std::make_shared<ProgData>( std::move( progsBytes.value() ) );
        } catch ( const exception::bad_value& e ) {
            throw exception::fatal{ std::format( "bad value exception caught, message:\n{}", e.what() ) };
        }
    }

    PakCollection( const PakCollection& rhs ) = delete;
    PakCollection( PakCollection&& rhs ) = default;
    auto operator=( const PakCollection& rhs ) -> PakCollection& = delete;
    auto operator=( PakCollection&& rhs ) -> PakCollection& = default;

    ~PakCollection() = default;

    [[nodiscard]]
    auto paks() const -> std::vector<std::shared_ptr<Pak>> {
        //
        return _paks;
    }

    [[nodiscard]]
    auto progData() const -> std::shared_ptr<ProgData> {
        //
        return _progData;
    }

    // Lookup by exact pak name, e.g. "pak0". Linear search by pak stem over
    // the load-ordered list.
    [[nodiscard]]
    auto pak( std::string_view name ) const -> std::optional<std::shared_ptr<Pak>> {
        for ( const auto& loaded : _paks ) {
            if ( loaded->path().stem().string() == name ) {
                return loaded;
            }
        }

        return std::nullopt;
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

    // Search runs in reverse load order, highest-numbered pak first, and the
    // first found entry wins, so newer paks override older ones.
    [[nodiscard]]
    auto getLump( std::string_view name ) const -> std::optional<std::vector<std::byte>> {
        for ( auto& it : _paks ) {
            const auto data = it->getLump( name );

            if ( data.has_value() ) {
                return data;
            }
        }

        return std::nullopt;
    }

private:
    std::vector<std::shared_ptr<Pak>> _paks{};
    std::shared_ptr<ProgData> _progData{};
};

}  // namespace tire
