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

    _lastKeepaliveReceivedTime = _lastTickTime = Time::sysDoubleTime();

    // ========== TODO: sv_user.c.h ===============
    // qboolean SV_ReadClientMessage (void)
    // ========== TODO: sv_user.h ===============

    while ( _isRun ) {
        const auto now = Time::sysDoubleTime();

        const auto tickDt = std::clamp( now - _lastTickTime, 0.0, 0.2 );

        _lastTickTime = now;

        // Drain every queued incoming frame; an empty optional is the normal way out.
        while ( true ) {
            auto message = _session.tryPop();

            // NOTE: Signal that queue is empty, strange and unclear, change it.
            if ( !message ) {
                break;
            }

            handleMessage( *message );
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
    if ( !_gameFaulted ) {
        const auto result = _level->runFrame( tickDt );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            log::error( "QC frame failed: {}; simulation paused", resultString( result ) );
            _gameFaulted = true;
        } else {
            _playerState = _level->playerState();
        }
    }

    sendEntityUpdate();
    sendSnapshot( _lastMoveSequence );
}

auto KuakeServer::checkSessionError() -> void {
    // A terminal tryPop status carries the session error, log it
    // once and give up, listen and accept failures are terminal.
    if ( ( _sessionError != UVStatus::OK ) && ( _session.status() == NetSessionStatus::FAILED ) ) {
        log::error( "network session failed: {}", uvStatusString( _sessionError ) );
        _isRun = false;
    }
}

auto KuakeServer::checkKeepAlive() -> void {
    const auto delay = _lastTickTime - _lastKeepaliveReceivedTime;

    if ( delay > _keepaliveTimeoutSeconds ) {
        log::info( "no keepalive for {:.3f} s, shutting down", delay );
        _isRun = false;
    }
}

// Dispatches one drained message. Message driven, not status polled: a
// fresh signon request is handled regardless of the state, because a
// status poll can miss a fast disconnect and re-accept swap between
// ticks.
auto KuakeServer::handleMessage( std::span<std::byte> payload ) -> void {
    if ( payload.empty() ) {
        log::warning( "empty message, dropped" );

        return;
    }

    const auto type = std::to_integer<uint8_t>( payload.front() );

    if ( type == sproto::d_clcSignon ) {
        handleSignon( payload );

        return;
    }

    if ( _signonState == sproto::SignonEnum::SPAWNED ) {
        respond( payload );

        return;
    }

    log::warning( "unexpected message before signon, dropped" );
}

}  // namespace tire
