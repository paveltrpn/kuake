module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module gamelib : gamelib;

import common;
import protocol;
import algebra;
import models;
import engcontrol;
import log;
import progdat;

import : progs;
import : edictsvector;
import : qcvm;
import : qcvmdef;
import : world;
import : phys;
import : move;

namespace tire {

constexpr auto d_spawnParmCount = size_t{ 16 };
constexpr auto d_lightStyleCount = size_t{ 64 };
constexpr auto d_precacheCapacity = size_t{ 256 };
constexpr auto d_worldEntity = int32_t{ 0 };
constexpr auto d_clientEntity = int32_t{ 1 };
constexpr auto d_spawnMarkerEntity = int32_t{ 2 };
constexpr auto d_solidSlidebox = float{ 3.0f };
constexpr auto d_solidBsp = float{ 4.0f };
constexpr auto d_movetypeWalk = float{ 3.0f };
constexpr auto d_movetypePush = float{ 7.0f };
constexpr auto d_flOnground = int32_t{ 512 };
constexpr auto d_flJumpReleased = int32_t{ 4096 };

auto gameLibStateCallback( QCVM* vm, float frame, int32_t think, void* user ) -> ResultCodesEnum;

// ============================================================================
// ============== GameLib =====================================================
// ============================================================================

export struct GameLib final {
public:
    GameLib() = default;

    GameLib( const GameLib& rhs ) = delete;
    GameLib( GameLib&& rhs ) = delete;

    auto operator=( const GameLib& rhs ) -> GameLib& = delete;
    auto operator=( GameLib&& rhs ) -> GameLib& = delete;

    ~GameLib() = default;

    auto initialize( std::shared_ptr<ProgData> progData, std::string_view mapName, const HullSct& worldHull,
                     const EntityRawData& spawnEntity ) -> ResultCodesEnum {
        if ( _initialized ) {
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        if ( !progData ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        // =============================================================================
        // TODO: parse a spawn entity only, remove with generic level entities parsing.
        const auto originText = spawnEntity.getValue( "origin" );
        if ( !originText.has_value() ) {
            log::error( "qc: info_player_start is missing its origin" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        auto origin = algebra::vector3f{};
        if ( std::sscanf( originText.value().c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2] ) != 3 ) {
            log::error( "qc: info_player_start has a malformed origin" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        auto yaw = 0.0f;
        const auto angleText = spawnEntity.getValue( "angle" );
        if ( angleText.has_value() ) {
            yaw = std::strtof( angleText.value().c_str(), nullptr );
        }
        // =============================================================================

        _progData = std::move( progData );
        _vm._progData = _progData;

        _worldHull = worldHull;

        _entitiesData = std::make_shared<EdictsVector<edict_t, d_maxEdicts>>( _progData->numEntityFields() );

        _vm._entitiesData = _entitiesData;

        {
            auto result = _vm.initialize();
            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }
        }

        if ( _progData->strings().empty() ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        for ( auto& builtin : _vm._builtins ) {
            builtin._user = this;
        }

        _vm._stateCallback = gameLibStateCallback;
        _vm._stateCallbackUser = this;

        registerCvars();

        const auto worldspawnString = _progData->findStringOffset( "worldspawn" );
        const auto spawnMarkerString = _progData->findStringOffset( "info_player_start" );
        const auto playerString = _progData->findStringOffset( "player" );

        if ( !worldspawnString.has_value() || !spawnMarkerString.has_value() || !playerString.has_value() ) {
            log::error( "qc: required worldspawn, info_player_start, or player string is absent" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        _worldspawnString = *worldspawnString;
        _spawnMarkerString = *spawnMarkerString;
        _playerString = *playerString;

        _entitiesData->setActiveEntityCount( 3 );

        _time = 1.0f;
        _frameTime = 0.0f;
        _currentCmd = sproto::UserCmdSct{};
        _spawnParms.fill( 0.0f );
        _playerSpawned = false;

        _modelPrecaches.clear();
        _modelPrecaches.emplace_back();
        _modelPrecaches.emplace_back( mapName );
        _soundPrecaches.clear();
        _soundPrecaches.emplace_back();

        std::fill( _lightStyles.begin(), _lightStyles.end(), std::string{ "m" } );

        auto* world = edict( d_worldEntity );
        world->free = false;
        world->v.classname = _worldspawnString;
        world->v.modelindex = 1.0f;
        world->v.solid = d_solidBsp;
        world->v.movetype = d_movetypePush;

        const auto mapNameString = _progData->findStringOffset( mapName );
        if ( mapNameString.has_value() ) {
            world->v.model = *mapNameString;
            _progData->globalsTyped()->mapname = *mapNameString;
        }

        _entitiesData->disableSlot( static_cast<size_t>( d_clientEntity ) );

        auto* marker = edict( d_spawnMarkerEntity );
        marker->free = false;
        marker->v.classname = _spawnMarkerString;

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            marker->v.origin[i] = origin[i];
        }
        marker->v.angles[1] = yaw;

        linkEdict( d_spawnMarkerEntity );

        auto* globals = _progData->globalsTyped();
        globals->self = d_worldEntity;
        globals->other = d_worldEntity;
        globals->world = d_worldEntity;
        globals->time = _time;
        globals->frametime = 0.0f;
        globals->deathmatch = 0.0f;
        globals->coop = 0.0f;
        globals->teamplay = 0.0f;
        globals->serverflags = 0.0f;

        {
            auto result = _vm.run( "worldspawn" );
            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }
        }

        _initialized = true;

        return ResultCodesEnum::QCVM_OK;
    }

    auto spawnPlayer() -> ResultCodesEnum {
        if ( !_initialized ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        if ( _playerSpawned ) {
            return ResultCodesEnum::QCVM_OK;
        }

        auto* player = edict( d_clientEntity );
        clearEntityVars( player );

        player->free = false;
        player->v.colormap = 1.0f;
        player->v.team = 1.0f;
        player->v.netname = _playerString;

        auto* globals = _progData->globalsTyped();
        globals->self = d_clientEntity;
        globals->other = d_worldEntity;
        globals->time = _time;

        auto result = runGlobal( globals->SetNewParms );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        for ( size_t i{}; i < d_spawnParmCount; ++i ) {
            _spawnParms[i] = ( &globals->parm1 )[i];
        }

        copySpawnParmsToGlobals();

        globals->self = d_clientEntity;
        globals->time = _time;

        result = runGlobal( globals->ClientConnect );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        globals->self = d_clientEntity;
        globals->time = _time;

        result = runGlobal( globals->PutClientInServer );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        if ( player->free || player->v.movetype != d_movetypeWalk || player->v.solid != d_solidSlidebox ) {
            log::error( "qc: PutClientInServer did not produce an active walk/slidebox player" );

            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            player->v.v_angle[i] = player->v.angles[i];
            _currentCmd._viewAngles[i] = player->v.angles[i];
        }

        _playerSpawned = true;

        return ResultCodesEnum::QCVM_OK;
    }

    auto submitUserCmd( const sproto::UserCmdSct& cmd ) -> void {
        //
        _currentCmd = cmd;
    }

    auto runFrame( float dt ) -> ResultCodesEnum {
        if ( !_initialized || !_playerSpawned ) {
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        auto* player = edict( d_clientEntity );
        if ( player->free ) {
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        auto* globals = _progData->globalsTyped();
        _frameTime = dt;
        globals->frametime = _frameTime;
        globals->time = _time;

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            player->v.v_angle[i] = _currentCmd._viewAngles[i];
        }

        player->v.button0 = 0.0f;
        if ( ( _currentCmd._buttons & sproto::d_buttonAttack ) != 0 ) {
            player->v.button0 = 1.0f;
        }

        player->v.button2 = 0.0f;
        if ( ( _currentCmd._buttons & sproto::d_buttonJump ) != 0 ) {
            player->v.button2 = 1.0f;
        }

        if ( player->v.movetype != 0.0f && player->v.health > 0.0f ) {
            auto state = stateFromEdict( player );
            playerClientThink( state, _currentCmd, dt );
            writeClientThinkState( player, state );
        }

        if ( player->v.fixangle == 0.0f ) {
            player->v.angles[0] = -player->v.v_angle[0] / 3.0f;
            player->v.angles[1] = player->v.v_angle[1];
            player->v.angles[2] = 0.0f;
        }

        globals->self = d_worldEntity;
        globals->other = d_worldEntity;
        globals->time = _time;

        auto result = runGlobal( globals->StartFrame );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        for ( size_t i{ 1 }; i < _entitiesData->activeEntityCount(); ++i ) {
            const auto entityNumber = static_cast<int32_t>( i );

            auto* entity = edict( entityNumber );
            if ( entity->free ) {
                continue;
            }

            if ( entityNumber == d_clientEntity ) {
                globals->self = d_clientEntity;
                globals->time = _time;

                result = runGlobal( globals->PlayerPreThink );
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }

                auto thinkResult = runThink( d_clientEntity, dt );
                if ( !thinkResult.has_value() ) {
                    return thinkResult.error();
                }

                if ( !thinkResult.value() ) {
                    continue;
                }

                player->v.waterlevel = 0.0f;
                player->v.watertype = 0.0f;

                auto state = stateFromEdict( player );

                playerPhysicsClient( state, dt, _worldHull );
                writePhysicsState( player, state );
                linkEdict( d_clientEntity );

                globals->self = d_clientEntity;
                globals->time = _time;
                result = runGlobal( globals->PlayerPostThink );

                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }
            } else {
                auto thinkResult = runThink( entityNumber, dt );
                if ( !thinkResult.has_value() ) {
                    return thinkResult.error();
                }
            }
        }

        _time += dt;
        globals->time = _time;

        return ResultCodesEnum::QCVM_OK;
    }

    [[nodiscard]]
    auto playerState() const -> PlayerStateSct {
        if ( !_initialized || !_playerSpawned ) {
            return PlayerStateSct{};
        }

        const auto* player = _entitiesData->entityAt( static_cast<size_t>( d_clientEntity ) );

        auto state = PlayerStateSct{};
        state._origin = algebra::vector3f{ player->v.origin };
        state._velocity = algebra::vector3f{ player->v.velocity };
        state._viewAngles = algebra::vector3f{ player->v.v_angle };

        const auto flags = static_cast<int32_t>( player->v.flags );

        state._onground = ( flags & d_flOnground ) != 0;
        state._jumpReleased = ( flags & d_flJumpReleased ) != 0;

        return state;
    }

    auto completeInitialSnapshot() -> void {
        if ( _initialized && _playerSpawned ) {
            edict( d_clientEntity )->v.fixangle = 0.0f;
        }
    }

    auto spawnEdict() -> std::expected<int32_t, ResultCodesEnum> {
        for ( size_t i{ 2 }; i < _entitiesData->activeEntityCount(); ++i ) {
            const auto number = static_cast<int32_t>( i );

            auto* entity = edict( number );

            if ( entity->free && ( entity->freetime < 2.0f || _time - entity->freetime > 0.5f ) ) {
                _entitiesData->zeroSlot( i );
                entity->free = false;

                return number;
            }
        }

        // NOTE: PARANOID.
        if ( _entitiesData->activeEntityCount() >= _entitiesData->entityCapacity() ) {
            log::error( "edict capacity of {} exhausted", _entitiesData->entityCapacity() );
            return std::unexpected( ResultCodesEnum::QCVM_UNKNOWN_ERROR );
        }

        const auto number = static_cast<int32_t>( _entitiesData->activeEntityCount() );

        _entitiesData->push_back( edict_t{} );

        return number;
    }

    auto removeEdict( int32_t entityNumber ) -> ResultCodesEnum {
        if ( entityNumber < d_spawnMarkerEntity || !validEntityNumber( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        if ( entity->free ) {
            return ResultCodesEnum::QCVM_OK;
        }

        entity->free = true;
        entity->freetime = _time;
        entity->v.model = 0;
        entity->v.modelindex = 0.0f;
        entity->v.colormap = 0.0f;
        entity->v.skin = 0.0f;
        entity->v.frame = 0.0f;
        entity->v.takedamage = 0.0f;
        entity->v.nextthink = -1.0f;
        entity->v.solid = 0.0f;

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.origin[i] = 0.0f;
            entity->v.angles[i] = 0.0f;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    [[nodiscard]]
    auto nextEntity( int32_t start ) const -> int32_t {
        auto next = start + 1;
        if ( next < 0 ) {
            next = 0;
        }

        for ( auto i = next; i < _entitiesData->activeEntityCount(); ++i ) {
            const auto* entity = _entitiesData->entityAt( i );
            if ( !entity->free ) {
                return static_cast<int32_t>( i );
            }
        }

        return d_worldEntity;
    }

    auto findEntity( int32_t start, int32_t fieldOffset, std::string_view match )
        -> std::expected<int32_t, ResultCodesEnum> {
        //

        if ( ( start < 0 ) || ( !validEntityNumber( start ) ) || ( fieldOffset < 0 ) ||
             ( fieldOffset >= _progData->numEntityFields() ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        for ( auto i = ( start + 1 ); i < _entitiesData->activeEntityCount(); ++i ) {
            auto* entity = edict( static_cast<int32_t>( i ) );
            if ( entity->free ) {
                continue;
            }

            auto stringOffset = int32_t{};
            const auto* field = reinterpret_cast<const uint8_t*>( &entity->v ) + fieldOffset * sizeof( uint32_t );
            std::memcpy( &stringOffset, field, sizeof( stringOffset ) );

            const auto* candidate = _vm.stringFromOffset( stringOffset );

            if ( match == candidate ) {
                return static_cast<int32_t>( i );
            }
        }

        return d_worldEntity;
    }

    auto setOrigin( int32_t entityNumber, const algebra::vector3f& origin ) -> ResultCodesEnum {
        if ( !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.origin[i] = origin[i];
        }

        return linkEdict( entityNumber );
    }

    auto setSize( int32_t entityNumber, const algebra::vector3f& mins, const algebra::vector3f& maxs )
        -> ResultCodesEnum {
        if ( !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( mins[i] > maxs[i] ) {
                return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
            }
            entity->v.mins[i] = mins[i];
            entity->v.maxs[i] = maxs[i];
            entity->v.size[i] = maxs[i] - mins[i];
        }

        return linkEdict( entityNumber );
    }

    auto setModel( int32_t entityNumber, int32_t stringOffset ) -> ResultCodesEnum {
        if ( !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        const auto* name = _vm.stringFromOffset( stringOffset );

        const auto found = std::find_if( _modelPrecaches.begin(), _modelPrecaches.end(),
                                         [name]( const std::string& candidate ) -> bool { return candidate == name; } );
        if ( found == _modelPrecaches.end() ) {
            log::error( "qc: setmodel without precache: {}", name );
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        auto* entity = edict( entityNumber );
        entity->v.model = stringOffset;
        entity->v.modelindex = static_cast<float>( std::distance( _modelPrecaches.begin(), found ) );

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.mins[i] = 0.0f;
            entity->v.maxs[i] = 0.0f;
            entity->v.size[i] = 0.0f;
        }

        return linkEdict( entityNumber );
    }

    auto precacheModel( std::string_view name ) -> ResultCodesEnum {
        //
        return precacheName( _modelPrecaches, name );
    }

    auto precacheSound( std::string_view name ) -> ResultCodesEnum {
        //
        return precacheName( _soundPrecaches, name );
    }

    auto setSpawnParms( int32_t entityNumber ) -> ResultCodesEnum {
        if ( entityNumber != d_clientEntity || !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        copySpawnParmsToGlobals();

        return ResultCodesEnum::QCVM_OK;
    }

    auto randomValue() -> float {
        //
        return std::generate_canonical<float, std::numeric_limits<float>::digits>( _rng );
    }

    auto cvarValue( std::string_view name ) const -> float {
        const auto* cvar = EngineControl::cvar()->findVar( name );
        if ( cvar == nullptr ) {
            return 0.0f;
        }

        return cvar->_value;
    }

    auto setCvar( std::string_view name, std::string_view value ) -> ResultCodesEnum {
        EngineControl::cvar()->set( name, value );
        return ResultCodesEnum::QCVM_OK;
    }

    auto setLightStyle( int32_t style, std::string_view value ) -> ResultCodesEnum {
        if ( style < 0 || static_cast<size_t>( style ) >= _lightStyles.size() ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        _lightStyles[static_cast<size_t>( style )] = value;

        return ResultCodesEnum::QCVM_OK;
    }

    auto setState( int32_t entityNumber, float frame, int32_t think ) -> ResultCodesEnum {
        if ( !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        entity->v.frame = frame;
        entity->v.think = think;
        entity->v.nextthink = _progData->globalsTyped()->time + 0.1f;

        return ResultCodesEnum::QCVM_OK;
    }

private:
    auto edict( int32_t entityNumber ) -> edict_t* {
        //
        return _entitiesData->entityAt( static_cast<size_t>( entityNumber ) );
    }

    auto validEntityNumber( int32_t entityNumber ) const -> bool {
        //
        return ( entityNumber >= 0 ) && ( static_cast<size_t>( entityNumber ) < _entitiesData->activeEntityCount() );
    }

    auto validActiveEntity( int32_t entityNumber ) const -> bool {
        if ( !validEntityNumber( entityNumber ) ) {
            return false;
        }

        const auto* entity = _entitiesData->entityAt( static_cast<size_t>( entityNumber ) );

        return !entity->free;
    }

    auto clearEntityVars( edict_t* entity ) -> void {
        //
        std::memset( &entity->v, 0, _progData->numEntityFields() * sizeof( uint32_t ) );
    }

    auto linkEdict( int32_t entityNumber ) -> ResultCodesEnum {
        if ( !validEntityNumber( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.absmin[i] = entity->v.origin[i] + entity->v.mins[i];
            entity->v.absmax[i] = entity->v.origin[i] + entity->v.maxs[i];
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto stateFromEdict( const edict_t* entity ) const -> PlayerStateSct {
        auto state = PlayerStateSct{};
        state._origin = algebra::vector3f{ entity->v.origin };
        state._velocity = algebra::vector3f{ entity->v.velocity };
        state._viewAngles = algebra::vector3f{ entity->v.v_angle };

        const auto flags = static_cast<int32_t>( entity->v.flags );

        state._onground = ( flags & d_flOnground ) != 0;
        state._jumpReleased = ( flags & d_flJumpReleased ) != 0;

        return state;
    }

    auto writeClientThinkState( edict_t* entity, const PlayerStateSct& state ) -> void {
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.velocity[i] = state._velocity[i];
            entity->v.v_angle[i] = state._viewAngles[i];
        }
    }

    auto writePhysicsState( edict_t* entity, const PlayerStateSct& state ) -> void {
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.origin[i] = state._origin[i];
            entity->v.velocity[i] = state._velocity[i];
        }

        auto flags = static_cast<int32_t>( entity->v.flags );
        flags &= ~( d_flOnground | d_flJumpReleased );

        if ( state._onground ) {
            flags |= d_flOnground;
        }

        if ( state._jumpReleased ) {
            flags |= d_flJumpReleased;
        }

        entity->v.flags = static_cast<float>( flags );
    }

    auto runGlobal( func_t function ) -> ResultCodesEnum {
        if ( function <= 0 ) {
            return ResultCodesEnum::QCVM_INVALID_FUNCTION;
        }

        return _vm.run( static_cast<uint32_t>( function ) );
    }

    auto runThink( int32_t entityNumber, float dt ) -> std::expected<bool, ResultCodesEnum> {
        auto* entity = edict( entityNumber );

        auto thinkTime = entity->v.nextthink;

        if ( thinkTime <= 0.0f || thinkTime > _time + dt ) {
            return true;
        }

        if ( thinkTime < _time ) {
            thinkTime = _time;
        }

        if ( entity->v.think == 0 ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_FUNCTION );
        }

        entity->oldthinktime = thinkTime;
        entity->oldframe = entity->v.frame;
        entity->v.nextthink = 0.0f;

        auto* globals = _progData->globalsTyped();
        globals->time = thinkTime;
        globals->self = entityNumber;
        globals->other = d_worldEntity;

        const auto result = _vm.run( static_cast<uint32_t>( entity->v.think ) );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return std::unexpected( result );
        }

        return !entity->free;
    }

    auto registerCvars() -> void {
        EngineControl::create( "skill", "1" );
        EngineControl::create( "deathmatch", "0" );
        EngineControl::create( "coop", "0" );
        EngineControl::create( "teamplay", "0" );
        EngineControl::create( "timelimit", "0" );
        EngineControl::create( "fraglimit", "0" );
        EngineControl::create( "pausable", "1" );
        EngineControl::create( "samelevel", "0" );
        EngineControl::create( "noexit", "0" );
        EngineControl::cvar()->set( "deathmatch", "0" );
        EngineControl::cvar()->set( "coop", "0" );
    }

    auto copySpawnParmsToGlobals() -> void {
        auto* globals = _progData->globalsTyped();
        for ( size_t i{}; i < d_spawnParmCount; ++i ) {
            ( &globals->parm1 )[i] = _spawnParms[i];
        }
    }

    auto precacheName( std::vector<std::string>& table, std::string_view name ) -> ResultCodesEnum {
        if ( name.empty() || name.front() <= ' ' ) {
            log::error( "qc: empty precache name" );
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        const auto found = std::find_if( table.begin(), table.end(),
                                         [name]( const std::string& candidate ) -> bool { return candidate == name; } );
        if ( found != table.end() ) {
            return ResultCodesEnum::QCVM_OK;
        }

        if ( table.size() >= d_precacheCapacity ) {
            log::error( "qc: precache table capacity exhausted for {}", name );
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        table.emplace_back( name );

        return ResultCodesEnum::QCVM_OK;
    }

public:
    // Edicts vector shared with the vm.
    std::shared_ptr<EdictsVector<edict_t, d_maxEdicts>> _entitiesData{};

    // Progs bytecode data shared with the vm.
    std::shared_ptr<ProgData> _progData{};

    //
    QCVM _vm{};

    //
    HullSct _worldHull{};

    //
    float _time{ 1.0f };
    float _frameTime{};

    sproto::UserCmdSct _currentCmd{};

    std::array<float, d_spawnParmCount> _spawnParms{};

    std::vector<std::string> _modelPrecaches{};
    std::vector<std::string> _soundPrecaches{};

    std::array<std::string, d_lightStyleCount> _lightStyles{};

    std::mt19937 _rng{ std::random_device{}() };

    bool _playerSpawned{};
    bool _initialized{};

    int32_t _worldspawnString{};
    int32_t _spawnMarkerString{};
    int32_t _playerString{};
};

auto gameLibStateCallback( QCVM* vm, float frame, int32_t think, void* user ) -> ResultCodesEnum {
    auto* game = static_cast<GameLib*>( user );

    if ( game == nullptr || vm == nullptr ) {
        return ResultCodesEnum::QCVM_NULL_POINTER;
    }

    return game->setState( vm->_progData->globalsTyped()->self, frame, think );
}

}  // namespace tire
