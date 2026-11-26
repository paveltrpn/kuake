module;

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <coroutine>

#include <uv.h>

export module client : session;

import io;
import time;
import transport;
import log;

import : client;
import : sessiondef;

namespace tire {

auto KuakeClient::runSession( tire::TcpBridge* bridge, SessionCompletion* completion ) -> tire::Task<int> {
    auto state{ NetSessionState::CONNECTING };
    auto failureStatus{ 0 };
    auto keepaliveCount{ size_t{ 0 } };

    while ( state != NetSessionState::COMPLETE && state != NetSessionState::FAILED &&
            state != NetSessionState::TRANSPORT_FAILED ) {
        switch ( state ) {
            case NetSessionState::CONNECTING: {
                const auto connectStatus =
                    co_await bridge->connect( std::string{ kServerHost }, kServerPort, tire::TcpBridgeRetryOptions{} );

                if ( connectStatus != 0 ) {
                    failureStatus = connectStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                tire::log::info( "kc: connected to {}:{}", kServerHost, kServerPort );

                state = NetSessionState::SENDING_HANDSHAKE;
                break;
            }

            case NetSessionState::SENDING_HANDSHAKE: {
                const auto sendStatus = co_await bridge->send( tire::handshakeRequestPayload() );

                if ( sendStatus != 0 ) {
                    failureStatus = sendStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                state = NetSessionState::RECEIVING_HANDSHAKE;
                break;
            }

            case NetSessionState::RECEIVING_HANDSHAKE: {
                const auto message = co_await bridge->read();

                if ( message._status != 0 ) {
                    failureStatus = message._status;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                const auto handshake = tire::parseHandshakeReply( message._payload );

                if ( !handshake ) {
                    tire::log::warning( "kc: unexpected handshake reply" );
                    state = NetSessionState::FAILED;
                    break;
                }

                if ( handshake->_type == HandshakeReply::REJECT ) {
                    tire::log::warning( "kc: handshake rejected: {}", handshake->_reason );
                    state = NetSessionState::FAILED;
                    break;
                }

                tire::log::info( "kc: handshake done, keepalive every {} ms", kKeepaliveDelayMilliseconds );

                state = NetSessionState::KEEPALIVE_DELAY;
                break;
            }

            case NetSessionState::KEEPALIVE_DELAY: {
                const auto delayStatus = co_await bridge->delay( kKeepaliveDelayMilliseconds );

                if ( delayStatus == UV_ECANCELED ) {
                    state = NetSessionState::COMPLETE;
                    break;
                }

                if ( delayStatus != 0 ) {
                    failureStatus = delayStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                state = NetSessionState::SENDING_KEEPALIVE;
                break;
            }

            case NetSessionState::SENDING_KEEPALIVE: {
                const auto time = static_cast<float>( Time::sysDoubleTime() );
                const auto sendStatus = co_await bridge->send( keepalivePayload( time ) );

                if ( sendStatus != 0 ) {
                    failureStatus = sendStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                tire::log::info( "kc: keepalive sent, time = {:.3f} s", time );

                state = NetSessionState::RECEIVING_KEEPALIVE;
                break;
            }

            case NetSessionState::RECEIVING_KEEPALIVE: {
                const auto message = co_await bridge->read();

                if ( message._status == UV_ECANCELED ) {
                    state = NetSessionState::COMPLETE;
                    break;
                }

                if ( message._status == UV_EOF || message._status == UV_ECONNRESET ) {
                    tire::log::warning( "kc: server gone" );
                    state = NetSessionState::FAILED;
                    break;
                }

                if ( message._status != 0 ) {
                    failureStatus = message._status;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                const auto keepalive = tire::parseKeepalive( message._payload );

                if ( !keepalive ) {
                    tire::log::warning( "kc: unexpected keepalive message" );
                    state = NetSessionState::FAILED;
                    break;
                }

                ++keepaliveCount;

                this->_lastKeepaliveTime = *keepalive;

                const auto age = Time::sysDoubleTime() - static_cast<double>( *keepalive );

                tire::log::info( "kc: keepalive #{} received, time = {:.3f} s, age = {:.3f} s", keepaliveCount,
                                 *keepalive, age );

                state = NetSessionState::KEEPALIVE_DELAY;
                break;
            }

            case NetSessionState::COMPLETE:
            case NetSessionState::FAILED:
            case NetSessionState::TRANSPORT_FAILED: {
                break;
            }
        }
    }

    switch ( state ) {
        case NetSessionState::FAILED: {
            tire::log::warning( "kc: network session failed, server gone" );

            break;
        }

        case NetSessionState::TRANSPORT_FAILED: {
            tire::log::warning( "kc: transport failure: {}", uv_strerror( failureStatus ) );

            break;
        }

        case NetSessionState::CONNECTING:
        case NetSessionState::SENDING_HANDSHAKE:
        case NetSessionState::RECEIVING_HANDSHAKE:
        case NetSessionState::KEEPALIVE_DELAY:
        case NetSessionState::SENDING_KEEPALIVE:
        case NetSessionState::RECEIVING_KEEPALIVE:
        case NetSessionState::COMPLETE: {
            break;
        }
    }

    {
        const std::scoped_lock lock{ completion->_mutex };
        completion->_finished = true;
    }

    completion->_condition.notify_all();

    if ( state == NetSessionState::COMPLETE ) {
        co_return 0;
    }

    co_return 1;
}

}  // namespace tire
