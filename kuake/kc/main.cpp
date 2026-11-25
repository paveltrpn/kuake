
#include <print>
#include <exception>

import client;
import log;
import engcontrol;
import io;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake client..." );

    tire::log::Logger::init( "client.log" );

    tire::Scheduler::init();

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

    tire::Scheduler::ptr()->shutdown();

    tire::log::Logger::ptr()->flushAndStop();

    return 0;
}
