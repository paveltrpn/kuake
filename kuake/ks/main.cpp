
#include <print>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>

import server;
import log;
import engcontrol;
import time;
import pak;
import io;

auto printHelp() -> void {
    std::println( "usage: ks [options]" );
    std::println( "" );
    std::println( "options:" );
    std::println( "  --id_dir <path>  path to the id1 directory (default: <base_path>/id1)" );
    std::println( "  --help           print this help and exit" );
}

auto parseCmdLineArgs( int argc, char** argv ) -> std::optional<std::filesystem::path> {
    auto idPath = std::optional<std::filesystem::path>{};

    for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
        const auto arg = std::string{ argv[i] };

        if ( arg == "--help" ) {
            printHelp();

            std::exit( 0 );
        }

        if ( arg == "--id_dir" ) {
            if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                throw std::runtime_error( "server: --id_dir requires a path argument" );
            }

            ++i;

            idPath = std::filesystem::path{ argv[i] };

            continue;
        }

        tire::log::warning( "server: unknown command line argument \"{}\"", arg );
    }

    return idPath;
}

// ============================================================================
// ============== Server ======================================================
// ============================================================================

auto main( int argc, char** argv ) -> int {
    // Init singltons.
    {
        try {
            tire::Time::init();

            tire::Logger::init( "server.log" );

            tire::Scheduler::init();

            tire::EngControl::init();
        } catch ( const std::exception& e ) {
            std::println( "Exception durning singltos initialization:\n{}!", e.what() );
            return 1;
        }
    }

    const auto finalize = []() -> void {
        // NOTE: Finalize other singletons?

        tire::Scheduler::ptr()->shutdown();
        tire::log::info( "Kuake server stopped." );
        tire::Logger::ptr()->flushAndStop();
        tire::Time::ptr()->shutdown();
    };

    // Default id directory can only be resolved after EngControl init.
    const auto defaultIdPath = tire::EngControl::basePath() / "id1";

    // Pick the id directory from command line arguments if given.
    auto idPath = defaultIdPath;

    try {
        const auto cmdIdPath = parseCmdLineArgs( argc, argv );

        if ( cmdIdPath.has_value() ) {
            idPath = cmdIdPath.value();
        }
    } catch ( const std::exception& e ) {
        std::println( "Command line parse exception:\n{}!", e.what() );

        finalize();

        return 1;
    }

    try {
        auto server = tire::KuakeServer{ idPath };
        server.run();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        finalize();

        return 1;
    }

    finalize();

    return 0;
}
