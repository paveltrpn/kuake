module;

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <limits>
#include <memory>
#include <numbers>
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
constexpr auto d_maxClients = int32_t{ 1 };
constexpr auto d_firstGeneralEntity = int32_t{ 2 };
constexpr auto d_fieldTypeMask = uint16_t{ 0x7fff };
constexpr auto d_spawnflagNotEasy = int32_t{ 256 };
constexpr auto d_spawnflagNotNormal = int32_t{ 512 };
constexpr auto d_spawnflagNotHard = int32_t{ 1024 };
constexpr auto d_spawnflagNotDeathmatch = int32_t{ 2048 };
constexpr auto d_spawnflagNotCoop = int32_t{ 4096 };
constexpr auto d_solidNot = float{ 0.0f };
constexpr auto d_solidTrigger = float{ 1.0f };
constexpr auto d_solidSlidebox = float{ 3.0f };
constexpr auto d_solidBsp = float{ 4.0f };
constexpr auto d_movetypeWalk = float{ 3.0f };
constexpr auto d_movetypePush = float{ 7.0f };
constexpr auto d_moveNormal = int32_t{ 0 };
constexpr auto d_moveNoMonsters = int32_t{ 1 };
constexpr auto d_moveMissile = int32_t{ 2 };
constexpr auto d_flFly = int32_t{ 1 };
constexpr auto d_flSwim = int32_t{ 2 };
constexpr auto d_flMonster = int32_t{ 32 };
constexpr auto d_flNotarget = int32_t{ 128 };
constexpr auto d_flOnground = int32_t{ 512 };
constexpr auto d_flPartialground = int32_t{ 1024 };
constexpr auto d_flJumpReleased = int32_t{ 4096 };
constexpr auto d_stepSize = float{ 18.0f };
constexpr auto d_dropDistance = float{ 256.0f };
constexpr auto d_noDirection = float{ -1.0f };
constexpr auto d_checkClientRefresh = float{ 0.1f };

auto gameLibStateCallback( QCVM* vm, float frame, int32_t think, void* user ) -> ResultCodesEnum;

// ============================================================================
// ============== GameLib =====================================================
// ============================================================================

export struct GameLib final {
public:
    explicit GameLib( std::shared_ptr<ProgData> progData )
        : _progData{ std::move( progData ) } {
        //
    }

    GameLib( const GameLib& rhs ) = delete;
    GameLib( GameLib&& rhs ) = delete;

    auto operator=( const GameLib& rhs ) -> GameLib& = delete;
    auto operator=( GameLib&& rhs ) -> GameLib& = delete;

    ~GameLib() = default;

    auto initialize( std::string_view mapName, const HullSct& worldHull, const WorldVisibilitySct& worldVisibility,
                     std::span<const BspModel> bspModels, const std::vector<EntityRawData>& entities )
        -> ResultCodesEnum {
        if ( _initialized ) {
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        if ( entities.empty() ) {
            log::error( "map entity list is empty" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        if ( bspModels.empty() ) {
            log::error( "map model list is empty" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        _vm._progData = _progData;

        _worldHull = worldHull;
        _worldVisibility = worldVisibility;
        _bspModels = bspModels;

        _entitiesData = std::make_shared<EdictsVector<edict_t, d_maxEdicts>>( _progData->numEntityFields() );

        _vm._entitiesData = _entitiesData;

        {
            auto result = _vm.initialize();
            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }
        }

        for ( auto& builtin : _vm._builtins ) {
            builtin._user = this;
        }

        _vm._stateCallback = gameLibStateCallback;
        _vm._stateCallbackUser = this;

        registerCvars();

        const auto playerString = _progData->findStringOffset( "player" );
        if ( !playerString.has_value() ) {
            log::error( "required player string is absent" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }
        _playerString = *playerString;

        _entitiesData->setActiveEntityCount( 2 );

        _time = 1.0f;
        _frameTime = 0.0f;
        _lastCheck = d_worldEntity;
        _lastCheckTime = 0.0f;
        _checkPvs.clear();
        _nextCheckPvs.clear();
        _currentCmd = sproto::UserCmdSct{};
        _spawnParms.fill( 0.0f );
        _playerSpawned = false;

        _modelPrecaches.clear();
        _modelPrecaches.emplace_back();
        _modelPrecaches.emplace_back( mapName );
        _soundPrecaches.clear();
        _soundPrecaches.emplace_back();
        _inlineModels.clear();
        _staticEntities.clear();
        _entityBaselines.clear();
        _initializingMapEntities = false;

        std::fill( _lightStyles.begin(), _lightStyles.end(), std::string{ "m" } );

        auto* world = edict( d_worldEntity );
        world->free = false;
        world->v.modelindex = 1.0f;
        world->v.solid = d_solidBsp;
        world->v.movetype = d_movetypePush;

        const auto mapNameString = _progData->storeString( mapName );
        if ( !mapNameString.has_value() ) {
            log::error( "map name cannot be stored in the string table" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }
        world->v.model = *mapNameString;

        auto* globals = _progData->globalsTyped();
        globals->mapname = *mapNameString;

        _entitiesData->disableSlot( static_cast<size_t>( d_clientEntity ) );

        globals->self = d_worldEntity;
        globals->other = d_worldEntity;
        globals->world = d_worldEntity;
        globals->time = _time;
        globals->frametime = 0.0f;
        globals->deathmatch = 0.0f;
        globals->coop = 0.0f;
        globals->teamplay = 0.0f;
        globals->serverflags = 0.0f;

        auto result = registerInlineModels( entities );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        auto playerStartSpawned = false;

        for ( size_t entityIndex{}; entityIndex < entities.size(); ++entityIndex ) {
            const auto isWorld = entityIndex == 0;
            auto entityNumber = d_worldEntity;

            if ( !isWorld ) {
                const auto spawned = spawnEdict();
                if ( !spawned.has_value() ) {
                    return spawned.error();
                }
                entityNumber = spawned.value();
            }

            const auto& rawEntity = entities[entityIndex];
            result = loadEntityFields( entityNumber, rawEntity );
            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }

            result = linkEdict( entityNumber );
            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }

            auto* entity = edict( entityNumber );
            const auto finalClassname = _progData->string( entity->v.classname );

            if ( !finalClassname.has_value() || finalClassname->empty() ) {
                if ( isWorld ) {
                    log::error( "worldspawn is missing its classname" );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                log::warning( "entity {} has no classname and will be skipped", entityNumber );
                removeEdict( entityNumber );
                continue;
            }

            if ( isWorld && finalClassname.value() != "worldspawn" ) {
                log::error( "first map entity is not worldspawn" );
                return ResultCodesEnum::QCVM_INVALID_PROGS;
            }

            if ( !isWorld && finalClassname.value() == "worldspawn" ) {
                log::error( "map contains a duplicate worldspawn" );
                return ResultCodesEnum::QCVM_INVALID_PROGS;
            }

            const auto isInfoPlayerStart = finalClassname.value() == "info_player_start";
            if ( isInfoPlayerStart ) {
                auto hasOrigin = false;
                for ( const auto& pair : rawEntity.pairs() ) {
                    if ( pair.first == "origin" ) {
                        hasOrigin = true;
                        break;
                    }
                }

                if ( !hasOrigin ) {
                    log::error( "info_player_start is missing its origin" );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }
            }

            if ( !isWorld && spawnflagsExclude( entity ) ) {
                removeEdict( entityNumber );
                continue;
            }

            globals->self = entityNumber;
            globals->other = d_worldEntity;
            globals->time = _time;

            _initializingMapEntities = true;
            result = _vm.run( finalClassname->data() );
            _initializingMapEntities = false;

            if ( result == ResultCodesEnum::QCVM_FUNCTION_NOT_FOUND ) {
                if ( isWorld || isInfoPlayerStart ) {
                    log::error( "required spawn function {} is missing", finalClassname.value() );
                    return result;
                }

                log::warning( "unknown classname {} will be skipped", finalClassname.value() );
                removeEdict( entityNumber );
                continue;
            }

            if ( result != ResultCodesEnum::QCVM_OK ) {
                return result;
            }

            if ( isInfoPlayerStart && !entity->free ) {
                playerStartSpawned = true;
            }
        }

        if ( !playerStartSpawned ) {
            log::error( "no active info_player_start was spawned" );
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        result = captureBaselines();
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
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
            log::error( "PutClientInServer did not produce an active walk/slidebox player" );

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
                player->v.watertype = static_cast<float>( d_contentsEmpty );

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

        auto state = PlayerStateSct{
            ._origin = algebra::vector3f{ player->v.origin },
            ._velocity = algebra::vector3f{ player->v.velocity },
            ._viewAngles = algebra::vector3f{ player->v.v_angle },
        };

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
        for ( size_t i{ static_cast<size_t>( d_firstGeneralEntity ) }; i < _entitiesData->activeEntityCount(); ++i ) {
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

    auto makeStatic( int32_t entityNumber ) -> ResultCodesEnum {
        if ( !_initializingMapEntities ) {
            log::error( "makestatic is only valid during map entity initialization" );
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        if ( entityNumber < d_firstGeneralEntity || !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        const auto modelName = std::string_view{ _vm.stringFromOffset( entity->v.model ) };
        auto validModel = false;

        if ( !modelName.empty() && modelName.front() == '*' ) {
            const auto modelIndex = inlineModelIndex( modelName );
            const auto registered =
                std::find_if( _inlineModels.begin(), _inlineModels.end(),
                              [modelName]( const std::pair<std::string, int32_t>& candidate ) -> bool {
                                  return candidate.first == modelName;
                              } );

            validModel = modelIndex.has_value() && registered != _inlineModels.end();
        } else {
            const auto precached = std::find( _modelPrecaches.begin(), _modelPrecaches.end(), modelName );
            validModel = modelName.size() > 4 && modelName.ends_with( ".mdl" ) && precached != _modelPrecaches.end();
        }

        if ( !validModel ) {
            log::error( "makestatic requires a registered inline model or precached MDL: {}", modelName );
            return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( !std::isfinite( entity->v.origin[i] ) || !std::isfinite( entity->v.angles[i] ) ) {
                log::error( "makestatic entity transform is not finite" );
                return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
            }
        }

        const auto byteValue = []( float value ) -> std::optional<uint8_t> {
            if ( !std::isfinite( value ) || std::trunc( value ) != value || value < 0.0f ||
                 value > static_cast<float>( std::numeric_limits<uint8_t>::max() ) ) {
                return std::nullopt;
            }

            return static_cast<uint8_t>( value );
        };

        const auto frame = byteValue( entity->v.frame );
        const auto colormap = byteValue( entity->v.colormap );
        const auto skin = byteValue( entity->v.skin );
        if ( !frame.has_value() || !colormap.has_value() || !skin.has_value() ) {
            log::error( "makestatic frame, colormap, and skin must be integral byte values" );
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto captured = sproto::StaticEntitySct{
            ._model = std::string{ modelName },
            ._origin = { entity->v.origin[0], entity->v.origin[1], entity->v.origin[2] },
            ._angles = { entity->v.angles[0], entity->v.angles[1], entity->v.angles[2] },
            ._frame = frame.value(),
            ._colormap = colormap.value(),
            ._skin = skin.value(),
        };

        _staticEntities.push_back( std::move( captured ) );

        const auto result = removeEdict( entityNumber );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            _staticEntities.pop_back();
        }

        return result;
    }

    [[nodiscard]]
    auto staticEntities() const -> std::span<const sproto::StaticEntitySct> {
        return _staticEntities;
    }

    [[nodiscard]]
    auto modelPrecaches() const -> std::span<const std::string> {
        return _modelPrecaches;
    }

    [[nodiscard]]
    auto entityBaselines() const -> std::span<const sproto::EntityStateSct> {
        return _entityBaselines;
    }

    [[nodiscard]]
    auto currentEntityStates() const -> std::vector<sproto::EntityStateSct> {
        auto states = std::vector<sproto::EntityStateSct>{};
        if ( !_entitiesData ) {
            return states;
        }

        for ( size_t entityNumber{ static_cast<size_t>( d_firstGeneralEntity ) };
              entityNumber < _entitiesData->activeEntityCount(); ++entityNumber ) {
            const auto* entity = _entitiesData->entityAt( entityNumber );
            if ( entity->free ) {
                continue;
            }

            const auto modelName = _progData->string( entity->v.model );
            if ( !modelName.has_value() ) {
                log::error( "entity {} has an invalid model string and will be omitted", entityNumber );
                continue;
            }
            if ( modelName->size() <= 4 || !modelName->ends_with( ".mdl" ) ) {
                continue;
            }

            const auto state = makeEntityState( entity, entityNumber, std::numeric_limits<uint32_t>::max() );
            if ( !state.has_value() ) {
                log::error( "entity {} has invalid replicated MDL state and will be omitted", entityNumber );
                continue;
            }
            states.push_back( state.value() );
        }

        return states;
    }

    auto removeEdict( int32_t entityNumber ) -> ResultCodesEnum {
        if ( entityNumber < d_firstGeneralEntity || !validEntityNumber( entityNumber ) ) {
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

    auto traceLine( const algebra::vector3f& start, const algebra::vector3f& end, int32_t moveType,
                    int32_t passingEntity ) -> std::expected<TraceSct, ResultCodesEnum> {
        return moveTrace( start, algebra::vector3f{}, algebra::vector3f{}, end, moveType, passingEntity );
    }

    auto pointContents( const algebra::vector3f& point ) -> std::expected<int32_t, ResultCodesEnum> {
        if ( !finiteVector( point ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( _bspModels.empty() || !validActiveEntity( d_worldEntity ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        const auto worldOrigin = algebra::vector3f{ edict( d_worldEntity )->v.origin };
        if ( !finiteVector( worldOrigin ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto hull = HullSct{
            ._firstClipNode = _bspModels.front()._headnode[0],
            ._clipNodes = _worldHull._clipNodes,
            ._planes = _worldHull._planes,
            ._clipMins = {},
            ._clipMaxs = {},
        };

        const auto contents = queryPointContents( hull, point - worldOrigin );
        if ( !contents.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        auto value = contents.value();
        if ( value <= d_contentsCurrent0 && value >= d_contentsCurrentDown ) {
            value = d_contentsWater;
        }

        return value;
    }

    auto checkClient( int32_t self ) -> std::expected<int32_t, ResultCodesEnum> {
        if ( !validActiveEntity( self ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto* selfEntity = edict( self );
        const auto selfView = algebra::vector3f{ selfEntity->v.origin } + algebra::vector3f{ selfEntity->v.view_ofs };
        if ( !finiteVector( selfView ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( _time - _lastCheckTime >= d_checkClientRefresh ) {
            const auto check = newCheckClient();
            if ( !check.has_value() ) {
                return std::unexpected( check.error() );
            }

            _lastCheck = check.value();
            _lastCheckTime = _time;
            _checkPvs = std::move( _nextCheckPvs );
        }

        if ( !validEntityNumber( _lastCheck ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        const auto* target = edict( _lastCheck );
        if ( target->free || target->v.health <= 0.0f ) {
            return d_worldEntity;
        }

        const auto leafIndex = queryPointLeaf( _worldVisibility, selfView );
        if ( !leafIndex.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        if ( leafIndex.value() == 0 ) {
            return d_worldEntity;
        }

        const auto visLeaf = leafIndex.value() - 1;
        const auto byteIndex = visLeaf >> 3;
        if ( byteIndex >= _checkPvs.size() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        const auto mask = static_cast<uint8_t>( 1U << ( visLeaf & 7 ) );
        if ( ( _checkPvs[byteIndex] & mask ) == 0 ) {
            return d_worldEntity;
        }

        return _lastCheck;
    }

    auto checkBottom( int32_t entityNumber ) -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( entityNumber ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto* entity = edict( entityNumber );
        if ( !validMovementState( entity ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto origin = algebra::vector3f{ entity->v.origin };
        const auto mins = origin + algebra::vector3f{ entity->v.mins };
        const auto maxs = origin + algebra::vector3f{ entity->v.maxs };
        if ( !validBounds( mins, maxs ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto start = algebra::vector3f{};
        start[2] = mins[2] - 1.0f;

        auto allCornersSolid = true;
        for ( size_t x{}; x < 2; ++x ) {
            for ( size_t y{}; y < 2; ++y ) {
                start[0] = mins[0];
                if ( x == 1 ) {
                    start[0] = maxs[0];
                }

                start[1] = mins[1];
                if ( y == 1 ) {
                    start[1] = maxs[1];
                }

                const auto contents = pointContents( start );
                if ( !contents.has_value() ) {
                    return std::unexpected( contents.error() );
                }

                if ( contents.value() != d_contentsSolid ) {
                    allCornersSolid = false;
                    break;
                }
            }

            if ( !allCornersSolid ) {
                break;
            }
        }

        if ( allCornersSolid ) {
            return true;
        }

        start[0] = ( mins[0] + maxs[0] ) * 0.5f;
        start[1] = ( mins[1] + maxs[1] ) * 0.5f;
        start[2] = mins[2];

        auto stop = start;
        stop[2] = start[2] - 2.0f * d_stepSize;

        const auto middleTrace =
            moveTrace( start, algebra::vector3f{}, algebra::vector3f{}, stop, d_moveNoMonsters, entityNumber );
        if ( !middleTrace.has_value() ) {
            return std::unexpected( middleTrace.error() );
        }

        if ( middleTrace.value()._fraction == 1.0f ) {
            return false;
        }

        const auto middleHeight = middleTrace.value()._endPos[2];
        for ( size_t x{}; x < 2; ++x ) {
            for ( size_t y{}; y < 2; ++y ) {
                start[0] = mins[0];
                stop[0] = mins[0];
                if ( x == 1 ) {
                    start[0] = maxs[0];
                    stop[0] = maxs[0];
                }

                start[1] = mins[1];
                stop[1] = mins[1];
                if ( y == 1 ) {
                    start[1] = maxs[1];
                    stop[1] = maxs[1];
                }

                const auto cornerTrace =
                    moveTrace( start, algebra::vector3f{}, algebra::vector3f{}, stop, d_moveNoMonsters, entityNumber );
                if ( !cornerTrace.has_value() ) {
                    return std::unexpected( cornerTrace.error() );
                }

                const auto& trace = cornerTrace.value();
                if ( trace._fraction == 1.0f || middleHeight - trace._endPos[2] > d_stepSize ) {
                    return false;
                }
            }
        }

        return true;
    }

    auto walkMove( int32_t self, float yaw, float dist ) -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( self ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto flags = int32Value( edict( self )->v.flags );
        if ( !flags.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( ( flags.value() & ( d_flOnground | d_flFly | d_flSwim ) ) == 0 ) {
            return false;
        }

        if ( !std::isfinite( yaw ) || !std::isfinite( dist ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto radians = yaw * 2.0f * std::numbers::pi_v<float> / 360.0f;
        const auto move = algebra::vector3f{ std::cos( radians ) * dist, std::sin( radians ) * dist, 0.0f };

        return moveStep( self, move, true );
    }

    auto changeYaw( int32_t entityNumber ) -> ResultCodesEnum {
        if ( !validActiveEntity( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        if ( !std::isfinite( entity->v.angles[1] ) || !std::isfinite( entity->v.ideal_yaw ) ||
             !std::isfinite( entity->v.yaw_speed ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        const auto current = algebra::repeat( entity->v.angles[1], 0.0f, 360.0f );
        const auto ideal = entity->v.ideal_yaw;
        const auto speed = entity->v.yaw_speed;

        if ( current == ideal ) {
            return ResultCodesEnum::QCVM_OK;
        }

        auto move = ideal - current;
        if ( !std::isfinite( move ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( ideal > current ) {
            if ( move >= 180.0f ) {
                move = move - 360.0f;
            }
        } else {
            if ( move <= -180.0f ) {
                move = move + 360.0f;
            }
        }

        if ( move > 0.0f ) {
            if ( move > speed ) {
                move = speed;
            }
        } else {
            if ( move < -speed ) {
                move = -speed;
            }
        }

        const auto updated = current + move;
        if ( !std::isfinite( updated ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        entity->v.angles[1] = algebra::repeat( updated, 0.0f, 360.0f );

        return ResultCodesEnum::QCVM_OK;
    }

    auto moveToGoal( int32_t self, float dist ) -> std::expected<void, ResultCodesEnum> {
        if ( !validActiveEntity( self ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto* entity = edict( self );
        const auto flags = int32Value( entity->v.flags );
        if ( !flags.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( ( flags.value() & ( d_flOnground | d_flFly | d_flSwim ) ) == 0 ) {
            _progData->globals()[d_ofsReturn]._f = 0.0f;
            return {};
        }

        if ( !std::isfinite( dist ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto goal = entity->v.goalentity;
        const auto enemy = entity->v.enemy;
        if ( !validActiveEntity( goal ) || !validActiveEntity( enemy ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( enemy != d_worldEntity ) {
            const auto close = closeEnough( self, goal, dist );
            if ( !close.has_value() ) {
                return std::unexpected( close.error() );
            }

            if ( close.value() ) {
                return {};
            }
        }

        auto chase = false;
        if ( ( _rng() & 3U ) == 1U ) {
            chase = true;
        } else {
            const auto stepped = stepDirection( self, entity->v.ideal_yaw, dist );
            if ( !stepped.has_value() ) {
                return std::unexpected( stepped.error() );
            }

            chase = !stepped.value();
        }

        if ( chase ) {
            return newChaseDir( self, goal, dist );
        }

        return {};
    }

    auto dropToFloor( int32_t self ) -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( self ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto* entity = edict( self );
        const auto flags = int32Value( entity->v.flags );
        if ( !flags.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto start = algebra::vector3f{ entity->v.origin };
        auto end = start;
        end[2] -= d_dropDistance;

        const auto traceResult = moveTrace( start, algebra::vector3f{ entity->v.mins },
                                            algebra::vector3f{ entity->v.maxs }, end, d_moveNormal, self );
        if ( !traceResult.has_value() ) {
            return std::unexpected( traceResult.error() );
        }

        const auto& trace = traceResult.value();
        if ( trace._fraction == 1.0f || trace._allSolid ) {
            return false;
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.origin[i] = trace._endPos[i];
        }

        const auto linkResult = linkEdict( self );
        if ( linkResult != ResultCodesEnum::QCVM_OK ) {
            return std::unexpected( linkResult );
        }

        entity->v.flags = static_cast<float>( flags.value() | d_flOnground );
        entity->v.groundentity = trace._entity;

        return true;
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

        auto modelindex = 0.0f;
        auto inlineIndex = std::optional<int32_t>{};

        if ( name[0] == '*' ) {
            const auto index = inlineModelIndex( name );
            const auto found = std::find_if( _inlineModels.begin(), _inlineModels.end(),
                                             [name]( const std::pair<std::string, int32_t>& candidate ) -> bool {
                                                 return candidate.first == name;
                                             } );

            if ( !index.has_value() || found == _inlineModels.end() ) {
                log::error( "inline model is not registered: {}", name );
                return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
            }

            modelindex = static_cast<float>( index.value() );
            inlineIndex = index.value();
        } else {
            const auto found =
                std::find_if( _modelPrecaches.begin(), _modelPrecaches.end(),
                              [name]( const std::string& candidate ) -> bool { return candidate == name; } );

            if ( found == _modelPrecaches.end() ) {
                log::error( "setmodel without precache: {}", name );
                return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
            }

            modelindex = static_cast<float>( std::distance( _modelPrecaches.begin(), found ) );
        }

        auto* entity = edict( entityNumber );
        entity->v.model = stringOffset;
        entity->v.modelindex = modelindex;

        if ( inlineIndex.has_value() ) {
            const auto& model = _bspModels[static_cast<size_t>( inlineIndex.value() )];

            for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
                entity->v.mins[i] = model._mins[i];
                entity->v.maxs[i] = model._maxs[i];
                entity->v.size[i] = model._maxs[i] - model._mins[i];
            }
        } else {
            for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
                entity->v.mins[i] = 0.0f;
                entity->v.maxs[i] = 0.0f;
                entity->v.size[i] = 0.0f;
            }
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

    [[nodiscard]]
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
    auto captureBaselines() -> ResultCodesEnum {
        if ( !_entitiesData ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        auto baselines = std::vector<sproto::EntityStateSct>{};
        for ( size_t entityNumber{ static_cast<size_t>( d_firstGeneralEntity ) };
              entityNumber < _entitiesData->activeEntityCount(); ++entityNumber ) {
            auto* entity = _entitiesData->entityAt( entityNumber );
            if ( entity->free ) {
                continue;
            }

            const auto modelName = _progData->string( entity->v.model );
            if ( !modelName.has_value() ) {
                log::error( "entity {} has an invalid model string", entityNumber );
                return ResultCodesEnum::QCVM_INVALID_PROGS;
            }
            if ( modelName->size() <= 4 || !modelName->ends_with( ".mdl" ) ) {
                continue;
            }

            const auto frameLimit = std::numeric_limits<decltype( entity->baseline.frame )>::max();
            const auto state = makeEntityState( entity, entityNumber, frameLimit );
            if ( !state.has_value() ) {
                log::error( "entity {} has invalid baseline MDL state", entityNumber );
                return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
            }

            entity->baseline = entity_state_t{};
            for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
                entity->baseline.origin[i] = state->_origin[i];
                entity->baseline.angles[i] = state->_angles[i];
            }
            entity->baseline.modelindex = static_cast<unsigned short>( state->_modelIndex );
            entity->baseline.frame = static_cast<unsigned short>( state->_frame );
            entity->baseline.colormap = state->_colormap;
            entity->baseline.skin = state->_skin;
            entity->baseline.alpha = d_entAlphaDefault;
            entity->baseline.scale = static_cast<unsigned char>( d_entScaleDefault );
            entity->baseline.effects = 0;

            baselines.push_back( state.value() );
        }

        _entityBaselines = std::move( baselines );
        return ResultCodesEnum::QCVM_OK;
    }

    [[nodiscard]]
    auto unsignedValue( float value, double maximum ) const -> std::optional<uint32_t> {
        const auto wideValue = static_cast<double>( value );
        if ( !std::isfinite( value ) || std::trunc( wideValue ) != wideValue || wideValue < 0.0 ||
             wideValue > maximum ) {
            return std::nullopt;
        }
        return static_cast<uint32_t>( wideValue );
    }

    [[nodiscard]]
    auto makeEntityState( const edict_t* entity, size_t entityNumber, uint32_t frameLimit ) const
        -> std::optional<sproto::EntityStateSct> {
        if ( entityNumber > std::numeric_limits<uint32_t>::max() ) {
            return std::nullopt;
        }

        const auto modelName = _progData->string( entity->v.model );
        if ( !modelName.has_value() || modelName->size() <= 4 || !modelName->ends_with( ".mdl" ) ) {
            return std::nullopt;
        }

        const auto modelIndex =
            unsignedValue( entity->v.modelindex, static_cast<double>( std::numeric_limits<uint32_t>::max() ) );
        const auto frame = unsignedValue( entity->v.frame, static_cast<double>( frameLimit ) );
        const auto colormap =
            unsignedValue( entity->v.colormap, static_cast<double>( std::numeric_limits<uint8_t>::max() ) );
        const auto skin = unsignedValue( entity->v.skin, static_cast<double>( std::numeric_limits<uint8_t>::max() ) );
        if ( !modelIndex.has_value() || modelIndex.value() >= _modelPrecaches.size() || !frame.has_value() ||
             !colormap.has_value() || !skin.has_value() ) {
            return std::nullopt;
        }
        if ( _modelPrecaches[modelIndex.value()] != modelName.value() ) {
            return std::nullopt;
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( !std::isfinite( entity->v.origin[i] ) || !std::isfinite( entity->v.angles[i] ) ) {
                return std::nullopt;
            }
        }

        return sproto::EntityStateSct{
            ._entityNumber = static_cast<uint32_t>( entityNumber),
            ._modelIndex = modelIndex.value(),
            ._frame = frame.value(),
            ._origin = { entity->v.origin[0], entity->v.origin[1], entity->v.origin[2] },
            ._angles = { entity->v.angles[0], entity->v.angles[1], entity->v.angles[2] },
            ._colormap = static_cast<uint8_t>( colormap.value() ),
            ._skin = static_cast<uint8_t>( skin.value() ),
        };
    }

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

    [[nodiscard]]
    auto finiteVector( const algebra::vector3f& value ) const -> bool {
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( !std::isfinite( value[i] ) ) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]]
    auto validBounds( const algebra::vector3f& mins, const algebra::vector3f& maxs ) const -> bool {
        if ( !finiteVector( mins ) || !finiteVector( maxs ) ) {
            return false;
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( mins[i] > maxs[i] ) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]]
    auto validMovementState( const edict_t* entity ) const -> bool {
        return finiteVector( algebra::vector3f{ entity->v.origin } ) &&
               validBounds( algebra::vector3f{ entity->v.mins }, algebra::vector3f{ entity->v.maxs } );
    }

    [[nodiscard]]
    auto int32Value( float value ) const -> std::optional<int32_t> {
        const auto wideValue = static_cast<double>( value );
        if ( !std::isfinite( value ) || wideValue < static_cast<double>( std::numeric_limits<int32_t>::lowest() ) ||
             wideValue > static_cast<double>( std::numeric_limits<int32_t>::max() ) ) {
            return std::nullopt;
        }

        return static_cast<int32_t>( value );
    }

    auto newCheckClient() -> std::expected<int32_t, ResultCodesEnum> {
        auto check = _lastCheck;
        if ( check < d_clientEntity ) {
            check = d_clientEntity;
        }
        if ( check > d_maxClients ) {
            check = d_maxClients;
        }

        auto i = int32_t{};
        if ( check == d_maxClients ) {
            i = d_clientEntity;
        } else {
            i = check + 1;
        }

        for ( ;; ++i ) {
            if ( i == d_maxClients + 1 ) {
                i = d_clientEntity;
            }

            if ( !validEntityNumber( i ) ) {
                return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
            }

            const auto* entity = edict( i );
            if ( i == check ) {
                break;
            }

            if ( entity->free ) {
                continue;
            }
            if ( entity->v.health <= 0.0f ) {
                continue;
            }

            const auto flags = int32Value( entity->v.flags );
            if ( !flags.has_value() ) {
                return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
            }
            if ( ( flags.value() & d_flNotarget ) != 0 ) {
                continue;
            }

            break;
        }

        const auto* entity = edict( i );
        const auto view = algebra::vector3f{ entity->v.origin } + algebra::vector3f{ entity->v.view_ofs };
        if ( !finiteVector( view ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto leafIndex = queryPointLeaf( _worldVisibility, view );
        if ( !leafIndex.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        auto pvs = queryLeafPvs( _worldVisibility, leafIndex.value() );
        if ( !pvs.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        _nextCheckPvs = std::move( pvs.value() );
        return i;
    }

    auto writeOrigin( edict_t* entity, const algebra::vector3f& origin ) -> void {
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.origin[i] = origin[i];
        }
    }

    auto rollbackMove( int32_t entityNumber, const algebra::vector3f& oldOrigin, ResultCodesEnum error )
        -> std::expected<bool, ResultCodesEnum> {
        writeOrigin( edict( entityNumber ), oldOrigin );

        const auto linkResult = linkEdict( entityNumber );
        if ( linkResult != ResultCodesEnum::QCVM_OK ) {
            return std::unexpected( linkResult );
        }

        return std::unexpected( error );
    }

    auto moveStep( int32_t entityNumber, const algebra::vector3f& move, bool relink )
        -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( entityNumber ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto* entity = edict( entityNumber );
        if ( !validMovementState( entity ) || !finiteVector( move ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto flags = int32Value( entity->v.flags );
        if ( !flags.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto oldOrigin = algebra::vector3f{ entity->v.origin };
        const auto oldFlags = entity->v.flags;
        const auto oldGroundentity = entity->v.groundentity;
        auto wishedOrigin = oldOrigin + move;

        if ( ( flags.value() & ( d_flFly | d_flSwim ) ) != 0 ) {
            for ( size_t attempt{}; attempt < 2; ++attempt ) {
                wishedOrigin = oldOrigin + move;

                const auto enemyNumber = entity->v.enemy;
                if ( !validActiveEntity( enemyNumber ) ) {
                    return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
                }

                const auto* enemy = edict( enemyNumber );
                if ( attempt == 0 && enemyNumber != d_worldEntity ) {
                    const auto enemyOrigin = algebra::vector3f{ enemy->v.origin };
                    if ( !finiteVector( enemyOrigin ) ) {
                        return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
                    }

                    const auto dz = oldOrigin[2] - enemyOrigin[2];
                    if ( dz > 40.0f ) {
                        wishedOrigin[2] -= 8.0f;
                    }
                    if ( dz < 30.0f ) {
                        wishedOrigin[2] += 8.0f;
                    }
                }

                const auto traceResult =
                    moveTrace( oldOrigin, algebra::vector3f{ entity->v.mins }, algebra::vector3f{ entity->v.maxs },
                               wishedOrigin, d_moveNormal, entityNumber );
                if ( !traceResult.has_value() ) {
                    return std::unexpected( traceResult.error() );
                }

                const auto& trace = traceResult.value();
                if ( trace._fraction == 1.0f ) {
                    if ( !finiteVector( trace._endPos ) ) {
                        return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
                    }

                    if ( ( flags.value() & d_flSwim ) != 0 ) {
                        const auto contents = pointContents( trace._endPos );
                        if ( !contents.has_value() ) {
                            return std::unexpected( contents.error() );
                        }

                        if ( contents.value() == d_contentsEmpty ) {
                            return false;
                        }
                    }

                    writeOrigin( entity, trace._endPos );
                    if ( relink ) {
                        const auto linkResult = linkEdict( entityNumber );
                        if ( linkResult != ResultCodesEnum::QCVM_OK ) {
                            return rollbackMove( entityNumber, oldOrigin, linkResult );
                        }
                    }

                    return true;
                }

                if ( enemyNumber == d_worldEntity ) {
                    break;
                }
            }

            return false;
        }

        wishedOrigin[2] += d_stepSize;
        auto end = wishedOrigin;
        end[2] -= d_stepSize * 2.0f;

        auto traceResult = moveTrace( wishedOrigin, algebra::vector3f{ entity->v.mins },
                                      algebra::vector3f{ entity->v.maxs }, end, d_moveNormal, entityNumber );
        if ( !traceResult.has_value() ) {
            return std::unexpected( traceResult.error() );
        }

        if ( traceResult.value()._allSolid ) {
            return false;
        }

        if ( traceResult.value()._startSolid ) {
            wishedOrigin[2] -= d_stepSize;
            traceResult = moveTrace( wishedOrigin, algebra::vector3f{ entity->v.mins },
                                     algebra::vector3f{ entity->v.maxs }, end, d_moveNormal, entityNumber );
            if ( !traceResult.has_value() ) {
                return std::unexpected( traceResult.error() );
            }

            if ( traceResult.value()._allSolid || traceResult.value()._startSolid ) {
                return false;
            }
        }

        if ( traceResult.value()._fraction == 1.0f ) {
            if ( ( flags.value() & d_flPartialground ) == 0 ) {
                return false;
            }

            writeOrigin( entity, oldOrigin + move );
            entity->v.flags = static_cast<float>( flags.value() & ~d_flOnground );

            if ( relink ) {
                const auto linkResult = linkEdict( entityNumber );
                if ( linkResult != ResultCodesEnum::QCVM_OK ) {
                    entity->v.flags = oldFlags;
                    return rollbackMove( entityNumber, oldOrigin, linkResult );
                }
            }

            return true;
        }

        if ( !finiteVector( traceResult.value()._endPos ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        writeOrigin( entity, traceResult.value()._endPos );

        const auto bottom = checkBottom( entityNumber );
        if ( !bottom.has_value() ) {
            return rollbackMove( entityNumber, oldOrigin, bottom.error() );
        }

        if ( !bottom.value() ) {
            if ( ( flags.value() & d_flPartialground ) != 0 ) {
                if ( relink ) {
                    const auto linkResult = linkEdict( entityNumber );
                    if ( linkResult != ResultCodesEnum::QCVM_OK ) {
                        return rollbackMove( entityNumber, oldOrigin, linkResult );
                    }
                }

                return true;
            }

            writeOrigin( entity, oldOrigin );
            return false;
        }

        if ( ( flags.value() & d_flPartialground ) != 0 ) {
            entity->v.flags = static_cast<float>( flags.value() & ~d_flPartialground );
        }
        entity->v.groundentity = traceResult.value()._entity;

        if ( relink ) {
            const auto linkResult = linkEdict( entityNumber );
            if ( linkResult != ResultCodesEnum::QCVM_OK ) {
                entity->v.flags = oldFlags;
                entity->v.groundentity = oldGroundentity;
                return rollbackMove( entityNumber, oldOrigin, linkResult );
            }
        }

        return true;
    }

    auto stepDirection( int32_t entityNumber, float yaw, float dist ) -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( entityNumber ) || !std::isfinite( yaw ) || !std::isfinite( dist ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto* entity = edict( entityNumber );
        entity->v.ideal_yaw = yaw;

        const auto yawResult = changeYaw( entityNumber );
        if ( yawResult != ResultCodesEnum::QCVM_OK ) {
            return std::unexpected( yawResult );
        }

        const auto radians = yaw * 2.0f * std::numbers::pi_v<float> / 360.0f;
        const auto move = algebra::vector3f{ std::cos( radians ) * dist, std::sin( radians ) * dist, 0.0f };
        const auto oldOrigin = algebra::vector3f{ entity->v.origin };
        const auto oldFlags = entity->v.flags;
        const auto oldGroundentity = entity->v.groundentity;

        const auto stepped = moveStep( entityNumber, move, false );
        if ( !stepped.has_value() ) {
            return std::unexpected( stepped.error() );
        }

        if ( stepped.value() ) {
            const auto delta = entity->v.angles[1] - entity->v.ideal_yaw;
            if ( delta > 45.0f && delta < 315.0f ) {
                writeOrigin( entity, oldOrigin );
            }

            const auto linkResult = linkEdict( entityNumber );
            if ( linkResult != ResultCodesEnum::QCVM_OK ) {
                entity->v.flags = oldFlags;
                entity->v.groundentity = oldGroundentity;
                return rollbackMove( entityNumber, oldOrigin, linkResult );
            }

            return true;
        }

        const auto linkResult = linkEdict( entityNumber );
        if ( linkResult != ResultCodesEnum::QCVM_OK ) {
            return std::unexpected( linkResult );
        }

        return false;
    }

    auto closeEnough( int32_t entityNumber, int32_t goalNumber, float dist ) -> std::expected<bool, ResultCodesEnum> {
        if ( !validActiveEntity( entityNumber ) || !validActiveEntity( goalNumber ) || !std::isfinite( dist ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto* entity = edict( entityNumber );
        const auto* goal = edict( goalNumber );
        if ( !validBounds( algebra::vector3f{ entity->v.absmin }, algebra::vector3f{ entity->v.absmax } ) ||
             !validBounds( algebra::vector3f{ goal->v.absmin }, algebra::vector3f{ goal->v.absmax } ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( goal->v.absmin[i] > entity->v.absmax[i] + dist ) {
                return false;
            }
            if ( goal->v.absmax[i] < entity->v.absmin[i] - dist ) {
                return false;
            }
        }

        return true;
    }

    auto newChaseDir( int32_t actorNumber, int32_t goalNumber, float dist ) -> std::expected<void, ResultCodesEnum> {
        if ( !validActiveEntity( actorNumber ) || !validActiveEntity( goalNumber ) || !std::isfinite( dist ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto* actor = edict( actorNumber );
        const auto* goal = edict( goalNumber );
        const auto actorOrigin = algebra::vector3f{ actor->v.origin };
        const auto goalOrigin = algebra::vector3f{ goal->v.origin };
        if ( !finiteVector( actorOrigin ) || !finiteVector( goalOrigin ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto quantizedDirection = int32Value( actor->v.ideal_yaw / 45.0f );
        if ( !quantizedDirection.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto oldDirection =
            algebra::repeat( static_cast<float>( quantizedDirection.value() ) * 45.0f, 0.0f, 360.0f );
        const auto turnaround = algebra::repeat( oldDirection - 180.0f, 0.0f, 360.0f );

        const auto deltax = goalOrigin[0] - actorOrigin[0];
        const auto deltay = goalOrigin[1] - actorOrigin[1];
        if ( !std::isfinite( deltax ) || !std::isfinite( deltay ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        auto directions = std::array<float, 3>{};
        if ( deltax > 10.0f ) {
            directions[1] = 0.0f;
        } else if ( deltax < -10.0f ) {
            directions[1] = 180.0f;
        } else {
            directions[1] = d_noDirection;
        }

        if ( deltay < -10.0f ) {
            directions[2] = 270.0f;
        } else if ( deltay > 10.0f ) {
            directions[2] = 90.0f;
        } else {
            directions[2] = d_noDirection;
        }

        if ( directions[1] != d_noDirection && directions[2] != d_noDirection ) {
            auto trialDirection = 0.0f;
            if ( directions[1] == 0.0f ) {
                if ( directions[2] == 90.0f ) {
                    trialDirection = 45.0f;
                } else {
                    trialDirection = 315.0f;
                }
            } else {
                if ( directions[2] == 90.0f ) {
                    trialDirection = 135.0f;
                } else {
                    trialDirection = 215.0f;
                }
            }

            if ( trialDirection != turnaround ) {
                const auto stepped = stepDirection( actorNumber, trialDirection, dist );
                if ( !stepped.has_value() ) {
                    return std::unexpected( stepped.error() );
                }
                if ( stepped.value() ) {
                    return {};
                }
            }
        }

        if ( ( ( _rng() & 3U ) & 1U ) != 0U || std::fabs( deltay ) > std::fabs( deltax ) ) {
            const auto temporary = directions[1];
            directions[1] = directions[2];
            directions[2] = temporary;
        }

        if ( directions[1] != d_noDirection && directions[1] != turnaround ) {
            const auto stepped = stepDirection( actorNumber, directions[1], dist );
            if ( !stepped.has_value() ) {
                return std::unexpected( stepped.error() );
            }
            if ( stepped.value() ) {
                return {};
            }
        }

        if ( directions[2] != d_noDirection && directions[2] != turnaround ) {
            const auto stepped = stepDirection( actorNumber, directions[2], dist );
            if ( !stepped.has_value() ) {
                return std::unexpected( stepped.error() );
            }
            if ( stepped.value() ) {
                return {};
            }
        }

        if ( oldDirection != d_noDirection ) {
            const auto stepped = stepDirection( actorNumber, oldDirection, dist );
            if ( !stepped.has_value() ) {
                return std::unexpected( stepped.error() );
            }
            if ( stepped.value() ) {
                return {};
            }
        }

        if ( ( _rng() & 1U ) != 0U ) {
            for ( auto trialDirection = 0.0f; trialDirection <= 315.0f; trialDirection += 45.0f ) {
                if ( trialDirection == turnaround ) {
                    continue;
                }

                const auto stepped = stepDirection( actorNumber, trialDirection, dist );
                if ( !stepped.has_value() ) {
                    return std::unexpected( stepped.error() );
                }
                if ( stepped.value() ) {
                    return {};
                }
            }
        } else {
            for ( auto trialDirection = 315.0f; trialDirection >= 0.0f; trialDirection -= 45.0f ) {
                if ( trialDirection == turnaround ) {
                    continue;
                }

                const auto stepped = stepDirection( actorNumber, trialDirection, dist );
                if ( !stepped.has_value() ) {
                    return std::unexpected( stepped.error() );
                }
                if ( stepped.value() ) {
                    return {};
                }
            }
        }

        if ( turnaround != d_noDirection ) {
            const auto stepped = stepDirection( actorNumber, turnaround, dist );
            if ( !stepped.has_value() ) {
                return std::unexpected( stepped.error() );
            }
            if ( stepped.value() ) {
                return {};
            }
        }

        actor->v.ideal_yaw = oldDirection;

        const auto bottom = checkBottom( actorNumber );
        if ( !bottom.has_value() ) {
            return std::unexpected( bottom.error() );
        }

        if ( !bottom.value() ) {
            const auto flags = int32Value( actor->v.flags );
            if ( !flags.has_value() ) {
                return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
            }

            actor->v.flags = static_cast<float>( flags.value() | d_flPartialground );
        }

        return {};
    }

    auto moveTrace( const algebra::vector3f& start, const algebra::vector3f& mins, const algebra::vector3f& maxs,
                    const algebra::vector3f& end, int32_t moveType, int32_t passingEntity )
        -> std::expected<TraceSct, ResultCodesEnum> {
        if ( !validActiveEntity( passingEntity ) || _bspModels.empty() ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        if ( moveType < d_moveNormal || moveType > d_moveMissile || !finiteVector( start ) || !finiteVector( mins ) ||
             !finiteVector( maxs ) || !finiteVector( end ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( mins[i] > maxs[i] ) {
                return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
            }
        }

        const auto* world = edict( d_worldEntity );
        if ( !finiteVector( algebra::vector3f{ world->v.origin } ) ) {
            return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
        }

        const auto worldTrace = traceBrushModel( _bspModels.front(), _worldHull._clipNodes, _worldHull._planes,
                                                 algebra::vector3f{ world->v.origin }, mins, maxs, start, end );
        if ( !worldTrace.has_value() ) {
            return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
        }

        auto result = worldTrace.value();

        auto secondaryMins = mins;
        auto secondaryMaxs = maxs;
        if ( moveType == d_moveMissile ) {
            secondaryMins = { -15.0f, -15.0f, -15.0f };
            secondaryMaxs = { 15.0f, 15.0f, 15.0f };
        }

        auto boxMins = algebra::vector3f{};
        auto boxMaxs = algebra::vector3f{};
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            if ( end[i] > start[i] ) {
                boxMins[i] = start[i] + secondaryMins[i] - 1.0f;
                boxMaxs[i] = end[i] + secondaryMaxs[i] + 1.0f;
            } else {
                boxMins[i] = end[i] + secondaryMins[i] - 1.0f;
                boxMaxs[i] = start[i] + secondaryMaxs[i] + 1.0f;
            }
        }

        const auto* passing = edict( passingEntity );

        for ( size_t i{ 1 }; i < _entitiesData->activeEntityCount(); ++i ) {
            if ( result._allSolid ) {
                break;
            }

            const auto entityNumber = static_cast<int32_t>( i );
            const auto* touch = edict( entityNumber );

            if ( touch->free || entityNumber == passingEntity || touch->v.solid == d_solidNot ||
                 touch->v.solid == d_solidTrigger ) {
                continue;
            }

            if ( moveType == d_moveNoMonsters && touch->v.solid != d_solidBsp ) {
                continue;
            }

            if ( passing->v.size[0] != 0.0f && touch->v.size[0] == 0.0f ) {
                continue;
            }

            if ( touch->v.owner == passingEntity || passing->v.owner == entityNumber ) {
                continue;
            }

            if ( !finiteVector( algebra::vector3f{ touch->v.origin } ) ||
                 !finiteVector( algebra::vector3f{ touch->v.mins } ) ||
                 !finiteVector( algebra::vector3f{ touch->v.maxs } ) ||
                 !finiteVector( algebra::vector3f{ touch->v.absmin } ) ||
                 !finiteVector( algebra::vector3f{ touch->v.absmax } ) ) {
                return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
            }

            auto outside = false;
            for ( size_t axis{}; axis < algebra::vector3f::size; ++axis ) {
                if ( boxMins[axis] > touch->v.absmax[axis] || boxMaxs[axis] < touch->v.absmin[axis] ) {
                    outside = true;
                    break;
                }
            }

            if ( outside ) {
                continue;
            }

            const auto touchFlags = int32Value( touch->v.flags );
            if ( !touchFlags.has_value() ) {
                return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
            }

            auto candidateMins = mins;
            auto candidateMaxs = maxs;
            if ( ( touchFlags.value() & d_flMonster ) != 0 ) {
                candidateMins = secondaryMins;
                candidateMaxs = secondaryMaxs;
            }

            auto candidate = TraceSct{};
            if ( touch->v.solid == d_solidBsp ) {
                const auto modelIndexValue = touch->v.modelindex;
                const auto modelIndex = int32Value( modelIndexValue );
                const auto modelName = std::string_view{ _vm.stringFromOffset( touch->v.model ) };
                const auto inlineIndex = inlineModelIndex( modelName );

                if ( touch->v.movetype != d_movetypePush || !modelIndex.has_value() ||
                     std::trunc( modelIndexValue ) != modelIndexValue || modelIndex.value() <= d_worldEntity ||
                     modelIndex.value() >= d_maxMapModels ||
                     static_cast<size_t>( modelIndex.value() ) >= _bspModels.size() || !inlineIndex.has_value() ||
                     inlineIndex.value() != modelIndex.value() ) {
                    return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
                }

                const auto brushTrace = traceBrushModel(
                    _bspModels[static_cast<size_t>( modelIndex.value() )], _worldHull._clipNodes, _worldHull._planes,
                    algebra::vector3f{ touch->v.origin }, candidateMins, candidateMaxs, start, end );
                if ( !brushTrace.has_value() ) {
                    return std::unexpected( ResultCodesEnum::QCVM_INVALID_PROGS );
                }

                candidate = brushTrace.value();
            } else {
                for ( size_t axis{}; axis < algebra::vector3f::size; ++axis ) {
                    if ( touch->v.mins[axis] > touch->v.maxs[axis] ) {
                        return std::unexpected( ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE );
                    }
                }

                candidate =
                    traceEntityBox( algebra::vector3f{ touch->v.origin }, algebra::vector3f{ touch->v.mins },
                                    algebra::vector3f{ touch->v.maxs }, candidateMins, candidateMaxs, start, end );
            }

            candidate._entity = entityNumber;

            if ( candidate._allSolid || candidate._startSolid || candidate._fraction < result._fraction ) {
                const auto previousStartSolid = result._startSolid;
                result = candidate;
                if ( previousStartSolid ) {
                    result._startSolid = true;
                }
            }
        }

        return result;
    }

    auto clearEntityVars( edict_t* entity ) -> void {
        //
        std::memset( &entity->v, 0, _progData->numEntityFields() * sizeof( uint32_t ) );
    }

    [[nodiscard]]
    auto parseFloatValue( std::string_view text ) const -> std::optional<float> {
        while ( !text.empty() && std::isspace( static_cast<unsigned char>( text.front() ) ) != 0 ) {
            text.remove_prefix( 1 );
        }
        while ( !text.empty() && std::isspace( static_cast<unsigned char>( text.back() ) ) != 0 ) {
            text.remove_suffix( 1 );
        }

        if ( text.empty() ) {
            return std::nullopt;
        }

        auto value = 0.0f;
        const auto* begin = text.data();
        const auto* end = begin + text.size();
        const auto result = std::from_chars( begin, end, value, std::chars_format::general );
        if ( result.ec != std::errc{} || result.ptr != end || !std::isfinite( value ) ) {
            return std::nullopt;
        }

        return value;
    }

    [[nodiscard]]
    auto parseVectorValue( std::string_view text ) const -> std::optional<algebra::vector3f> {
        auto value = algebra::vector3f{};
        auto cursor = size_t{};

        const auto skipWhitespace = [&text, &cursor]() -> void {
            while ( cursor < text.size() && std::isspace( static_cast<unsigned char>( text[cursor] ) ) != 0 ) {
                ++cursor;
            }
        };

        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            skipWhitespace();
            if ( cursor >= text.size() ) {
                return std::nullopt;
            }

            const auto* begin = text.data() + cursor;
            const auto* end = text.data() + text.size();
            const auto result = std::from_chars( begin, end, value[i], std::chars_format::general );
            if ( result.ec != std::errc{} || result.ptr == begin || !std::isfinite( value[i] ) ) {
                return std::nullopt;
            }

            cursor = static_cast<size_t>( result.ptr - text.data() );
        }

        skipWhitespace();
        if ( cursor != text.size() ) {
            return std::nullopt;
        }

        return value;
    }

    [[nodiscard]]
    auto inlineModelIndex( std::string_view name ) const -> std::optional<int32_t> {
        if ( name.size() < 2 || name.front() != '*' ) {
            return std::nullopt;
        }

        const auto suffix = name.substr( 1 );
        for ( const auto digit : suffix ) {
            if ( std::isdigit( static_cast<unsigned char>( digit ) ) == 0 ) {
                return std::nullopt;
            }
        }

        auto index = int32_t{};
        const auto result = std::from_chars( suffix.data(), suffix.data() + suffix.size(), index );
        if ( result.ec != std::errc{} || result.ptr != suffix.data() + suffix.size() || index <= 0 ||
             index >= d_maxMapModels || static_cast<size_t>( index ) >= _bspModels.size() ) {
            return std::nullopt;
        }

        return index;
    }

    auto registerInlineModels( const std::vector<EntityRawData>& entities ) -> ResultCodesEnum {
        for ( const auto& entity : entities ) {
            for ( const auto& pair : entity.pairs() ) {
                if ( pair.first != "model" || pair.second.empty() || pair.second.front() != '*' ) {
                    continue;
                }

                const auto index = inlineModelIndex( pair.second );
                if ( !index.has_value() ) {
                    log::error( "invalid inline map model {}", pair.second );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                const auto name = std::string_view{ pair.second };
                const auto found = std::find_if( _inlineModels.begin(), _inlineModels.end(),
                                                 [name]( const std::pair<std::string, int32_t>& candidate ) -> bool {
                                                     return candidate.first == name;
                                                 } );

                if ( found == _inlineModels.end() ) {
                    _inlineModels.emplace_back( pair.second, index.value() );
                }
            }
        }

        return ResultCodesEnum::QCVM_OK;
    }

    [[nodiscard]]
    auto findFieldDefinition( std::string_view name ) const -> const QCVMVarSct* {
        const auto fields = _progData->fieldVars();
        for ( const auto& field : fields ) {
            const auto fieldName = _progData->string( field._name );
            if ( fieldName.has_value() && fieldName.value() == name ) {
                return &field;
            }
        }

        return nullptr;
    }

    auto loadEntityFields( int32_t entityNumber, const EntityRawData& rawEntity ) -> ResultCodesEnum {
        const auto numEntityFields = static_cast<size_t>( _progData->numEntityFields() );

        for ( const auto& [name, value] : rawEntity.pairs() ) {
            auto fieldName = std::string_view{ name };
            if ( name == "angle" ) {
                fieldName = "angles";
            }

            const auto* definition = findFieldDefinition( fieldName );
            if ( definition == nullptr ) {
                log::warning( "unknown entity field {} will be ignored", name );
                continue;
            }

            const auto fieldType = static_cast<VariableTypesEnum>( definition->_type & d_fieldTypeMask );
            const auto fieldOffset = static_cast<size_t>( definition->_ofs );
            auto* fieldBytes =
                _entitiesData->bytesAt( static_cast<size_t>( entityNumber ) ) + _entitiesData->entityFieldOffset();

            if ( name == "angle" ) {
                if ( fieldType != VariableTypesEnum::QCVM_TYPE_VECTOR ) {
                    log::warning( "entity field angle has an unsupported type and will be ignored" );
                    continue;
                }

                if ( fieldOffset >= numEntityFields || numEntityFields - fieldOffset < 2 ) {
                    log::error( "entity field angle is outside entity storage" );
                    return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
                }

                const auto parsed = parseFloatValue( value );
                if ( !parsed.has_value() ) {
                    log::error( "entity field angle has a malformed value: {}", value );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                const auto angle = parsed.value();
                std::memcpy( fieldBytes + ( fieldOffset + 1 ) * sizeof( uint32_t ), &angle, sizeof( angle ) );
                continue;
            }

            if ( fieldType != VariableTypesEnum::QCVM_TYPE_STRING && fieldType != VariableTypesEnum::QCVM_TYPE_FLOAT &&
                 fieldType != VariableTypesEnum::QCVM_TYPE_VECTOR ) {
                log::warning( "entity field {} has an unsupported type and will be ignored", name );
                continue;
            }

            auto wordCount = size_t{ 1 };
            if ( fieldType == VariableTypesEnum::QCVM_TYPE_VECTOR ) {
                wordCount = algebra::vector3f::size;
            }

            if ( fieldOffset > numEntityFields || wordCount > numEntityFields - fieldOffset ) {
                log::error( "entity field {} is outside entity storage", name );
                return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
            }

            fieldBytes += fieldOffset * sizeof( uint32_t );

            if ( fieldType == VariableTypesEnum::QCVM_TYPE_STRING ) {
                const auto stored = _progData->storeString( value );
                if ( !stored.has_value() ) {
                    log::error( "entity field {} cannot be stored in the string table", name );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                const auto stringOffset = stored.value();
                std::memcpy( fieldBytes, &stringOffset, sizeof( stringOffset ) );
                continue;
            }

            if ( fieldType == VariableTypesEnum::QCVM_TYPE_FLOAT ) {
                const auto parsed = parseFloatValue( value );
                if ( !parsed.has_value() ) {
                    log::error( "entity field {} has a malformed value: {}", name, value );
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                const auto floatValue = parsed.value();
                std::memcpy( fieldBytes, &floatValue, sizeof( floatValue ) );
                continue;
            }

            const auto parsed = parseVectorValue( value );
            if ( !parsed.has_value() ) {
                log::error( "entity field {} has a malformed value: {}", name, value );
                return ResultCodesEnum::QCVM_INVALID_PROGS;
            }

            for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
                const auto component = parsed.value()[i];
                std::memcpy( fieldBytes + i * sizeof( uint32_t ), &component, sizeof( component ) );
            }
        }

        return ResultCodesEnum::QCVM_OK;
    }

    [[nodiscard]]
    auto spawnflagsExclude( const edict_t* entity ) const -> bool {
        const auto spawnflags = static_cast<int32_t>( entity->v.spawnflags );

        if ( cvarValue( "deathmatch" ) != 0.0f ) {
            return ( spawnflags & d_spawnflagNotDeathmatch ) != 0;
        }

        if ( cvarValue( "coop" ) != 0.0f && ( spawnflags & d_spawnflagNotCoop ) != 0 ) {
            return true;
        }

        const auto skill = cvarValue( "skill" );
        if ( skill == 0.0f ) {
            return ( spawnflags & d_spawnflagNotEasy ) != 0;
        }
        if ( skill == 1.0f ) {
            return ( spawnflags & d_spawnflagNotNormal ) != 0;
        }
        if ( skill >= 2.0f ) {
            return ( spawnflags & d_spawnflagNotHard ) != 0;
        }

        return false;
    }

    auto linkEdict( int32_t entityNumber ) -> ResultCodesEnum {
        if ( !validEntityNumber( entityNumber ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        auto* entity = edict( entityNumber );
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            entity->v.absmin[i] = entity->v.origin[i] + entity->v.mins[i];
            entity->v.absmax[i] = entity->v.origin[i] + entity->v.maxs[i];
            ;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto stateFromEdict( const edict_t* entity ) const -> PlayerStateSct {
        auto state = PlayerStateSct{
            ._origin = algebra::vector3f{ entity->v.origin },
            ._velocity = algebra::vector3f{ entity->v.velocity },
            ._viewAngles = algebra::vector3f{ entity->v.v_angle },
        };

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

    auto logExecutionFailure( ResultCodesEnum result, func_t requestedFunction ) -> void {
        const char* requestedFunctionName = "unavailable";
        if ( requestedFunction > 0 && static_cast<size_t>( requestedFunction ) < _progData->functions().size() ) {
            const auto& function = _progData->functions()[static_cast<size_t>( requestedFunction )];
            requestedFunctionName = _vm.stringFromOffset( function._ofsName );
        }

        const char* activeFunctionName = "unavailable";
        if ( _vm._currentFunction != nullptr ) {
            activeFunctionName = _vm.stringFromOffset( _vm._currentFunction->_ofsName );
        }

        auto statementIndex = std::string{ "unavailable" };
        if ( _vm._currentStatement != nullptr ) {
            statementIndex = std::to_string( _vm._currentStatementIndex );
        }

        const auto self = _progData->globalsTyped()->self;
        log::error( "QC execution failed: result {}, requested function {}, active function {}, statement {}, self {}",
                    resultString( result ), requestedFunctionName, activeFunctionName, statementIndex, self );
    }

    auto runGlobal( func_t function ) -> ResultCodesEnum {
        if ( function <= 0 ) {
            const auto result = ResultCodesEnum::QCVM_INVALID_FUNCTION;
            logExecutionFailure( result, function );
            return result;
        }

        const auto result = _vm.run( static_cast<uint32_t>( function ) );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            logExecutionFailure( result, function );
        }

        return result;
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
            const auto result = ResultCodesEnum::QCVM_INVALID_FUNCTION;
            _progData->globalsTyped()->self = entityNumber;
            logExecutionFailure( result, entity->v.think );
            return std::unexpected( result );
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
            logExecutionFailure( result, entity->v.think );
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
            log::error( "empty precache name" );
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        const auto found = std::find_if( table.begin(), table.end(),
                                         [name]( const std::string& candidate ) -> bool { return candidate == name; } );
        if ( found != table.end() ) {
            return ResultCodesEnum::QCVM_OK;
        }

        if ( table.size() >= d_precacheCapacity ) {
            log::error( "precache table capacity exhausted for {}", name );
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
    WorldVisibilitySct _worldVisibility{};
    std::span<const BspModel> _bspModels{};

    //
    float _time{ 1.0f };
    float _frameTime{};

    int32_t _lastCheck{};
    float _lastCheckTime{};
    std::vector<uint8_t> _checkPvs{};
    std::vector<uint8_t> _nextCheckPvs{};

    sproto::UserCmdSct _currentCmd{};

    std::array<float, d_spawnParmCount> _spawnParms{};

    std::vector<std::string> _modelPrecaches{};
    std::vector<std::string> _soundPrecaches{};
    std::vector<std::pair<std::string, int32_t>> _inlineModels{};
    std::vector<sproto::StaticEntitySct> _staticEntities{};

    std::array<std::string, d_lightStyleCount> _lightStyles{};

    std::mt19937 _rng{ std::random_device{}() };

    bool _playerSpawned{};
    bool _initialized{};
    bool _initializingMapEntities{};

    int32_t _playerString{};

private:
    std::vector<sproto::EntityStateSct> _entityBaselines{};
};

auto gameLibStateCallback( QCVM* vm, float frame, int32_t think, void* user ) -> ResultCodesEnum {
    auto* game = static_cast<GameLib*>( user );

    if ( game == nullptr || vm == nullptr ) {
        return ResultCodesEnum::QCVM_NULL_POINTER;
    }

    return game->setState( vm->_progData->globalsTyped()->self, frame, think );
}

}  // namespace tire
