
#include <print>
#include <exception>
#include <memory>
#include <filesystem>

import client;
import log;
import engcontrol;
import io;

namespace {

// Owned ks server process handle.
std::shared_ptr<tire::Process> serverProcess{};

}  // namespace

auto startServer() -> void {
    const auto path = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

    if ( !std::filesystem::exists( path ) ) {
        tire::log::error( "kc: server executable not found: {}", path.string() );

        return;
    }

    serverProcess = std::make_shared<tire::Process>( tire::Scheduler::ptr() );
    serverProcess->start( path.string(), "" );
}

auto stopServer() -> void {
    serverProcess->stop();
    serverProcess.reset();
}

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake client..." );

    tire::log::Logger::init( "client.log" );

    tire::Scheduler::init();

    tire::EngControl::init();

    // Spawn the default ks server with no
    // arguments, the net session below absorbs its startup latency.
    startServer();

    try {
        auto foo = tire::KuakeClient{ argc, argv };

        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        stopServer();

        tire::log::Logger::ptr()->flushAndStop();

        return 1;
    }

    stopServer();

    // NOTE: Finalize other singletons?

    tire::Scheduler::ptr()->shutdown();

    tire::log::Logger::ptr()->flushAndStop();

    return 0;
}
