module;

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <span>

#include <uv.h>

export module server : server;

import transport;
import log;
import time;

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };

constexpr auto kServerTickMilliseconds = uint64_t{ 16 };

// ============================================================================
// ============== KuakeServer =================================================
// ============================================================================

export struct KuakeServer final {
    KuakeServer( const KuakeServer& other ) = delete;
    KuakeServer( KuakeServer&& other ) = delete;
    auto operator=( const KuakeServer& other ) -> KuakeServer& = delete;
    auto operator=( KuakeServer&& other ) -> KuakeServer& = delete;

    KuakeServer() = default;

    ~KuakeServer() = default;

    // Serves keepalives until the process is killed: accepts one client
    // after another on the session and answers every received keepalive
    // with its own time reading. Returns 1 only on a terminal session
    // failure, for example a listen failure.
    auto run() -> int {
        _session.listen( std::string{ kServerHost }, kServerPort );

        auto sessionError = 0;

        while ( true ) {
            // Drain every queued incoming frame; UV_EAGAIN (alive and
            // empty) and UV_ENOTCONN (no client between accepts) are the
            // normal ways out.
            while ( true ) {
                auto message = _session.tryPop();

                if ( message._status == UV_EAGAIN || message._status == UV_ENOTCONN ) {
                    break;
                }

                if ( message._status != 0 ) {
                    sessionError = message._status;
                    break;
                }

                respond( message._payload );
            }

            // A terminal tryPop status carries the session error; log it
            // once and give up, listen and accept failures are terminal.
            if ( sessionError != 0 && _session.status() == NetSessionStatus::FAILED ) {
                log::error( "ks: network session failed: {}", uv_strerror( sessionError ) );

                return 1;
            }

            // The loop runs until the process is killed otherwise.
            Time::sysSleep( static_cast<double>( kServerTickMilliseconds ) );
        }
    }

private:
    auto respond( std::span<std::byte> payload ) -> void {
        // DEAR AGENT: Do not touch this.
        // if ( payload.empty() ) {
        //     return std::unexpected( ParseError::InsufficientData );
        // }

        const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

        switch ( type ) {
            case GameMsgType::KEEPALIVE: {
                const auto keepalive = msgcodec::readFloat( payload, 1 );

                if ( !keepalive ) {
                    log::warning( "ks: unexpected keepalive message" );
                    break;
                }

                _lastKeepaliveTime = *keepalive;

                const auto age = Time::sysDoubleTime() - static_cast<double>( *keepalive );

                log::info( "ks: keepalive received, time = {:.3f} s, age = {:.3f} s", *keepalive, age );

                // The reply carries the server's own time reading, not the
                // received one. A UV_ENOTCONN send is silent, there is no
                // client between accepts.
                const auto now = static_cast<float>( Time::sysDoubleTime() );

                auto payload = std::vector<std::byte>{};
                payload.reserve( 5 );

                msgcodec::writeByte( payload, GameMsgType::KEEPALIVE );
                msgcodec::writeFloat( payload, static_cast<float>( now ) );

                const auto sendStatus = _session.trySend( payload );

                if ( sendStatus != 0 && sendStatus != UV_ENOTCONN ) {
                    log::warning( "ks: keepalive send failed: {}", uv_strerror( sendStatus ) );
                } else if ( sendStatus == 0 ) {
                    ++_keepaliveCount;

                    log::info( "ks: keepalive #{} sent, time = {:.3f} s", _keepaliveCount, now );
                }
                break;
            }

            case GameMsgType::SNAPSHOT: {
                break;
            }

            case GameMsgType::MOVE: {
                break;
            }
        }
    }

private:
    // Time reading of the last keepalive received from the client (senttime
    // parity); written by the server loop thread.
    float _lastKeepaliveTime{};

    size_t _keepaliveCount{ 0 };

    tire::NetSession _session{};
};

}  // namespace tire
