
#include <print>
#include <exception>

import server;

auto main( int argc, char** argv ) -> int {
    std::println( "start kuake server..." );

    try {
        auto server = tire::KuakeServer{};

        return server.run();
    } catch ( const std::exception& e ) {
        std::println( "Caught exception: {}!", e.what() );
        return 1;
    }
}
