module;

#include <condition_variable>
#include <memory>
#include <mutex>

export module server : server;

import engcontrol;
import transport;
import log;

import : session;

// ============================================================================
// ============== KuakeServer =================================================
// ============================================================================

export struct KuakeServer final : tire::Servant {
    KuakeServer( const KuakeServer& other ) = delete;
    KuakeServer( KuakeServer&& other ) = delete;
    auto operator=( const KuakeServer& other ) -> KuakeServer& = delete;
    auto operator=( KuakeServer&& other ) -> KuakeServer& = delete;

    KuakeServer() {
        //
        // Initialize EngControl singleton.
        tire::EngControl::init( this );
    };

    ~KuakeServer() = default;

    auto run() -> int {
        auto completion = SessionCompletion{};
        auto bridge = std::make_unique<tire::TcpBridge>();

        auto session = serveClients( *bridge, completion );

        // TODO: maybe initial suspend never?
        session.start();

        // TODO: working cycle of server.
        // while ( 1 ) {
        //     // Do server stuff
        //     tire::EngControl::parseAndDispath();
        // }

        std::unique_lock lock{ completion._mutex };
        completion._condition.wait( lock, [&completion]() -> bool {
            //
            return completion._finished;
        } );

        lock.unlock();

        bridge->close();

        // Join the event loop thread before the completed session frame is
        // destroyed by ~Task: the coroutine now runs to completion on that thread.
        bridge.reset();

        if ( session.exception() ) {
            tire::log::error()( "ks: session terminated by exception" );

            return 1;
        }

        return session.get();
    }
};
