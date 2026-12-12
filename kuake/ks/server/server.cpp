module;

#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

export module server : server;

import io;
import transport;
import common;
import log;
import time;
import protocol;
import level;
import pak;

import : phys;

namespace tire {

// ============================================================================
// ============== KuakeServer =================================================
// ============================================================================

export struct KuakeServer final {
    KuakeServer( const KuakeServer& other ) = delete;
    KuakeServer( KuakeServer&& other ) = delete;
    auto operator=( const KuakeServer& other ) -> KuakeServer& = delete;
    auto operator=( KuakeServer&& other ) -> KuakeServer& = delete;

    KuakeServer() = delete;

    explicit KuakeServer( std::shared_ptr<tire::PakCollection> paks, bool didicated,
                          std::optional<std::string> execString )
        : _paks{ std::move( paks ) }
        , _didicated{ didicated } {
        _level = std::make_shared<LevelServer>( _paks );

        _level->loadLevel( sproto::d_defaultMap );

        const auto spot = _level->spawnPoint();

        if ( !spot.has_value() ) {
            throw std::runtime_error( std::format( "ks: no info_player_start found in {}", sproto::d_defaultMap ) );
        }

        // One spawn per server process: the session swap on re-accept keeps
        // the same world and player state for now.
        _playerState = playerSpawn( spot.value() );

        log::info( "ks: spawned player at ({:.1f}, {:.1f}, {:.1f}), yaw {:.1f}", _playerState._origin[0],
                   _playerState._origin[1], _playerState._origin[2], _playerState._viewAngles[1] );
    }

    ~KuakeServer() = default;

    auto loop() -> int;

private:
    auto checkSessionError() -> void;

    auto checkKeepAlive() -> void;

    auto handleMessage( std::span<std::byte> payload, float tickDt ) -> void;

    // Server side of the signon plane. Handles a signon request regardless
    // of the current state. A short payload or an unknown code is logged and
    // dropped, no reject reply and no session teardown either way.
    auto handleSignon( std::span<std::byte> payload ) -> void {
        const auto code = msgcodec::readUint32( payload, 1 );

        if ( !code ) {
            log::warning( "ks: short signon request, dropped" );

            return;
        }

        if ( *code == sproto::d_sigonSpawnMe ) {
            log::info( "ks: signon spawn-me request received" );

            // Build signon spawn accepted reply: [SIGNON][SPAWN_ACCEPTED]
            _sendBuffer.flush();

            _sendBuffer.writeByte( sproto::GameMsgType::SIGNON );
            _sendBuffer.writeUint32( sproto::d_sigonSpawnAccepted );

            const auto sendStatus = _session.trySend( _sendBuffer.data() );

            if ( sendStatus != UVStatus::OK && sendStatus != UVStatus::ERROR_NOT_CONNECTED ) {
                log::warning( "ks: signon accept send failed: {}", uvStatusString( sendStatus ) );
            }

            _signonState = sproto::SignonEnum::SPAWNED;

            log::info( "ks: signon done, client spawned" );

            return;
        }

        if ( *code == sproto::d_sigonKickMe ) {
            // A client side kick code is not a server concern.
            log::warning( "ks: unexpected signon kick code, dropped" );

            return;
        }

        log::warning( "ks: unexpected signon request code, dropped" );
    }

    auto respond( std::span<std::byte> payload, float tickDt ) -> void {
        // DEAR AGENT: Do not touch this.
        // if ( payload.empty() ) {
        //     return std::unexpected( ParseError::InsufficientData );
        // }

        const auto type = static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

        switch ( type ) {
            case sproto::GameMsgType::SNAPSHOT: {
                const auto mark = msgcodec::readUint32( payload, 1 );

                if ( !mark ) {
                    log::warning( "ks: short snapshot message" );
                    break;
                }

                switch ( *mark ) {
                    case sproto::d_keepaliveMark: {
                        serveKeepAlive( payload );
                        break;
                    }

                    default: {
                        break;
                    }
                }

                break;
            }

            case sproto::GameMsgType::MOVE: {
                const auto cmd = sproto::decodeUserCmd( payload );

                if ( !cmd ) {
                    log::warning( "ks: malformed move command, dropped" );
                    break;
                }

                // One physics step per received MOVE with the measured
                // tick dt, never the inter-MOVE interval.
                playerApplyUserCmd( _playerState, *cmd, tickDt, _level->worldHull() );

                const auto snapshot = sproto::SnapshotSct{
                    ._origin = { _playerState._origin[0], _playerState._origin[1], _playerState._origin[2] },
                    ._velocity = { _playerState._velocity[0], _playerState._velocity[1], _playerState._velocity[2] },
                    ._viewAngles = { _playerState._viewAngles[0], _playerState._viewAngles[1],
                                     _playerState._viewAngles[2] },
                    ._sequence = cmd->_sequence,
                    ._serverTime = static_cast<float>( Time::sysDoubleTime() ) };

                const auto snapshotPayload = sproto::encodeSnapshot( snapshot );

                const auto sendStatus = _session.trySend( snapshotPayload );

                // A UVStatus::ERROR_NOT_CONNECTED send is silent, there is no client between
                // accepts; any other failure warns.
                if ( sendStatus != UVStatus::OK && sendStatus != UVStatus::ERROR_NOT_CONNECTED ) {
                    log::warning( "ks: snapshot send failed: {}", uvStatusString( sendStatus ) );
                }

                break;
            }

            default: {
                break;
            }
        }
    }

    auto serveKeepAlive( std::span<std::byte> payload ) -> void {
        const auto keepalive = msgcodec::readFloat( payload, 5 );

        if ( !keepalive ) {
            log::warning( "Unexpected keepalive message" );
            return;
        }

        _lastKeepaliveTime = *keepalive;

        _lastKeepaliveReceivedTime = Time::sysDoubleTime();

        const auto age = Time::sysDoubleTime() - static_cast<double>( *keepalive );

        // log::info( "Kkeepalive received, time = {:.3f} s, age = {:.3f} s", *keepalive, age );

        // The reply carries the server's own time reading, not the
        // received one. A UVStatus::ERROR_NOT_CONNECTED send is silent, there is no
        // client between accepts.
        const auto now = static_cast<float>( Time::sysDoubleTime() );

        _sendBuffer.flush();

        // Build keepalive msg: [SNAPSHOT][keepalive mark][SERVER NOW]
        _sendBuffer.writeByte( sproto::GameMsgType::SNAPSHOT );
        _sendBuffer.writeUint32( sproto::d_keepaliveMark );
        _sendBuffer.writeFloat( now );

        const auto sendStatus = _session.trySend( _sendBuffer.data() );

        if ( sendStatus != UVStatus::OK && sendStatus != UVStatus::ERROR_NOT_CONNECTED ) {
            log::warning( "Keepalive send failed: {}", uvStatusString( sendStatus ) );
        } else if ( sendStatus == UVStatus::OK ) {
            ++_keepaliveCount;

            // log::info( "Keepalive #{} sent, time = {:.3f} s", _keepaliveCount, now );
        }
    }

private:
    tire::NetSession _session{};

    bool _isRun{ true };

    UVStatus _sessionError{ UVStatus::OK };

    bool _didicated{};

    // Pak files storage.
    std::shared_ptr<tire::PakCollection> _paks{};

    // The loaded level, owns the collision world and spawn point.
    std::shared_ptr<LevelServer> _level{};

    // Network state of the current connection: game traffic is answered
    // only after the signon is done.
    sproto::SignonEnum _signonState{ sproto::SignonEnum::ALONE };

    // Time reading of the last keepalive received from the client (senttime
    // parity).
    // Written by the server loop thread.
    float _lastKeepaliveTime{};
    size_t _keepaliveCount{ 0 };

    // Server clock reading of the last keepalive receive, armed at server
    // start.
    // The run loop shuts the server down once it ages past the
    // keepalive timeout.
    double _lastKeepaliveReceivedTime{};

    // Authoritative player state for the single accepted client, advanced
    // by one physics step per received MOVE.
    PlayerStateSct _playerState{};

    // Time reading of the previous loop iteration, the base for the
    // measured tick dt fed to the physics step.
    double _lastTickTime{};

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer _sendBuffer{};
};

}  // namespace tire
