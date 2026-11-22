module;

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <coroutine>

#include <uv.h>

export module client : session;

import io;
import transport;
import log;

import : client;
import : sessiondef;

namespace tire {

    auto KuakeClient::runNetSession( tire::TcpBridge* bridge, ClientSessionCompletion* completion ) -> tire::Task<int> {
        auto state{ NetSessionState::CONNECTING };
        auto failureStatus{ 0 };
        auto pingCount{ size_t{ 0 } };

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

                    tire::log::info()( "kc: connected to {}:{}", kServerHost, kServerPort );

                    state = NetSessionState::SENDING_HANDSHAKE;
                    break;
                }

                case NetSessionState::SENDING_HANDSHAKE: {
                    const auto sendStatus = co_await bridge->send( toPayload( kHandshakeFromKc ) );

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

                    const auto handshake = payloadToString( message._payload );

                    if ( handshake != kHelloFromKs ) {
                        tire::log::warning()( "kc: unexpected handshake reply \"{}\"", handshake );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    tire::log::info()( "kc: handshake done, pinging every {} ms", kPingDelayMilliseconds );

                    state = NetSessionState::PING_DELAY;
                    break;
                }

                case NetSessionState::PING_DELAY: {
                    const auto delayStatus = co_await bridge->delay( kPingDelayMilliseconds );

                    if ( delayStatus == UV_ECANCELED ) {
                        state = NetSessionState::COMPLETE;
                        break;
                    }

                    if ( delayStatus != 0 ) {
                        failureStatus = delayStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    state = NetSessionState::SENDING_PING;
                    break;
                }

                case NetSessionState::SENDING_PING: {
                    const auto sendStatus = co_await bridge->send( toPayload( kPing ) );

                    if ( sendStatus != 0 ) {
                        failureStatus = sendStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    state = NetSessionState::RECEIVING_PONG;
                    break;
                }

                case NetSessionState::RECEIVING_PONG: {
                    const auto message = co_await bridge->read();

                    if ( message._status == UV_ECANCELED ) {
                        state = NetSessionState::COMPLETE;
                        break;
                    }

                    if ( message._status == UV_EOF || message._status == UV_ECONNRESET ) {
                        tire::log::warning()( "kc: server gone" );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    if ( message._status != 0 ) {
                        failureStatus = message._status;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    const auto payload = payloadToString( message._payload );

                    if ( payload != kPong ) {
                        tire::log::warning()( "kc: unexpected message \"{}\"", payload );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    ++pingCount;

                    tire::log::info()( "kc: pong #{} received", pingCount );

                    state = NetSessionState::PING_DELAY;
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
                tire::log::warning()( "kc: network session failed, server gone" );

                break;
            }

            case NetSessionState::TRANSPORT_FAILED: {
                tire::log::warning()( "kc: transport failure: {}", uv_strerror( failureStatus ) );

                break;
            }

            case NetSessionState::CONNECTING:
            case NetSessionState::SENDING_HANDSHAKE:
            case NetSessionState::RECEIVING_HANDSHAKE:
            case NetSessionState::PING_DELAY:
            case NetSessionState::SENDING_PING:
            case NetSessionState::RECEIVING_PONG:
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
