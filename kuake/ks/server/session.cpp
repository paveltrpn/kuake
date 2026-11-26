module;

#include <condition_variable>
#include <coroutine>
#include <cstddef>
#include <cstdint>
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

// Serves one connected client: validates the handshake, replies hello, then
// answers every keepalive with its own keepalive carrying the send time until
// the client leaves.
auto KuakeServer::runClientSession() -> tire::Task<int> {
    auto state{ ClientSessionState::AWAITING_HANDSHAKE };
    auto keepaliveCount{ size_t{ 0 } };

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

                state = ClientSessionState::AWAITING_KEEPALIVE;
                break;
            }

            case ClientSessionState::AWAITING_KEEPALIVE: {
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
                    tire::log::warning( "ks: unexpected keepalive message" );
                    state = ClientSessionState::FAILED;
                    break;
                }

                this->_lastKeepaliveTime = *keepalive;

                const auto age = Time::sysDoubleTime() - static_cast<double>( *keepalive );

                tire::log::info( "ks: keepalive received, time = {:.3f} s, age = {:.3f} s", *keepalive, age );

                const auto time = static_cast<float>( Time::sysDoubleTime() );

                const auto sendStatus = co_await _bridge->send( tire::keepalivePayload( time ) );

                if ( sendStatus != 0 ) {
                    tire::log::warning( "ks: keepalive send failed: {}", uv_strerror( sendStatus ) );
                    state = ClientSessionState::FAILED;
                    break;
                }

                ++keepaliveCount;

                tire::log::info( "ks: keepalive #{} sent, time = {:.3f} s", keepaliveCount, time );

                state = ClientSessionState::AWAITING_KEEPALIVE;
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
