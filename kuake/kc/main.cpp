
#include <print>
#include <exception>
#include <memory>
#include <filesystem>
#include <optional>

import client;
import common;
import log;
import engcontrol;
import io;
import time;
import pak;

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

    // Parse command line arguments, the pak path must survive the parse scope.
    auto cmdOpt = std::shared_ptr<tire::CmdOpt>{};
    try {
        cmdOpt = std::make_shared<tire::CmdOpt>( argc, argv );

        if ( cmdOpt->helpNeeded() ) {
            cmdOpt->help();

            finalize();

            return 0;
        }

    } catch ( const std::exception& e ) {
        std::println( "Command line parse exception:\n{}!", e.what() );

        finalize();

        return 1;
    }

    // Obtain a pak path.
    const auto pakPath = cmdOpt->pakPath();
    auto idPath = tire::EngControl::basePath() / "id1";
    if ( pakPath.has_value() ) {
        idPath = std::filesystem::path{ pakPath.value() };
    }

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

            // The paks directory is passed quoted.
            serverProcess->start( path.string(), "--pakpath \"" + idPath.string() + "\"" );
        } catch ( const std::exception& e ) {
            std::println( "Server process start exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Initialize client itself.
    {
        try {
            client = std::make_shared<tire::KuakeClient>( std::move( paks ), cmdOpt->clAlone(), cmdOpt->execString() );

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
