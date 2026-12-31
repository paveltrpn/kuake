
#include <print>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>

import server;
import common;
import log;
import engcontrol;
import time;
import fileres;
import io;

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

            tire::EngineControl::init();
        } catch ( const tire::exception::fatal& e ) {
            std::println( "Exception durning singltos initialization:\n{}!", e.what() );
            return 1;
        }
    }

    auto paks = std::shared_ptr<tire::Storage>{};
    auto server = std::shared_ptr<tire::KuakeServer>{};

    const auto finalize = [&server]() -> void {
        server.reset();

        // NOTE: Finalize other singletons?

        tire::Scheduler::ptr()->shutdown();

        // We still can log something.
        tire::log::info( "Kuake server stopped." );

        tire::Logger::ptr()->flushAndStop();
        tire::Time::ptr()->shutdown();
    };

    // Parse command line arguments, the pak path must survive the parse scope.
    auto cmdOpt = std::shared_ptr<tire::CmdOpt>{};
    try {
        cmdOpt = std::make_shared<tire::CmdOpt>( argc, argv );

        if ( cmdOpt->helpNeeded() ) {
            cmdOpt->help();

            finalize();

            return 0;
        }

    } catch ( const tire::exception::fatal& e ) {
        std::println( "Command line parse exception:\n{}!", e.what() );

        finalize();

        return 1;
    }

    // Obtain a pak path.
    const auto pakPath = cmdOpt->pakPath();

    auto idPath = tire::EngineControl::basePath() / "id1";
    if ( pakPath.has_value() ) {
        idPath = std::filesystem::path{ pakPath.value() };
    }

    // Read available pak files. If not exist then nothing to start.
    {
        try {
            paks = std::make_shared<tire::Storage>( idPath );
        } catch ( const tire::exception::fatal& e ) {
            std::println( "Pak initialization exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    try {
        server = std::make_shared<tire::KuakeServer>( std::move( paks ), cmdOpt->svDidicated(), cmdOpt->svLonglive(),
                                                      cmdOpt->execString() );

        server->loop();
    } catch ( const tire::exception::fatal& e ) {
        std::println( "Caught exception: {}!", e.what() );
        finalize();
        return 1;
    }

    finalize();

    return 0;
}
