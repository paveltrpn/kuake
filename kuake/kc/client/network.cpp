module;

#include <cstdint>
#include <vector>
#include <span>

export module client : network;

import io;

import : client;

namespace tire {

auto KuakeClient::sendSpawnMe() -> void {
    // Build signon spawn request: [SIGNON][SPAWN_ME]
    _clientState._sendBuffer.flush();

    _clientState._sendBuffer.writeByte( sproto::GameMsgType::SIGNON );
    _clientState._sendBuffer.writeUint32( sproto::d_sigonSpawnMe );

    _session.trySend( _clientState._sendBuffer.data() );

    _clientState._signonState = sproto::SignonEnum::SENT;

    log::info( "signon spawn-me request sent" );
}

auto KuakeClient::sendKeepAlive( double now ) -> void {
    if ( now - static_cast<double>( _clientState._lastKeepaliveSentTime ) >=
         sproto::d_keepaliveDelayMilliseconds / 1000.0 ) {
        _clientState._sendBuffer.flush();

        // Build keepalive msg: [SNAPSHOT][keepalive mark][NOW TIME]
        _clientState._sendBuffer.writeByte( sproto::GameMsgType::SNAPSHOT );
        _clientState._sendBuffer.writeUint32( sproto::d_keepaliveMark );
        _clientState._sendBuffer.writeFloat( static_cast<float>( now ) );

        _session.trySend( _clientState._sendBuffer.data() );
    }
}

auto KuakeClient::updateState( std::span<std::byte> payload ) -> void {
    // DEAR AGENT: Do not touch this.
    // if ( payload.empty() ) {
    //     return std::unexpected( ParseError::InsufficientData );
    // }

    const auto type = static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

    switch ( type ) {
        case sproto::GameMsgType::SNAPSHOT: {
            const auto mark = msgcodec::readUint32( payload, 1 );

            if ( !mark ) {
                log::warning( "short snapshot message" );
                break;
            }

            if ( *mark != sproto::d_keepaliveMark ) {
                // A real game snapshot: decode and store latest-wins, a
                // decode failure warns and drops the message.
                const auto snapshot = sproto::decodeSnapshot( payload );

                if ( !snapshot ) {
                    log::warning( "malformed snapshot message, dropped" );
                    break;
                }

                _clientState._lastSnapshot = *snapshot;

                // Latch the local input angles from the first post-spawn
                // snapshot (fixangle parity), the map spawn yaw sticks
                // before the first command overwrites the server angles.
                if ( !_clientState._anglesLatched ) {
                    _clientState._anglesLatched = true;

                    setViewAngles( snapshot->_viewAngles );
                }

                break;
            }

            const auto keepalive = msgcodec::readFloat( payload, 5 );

            if ( !keepalive ) {
                log::warning( "unexpected keepalive message" );
                break;
            }

            ++_clientState._keepaliveCount;

            _clientState._lastKeepaliveTime = *keepalive;

            break;
        }

        case sproto::GameMsgType::MOVE: {
            break;
        }

        case sproto::GameMsgType::SIGNON: {
            // But we are already spawned?
            log::warning( "receive signon when already spawned." );
            break;
        }

        default: {
            break;
        }
    }
}

auto KuakeClient::readFromServer() -> void {
    // Drain: pop every queued incoming message. An empty optional is the normal way out.
    // The drain runs before any transport status check so frames queued before a
    // terminal error are not skipped.
    while ( true ) {
        auto message = _session.tryPop();

        // NOTE: Signal that queue is empty, strange and unclear, change it.
        if ( !message ) {
            break;
        }

        switch ( _clientState._signonState ) {
            case sproto::SignonEnum::ALONE: {
                // Before the spawn-me request is queued the server sends
                // nothing, so any message here is unexpected.
                log::warning( "kc: unexpected message before signon, dropped" );

                break;
            }

            case sproto::SignonEnum::SENT: {
                const auto type =
                    static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( (*message).front() ) );

                if ( type != sproto::GameMsgType::SIGNON ) {
                    log::warning( "kc: unexpected message before signon, dropped" );

                    continue;
                }

                const auto code = msgcodec::readUint32( *message, 1 );

                if ( !code ) {
                    log::warning( "kc: short signon message, dropped" );

                    continue;
                }

                if ( *code == sproto::d_sigonSpawnAccepted ) {
                    _clientState._signonState = sproto::SignonEnum::SPAWNED;

                    log::info( "kc: spawn accepted" );

                    continue;
                }

                if ( *code == sproto::d_sigonKickMe ) {
                    log::warning( "kc: signon kick received" );

                    _isRun = false;

                    continue;
                }

                log::warning( "kc: unexpected signon reply code, dropped" );

                break;
            }

            case sproto::SignonEnum::SPAWNED: {
                updateState( *message );

                break;
            }

            default: {
                break;
            }
        }
    }
}

auto KuakeClient::sendKeyEvents() -> void {
    // Drain collected input events.
    const auto intent = collect();

    const auto cmd = sproto::buildUserCmd( intent, _clientState._nextUserCmdSequence );

    // Encode: the encode parameter is the wire clientTime per spec, the
    // cmd's own field is only meaningful after a decode.
    const auto payload = sproto::encodeUserCmd( cmd, static_cast<float>( tire::Time::sysDoubleTime() ) );

    _session.trySend( payload );
}

}  // namespace tire