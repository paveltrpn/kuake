module;

#include <memory>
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
            if ( pakKey == argv[i] ) {
                _requested = true;

                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    tire::log::error()( "pak: missing file name after --pak" );
                    _exitCode = 1;

                    return;
                }

                _pak = std::make_shared<tire::Pak>( tire::Pak{ std::filesystem::path{ argv[i + 1] } } );

                listEntries();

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
    auto listEntries() -> void {
        const auto entries{ _pak->entries() };

        tire::log::info()( "pak: opened {}, {} entries", _pak->path().string(), entries.size() );

        for ( const auto& entry : entries ) {
            std::print( "{}\n", entry._name );
        }

        _exitCode = 0;
    }

private:
    std::shared_ptr<tire::Pak> _pak;

    bool _requested{};
    int _exitCode{};
};
