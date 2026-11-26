module;

#include <condition_variable>
#include <coroutine>
#include <memory>
#include <mutex>
#include <string>

#include <uv.h>

export module server : server;

import engcontrol;
import transport;
import log;
import io;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };

constexpr auto kHandshakeFromKc = std::string_view{ "handshake_from_kc" };
constexpr auto kHelloFromKs = std::string_view{ "hello_from_ks" };

struct SessionCompletion {
    std::mutex _mutex{};
    std::condition_variable _condition{};
    bool _finished{ false };
};

enum class ClientSessionState {
    //
    AWAITING_HANDSHAKE,
    AWAITING_KEEPALIVE,
    COMPLETE,
    FAILED
};

// ============================================================================
// ============== KuakeServer =================================================
// ============================================================================

export struct KuakeServer final {
    KuakeServer( const KuakeServer& other ) = delete;
    KuakeServer( KuakeServer&& other ) = delete;
    auto operator=( const KuakeServer& other ) -> KuakeServer& = delete;
    auto operator=( KuakeServer&& other ) -> KuakeServer& = delete;

    KuakeServer()
        : _bridge{ std::make_unique<tire::TcpBridge>() } {
            //
        };

    ~KuakeServer() = default;

    auto run() -> int {
        _session = serveClients();

        // TODO: maybe initial suspend never?
        _session.start();

        // TODO: working cycle of server.
        // while ( 1 ) {
        //     // Do server stuff
        //     tire::EngControl::execute();
        // }

        std::unique_lock lock{ _sessionCompletion._mutex };
        _sessionCompletion._condition.wait( lock, [this]() -> bool {
            //
            return _sessionCompletion._finished;
        } );

        lock.unlock();

        _bridge->close();

        // Join the event loop thread before the completed session frame is
        // destroyed by ~Task: the coroutine now runs to completion on that thread.
        _bridge.reset();

        if ( _session.exception() ) {
            tire::log::error( "ks: session terminated by exception" );

            return 1;
        }

        return _session.get();
    }

private:
    auto runClientSession() -> tire::Task<int>;

    // Serves clients one after another on a single listener and gives up only on
    // listen or accept failure; per-client errors just move on to the next client.
    auto serveClients() -> tire::Task<int> {
        auto& bridge = *_bridge;
        auto& completion = _sessionCompletion;

        auto status = 0;

        const auto listenStatus = co_await bridge.listen( std::string{ kServerHost }, kServerPort );

        if ( listenStatus != 0 ) {
            tire::log::error( "ks: listen on {}:{} failed: {}", kServerHost, kServerPort, uv_strerror( listenStatus ) );

            status = 1;
        } else {
            tire::log::info( "ks: listening on {}:{}", kServerHost, kServerPort );

            auto serving = true;

            while ( serving ) {
                const auto clientStatus = co_await runClientSession();

                if ( clientStatus == 0 ) {
                    tire::log::info( "ks: waiting for the next client..." );
                } else {
                    tire::log::warning( "ks: client session failed, waiting for the next client..." );
                }

                const auto acceptStatus = co_await bridge.accept();

                if ( acceptStatus != 0 ) {
                    tire::log::error( "ks: accept failed: {}", uv_strerror( acceptStatus ) );

                    serving = false;
                    status = 1;
                }
            }
        }

        {
            const std::scoped_lock lock{ completion._mutex };
            completion._finished = true;
        }

        completion._condition.notify_all();

        co_return status;
    }

private:
    std::unique_ptr<tire::TcpBridge> _bridge{};
    tire::Task<int> _session{};
    SessionCompletion _sessionCompletion{};

    // Time reading of the last keepalive received from the client (senttime
    // parity); only the client session coroutine writes it on the uv thread.
    float _lastKeepaliveTime{};
};

}  // namespace tire
