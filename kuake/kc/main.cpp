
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
    tire::Time::init();

    tire::log::Logger::init( "client.log" );

    tire::log::info<false>( "Kuake client start..." );

    tire::Scheduler::init();

    tire::EngControl::init();

    std::shared_ptr<tire::PakCollection> paks{};
    {
        // Default id directory can only be resolved after EngControl init.
        const auto defaultIdPath = tire::EngControl::basePath() / "id1";
        paks = std::make_shared<tire::PakCollection>( defaultIdPath );
    }

    // Spawn the default ks server with no
    // arguments, the net session below absorbs its
    // startup latency.
    std::shared_ptr<tire::Process> serverProcess{};
    {
        const auto path = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

        if ( !std::filesystem::exists( path ) ) {
            tire::log::error( "kc: server executable not found: {}", path.string() );

            return 1;
        }

        serverProcess = std::make_shared<tire::Process>( tire::Scheduler::ptr() );
        serverProcess->start( path.string(), "" );
    }

    const auto finalize = [&serverProcess]() -> void {
        serverProcess.reset();

        // NOTE: Finalize other singletons?

        tire::Scheduler::ptr()->shutdown();

        tire::log::info( "Kuake client stopped." );

        tire::log::Logger::ptr()->flushAndStop();

        tire::Time::ptr()->shutdown();
    };

    try {
        auto foo = tire::KuakeClient{ std::move( paks ) };
        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        finalize();

        return 1;
    }

    finalize();

    return 0;
}
