module;

#include <algorithm>
#include <cstdint>
#include <string>
#include <span>

#include <uv.h>

export module server : loop;

import protocol;
import level;
import log;

import : server;

namespace tire {

constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
constexpr auto d_serverPort = uint16_t{ 45454 };
constexpr auto d_serverTickMilliseconds = double{ 16.0 };
constexpr auto d_serverKeepaliveTimeoutSeconds = double{ 5.0 };

auto KuakeServer::loop() -> int {
    _session.startServer( std::string{ d_serverHost }, d_serverPort );

    _lastTickTime = Time::sysDoubleTime();

    // The keepalive deadline is armed at start, so a detached server
    // without a client dies after the timeout.
    _lastKeepaliveReceivedTime = Time::sysDoubleTime();

    // ========== TODO: sv_user.c.h ===============
    // qboolean SV_ReadClientMessage (void)
    // ========== TODO: sv_user.h ===============

    while ( _isRun ) {
        const auto now = Time::sysDoubleTime();

        const auto tickDt = std::clamp( now - _lastTickTime, 0.0, 0.2 );

        _lastTickTime = now;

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
                _sessionError = message._status;
                break;
            }

            handleMessage( message._payload, static_cast<float>( tickDt ) );
        }

        checkSessionError();

        checkKeepAlive();

        Time::sysSleep( d_serverTickMilliseconds );
    }

    return 0;
}

auto KuakeServer::checkSessionError() -> void {
    // A terminal tryPop status carries the session error, log it
    // once and give up, listen and accept failures are terminal.
    if ( ( _sessionError != 0 ) && ( _session.status() == NetSessionStatus::FAILED ) ) {
        log::error( "ks: network session failed: {}", uv_strerror( _sessionError ) );
        _isRun = false;
    }
}

auto KuakeServer::checkKeepAlive() -> void {
    const auto delay = _lastTickTime - _lastKeepaliveReceivedTime;

    if ( delay > d_serverKeepaliveTimeoutSeconds ) {
        log::info( "ks: no keepalive for {:.3f} s, shutting down", delay );
        _isRun = false;
    }
}

// Dispatches one drained message. Message driven, not status polled: a
// fresh signon request is handled regardless of the state, because a
// status poll can miss a fast disconnect and re-accept swap between
// ticks.
auto KuakeServer::handleMessage( std::span<std::byte> payload, float tickDt ) -> void {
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
        respond( payload, tickDt );

        return;
    }

    log::warning( "ks: unexpected message before signon, dropped" );
}

}  // namespace tire
