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

namespace tire {

constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
constexpr auto kServerPort = uint16_t{ 45454 };

constexpr auto kServerTickMilliseconds = uint64_t{ 16 };

// Server side of the Ironwail-style control handshake, endpoint owned by
// design: the client sends [HANDSHAKE][CONNECT]["QUAKE" + NUL][version], the
// server answers with either [HANDSHAKE][ACCEPT] or [HANDSHAKE][REJECT]
// [reason + NUL]. Duplicated version constants are intentional, a skew
// between client and server is exactly what the negotiation catches.

constexpr auto kHandshakeMagic = std::string_view{ "QUAKE" };

constexpr auto kHandshakeProtocolVersion = uint8_t{ 3 };

constexpr auto kHandshakeVersionMismatchReason = std::string_view{ "Incompatible version." };

enum class HandshakeCode : uint8_t {
    //
    CONNECT = 0x01,
    ACCEPT = 0x81,
    REJECT = 0x82,
};

enum class ServerStateEnum {
    //
    ALONE,
    HANDHAKE_DONE
};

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
            Time::sysSleep( static_cast<double>( kServerTickMilliseconds ) );
        }
    }

private:
    // Dispatches one drained message. Message driven, not status polled: a
    // fresh handshake request is handled regardless of the state, because a
    // status poll can miss a fast disconnect and re-accept swap between
    // ticks.
    auto handleMessage( std::span<std::byte> payload ) -> void {
        if ( payload.empty() ) {
            log::warning( "ks: empty message, dropped" );

            return;
        }

        const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

        switch ( type ) {
            case: GameMsgType::HANDSHAKE ) {
                    handleHandshake( payload );

                    return;
                }

                if ( _networkState == ServerStateEnum::HANDHAKE_DONE ) {
                    respond( payload );

                    return;
                }
        }

        log::warning( "ks: unexpected message before handshake, dropped" );
    }

    // Handles a handshake request regardless of the current state. A bad
    // request is logged and dropped, a version mismatch additionally sends
    // a reject, no session teardown either way.
    auto handleHandshake( std::span<std::byte> payload ) -> void {
        if ( payload.size() < 2 ) {
            log::warning( "ks: short handshake request, dropped" );

            return;
        }

        const auto code = static_cast<HandshakeCode>( std::to_integer<uint8_t>( payload[1] ) );

        if ( code != HandshakeCode::CONNECT ) {
            log::warning( "ks: unexpected handshake request code, dropped" );

            return;
        }

        const auto magic = msgcodec::readString( payload, 2 );

        if ( !magic || *magic != kHandshakeMagic ) {
            log::warning( "ks: unexpected handshake magic, dropped" );

            return;
        }

        const auto version = msgcodec::readUint8( payload, 2 + kHandshakeMagic.size() + 1 );

        if ( !version ) {
            log::warning( "ks: short handshake version, dropped" );

            return;
        }

        log::info( "ks: handshake request received, version = {}", *version );

        if ( *version != kHandshakeProtocolVersion ) {
            // Build the CCREP_REJECT reply:
            // [HANDSHAKE][REJECT][reason + NUL]. A UV_ENOTCONN send
            // is silent, there is no client between accepts.
            _sendBuffer.flush();

            _sendBuffer.writeByte( GameMsgType::HANDSHAKE );
            _sendBuffer.writeByte( static_cast<uint8_t>( HandshakeCode::REJECT ) );
            _sendBuffer.writeString( kHandshakeVersionMismatchReason );

            if ( !_sendBuffer.check() ) {
                log::warning( "ks: handshake reject does not fit the send buffer" );

                return;
            }

            const auto sendStatus = _session.trySend( _sendBuffer.data() );

            if ( sendStatus != 0 && sendStatus != UV_ENOTCONN ) {
                log::warning( "ks: handshake reject send failed: {}", uv_strerror( sendStatus ) );
            }

            log::warning( "ks: rejected client protocol version {}", *version );

            // Stay alone, the client exits itself; the EOF read then makes
            // the pump accept the next client.
            return;
        }

        // Build the CCREP_ACCEPT reply: [HANDSHAKE][ACCEPT].
        _sendBuffer.flush();

        _sendBuffer.writeByte( GameMsgType::HANDSHAKE );
        _sendBuffer.writeByte( static_cast<uint8_t>( HandshakeCode::ACCEPT ) );

        if ( !_sendBuffer.check() ) {
            log::warning( "ks: handshake accept does not fit the send buffer" );

            return;
        }

        const auto sendStatus = _session.trySend( _sendBuffer.data() );

        if ( sendStatus != 0 && sendStatus != UV_ENOTCONN ) {
            log::warning( "ks: handshake accept send failed: {}", uv_strerror( sendStatus ) );
        }

        _networkState = ServerStateEnum::HANDHAKE_DONE;

        log::info( "ks: handshake done" );
    }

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

                _sendBuffer.flush();

                _sendBuffer.writeByte( GameMsgType::KEEPALIVE );
                _sendBuffer.writeFloat( static_cast<float>( now ) );

                if ( !_sendBuffer.check() ) {
                    log::warning( "ks: keepalive does not fit the send buffer" );
                    break;
                }

                const auto sendStatus = _session.trySend( _sendBuffer.data() );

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

            default: {
                break;
            }
        }
    }

private:
    // Network state of the current connection: game traffic is answered
    // only after the handshake is done.
    ServerStateEnum _networkState{ ServerStateEnum::ALONE };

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
