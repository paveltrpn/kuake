module;

#include <condition_variable>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <uv.h>

export module server : session;

import io;
import time;
import transport;
import log;

import : server;

namespace tire {

auto toPayload( std::string_view message ) -> std::vector<std::byte> {
    auto payload = std::vector<std::byte>{};
    payload.reserve( message.size() );

    for ( const auto character : message ) {
        payload.push_back( static_cast<std::byte>( character ) );
    }

    return payload;
}

auto payloadToString( const std::vector<std::byte>& payload ) -> std::string {
    auto message = std::string{};
    message.reserve( payload.size() );

    for ( const auto byte : payload ) {
        message.push_back( static_cast<char>( byte ) );
    }

    return message;
}

// Parses a typed keepalive frame: one GameMsgType byte followed by a
// little-endian float of the client's time reading; anything else is a
// protocol error for the current session state.
auto parseKeepalive( const std::vector<std::byte>& payload ) -> std::expected<float, ParseError> {
    if ( payload.empty() ) {
        return std::unexpected( ParseError::InsufficientData );
    }

    const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

    if ( type != GameMsgType::KEEPALIVE ) {
        return std::unexpected( ParseError::InvalidMessageType );
    }

    return GameMsgCodec::readFloat( payload, 1 );
}

// Serves one connected client: validates the handshake, replies hello, then
// answers every ping with a pong after a fixed delay until the client leaves.
auto KuakeServer::runClientSession() -> tire::Task<int> {
    auto state{ ClientSessionState::AWAITING_HANDSHAKE };
    auto pingCount{ size_t{ 0 } };

    while ( state != ClientSessionState::COMPLETE && state != ClientSessionState::FAILED ) {
        switch ( state ) {
            case ClientSessionState::AWAITING_HANDSHAKE: {
                const auto message = co_await _bridge->read();

                if ( message._status == UV_EOF ) {
                    state = ClientSessionState::COMPLETE;
                    break;
                }

                if ( message._status != 0 ) {
                    tire::log::warning( "ks: client read failed: {}", uv_strerror( message._status ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                const auto handshake = payloadToString( message._payload );

                if ( handshake != kHandshakeFromKc ) {
                    tire::log::warning( "ks: unexpected handshake \"{}\"", handshake );
                    state = ClientSessionState::FAILED;
                    break;
                }

                const auto sendStatus = co_await _bridge->send( toPayload( kHelloFromKs ) );

                if ( sendStatus != 0 ) {
                    tire::log::warning( "ks: handshake reply send failed: {}", uv_strerror( sendStatus ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                tire::log::info( "ks: handshake done" );

                state = ClientSessionState::AWAITING_PING;
                break;
            }

            case ClientSessionState::AWAITING_PING: {
                const auto message = co_await _bridge->read();

                if ( message._status == UV_EOF ) {
                    state = ClientSessionState::COMPLETE;
                    break;
                }

                if ( message._status != 0 ) {
                    tire::log::warning( "ks: client read failed: {}", uv_strerror( message._status ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                const auto keepalive = parseKeepalive( message._payload );

                if ( !keepalive ) {
                    tire::log::warning( "ks: unexpected ping message" );
                    state = ClientSessionState::FAILED;
                    break;
                }

                const auto age = Time::sysDoubleTime() - static_cast<double>( *keepalive );

                tire::log::info( "ks: keepalive received, time = {:.3f} s, age = {:.3f} s", *keepalive, age );

                state = ClientSessionState::DELAYING_PONG;
                break;
            }

            case ClientSessionState::DELAYING_PONG: {
                const auto delayStatus = co_await _bridge->delay( kPingDelayMilliseconds );

                if ( delayStatus != 0 ) {
                    tire::log::warning( "ks: pong delay failed: {}", uv_strerror( delayStatus ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                const auto sendStatus = co_await _bridge->send( toPayload( kPong ) );

                if ( sendStatus != 0 ) {
                    tire::log::warning( "ks: pong send failed: {}", uv_strerror( sendStatus ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                ++pingCount;

                tire::log::info( "ks: ping #{} -> pong sent", pingCount );

                state = ClientSessionState::AWAITING_PING;
                break;
            }

            case ClientSessionState::COMPLETE:
            case ClientSessionState::FAILED: {
                break;
            }
        }
    }

    if ( state == ClientSessionState::COMPLETE ) {
        tire::log::info( "ks: client disconnected" );

        co_return 0;
    }

    co_return 1;
}

}  // namespace tire
