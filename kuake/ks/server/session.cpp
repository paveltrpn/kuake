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
import transport;
import log;

namespace tire {

    constexpr auto kServerHost = std::string_view{ "127.0.0.1" };
    constexpr auto kServerPort = uint16_t{ 45454 };
    constexpr auto kPingDelayMilliseconds = uint64_t{ 250 };

    constexpr auto kHandshakeFromKc = std::string_view{ "handshake_from_kc" };
    constexpr auto kHelloFromKs = std::string_view{ "hello_from_ks" };
    constexpr auto kPing = std::string_view{ "ping" };
    constexpr auto kPong = std::string_view{ "pong" };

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
    // ==================== SessionCompletion =====================================
    // ============================================================================

    struct SessionCompletion {
        std::mutex _mutex{};
        std::condition_variable _condition{};
        bool _finished{ false };
    };

    enum class ClientSessionState {
        //
        AWAITING_HANDSHAKE,
        AWAITING_PING,
        DELAYING_PONG,
        COMPLETE,
        FAILED
    };

    // Serves one connected client: validates the handshake, replies hello, then
    // answers every ping with a pong after a fixed delay until the client leaves.
    auto runClientSession( tire::TcpBridge& bridge ) -> tire::Task<int> {
        auto state{ ClientSessionState::AWAITING_HANDSHAKE };
        auto pingCount{ size_t{ 0 } };

        while ( state != ClientSessionState::COMPLETE && state != ClientSessionState::FAILED ) {
            switch ( state ) {
                case ClientSessionState::AWAITING_HANDSHAKE: {
                    const auto message = co_await bridge.read();

                    if ( message._status == UV_EOF ) {
                        state = ClientSessionState::COMPLETE;
                        break;
                    }

                    if ( message._status != 0 ) {
                        tire::log::warning()( "ks: client read failed: {}", uv_strerror( message._status ) );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    const auto handshake = payloadToString( message._payload );

                    if ( handshake != kHandshakeFromKc ) {
                        tire::log::warning()( "ks: unexpected handshake \"{}\"", handshake );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    const auto sendStatus = co_await bridge.send( toPayload( kHelloFromKs ) );

                    if ( sendStatus != 0 ) {
                        tire::log::warning()( "ks: handshake reply send failed: {}", uv_strerror( sendStatus ) );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    tire::log::info()( "ks: handshake done" );

                    state = ClientSessionState::AWAITING_PING;
                    break;
                }

                case ClientSessionState::AWAITING_PING: {
                    const auto message = co_await bridge.read();

                    if ( message._status == UV_EOF ) {
                        state = ClientSessionState::COMPLETE;
                        break;
                    }

                    if ( message._status != 0 ) {
                        tire::log::warning()( "ks: client read failed: {}", uv_strerror( message._status ) );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    const auto payload = payloadToString( message._payload );

                    if ( payload != kPing ) {
                        tire::log::warning()( "ks: unexpected message \"{}\"", payload );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    state = ClientSessionState::DELAYING_PONG;
                    break;
                }

                case ClientSessionState::DELAYING_PONG: {
                    const auto delayStatus = co_await bridge.delay( kPingDelayMilliseconds );

                    if ( delayStatus != 0 ) {
                        tire::log::warning()( "ks: pong delay failed: {}", uv_strerror( delayStatus ) );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    const auto sendStatus = co_await bridge.send( toPayload( kPong ) );

                    if ( sendStatus != 0 ) {
                        tire::log::warning()( "ks: pong send failed: {}", uv_strerror( sendStatus ) );
                        state = ClientSessionState::FAILED;
                        break;
                    }

                    ++pingCount;

                    tire::log::info()( "ks: ping #{} -> pong sent", pingCount );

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
            tire::log::info()( "ks: client disconnected" );

            co_return 0;
        }

        co_return 1;
    }

}  // namespace tire
