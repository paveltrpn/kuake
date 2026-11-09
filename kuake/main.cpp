
#include <exception>

// import log;
import barewindow;

auto main( int argc, char** argv ) -> int {
    //tire::log::info()( "start kuake..." );

    try {
        const auto pakTest{ PakTest{ argc, argv } };

        if ( pakTest.requested() ) {
            return pakTest.exitCode();
        }

        auto foo = BareWindow{};
        foo.loop();
    } catch ( const std::exception& e ) {
        //tire::log::error()( "Caught exception: {}!", e.what() );
        return 1;
    }

    return 0;
}
