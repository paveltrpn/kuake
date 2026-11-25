
#include <print>
#include <exception>

import server;
import log;
import engcontrol;
import io;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake server..." );

    tire::log::Logger::init( "server.log" );

    tire::Scheduler::init();

    tire::EngControl::init();

    auto exitCode{ 0 };

    try {
        auto server = tire::KuakeServer{};

        exitCode = server.run();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        exitCode = 1;
    }

    // NOTE: Finalize other singletons?

    tire::Scheduler::ptr()->shutdown();

    tire::log::Logger::ptr()->flushAndStop();

    return exitCode;
}
