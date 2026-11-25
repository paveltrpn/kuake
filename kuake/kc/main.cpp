
#include <print>
#include <exception>

import client;
import log;
import engcontrol;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake client..." );

    tire::log::Logger::init( "client.log" );

    tire::EngControl::init();

    try {
        auto foo = tire::KuakeClient{ argc, argv };

        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );

        tire::log::Logger::ptr()->flushAndStop();

        return 1;
    }

    // NOTE: Finalize other singletons?

    tire::log::Logger::ptr()->flushAndStop();

    return 0;
}
