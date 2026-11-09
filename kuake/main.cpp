
#include <print>
#include <exception>

import barewindow;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake..." );

    try {
        const auto pakTest{ PakTest{ argc, argv } };

        if ( pakTest.requested() ) {
            return pakTest.exitCode();
        }

        auto foo = BareWindow{};
        foo.loop();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );
        return 1;
    }

    return 0;
}
