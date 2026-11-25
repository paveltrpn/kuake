
#include <print>
#include <exception>

import server;
import log;
import engcontrol;
import io;

auto main( int argc, char** argv ) -> int {
    tire::log::Logger::init( "server.log" );

    tire::log::info( "Kuake server start..." );

    tire::Scheduler::init();

    tire::EngControl::init();

    const auto finalize = []() -> void {
        // NOTE: Finalize other singletons?

        tire::Scheduler::ptr()->shutdown();

        tire::log::info( "Kuake server stopped." );

        tire::log::Logger::ptr()->flushAndStop();
    };

    try {
        auto server = tire::KuakeServer{};
        server.run();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        finalize();

        return 1;
    }

    finalize();

    return 0;
}
