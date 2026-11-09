module;

#include <filesystem>
#include <print>
#include <string_view>

export module barewindow : paktest;

import log;
import pak;

// ============================================================================
// ============== PakTest =====================================================
// ============================================================================

export struct PakTest final {
public:
    PakTest( int argc, char** argv )
        : _requested{}
        , _exitCode{} {
        const std::string_view pakKey{ "--pak" };

        for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
            if ( pakKey == argv[ i ] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing file name after --pak" );
                    _exitCode = 1;

                    return;
                }

                listEntries( std::filesystem::path{ argv[ i + 1 ] } );

                return;
            }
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
    auto listEntries( const std::filesystem::path& path ) -> void {
        const auto pak{ tire::Pak{ path } };
        const auto entries{ pak.entries() };

        tire::log::info()( "pak: opened {}, {} entries", pak.path().string(), entries.size() );

        for ( const auto& entry : entries ) {
            std::print( "{}\n", entry._name );
        }

        _exitCode = 0;
    }

private:
    bool _requested{};
    int _exitCode{};
};
