module;

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

export module server : server;

import io;
import transport;
import common;
import log;
import time;
import protocol;
import level;
import fileres;

import gamelib;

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

    explicit KuakeServer( std::shared_ptr<tire::Storage> paks, bool didicated, bool longlive,
                          std::optional<std::string> execString )
        : _paks{ std::move( paks ) }
        , _didicated{ didicated } {
        if ( longlive ) {
            _keepaliveTimeoutSeconds = sproto::d_serverKeepaliveTimeoutSecondsDEBUG;
        }

        _level = std::make_shared<LevelServer>( _paks );

        _level->loadLevel( sproto::d_defaultMap );

        log::info( "QC world loaded for {}", sproto::d_defaultMap );
    }

    ~KuakeServer() = default;

    auto loop() -> int;

private:
    auto checkSessionError() -> void;

    auto checkKeepAlive() -> void;

    auto advanceGame( float tickDt ) -> void;

    auto handleMessage( std::span<std::byte> payload ) -> void;

    auto handleSignon( std::span<std::byte> payload ) -> void {
        const auto [code, _] = msgcodec::readUint32( payload, 1 );

        if ( code == sproto::d_sigonSpawnMe ) {
            log::info( "signon spawn-me request received" );

            const auto firstSpawn = _signonState != sproto::SignonEnum::SPAWNED;
            if ( firstSpawn ) {
                const auto result = _level->spawnPlayer();
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    log::error( "QC player spawn failed: {}", resultString( result ) );
                    _isRun = false;
                    return;
                }

                _signonState = sproto::SignonEnum::SPAWNED;
                _playerState = _level->playerState();
            }

            const auto modelPrecachePayload = sproto::encodeModelPrecaches( _level->modelPrecaches() );
            _session.trySend( modelPrecachePayload );

            for ( const auto& baseline : _level->entityBaselines() ) {
                const auto baselinePayload = sproto::encodeBaseline( baseline );
                _session.trySend( baselinePayload );
            }

            for ( const auto& entity : _level->staticEntities() ) {
                const auto staticPayload = sproto::encodeStaticEntity( entity );
                _session.trySend( staticPayload );
            }

            // Build signon spawn accepted reply: [d_svcSignon][SPAWN_ACCEPTED]
            _sendBuffer.flush();

            _sendBuffer.writeByte( sproto::d_svcSignon );
            _sendBuffer.writeUint32( sproto::d_sigonSpawnAccepted );

            _session.trySend( _sendBuffer.data() );

            sendEntityUpdate();

            if ( firstSpawn ) {
                sendSnapshot( _lastMoveSequence );
                _level->completeInitialSnapshot();
            }

            log::info( "signon done, client spawned at ({:.1f}, {:.1f}, {:.1f}), yaw {:.1f}", _playerState._origin[0],
                       _playerState._origin[1], _playerState._origin[2], _playerState._viewAngles[1] );

            return;
        }

        if ( code == sproto::d_sigonKickMe ) {
            // A client side kick code is not a server concern.
            log::warning( "unexpected signon kick code, dropped" );

            return;
        }

        log::warning( "unexpected signon request code, dropped" );
    }

    auto respond( std::span<std::byte> payload ) -> void {
        const auto type = std::to_integer<uint8_t>( payload.front() );

        switch ( type ) {
            case sproto::d_clcMove: {
                const auto [cmd, _] = sproto::decodeUserCmd( payload );

                if ( !_gameFaulted ) {
                    _level->submitUserCmd( cmd );
                    _lastMoveSequence = cmd._sequence;
                }

                break;
            }

            case sproto::d_clcKeepalive: {
                serveKeepAlive( payload );
                break;
            }

            default: {
                break;
            }
        }
    }

    auto sendEntityUpdate() -> void {
        const auto states = _level->currentEntityStates();
        const auto payload = sproto::encodeEntityUpdate( states );
        _session.trySend( payload );
    }

    auto sendSnapshot( uint32_t sequence ) -> void {
        const auto snapshot = sproto::SnapshotSct{
            ._origin = { _playerState._origin[0], _playerState._origin[1], _playerState._origin[2] },
            ._velocity = { _playerState._velocity[0], _playerState._velocity[1], _playerState._velocity[2] },
            ._viewAngles = { _playerState._viewAngles[0], _playerState._viewAngles[1], _playerState._viewAngles[2] },
            ._sequence = sequence,
            ._serverTime = static_cast<float>( Time::sysDoubleTime() ) };

        const auto snapshotPayload = sproto::encodeSnapshot( snapshot );
        _session.trySend( snapshotPayload );
    }

    auto serveKeepAlive( std::span<std::byte> payload ) -> void {
        const auto [keepalive, _] = msgcodec::readFloat( payload, 1 );

        _lastKeepaliveTime = keepalive;

        _lastKeepaliveReceivedTime = Time::sysDoubleTime();

        const auto age = Time::sysDoubleTime() - static_cast<double>( keepalive );

        // log::info( "Kkeepalive received, time = {:.3f} s, age = {:.3f} s", *keepalive, age );

        // The reply carries the server's own time reading, not the
        // received one. A UVStatus::ERROR_NOT_CONNECTED send is silent, there is no
        // client between accepts.
        const auto now = static_cast<float>( Time::sysDoubleTime() );

        _sendBuffer.flush();

        // Build keepalive msg: [d_svcKeepalive][SERVER NOW]
        _sendBuffer.writeByte( sproto::d_svcKeepalive );
        _sendBuffer.writeFloat( now );

        _session.trySend( _sendBuffer.data() );
    }

private:
    tire::NetSession _session{};

    bool _isRun{ true };

    UVStatus _sessionError{ UVStatus::OK };

    bool _didicated{};

    double _keepaliveTimeoutSeconds{ sproto::d_serverKeepaliveTimeoutSeconds };

    // Pak files storage.
    std::shared_ptr<tire::Storage> _paks{};

    // The loaded level, owns the collision world and QC game.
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

    // Cached DTO of the player edict used only by the snapshot encoder.
    PlayerStateSct _playerState{};
    uint32_t _lastMoveSequence{};
    bool _gameFaulted{ false };

    // Time reading of the previous loop iteration, the base for the
    // measured tick dt fed to the physics step.
    double _lastTickTime{};

    common::SendBuffer<1024> _sendBuffer{};
};

}  // namespace tire
