
#include <print>
#include <exception>

import client;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake client..." );

    try {
        auto foo = tire::KuakeClient{ argc, argv };
        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );
        return 1;
    }

    return 0;
}
