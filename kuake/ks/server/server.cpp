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
import common;
import log;
import time;
import protocol;

namespace tire {

constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
constexpr auto d_serverPort = uint16_t{ 45454 };
constexpr auto d_serverTickMilliseconds = uint64_t{ 16 };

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
        _session.listen( std::string{ d_serverHost }, d_serverPort );

        auto sessionError = 0;

        while ( true ) {
            // Drain every queued incoming frame; UV_EAGAIN (alive and
            // empty) and UV_ENOTCONN (no client between accepts) are the
            // normal ways out.
            while ( true ) {
                auto message = _session.tryPop();

                // NOTE: Signal that queue is empty, strange and unclear, change it.
                if ( message._status == UV_EAGAIN ) {
                    break;
                }

                if ( message._status == UV_ENOTCONN ) {
                    break;
                }

                if ( message._status != 0 ) {
                    sessionError = message._status;
                    break;
                }

                handleMessage( message._payload );
            }

            // A terminal tryPop status carries the session error; log it
            // once and give up, listen and accept failures are terminal.
            if ( sessionError != 0 && _session.status() == NetSessionStatus::FAILED ) {
                log::error( "ks: network session failed: {}", uv_strerror( sessionError ) );

                return 1;
            }

            // The loop runs until the process is killed otherwise.
            Time::sysSleep( static_cast<double>( d_serverTickMilliseconds ) );
        }
    }

private:
    // Dispatches one drained message. Message driven, not status polled: a
    // fresh signon request is handled regardless of the state, because a
    // status poll can miss a fast disconnect and re-accept swap between
    // ticks.
    auto handleMessage( std::span<std::byte> payload ) -> void {
        if ( payload.empty() ) {
            log::warning( "ks: empty message, dropped" );

            return;
        }

        const auto type = static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

        if ( type == sproto::GameMsgType::SIGNON ) {
            handleSignon( payload );

            return;
        }

        if ( _signonState == sproto::SignonEnum::SPAWNED ) {
            respond( payload );

            return;
        }

        log::warning( "ks: unexpected message before signon, dropped" );
    }

    // Server side of the signon plane. Handles a signon request regardless
    // of the current state. A short payload or an unknown code is logged and
    // dropped, no reject reply and no session teardown either way.
    auto handleSignon( std::span<std::byte> payload ) -> void {
        const auto code = msgcodec::readUint32( payload, 1 );

        if ( !code ) {
            log::warning( "ks: short signon request, dropped" );

            return;
        }

        if ( *code == sproto::d_sigonSpawnMe ) {
            log::info( "ks: signon spawn-me request received" );

            // Build signon spawn accepted reply: [SIGNON][SPAWN_ACCEPTED]
            _sendBuffer.flush();

            _sendBuffer.writeByte( sproto::GameMsgType::SIGNON );
            _sendBuffer.writeUint32( sproto::d_sigonSpawnAccepted );

            const auto sendStatus = _session.trySend( _sendBuffer.data() );

            if ( sendStatus != 0 && sendStatus != UV_ENOTCONN ) {
                log::warning( "ks: signon accept send failed: {}", uv_strerror( sendStatus ) );
            }

            _signonState = sproto::SignonEnum::SPAWNED;

            log::info( "ks: signon done, client spawned" );

            return;
        }

        if ( *code == sproto::d_sigonKickMe ) {
            // A client side kick code is not a server concern.
            log::warning( "ks: unexpected signon kick code, dropped" );

            return;
        }

        log::warning( "ks: unexpected signon request code, dropped" );
    }

    auto respond( std::span<std::byte> payload ) -> void {
        // DEAR AGENT: Do not touch this.
        // if ( payload.empty() ) {
        //     return std::unexpected( ParseError::InsufficientData );
        // }

        const auto type = static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

        switch ( type ) {
            case sproto::GameMsgType::SNAPSHOT: {
                const auto mark = msgcodec::readUint32( payload, 1 );

                if ( !mark ) {
                    log::warning( "ks: short snapshot message" );
                    break;
                }

                if ( *mark != sproto::d_keepaliveMark ) {
                    // A real game snapshot, decoded by the future movement code.
                    break;
                }

                const auto keepalive = msgcodec::readFloat( payload, 5 );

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

                _sendBuffer.flush();

                // Build keepalive msg: [SNAPSHOT][keepalive mark][SERVER NOW]
                _sendBuffer.writeByte( sproto::GameMsgType::SNAPSHOT );
                _sendBuffer.writeUint32( sproto::d_keepaliveMark );
                _sendBuffer.writeFloat( now );

                const auto sendStatus = _session.trySend( _sendBuffer.data() );

                if ( sendStatus != 0 && sendStatus != UV_ENOTCONN ) {
                    log::warning( "ks: keepalive send failed: {}", uv_strerror( sendStatus ) );
                } else if ( sendStatus == 0 ) {
                    ++_keepaliveCount;

                    log::info( "ks: keepalive #{} sent, time = {:.3f} s", _keepaliveCount, now );
                }

                break;
            }

            case sproto::GameMsgType::MOVE: {
                break;
            }

            default: {
                break;
            }
        }
    }

private:
    // Network state of the current connection: game traffic is answered
    // only after the signon is done.
    sproto::SignonEnum _signonState{ sproto::SignonEnum::ALONE };

    // Time reading of the last keepalive received from the client (senttime
    // parity); written by the server loop thread.
    float _lastKeepaliveTime{};

    size_t _keepaliveCount{ 0 };

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer _sendBuffer{};

    tire::NetSession _session{};
};

}  // namespace tire
