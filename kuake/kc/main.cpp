
#include <print>
#include <exception>

import barewindow;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake..." );

    try {
        auto foo = BareWindow{ argc, argv };
        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );
        return 1;
    }

    return 0;
}
