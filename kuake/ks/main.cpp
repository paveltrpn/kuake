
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
import pak;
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

    // The pak path must survive the parse scope.
    auto pakPath = std::optional<std::string>{};

    try {
        const auto cmdOpt = tire::CmdOpt{ argc, argv };

        if ( cmdOpt.helpNeeded() ) {
            cmdOpt.help();

            finalize();

            return 0;
        }

        pakPath = cmdOpt.pakPath();
    } catch ( const std::exception& e ) {
        std::println( "Command line parse exception:\n{}!", e.what() );

        finalize();

        return 1;
    }

    if ( pakPath.has_value() ) {
        idPath = std::filesystem::path{ pakPath.value() };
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
