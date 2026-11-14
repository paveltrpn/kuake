module;

#include <memory>
#include <filesystem>
#include <print>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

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
        const std::string_view mdlKey{ "-mdl" };

        std::optional<std::string_view> pakPath{};

        bool mdlSeen{};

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

            if ( mdlKey == argv[i] ) {
                mdlSeen = true;

                // Consume every following token until the next '-'-prefixed
                // one or the end of argv.
                ++i;

                while ( i < static_cast<size_t>( argc ) ) {
                    const std::string_view arg{ argv[i] };

                    if ( arg.starts_with( '-' ) ) {
                        // Compensate the outer loop increment so the flag
                        // token is re-examined on the next iteration.
                        --i;

                        break;
                    }

                    _mdlFiles.emplace_back( arg );
                    ++i;
                }

                continue;
            }
        }

        // --pak wins over -mdl: print the entry list and exit.
        if ( pakPath.has_value() ) {
            _pak = std::make_shared<tire::Pak>( tire::Pak{ std::filesystem::path{ *pakPath } } );

            listEntries();

            return;
        }

        if ( mdlSeen && _mdlFiles.empty() ) {
            tire::log::error()( "pak: missing file names after -mdl" );
            _exitCode = 1;

            // Error paths exit through the requested() routing in main.
            _requested = true;

            return;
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

    [[nodiscard]] auto mdlFiles() const -> const std::vector<std::string>& {
        //
        return _mdlFiles;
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
    std::shared_ptr<tire::Pak> _pak{};

    std::vector<std::string> _mdlFiles{};

    bool _requested{};
    int _exitCode{};
};
