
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
import fileres;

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

            tire::EngineControl::init();
        } catch ( const tire::exception::fatal& e ) {
            std::println( "Exception durning singletons initialization:\n{}!", e.what() );
            return 1;
        }
    }

    auto paks = std::shared_ptr<tire::Storage>{};
    auto serverProcess = std::shared_ptr<tire::Process>{};
    auto client = std::shared_ptr<tire::KuakeClient>{};

    const auto finalize = [&client, &serverProcess]() -> void {
        client.reset();
        serverProcess.reset();

        tire::Scheduler::ptr()->shutdown();

        // We still can log something.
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

    } catch ( const tire::exception::fatal& e ) {
        tire::log::error( "Command line parse exception:\n{}!", e.what() );

        finalize();

        return 1;
    }

    // TODO:
    //
    // Loading content
    // ---------------
    // - Load a .pak file (e.g. id1/pak0.pak) from a Quake data directory.
    //   The full directory layout around the pak is used, so custom content
    //   in the same game directory is picked up as usual.
    // - Mission packs are detected automatically from the content path:
    //     * "hipnotic" -> Scourge of Armagon  (-hipnotic)
    //     * "rogue"    -> Dissolution of Eternity (-rogue)
    //     * "quoth"    -> Quoth (-quoth)
    // - Any other (non-id1) game directory is launched as a mod via -game,
    //   so total conversions and standalone mods work by loading their pak
    //   from inside their own directory.
    //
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
            tire::log::error( "Pak initialization exception:\n{}!", e.what() );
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
            // The paks directory is passed quoted.
            serverProcess = std::make_shared<tire::Process>( path.string(), "--pakpath \"" + idPath.string() + "\"" );
        } catch ( const tire::exception::fatal& e ) {
            tire::log::error( "Server process start exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Initialize client itself.
    {
        try {
            client = std::make_shared<tire::KuakeClient>( std::move( paks ), cmdOpt->clAlone(), cmdOpt->noGrub(), cmdOpt->execString() );

            // Start main loop.
            client->loop();
        } catch ( const tire::exception::fatal& e ) {
            tire::log::error( "Client start exception:\n{}!", e.what() );
            finalize();
            return 1;
        }
    }

    // Normal exit.
    finalize();

    return 0;
}
