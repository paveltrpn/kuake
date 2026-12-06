
#include <print>
#include <exception>
#include <memory>
#include <filesystem>
#include <optional>

import client;
import log;
import engcontrol;
import io;
import time;
import pak;

auto printHelp() -> void {
    std::println( "usage: kc [options]" );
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
                throw std::runtime_error( "client: --id_dir requires a path argument" );
            }

            ++i;

            idPath = std::filesystem::path{ argv[i] };

            continue;
        }

        tire::log::warning( "client: unknown command line argument \"{}\"", arg );
    }

    return idPath;
}

// ============================================================================
// ============== Client ======================================================
// ============================================================================

auto main( int argc, char** argv ) -> int {
    // Init singltons.
    {
        try {
            tire::Time::init();

            tire::Logger::init( "client.log" );

            tire::Scheduler::init();

            tire::EngControl::init();
        } catch ( const std::exception& e ) {
            std::println( "Exception durning singltos initialization:\n{}!", e.what() );
            return 1;
        }
    }

    // Default id directory can only be resolved after EngControl init.
    const auto defaultIdPath = tire::EngControl::basePath() / "id1";

    // Pick the id directory from command line arguments if given.
    auto idPath = defaultIdPath;

    const auto cmdIdPath = parseCmdLineArgs( argc, argv );

    if ( cmdIdPath.has_value() ) {
        idPath = cmdIdPath.value();
    }

    auto paks = std::shared_ptr<tire::PakCollection>{};
    auto serverProcess = std::shared_ptr<tire::Process>{};
    auto client = std::shared_ptr<tire::KuakeClient>{};

    const auto finalize = [&client, &serverProcess]() -> void {
        client.reset();
        serverProcess.reset();

        tire::Scheduler::ptr()->shutdown();
        tire::log::info( "Kuake client stopped." );
        tire::Logger::ptr()->flushAndStop();
        tire::Time::ptr()->shutdown();
    };

    // Read available pak files. If not exist then nothing to start.
    {
        try {
            paks = std::make_shared<tire::PakCollection>( idPath );
        } catch ( const std::exception& e ) {
            std::println( "Pak initialization exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Spawn the default ks server. If fails then nothing to start.
    {
        const auto path = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

        if ( !std::filesystem::exists( path ) ) {
            tire::log::error( "Server executable not found:\n{}", path.string() );
            finalize();
            return 1;
        }

        try {
            serverProcess = std::make_shared<tire::Process>( tire::Scheduler::ptr() );

            // The paks directory is passed quoted, a path with spaces must
            // survive the whitespace tokenizer on the server side.
            serverProcess->start( path.string(), "--id_dir \"" + idPath.string() + "\"" );
        } catch ( const std::exception& e ) {
            std::println( "Server process start exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Initialize client itself.
    {
        try {
            client = std::make_shared<tire::KuakeClient>( std::move( paks ) );

            // Start main loop.
            client->loop();
        } catch ( const std::exception& e ) {
            std::println( "Client start exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Normal exit.
    finalize();

    return 0;
}
