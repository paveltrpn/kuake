module;

#include <cstdint>
#include <vector>
#include <span>

export module client : network;

import io;

import : client;

namespace tire {

auto KuakeClient::sendSpawnMe() -> void {
    if ( _level ) {
        _level->resetStatics();
        _level->resetEntities();
    }

    // Build signon spawn request: [d_clcSignon][SPAWN_ME]
    _clientState._sendBuffer.flush();

    _clientState._sendBuffer.writeByte( sproto::d_clcSignon );
    _clientState._sendBuffer.writeUint32( sproto::d_sigonSpawnMe );

    _session.trySend( _clientState._sendBuffer.data() );

    _clientState._signonState = sproto::SignonEnum::SENT;

    log::info( "signon spawn-me request sent" );
}

auto KuakeClient::sendKeepAlive( double now ) -> void {
    if ( _session.status() != NetSessionStatus::CONNECTED ) {
        return;
    }

    if ( now - static_cast<double>( _clientState._lastKeepaliveSentTime ) >=
         sproto::d_keepaliveDelayMilliseconds / 1000.0 ) {
        _clientState._sendBuffer.flush();

        // Build keepalive msg: [d_clcKeepalive][NOW TIME]
        _clientState._sendBuffer.writeByte( sproto::d_clcKeepalive );
        _clientState._sendBuffer.writeFloat( static_cast<float>( now ) );

        _session.trySend( _clientState._sendBuffer.data() );
        _clientState._lastKeepaliveSentTime = static_cast<float>( now );
    }
}

auto KuakeClient::updateState( std::span<std::byte> payload ) -> void {
    const auto type = std::to_integer<uint8_t>( payload.front() );

    switch ( type ) {
        case sproto::d_svcModelPrecache: {
            log::error( "unexpected model precache after spawn" );
            _isRun = false;
            break;
        }

        case sproto::d_svcSpawnBaseline: {
            log::error( "unexpected entity baseline after spawn" );
            _isRun = false;
            break;
        }

        case sproto::d_svcSpawnStatic: {
            log::error( "unexpected static entity after spawn" );
            _isRun = false;
            break;
        }

        case sproto::d_svcSnapshot: {
            const auto [snapshot, _] = sproto::decodeSnapshot( payload );

            _clientState._lastSnapshot = snapshot;

            if ( !_clientState._anglesLatched ) {
                _clientState._anglesLatched = true;

                setViewAngles( snapshot._viewAngles );
            }

            break;
        }

        case sproto::d_svcEntityUpdate: {
            const auto states = sproto::decodeEntityUpdate( payload );
            if ( !states.has_value() ) {
                log::error( "malformed entity update message" );
                _isRun = false;
                break;
            }

            if ( !_level || !_level->updateEntities( states.value() ) ) {
                log::error( "entity update scene graph reconciliation failed" );
                _isRun = false;
            }

            break;
        }

        case sproto::d_svcKeepalive: {
            const auto [keepalive, _] = msgcodec::readFloat( payload, 1 );

            ++_clientState._keepaliveCount;

            _clientState._lastKeepaliveTime = keepalive;

            break;
        }

        case sproto::d_svcSignon: {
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
    while ( true ) {
        auto message = _session.tryPop();

        if ( !message ) {
            break;
        }

        if ( ( *message ).empty() ) {
            log::warning( "kc: empty message, dropped" );
            continue;
        }

        switch ( _clientState._signonState ) {
            case sproto::SignonEnum::ALONE: {
                // Before the spawn-me request is queued the server sends
                // nothing, so any message here is unexpected.
                log::warning( "unexpected message before signon, dropped" );

                break;
            }

            case sproto::SignonEnum::SENT: {
                const auto type = std::to_integer<uint8_t>( ( *message ).front() );

                if ( type == sproto::d_svcModelPrecache ) {
                    const auto models = sproto::decodeModelPrecaches( *message );
                    if ( !models.has_value() ) {
                        log::error( "malformed model precache message" );
                        _isRun = false;
                        return;
                    }

                    if ( !_level || !_level->setModelPrecaches( models.value() ) ) {
                        log::error( "model precache initialization failed" );
                        _isRun = false;
                        return;
                    }

                    continue;
                }

                if ( type == sproto::d_svcSpawnBaseline ) {
                    const auto baseline = sproto::decodeBaseline( *message );
                    if ( !baseline.has_value() ) {
                        log::error( "malformed entity baseline message" );
                        _isRun = false;
                        return;
                    }

                    if ( !_level || !_level->setEntityBaseline( baseline.value() ) ) {
                        log::error( "entity baseline initialization failed" );
                        _isRun = false;
                        return;
                    }

                    continue;
                }

                if ( type == sproto::d_svcSpawnStatic ) {
                    const auto staticEntity = sproto::decodeStaticEntity( *message );
                    if ( !staticEntity.has_value() ) {
                        log::error( "malformed static entity message" );
                        _isRun = false;
                        return;
                    }

                    if ( !_level || !_level->spawnStatic( staticEntity.value() ) ) {
                        log::error( "static entity scene graph insertion failed" );
                        _isRun = false;
                        return;
                    }

                    continue;
                }

                if ( type != sproto::d_svcSignon ) {
                    log::warning( "unexpected message before signon, dropped" );

                    continue;
                }

                const auto [code, _] = msgcodec::readUint32( *message, 1 );

                if ( code == sproto::d_sigonSpawnAccepted ) {
                    _clientState._signonState = sproto::SignonEnum::SPAWNED;

                    log::info( "spawn accepted" );

                    continue;
                }

                if ( code == sproto::d_sigonKickMe ) {
                    log::warning( "signon kick received" );

                    _isRun = false;

                    continue;
                }

                log::warning( "unexpected signon reply code, dropped" );

                break;
            }

            case sproto::SignonEnum::SPAWNED: {
                updateState( *message );
                if ( !_isRun ) {
                    return;
                }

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