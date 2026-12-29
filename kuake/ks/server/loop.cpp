module;

#include <algorithm>
#include <cstdint>
#include <string>
#include <span>

export module server : loop;

import io;
import protocol;
import level;
import log;
import time;
import gamelib;

import : server;

namespace tire {

auto KuakeServer::loop() -> int {
    _session.startServer( std::string{ sproto::d_serverHost }, sproto::d_serverPort );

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

        // Drain every queued incoming frame; UVStatus::ERROR_AGAIN (alive and
        // empty) and UVStatus::ERROR_NOT_CONNECTED (no client between accepts) are the
        // normal ways out.
        while ( true ) {
            auto message = _session.tryPop();

            // NOTE: Signal that queue is empty, strange and unclear, change it.
            if ( message._status == UVStatus::ERROR_AGAIN ) {
                break;
            }

            if ( message._status == UVStatus::ERROR_NOT_CONNECTED ) {
                break;
            }

            if ( message._status != UVStatus::OK ) {
                _sessionError = message._status;
                break;
            }

            handleMessage( message._payload );
        }

        if ( _isRun && _signonState == sproto::SignonEnum::SPAWNED ) {
            advanceGame( static_cast<float>( tickDt ) );
        }

        checkSessionError();

        checkKeepAlive();

        Time::sysSleep( sproto::d_serverTickMilliseconds );
    }

    return 0;
}

auto KuakeServer::advanceGame( float tickDt ) -> void {
    const auto result = _level->runFrame( tickDt );
    if ( result != ResultCodesEnum::QCVM_OK ) {
        log::error( "ks: QC frame failed: {}", resultString( result ) );
        _isRun = false;
        return;
    }

    _playerState = _level->playerState();
    sendSnapshot( _lastMoveSequence );
}

auto KuakeServer::checkSessionError() -> void {
    // A terminal tryPop status carries the session error, log it
    // once and give up, listen and accept failures are terminal.
    if ( ( _sessionError != UVStatus::OK ) && ( _session.status() == NetSessionStatus::FAILED ) ) {
        log::error( "ks: network session failed: {}", uvStatusString( _sessionError ) );
        _isRun = false;
    }
}

auto KuakeServer::checkKeepAlive() -> void {
    const auto delay = _lastTickTime - _lastKeepaliveReceivedTime;

    if ( delay > sproto::d_serverKeepaliveTimeoutSeconds ) {
        log::info( "ks: no keepalive for {:.3f} s, shutting down", delay );
        _isRun = false;
    }
}

// Dispatches one drained message. Message driven, not status polled: a
// fresh signon request is handled regardless of the state, because a
// status poll can miss a fast disconnect and re-accept swap between
// ticks.
auto KuakeServer::handleMessage( std::span<std::byte> payload ) -> void {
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

}  // namespace tire
