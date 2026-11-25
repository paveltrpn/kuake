
#include <print>
#include <exception>

import server;
import log;
import engcontrol;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake server..." );

    tire::log::Logger::init( "client.log" );

    tire::EngControl::init();

    try {
        auto server = tire::KuakeServer{};

        return server.run();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        return 1;
    }

    // NOTE: Finalize other singletons?

    tire::log::Logger::ptr()->flushAndStop();

    return 0;
}
