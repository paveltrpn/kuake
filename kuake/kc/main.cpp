
#include <print>
#include <exception>
#include <memory>
#include <filesystem>

import client;
import log;
import engcontrol;
import io;
import time;

auto main( int argc, char** argv ) -> int {
    tire::Time::init();

    tire::log::Logger::init( "client.log" );

    tire::log::info<false>( "Kuake client start..." );

    tire::Scheduler::init();

    tire::EngControl::init();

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
        auto foo = tire::KuakeClient{ argc, argv };
        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        finalize();

        return 1;
    }

    finalize();

    return 0;
}
