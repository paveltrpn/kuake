
#include <print>
#include <exception>
#include <memory>
#include <filesystem>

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

auto parseCmdLineArgs( int argc, char** argv ) -> void {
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

            // _id1Path = std::string{ argv[i] };

            continue;
        }

        tire::log::warning( "client: unknown command line argument \"{}\"", arg );
    }
}

auto main( int argc, char** argv ) -> int {
    // Init singltons.
    {
        tire::Time::init();

        tire::log::Logger::init( "client.log" );

        tire::log::info( "Kuake client start..." );

        tire::Scheduler::init();

        tire::EngControl::init();
    }

    // Cummulative singletons finalization.
    const auto finalizeSingltons = []() -> void {
        tire::Scheduler::ptr()->shutdown();
        tire::log::Logger::ptr()->flushAndStop();
        tire::Time::ptr()->shutdown();
    };

    // Default id directory can only be resolved after EngControl init.
    const auto defaultIdPath = tire::EngControl::basePath() / "id1";

    // Read available pak files. If not exist then nothing to start.
    auto paks = std::shared_ptr<tire::PakCollection>{};
    {
        try {
            paks = std::make_shared<tire::PakCollection>( defaultIdPath );
        } catch ( const std::exception& e ) {
            std::println( "Caught exception: {}!", e.what() );
            finalizeSingltons();
            return 1;
        }
    }

    // Spawn the default ks server. If fails then nothing to start.
    auto serverProcess = std::shared_ptr<tire::Process>{};
    {
        const auto path = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

        if ( !std::filesystem::exists( path ) ) {
            tire::log::error( "kc: server executable not found: {}", path.string() );

            finalizeSingltons();

            return 1;
        }

        try {
            serverProcess = std::make_shared<tire::Process>( tire::Scheduler::ptr() );

            // TODO: Pass paks directory path, if we reach this point then pak file exists.
            serverProcess->start( path.string(), "" );
        } catch ( const std::exception& e ) {
            std::println( "Caught exception: {}!", e.what() );
            finalizeSingltons();
            return 1;
        }
    }

    // Initialize client itself.
    auto client = std::shared_ptr<tire::KuakeClient>{};
    {
        try {
            client = std::make_shared<tire::KuakeClient>( std::move( paks ) );

            // Start main loop.
            client->loop();
        } catch ( const std::exception& e ) {
            std::println( "Caught exception: {}!", e.what() );
            finalizeSingltons();
            return 1;
        }
    }

    // Normal exit.
    finalizeSingltons();

    return 0;
}
