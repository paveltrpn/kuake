// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
module;

#include <cstdint>
#include <cstddef>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <span>
#include <string>
#include <tuple>
#include <vector>

export module gamelib : cmds;

import algebra;
import log;
import progdat;

import : edictsvector;
import : qcvm;
import : qcvmdef;
import : progs;
import : gamelib;

namespace tire {

using namespace algebra;

auto unsupportedFunction( const char* name ) -> ResultCodesEnum {
    log::error( "qc: unsupported builtin reached: {}", name );
    return ResultCodesEnum::QCVM_UNSUPPORTED_FUNCTION;
}

auto G_VECTOR( QCVM* vm, int32_t parm ) -> std::tuple<float&, float&, float&> {
    auto globals = vm->_progData->globals();
    return { globals[parm + 0]._f, globals[parm + 1]._f, globals[parm + 2]._f };
}

auto G_FLOAT( QCVM* vm, int32_t parm ) -> float& {
    return vm->_progData->globals()[parm]._f;
}

auto G_INT( QCVM* vm, int32_t parm ) -> int32_t& {
    return vm->_progData->globals()[parm]._i;
}

auto G_EDICT( QCVM* vm, int32_t parm ) -> edict_t* {
    //
    return vm->_entitiesData->entityAt( static_cast<size_t>( vm->_progData->globals()[parm]._i ) );
}

auto G_EDICTNUM( QCVM* vm, int32_t parm ) -> int32_t {
    const auto* edict = reinterpret_cast<uint8_t*>( G_EDICT( vm, parm ) );
    const auto* entities = reinterpret_cast<const uint8_t*>( vm->_entitiesData->entityStorage() );

    return static_cast<int32_t>( ( edict - entities ) / static_cast<ptrdiff_t>( vm->_entitiesData->edictSize() ) );
}

auto G_STRING( QCVM* vm, int32_t parm ) -> const char* {
    return vm->stringFromOffset( vm->_progData->globals()[parm]._i );
}

auto argumentText( QCVM* vm, int32_t first ) -> std::string {
    auto text = std::string{};
    for ( int32_t i{ first }; i < vm->_currentArgc; ++i ) {
        text += G_STRING( vm, d_ofsParm0 + i * 3 );
    }
    return text;
}

auto G_FUNCTION( QCVM* vm, int32_t parm ) -> int32_t {
    return vm->_progData->globals()[parm]._i;
}

auto G_VECTORSET( QCVM* vm, int32_t parm, float x, float y, float z ) -> void {
    G_FLOAT( vm, parm + 0 ) = x;
    G_FLOAT( vm, parm + 1 ) = y;
    G_FLOAT( vm, parm + 2 ) = z;
}

/*
==============
PF_noop

Noop builtin.
==============
*/
auto PF_noop( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    //
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_makevectors

Writes new values for v_forward, v_up, and v_right based on angles
makevectors(vector)
==============
*/
auto PF_makevectors( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{}, y{}, z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    auto [forward, right, up] = angleVectors( vector3f{ x, y, z } );

    auto globals = vm->_progData->globalsTyped();

    for ( size_t i{}; i < vector3f::size; ++i ) {
        globals->v_forward[i] = forward[i];
        globals->v_right[i] = right[i];
        globals->v_up[i] = up[i];
    }

    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_setorigin

This is the only valid way to move an object without using the physics
of the world (setting velocity and waiting).  Directly changing origin
will not set internal links correctly, so clipping would be messed up.

This should be called when an object is spawned, and then only if it is
teleported.

setorigin (entity, origin)
=================
*/
auto PF_setorigin( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};
    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm1 );
    return gm->setOrigin( G_EDICTNUM( vm, d_ofsParm0 ), vector3f{ x, y, z } );
}

/*
=================
PF_setmodel

setmodel(entity, model)
=================
*/
auto PF_setmodel( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->setModel( G_EDICTNUM( vm, d_ofsParm0 ), G_INT( vm, d_ofsParm1 ) );
}

/*
=================
PF_setsize

the size box is rotated by the current angle

setsize (entity, minvector, maxvector)
=================
*/
auto PF_setsize( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float minX{};
    float minY{};
    float minZ{};
    float maxX{};
    float maxY{};
    float maxZ{};
    std::tie( minX, minY, minZ ) = G_VECTOR( vm, d_ofsParm1 );
    std::tie( maxX, maxY, maxZ ) = G_VECTOR( vm, d_ofsParm2 );
    return gm->setSize( G_EDICTNUM( vm, d_ofsParm0 ), vector3f{ minX, minY, minZ }, vector3f{ maxX, maxY, maxZ } );
}

/*
=================
PF_break

break()
=================
*/
auto PF_break( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_Random

Returns a number from 0 < num < 1

random()
=================
*/
auto PF_random( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return vm->returnFloat( gm->randomValue() );
}

/*
=================
PF_sound

Each entity can have eight independant sound sources, like voice,
weapon, feet, etc.

Channel 0 is an auto-allocate channel, the others override anything
already running on that entity/channel pair.

An attenuation of 0 will play full volume everywhere in the level.
Larger attenuations will drop off.

=================
*/
auto PF_sound( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_normalize

vector normalize(vector)
=================
*/
auto PF_normalize( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    auto newTemp = static_cast<double>( x ) * x + static_cast<double>( y ) * y + static_cast<double>( z ) * z;
    newTemp = std::sqrt( newTemp );

    if ( newTemp == 0 ) {
        G_VECTORSET( vm, d_ofsReturn, 0, 0, 0 );
    } else {
        newTemp = 1 / newTemp;
        G_VECTORSET( vm, d_ofsReturn, static_cast<float>( x * newTemp ), static_cast<float>( y * newTemp ),
                     static_cast<float>( z * newTemp ) );
    }

    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_error

This is a TERMINAL error, which will kill off the entire server.
Dumps self.

error(value)
=================
*/
auto PF_error( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto message = argumentText( vm, 0 );
    const char* functionName = "unknown";
    if ( vm->_currentFunction != nullptr ) {
        functionName = vm->stringFromOffset( vm->_currentFunction->_ofsName );
    }
    log::error( "qc: server error in {}: {}", functionName, message );
    return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
}

/*
=================
PF_objerror

Dumps out self, then an error message.  The program is aborted and self is
removed, but the level can continue.

objerror(value)
=================
*/
auto PF_objerror( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto message = argumentText( vm, 0 );
    const char* functionName = "unknown";
    if ( vm->_currentFunction != nullptr ) {
        functionName = vm->stringFromOffset( vm->_currentFunction->_ofsName );
    }
    log::error( "qc: object error in {}: {}", functionName, message );
    return ResultCodesEnum::QCVM_UNKNOWN_ERROR;
}

/*
=================
PF_vlen

scalar vlen(vector)
=================
*/
auto PF_vlen( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    auto newTemp = static_cast<double>( x ) * x + static_cast<double>( y ) * y + static_cast<double>( z ) * z;
    newTemp = std::sqrt( newTemp );

    G_FLOAT( vm, d_ofsReturn ) = static_cast<float>( newTemp );

    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_vectoyaw

float vectoyaw(vector)
=================
*/
auto PF_vectoyaw( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    float yaw{};

    if ( y == 0 && x == 0 ) {
        yaw = 0;
    } else {
        yaw = static_cast<int32_t>( std::atan2( static_cast<double>( y ), static_cast<double>( x ) ) * 180 /
                                    std::numbers::pi );
        if ( yaw < 0 ) {
            yaw += 360;
        }
    }

    G_FLOAT( vm, d_ofsReturn ) = yaw;

    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_Spawn

entity() spawn
==============
*/
auto PF_Spawn( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto entity = gm->spawnEdict();
    if ( !entity.has_value() ) {
        return entity.error();
    }
    return vm->returnEntity( static_cast<uint32_t>( entity.value() ) );
}

/*
==============
PF_Remove

void(entity e) remove
==============
*/
auto PF_Remove( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->removeEdict( G_EDICTNUM( vm, d_ofsParm0 ) );
}

/*
=================
PF_traceline

Used for use tracing and shot targeting
Traces are blocked by bbox and exact bsp entityes, and also slide box entities
if the tryents flag is set.

traceline (vector1, vector2, tryents)
=================
*/
auto PF_traceline( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float startX{};
    float startY{};
    float startZ{};
    float endX{};
    float endY{};
    float endZ{};
    std::tie( startX, startY, startZ ) = G_VECTOR( vm, d_ofsParm0 );
    std::tie( endX, endY, endZ ) = G_VECTOR( vm, d_ofsParm1 );

    const auto start = vector3f{ startX, startY, startZ };
    const auto end = vector3f{ endX, endY, endZ };
    const auto moveTypeValue = G_FLOAT( vm, d_ofsParm2 );

    for ( size_t i{}; i < vector3f::size; ++i ) {
        if ( !std::isfinite( start[i] ) || !std::isfinite( end[i] ) ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }
    }

    const auto wideMoveType = static_cast<double>( moveTypeValue );
    if ( !std::isfinite( moveTypeValue ) ||
         wideMoveType < static_cast<double>( std::numeric_limits<int32_t>::lowest() ) ||
         wideMoveType > static_cast<double>( std::numeric_limits<int32_t>::max() ) ) {
        return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
    }

    const auto moveType = static_cast<int32_t>( moveTypeValue );
    const auto passingEntity = vm->_progData->globalsTyped()->self;
    const auto traceResult = gm->traceLine( start, end, moveType, passingEntity );
    if ( !traceResult.has_value() ) {
        return traceResult.error();
    }

    const auto& trace = traceResult.value();
    auto* globals = vm->_progData->globalsTyped();

    globals->trace_allsolid = static_cast<float>( trace._allSolid );
    globals->trace_startsolid = static_cast<float>( trace._startSolid );
    globals->trace_fraction = trace._fraction;
    globals->trace_plane_dist = trace._plane._dist;
    globals->trace_ent = trace._entity;
    globals->trace_inopen = static_cast<float>( trace._inOpen );
    globals->trace_inwater = static_cast<float>( trace._inWater );

    for ( size_t i{}; i < vector3f::size; ++i ) {
        globals->trace_endpos[i] = trace._endPos[i];
        globals->trace_plane_normal[i] = trace._plane._normal[i];
    }

    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_checkclient

Returns a client (or object that has a client enemy) that would be a
valid target.

If there are more than one valid options, they are cycled each frame

If (self.origin + self.viewofs) is not in the PVS of the current target,
it is not returned at all.

name checkclient ()
=================
*/
auto PF_checkclient( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto entity = gm->checkClient( vm->_progData->globalsTyped()->self );
    if ( !entity.has_value() ) {
        return entity.error();
    }

    return vm->returnEntity( static_cast<uint32_t>( entity.value() ) );
}

/*
==============
PF_Find

entity(entity start, .string fld, string match) find
==============
*/
auto PF_Find( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto entity =
        gm->findEntity( G_EDICTNUM( vm, d_ofsParm0 ), G_INT( vm, d_ofsParm1 ), G_STRING( vm, d_ofsParm2 ) );
    if ( !entity.has_value() ) {
        return entity.error();
    }
    return vm->returnEntity( static_cast<uint32_t>( entity.value() ) );
}

/*
==============
PF_precache_sound

void(string s) precache_sound
==============
*/
auto PF_precache_sound( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto result = gm->precacheSound( G_STRING( vm, d_ofsParm0 ) );
    if ( result != ResultCodesEnum::QCVM_OK ) {
        return result;
    }
    G_INT( vm, d_ofsReturn ) = G_INT( vm, d_ofsParm0 );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_precache_model

void(string s) precache_model
==============
*/
auto PF_precache_model( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto result = gm->precacheModel( G_STRING( vm, d_ofsParm0 ) );
    if ( result != ResultCodesEnum::QCVM_OK ) {
        return result;
    }
    G_INT( vm, d_ofsReturn ) = G_INT( vm, d_ofsParm0 );
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_stuffcmd

Sends text over to the client's execution buffer

stuffcmd (clientent, value)
=================
*/
auto PF_stuffcmd( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_findradius

Returns a chain of entities that have origins within a spherical area

findradius (origin, radius)
=================
*/
auto PF_findradius( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};
    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );
    const auto queryOrigin = vector3f{ x, y, z };
    const auto radius = G_FLOAT( vm, d_ofsParm1 );
    auto chainHead = int32_t{};

    for ( size_t i{ 1 }; i < vm->_entitiesData->activeEntityCount(); ++i ) {
        auto* entity = vm->_entitiesData->entityAt( i );
        if ( entity->free ) {
            continue;
        }

        auto delta = vector3f{};
        for ( size_t axis{}; axis < vector3f::size; ++axis ) {
            delta[axis] = queryOrigin[axis] -
                          ( entity->v.origin[axis] + ( entity->v.mins[axis] + entity->v.maxs[axis] ) * 0.5f );
        }

        if ( delta.length() > radius ) {
            continue;
        }

        entity->v.chain = chainHead;
        chainHead = static_cast<int32_t>( i );
    }

    return vm->returnEntity( static_cast<uint32_t>( chainHead ) );
}

/*
=================
PF_bprint

broadcast print to everyone on server

bprint(value)
=================
*/
auto PF_bprint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    log::info( "{}", argumentText( vm, 0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_sprint

single print to a specific client

sprint(clientent, value)
=================
*/
auto PF_sprint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    if ( G_EDICTNUM( vm, d_ofsParm0 ) != 1 ) {
        log::warning( "qc: sprint target is not the reserved client" );
        return ResultCodesEnum::QCVM_OK;
    }
    log::info( "{}", argumentText( vm, 1 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
=========
PF_dprint
=========
*/
auto PF_dprint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    log::info( "{}", argumentText( vm, 0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_ftos

void(string s) ftos
==============
*/
auto PF_ftos( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto value = G_FLOAT( vm, d_ofsParm0 );

    if ( value == static_cast<int32_t>( value ) ) {
        const auto string = std::format( "{}", static_cast<int32_t>( value ) );
        return vm->returnString( string.c_str() );
    }

    const auto string = std::format( "{:5.1f}", value );
    return vm->returnString( string.c_str() );
}

/*
==============
PF_vtos

void(string s) vtos
==============
*/
auto PF_vtos( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    const auto string = std::format( "'{:5.1f} {:5.1f} {:5.1f}'", x, y, z );
    return vm->returnString( string.c_str() );
}

/*
==============
PF_coredump

void() coredump
==============
*/
auto PF_coredump( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_traceon

void() traceon
==============
*/
auto PF_traceon( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_traceoff

void() traceoff
==============
*/
auto PF_traceoff( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_eprint

void(entity e) eprint
==============
*/
auto PF_eprint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
===============
PF_walkmove

float(float yaw, float dist) walkmove
===============
*/
auto PF_walkmove( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    auto* globals = vm->_progData->globalsTyped();
    const auto oldSelf = globals->self;
    auto* oldStackFunction = vm->_xstack._function;
    auto* oldCurrentFunction = vm->_currentFunction;

    const auto moved = gm->walkMove( oldSelf, G_FLOAT( vm, d_ofsParm0 ), G_FLOAT( vm, d_ofsParm1 ) );

    vm->_xstack._function = oldStackFunction;
    vm->_currentFunction = oldCurrentFunction;
    globals->self = oldSelf;

    if ( !moved.has_value() ) {
        return moved.error();
    }

    return vm->returnFloat( static_cast<float>( moved.value() ) );
}

/*
===============
PF_droptofloor

void() droptofloor
===============
*/
auto PF_droptofloor( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto dropped = gm->dropToFloor( vm->_progData->globalsTyped()->self );
    if ( !dropped.has_value() ) {
        return dropped.error();
    }

    return vm->returnFloat( static_cast<float>( dropped.value() ) );
}

/*
===============
PF_lightstyle

void(float style, string value) lightstyle
===============
*/
auto PF_lightstyle( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto style = static_cast<int32_t>( G_FLOAT( vm, d_ofsParm0 ) );
    return gm->setLightStyle( style, G_STRING( vm, d_ofsParm1 ) );
}

/*
==============
PF_rint

float(float value) rint
==============
*/
auto PF_rint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto value = G_FLOAT( vm, d_ofsParm0 );

    if ( value > 0 ) {
        G_FLOAT( vm, d_ofsReturn ) = static_cast<int32_t>( value + 0.5 );
    } else {
        G_FLOAT( vm, d_ofsReturn ) = static_cast<int32_t>( value - 0.5 );
    }

    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_floor

float(float value) floor
==============
*/
auto PF_floor( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::floor( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_ceil

float(float value) ceil
==============
*/
auto PF_ceil( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::ceil( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
=============
PF_checkbottom
=============
*/
auto PF_checkbottom( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto supported = gm->checkBottom( G_INT( vm, d_ofsParm0 ) );
    if ( !supported.has_value() ) {
        return supported.error();
    }

    return vm->returnFloat( static_cast<float>( supported.value() ) );
}

/*
=============
PF_pointcontents
=============
*/
auto PF_pointcontents( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};
    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    const auto contents = gm->pointContents( vector3f{ x, y, z } );
    if ( !contents.has_value() ) {
        return contents.error();
    }

    return vm->returnFloat( static_cast<float>( contents.value() ) );
}

/*
==============
PF_fabs

float(float value) fabs
==============
*/
auto PF_fabs( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::fabs( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
=============
PF_aim

Pick a vector for the player to shoot along
vector aim(entity, missilespeed)
=============
*/
auto PF_aim( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return unsupportedFunction( "aim" );
}

/*
=================
PF_cvar

float cvar (string)
=================
*/
auto PF_cvar( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return vm->returnFloat( gm->cvarValue( G_STRING( vm, d_ofsParm0 ) ) );
}

/*
=================
PF_localcmd

Sends text over to the client's execution buffer

localcmd (string)
=================
*/
auto PF_localcmd( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return unsupportedFunction( "localcmd" );
}

/*
=============
PF_nextent

entity nextent(entity)
=============
*/
auto PF_nextent( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto entity = gm->nextEntity( G_EDICTNUM( vm, d_ofsParm0 ) );
    return vm->returnEntity( static_cast<uint32_t>( entity ) );
}

/*
=================
PF_particle

particle(origin, color, count)
=================
*/
auto PF_particle( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_changeyaw

This was a major timewaster in progs, so it was converted to C
==============
*/
auto PF_changeyaw( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->changeYaw( vm->_progData->globalsTyped()->self );
}

/*
=================
PF_vectoangles

vector vectoangles(vector)
=================
*/
auto PF_vectoangles( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    float x{};
    float y{};
    float z{};

    std::tie( x, y, z ) = G_VECTOR( vm, d_ofsParm0 );

    float yaw{};
    float pitch{};

    if ( y == 0 && x == 0 ) {
        yaw = 0;
        if ( z > 0 ) {
            pitch = 90;
        } else {
            pitch = 270;
        }
    } else {
        yaw = static_cast<int32_t>( std::atan2( static_cast<double>( y ), static_cast<double>( x ) ) * 180 /
                                    std::numbers::pi );
        if ( yaw < 0 ) {
            yaw += 360;
        }

        const auto forward = std::sqrt( x * x + y * y );
        pitch = static_cast<int32_t>( std::atan2( static_cast<double>( z ), static_cast<double>( forward ) ) * 180 /
                                      std::numbers::pi );
        if ( pitch < 0 ) {
            pitch += 360;
        }
    }

    G_VECTORSET( vm, d_ofsReturn, pitch, yaw, 0 );

    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteByte

void(float to, float value) WriteByte
==============
*/
auto PF_WriteByte( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteChar

void(float to, float value) WriteChar
==============
*/
auto PF_WriteChar( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteShort

void(float to, float value) WriteShort
==============
*/
auto PF_WriteShort( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteLong

void(float to, float value) WriteLong
==============
*/
auto PF_WriteLong( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteCoord

void(float to, float value) WriteCoord
==============
*/
auto PF_WriteCoord( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteAngle

void(float to, float value) WriteAngle
==============
*/
auto PF_WriteAngle( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteString

void(float to, string value) WriteString
==============
*/
auto PF_WriteString( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_WriteEntity

void(float to, entity value) WriteEntity
==============
*/
auto PF_WriteEntity( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_Sin

float(float angle) sin
==============
*/
auto PF_Sin( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::sin( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_Cos

float(float angle) cos
==============
*/
auto PF_Cos( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::cos( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_Sqrt

float(float value) sqrt
==============
*/
auto PF_Sqrt( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_FLOAT( vm, d_ofsReturn ) = std::sqrt( G_FLOAT( vm, d_ofsParm0 ) );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_etos

string(entity ent) etos
==============
*/
auto PF_etos( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto string = std::format( "entity {}", G_EDICTNUM( vm, d_ofsParm0 ) );
    return vm->returnString( string.c_str() );
}

/*
==============
SV_MoveToGoal

void(float step) movetogoal
==============
*/
auto SV_MoveToGoal( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    const auto result = gm->moveToGoal( vm->_progData->globalsTyped()->self, G_FLOAT( vm, d_ofsParm0 ) );
    if ( !result.has_value() ) {
        return result.error();
    }

    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_precache_file

string(string s) precache_file
==============
*/
auto PF_precache_file( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    G_INT( vm, d_ofsReturn ) = G_INT( vm, d_ofsParm0 );
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_makestatic

void(entity e) makestatic
==============
*/
auto PF_makestatic( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->makeStatic( G_EDICTNUM( vm, d_ofsParm0 ) );
}

/*
==============
PF_changelevel
==============
*/
auto PF_changelevel( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return unsupportedFunction( "changelevel" );
}

/*
=================
PF_cvar_set

float cvar (string)
=================
*/
auto PF_cvar_set( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->setCvar( G_STRING( vm, d_ofsParm0 ), G_STRING( vm, d_ofsParm1 ) );
}

/*
=================
PF_centerprint

single print to a specific client

centerprint(clientent, value)
=================
*/
auto PF_centerprint( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    if ( G_EDICTNUM( vm, d_ofsParm0 ) == 1 ) {
        log::info( "{}", argumentText( vm, 1 ) );
    }
    return ResultCodesEnum::QCVM_OK;
}

/*
=================
PF_ambientsound

=================
*/
auto PF_ambientsound( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return ResultCodesEnum::QCVM_OK;
}

/*
==============
PF_setspawnparms
==============
*/
auto PF_setspawnparms( QCVM* vm, GameLib* gm ) -> ResultCodesEnum {
    return gm->setSpawnParms( G_EDICTNUM( vm, d_ofsParm0 ) );
}

// QCVM member func - register builtins.

auto QCVM::registerBuiltins() -> size_t {
    _builtins.clear();
    _builtins.reserve( 78 );

    _builtins.push_back( QCVMBuiltinSct{ "makevectors", PF_makevectors, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "setorigin", PF_setorigin, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "setmodel", PF_setmodel, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "setsize", PF_setsize, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "break", PF_break, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "random", PF_random, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "sound", PF_sound, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "normalize", PF_normalize, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "error", PF_error, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "objerror", PF_objerror, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "vlen", PF_vlen, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "vectoyaw", PF_vectoyaw, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "spawn", PF_Spawn, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "remove", PF_Remove, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "traceline", PF_traceline, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "checkclient", PF_checkclient, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "find", PF_Find, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_sound", PF_precache_sound, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_model", PF_precache_model, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "stuffcmd", PF_stuffcmd, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "findradius", PF_findradius, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "bprint", PF_bprint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "sprint", PF_sprint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "dprint", PF_dprint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "ftos", PF_ftos, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "vtos", PF_vtos, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "coredump", PF_coredump, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "traceon", PF_traceon, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "traceoff", PF_traceoff, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "eprint", PF_eprint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "walkmove", PF_walkmove, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "droptofloor", PF_droptofloor, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "lightstyle", PF_lightstyle, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "rint", PF_rint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "floor", PF_floor, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "ceil", PF_ceil, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "checkbottom", PF_checkbottom, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "pointcontents", PF_pointcontents, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "fabs", PF_fabs, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "aim", PF_aim, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "cvar", PF_cvar, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "localcmd", PF_localcmd, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "nextent", PF_nextent, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "particle", PF_particle, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "ChangeYaw", PF_changeyaw, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "vectoangles", PF_vectoangles, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteByte", PF_WriteByte, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteChar", PF_WriteChar, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteShort", PF_WriteShort, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteLong", PF_WriteLong, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteCoord", PF_WriteCoord, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteAngle", PF_WriteAngle, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteString", PF_WriteString, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "WriteEntity", PF_WriteEntity, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "sin", PF_Sin, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "cos", PF_Cos, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "sqrt", PF_Sqrt, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "etos", PF_etos, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "movetogoal", SV_MoveToGoal, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_file", PF_precache_file, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "makestatic", PF_makestatic, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "changelevel", PF_changelevel, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "", PF_noop, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "cvar_set", PF_cvar_set, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "centerprint", PF_centerprint, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "ambientsound", PF_ambientsound, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_model2", PF_precache_model, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_sound2", PF_precache_sound, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "precache_file2", PF_precache_file, nullptr } );
    _builtins.push_back( QCVMBuiltinSct{ "setspawnparms", PF_setspawnparms, nullptr } );

    return _builtins.size();
}

};  // namespace tire
// NOLINTEND(cppcoreguidelines-pro-type-union-access)
