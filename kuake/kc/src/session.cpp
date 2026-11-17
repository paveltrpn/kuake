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

export module client : session;

import io;
import transport;
import log;

constexpr auto kServerHost{ std::string_view{ "127.0.0.1" } };
constexpr auto kServerPort{ uint16_t{ 45454 } };
constexpr auto kPingDelayMilliseconds{ uint64_t{ 250 } };

constexpr auto kHandshakeFromKc{ std::string_view{ "handshake_from_kc" } };
constexpr auto kHelloFromKs{ std::string_view{ "hello_from_ks" } };
constexpr auto kPing{ std::string_view{ "ping" } };
constexpr auto kPong{ std::string_view{ "pong" } };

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

// ============================================================================
// ==================== ClientSessionCompletion ===============================
// ============================================================================

struct ClientSessionCompletion {
    std::mutex _mutex{};
    std::condition_variable _condition{};
    bool _finished{ false };
};

enum class NetSessionState {
    CONNECTING,
    SENDING_HANDSHAKE,
    RECEIVING_HANDSHAKE,
    PING_DELAY,
    SENDING_PING,
    RECEIVING_PONG,
    COMPLETE,
    FAILED,
    TRANSPORT_FAILED
};

// Runs alongside the render loop: connects to the ks server with retry,
// handshakes, then pings every fixed delay and logs each received pong.
auto runNetSession( tire::TcpBridge& bridge, ClientSessionCompletion& completion ) -> tire::Task<int> {
    auto state{ NetSessionState::CONNECTING };
    auto failureStatus{ 0 };
    auto pingCount{ size_t{ 0 } };

    while ( state != NetSessionState::COMPLETE && state != NetSessionState::FAILED &&
            state != NetSessionState::TRANSPORT_FAILED ) {
        switch ( state ) {
            case NetSessionState::CONNECTING: {
                const auto connectStatus = co_await bridge.connect( std::string{ kServerHost }, kServerPort,
                                                                    tire::TcpBridgeRetryOptions{} );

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
                const auto sendStatus = co_await bridge.send( toPayload( kHandshakeFromKc ) );

                if ( sendStatus != 0 ) {
                    failureStatus = sendStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                state = NetSessionState::RECEIVING_HANDSHAKE;
                break;
            }

            case NetSessionState::RECEIVING_HANDSHAKE: {
                const auto message = co_await bridge.read();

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
                const auto delayStatus = co_await bridge.delay( kPingDelayMilliseconds );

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
                const auto sendStatus = co_await bridge.send( toPayload( kPing ) );

                if ( sendStatus != 0 ) {
                    failureStatus = sendStatus;
                    state = NetSessionState::TRANSPORT_FAILED;
                    break;
                }

                state = NetSessionState::RECEIVING_PONG;
                break;
            }

            case NetSessionState::RECEIVING_PONG: {
                const auto message = co_await bridge.read();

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
        const std::scoped_lock lock{ completion._mutex };
        completion._finished = true;
    }

    completion._condition.notify_all();

    if ( state == NetSessionState::COMPLETE ) {
        co_return 0;
    }

    co_return 1;
}
