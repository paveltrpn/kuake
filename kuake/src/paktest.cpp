module;

#include <memory>
#include <array>
#include <cstring>
#include <filesystem>
#include <print>
#include <string_view>
#include <optional>
#include <utility>
#include <vector>

export module barewindow : paktest;

import log;
import pak;
import level;
import mdl;
import image;

// ============================================================================
// ============== PakTest =====================================================
// ============================================================================

export struct PakTest final {
public:
    PakTest( int argc, char** argv )
        : _requested{}
        , _exitCode{} {
        const std::string_view pakKey{ "--pak" };
        const std::string_view bspKey{ "--bsp" };
        const std::string_view mdlKey{ "--mdl" };
        const std::string_view lmpKey{ "--lmp" };

        std::optional<std::string_view> pakPath{};
        std::optional<std::string_view> bspName{};
        std::optional<std::string_view> mdlName{};
        std::optional<std::string_view> lmpName{};

        for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
            if ( pakKey == argv[i] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing file name after --pak" );
                    _exitCode = 1;

                    return;
                }

                pakPath = std::string_view{ argv[i + 1] };
                ++i;

                continue;
            }

            if ( bspKey == argv[i] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing entry name after --bsp" );
                    _exitCode = 1;

                    return;
                }

                bspName = std::string_view{ argv[i + 1] };
                ++i;

                continue;
            }

            if ( mdlKey == argv[i] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing entry name after --mdl" );
                    _exitCode = 1;

                    return;
                }

                mdlName = std::string_view{ argv[i + 1] };
                ++i;

                continue;
            }

            if ( lmpKey == argv[i] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing entry name after --lmp" );
                    _exitCode = 1;

                    return;
                }

                lmpName = std::string_view{ argv[i + 1] };
                ++i;

                continue;
            }
        }

        if ( bspName.has_value() && !pakPath.has_value() ) {
            tire::log::error()( "pak: --bsp requires --pak" );
            _exitCode = 1;

            return;
        }

        if ( mdlName.has_value() && !pakPath.has_value() ) {
            tire::log::error()( "pak: --mdl requires --pak" );
            _exitCode = 1;

            return;
        }

        if ( lmpName.has_value() && !pakPath.has_value() ) {
            tire::log::error()( "pak: --lmp requires --pak" );
            _exitCode = 1;

            return;
        }

        if ( !pakPath.has_value() ) {
            return;
        }

        _pak = std::make_shared<tire::Pak>( tire::Pak{ std::filesystem::path{ *pakPath } } );

        if ( bspName.has_value() ) {
            printBspHeader( *bspName );
        }

        if ( mdlName.has_value() ) {
            printMdlHeader( *mdlName );
        }

        if ( lmpName.has_value() ) {
            dumpLmp( *lmpName );
        }

        if ( !bspName.has_value() && !mdlName.has_value() && !lmpName.has_value() ) {
            listEntries();
        }
    }

    PakTest( const PakTest& other ) = delete;
    PakTest( PakTest&& other ) = default;
    auto operator=( const PakTest& other ) -> PakTest& = delete;
    auto operator=( PakTest&& other ) -> PakTest& = default;

    ~PakTest() = default;

    [[nodiscard]] auto requested() const -> bool {
        //
        return _requested;
    }

    [[nodiscard]] auto exitCode() const -> int {
        //
        return _exitCode;
    }

private:
    auto listEntries() -> void {
        const auto entries{ _pak->entries() };

        tire::log::info()( "pak: opened {}, {} entries", _pak->path().string(), entries.size() );

        for ( const auto& entry : entries ) {
            std::print( "{}\n", entry._name );
        }

        _exitCode = 0;
    }

    auto printBspHeader( std::string_view name ) -> void {
        const auto entry{ _pak->find( name ) };

        if ( !entry.has_value() ) {
            tire::log::error()( "pak: entry not found: {}", name );
            _exitCode = 1;

            return;
        }

        auto bspData = _pak->read( *entry );

        const auto level = tire::Level{ std::move( bspData ) };

        level.printHeader();

        _exitCode = 0;
    }

    auto printMdlHeader( std::string_view name ) -> void {
        const auto entry{ _pak->find( name ) };

        if ( !entry.has_value() ) {
            tire::log::error()( "pak: entry not found: {}", name );
            _exitCode = 1;

            return;
        }

        auto mdlData = _pak->read( *entry );

        const auto mdl = tire::Mdl{ std::move( mdlData ) };

        mdl.printHeader();

        _exitCode = 0;
    }

    auto dumpLmp( std::string_view name ) -> void {
        const std::string_view palettePath{ "gfx/palette.lmp" };

        const auto entry{ _pak->find( name ) };

        if ( !entry.has_value() ) {
            tire::log::error()( "pak: entry not found: {}", name );
            _exitCode = 1;

            return;
        }

        const auto paletteEntry{ _pak->find( palettePath ) };

        if ( !paletteEntry.has_value() ) {
            tire::log::error()( "pak: palette entry {} not found in {}", palettePath, _pak->path().string() );
            _exitCode = 1;

            return;
        }

        auto paletteData = _pak->read( *paletteEntry );

        constexpr size_t paletteSize{ 768 };

        if ( paletteData.size() != paletteSize ) {
            tire::log::error()( "pak: palette entry {} has size {} bytes, expected {}", palettePath,
                                paletteData.size(), paletteSize );
            _exitCode = 1;

            return;
        }

        auto palette = std::array<std::byte, paletteSize>{};

        std::memcpy( palette.data(), paletteData.data(), palette.size() );

        auto lmpData = _pak->read( *entry );

        const auto image = tire::QImage{ std::move( lmpData ), palette };

        const auto outPath = std::filesystem::path{ name }.filename().replace_extension( ".tga" ).string();

        image.writeToFile( outPath );

        tire::log::info()( "pak: dumped {} ({}x{}) to {}", name, image.width(), image.height(), outPath );

        _exitCode = 0;
    }

private:
    std::shared_ptr<tire::Pak> _pak;

    bool _requested{};
    int _exitCode{};
};
