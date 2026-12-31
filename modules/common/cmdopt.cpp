module;

#include <optional>
#include <print>
#include <stdexcept>
#include <string>

export module common : cmdopt;

namespace tire {

export struct CmdOpt final {
    CmdOpt() = delete;

    CmdOpt( int argc, char** argv ) {
        if ( argc > 0 && argv != nullptr && argv[0] != nullptr ) {
            _programName = std::string{ argv[0] };
        }

        parseArgs( argc, argv );
    }

    CmdOpt( const CmdOpt& ) = default;
    CmdOpt( CmdOpt&& ) = default;
    auto operator=( const CmdOpt& ) -> CmdOpt& = default;
    auto operator=( CmdOpt&& ) -> CmdOpt& = default;

    ~CmdOpt() = default;

    auto help() const -> void {
        std::println( "usage: {} [options]", _programName );
        std::println( "" );
        std::println( "options:" );
        std::println( "  --pakpath <path>  path to the id1 directory (default: <base_path>/id1)" );
        std::println( "  --alone           client starts the server process" );
        std::println( "  --nogrub          disable cursor grab at startup" );
        std::println( "  --didicated       server runs alone beside the client" );
        std::println( "  --longlive        use debug server keepalive timeout" );
        std::println( "  --exec <string>   string to execute" );
        std::println( "  --help            print this help and exit" );
    }

    [[nodiscard]]
    auto helpNeeded() const -> bool {
        //
        return _helpNeeded;
    }

    [[nodiscard]]
    auto pakPath() const -> std::optional<std::string> {
        //
        return _pakPath;
    }

    [[nodiscard]]
    auto clAlone() const -> bool {
        //
        return _clAlone;
    }

    [[nodiscard]]
    auto noGrub() const -> bool {
        return _noGrub;
    }

    [[nodiscard]]
    auto svDidicated() const -> bool {
        //
        return _svDidicated;
    }

    [[nodiscard]]
    auto svLonglive() const -> bool {
        return _svLonglive;
    }

    [[nodiscard]]
    auto execString() const -> std::optional<std::string> {
        //
        return _execString;
    }

private:
    auto parseArgs( int argc, char** argv ) -> void {
        for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
            const auto arg = std::string{ argv[i] };

            if ( arg == "--help" ) {
                _helpNeeded = true;

                continue;
            }

            if ( arg == "--pakpath" ) {
                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    throw std::runtime_error( "--pakpath requires a path argument" );
                }

                ++i;

                _pakPath = std::string{ argv[i] };

                continue;
            }

            if ( arg == "--alone" ) {
                _clAlone = true;

                continue;
            }

            if ( arg == "--nogrub" ) {
                _noGrub = true;

                continue;
            }

            if ( arg == "--didicated" ) {
                _svDidicated = true;

                continue;
            }

            if ( arg == "--longlive" ) {
                _svLonglive = true;

                continue;
            }

            if ( arg == "--exec" ) {
                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    throw std::runtime_error( "--exec requires a string argument" );
                }

                ++i;

                _execString = std::string{ argv[i] };

                continue;
            }

            std::println( "unknown command line argument \"{}\"", arg );
        }
    }

private:
    // Display help message (--help).
    bool _helpNeeded{};

    // Session wide user provided pak path (--pakpath "{path}").
    std::optional<std::string> _pakPath{};

    // Is client launch server process (--alone).
    bool _clAlone{};

    bool _noGrub{};

    // Server runs alone, bside of client (--didicated).
    bool _svDidicated{};

    bool _svLonglive{};

    // String to execute (--exec "{some tokens; to execute;}").
    std::optional<std::string> _execString{};

    // Program name for the help usage line, from argv[0].
    std::string _programName{ "kuake" };
};

}  // namespace tire
