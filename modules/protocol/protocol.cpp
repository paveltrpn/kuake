module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

export module protocol : protocol;

import common;
import algebra;

namespace tire {

using namespace algebra;

// Quake network protocol constants and wire structures.

export constexpr auto d_entScaleDefault = int32_t{ 16 };  // Equivalent to float 1.0f due to byte packing.
export constexpr auto d_defaultSoundPacketVolume = int32_t{ 255 };
export constexpr auto d_defaultSoundPacketAttenuation = float{ 1.0f };
export constexpr auto d_defaultViewHeight = int32_t{ 22 };  // Defaults for clientinfo messages.
export constexpr auto d_entAlphaDefault = uint8_t{
    0 };  //entity's alpha is "default" (i.e. water obeys r_wateralpha) -- must be zero so zeroed out memory works
export constexpr auto d_entAlphaZero = uint8_t{ 1 };   //entity is invisible (lowest possible alpha)
export constexpr auto d_entAlphaOne = uint8_t{ 255 };  //entity is fully opaque (highest possible alpha)

// Entity alpha and entity scale conversion helpers.

// True if the entity is opaque (alpha is default or 255).
export auto entityAlphaOpaque( const uint8_t alpha ) -> bool {
    const auto raw = static_cast<uint8_t>( alpha );
    const auto shifted = static_cast<uint8_t>( raw - 1 );  // Wraps 0 to 255.
    return shifted >= 254;
}

// Server converts alpha to byte to send to client.
export auto entityAlphaEncode( const float alpha ) -> uint8_t {
    if ( alpha == 0.0f ) {
        return d_entAlphaDefault;
    }

    const auto clamped = std::clamp( alpha * 254.0f + 1.0f, 1.0f, 255.0f );
    return static_cast<uint8_t>( std::floor( clamped + 0.5f ) );
}

// Client converts alpha to float for rendering.
export auto entityAlphaDecode( const uint8_t alpha ) -> float {
    if ( alpha == d_entAlphaDefault ) {
        return 1.0f;
    }

    return ( static_cast<float>( alpha ) - 1.0f ) / 254.0f;
}

// Server converts alpha to float for savegame.
export auto entityAlphaToSave( const uint8_t alpha ) -> float {
    if ( alpha == d_entAlphaDefault ) {
        return 0.0f;
    }

    if ( alpha == d_entAlphaZero ) {
        return -1.0f;
    }

    return ( static_cast<float>( alpha ) - 1.0f ) / 254.0f;
}

// Convert entity scale to byte.
export auto entScaleEncode( const float scale ) -> float {
    if ( scale == 0.0f ) {
        return d_entScaleDefault;
    }

    return scale * static_cast<float>( d_entScaleDefault );
}

// Convert entity scale to float for rendering.
export auto entScaleDecode( const uint8_t scale ) -> float {
    return static_cast<float>( scale ) / static_cast<float>( d_entScaleDefault );
}

/* Game types sent by serverinfo, they select the intermission screen */
export enum class GameType : uint8_t {
    COOP = 0,
    DEATHMATCH = 1,
};

// protocol.h -- communications protocols

export constexpr auto d_protocolNetquake = int32_t{ 15 };    //johnfitz -- standard quake protocol
export constexpr auto d_protocolFitzquake = int32_t{ 666 };  //johnfitz -- added new protocol for fitzquake 0.85
export constexpr auto d_protocolRmq = int32_t{ 999 };

// PROTOCOL_RMQ protocol flags
export constexpr auto d_prflShortAngle = uint32_t{ 1U << 1 };
export constexpr auto d_prflFloatAngle = uint32_t{ 1U << 2 };
export constexpr auto d_prfl24BitCoord = uint32_t{ 1U << 3 };
export constexpr auto d_prflFloatCoord = uint32_t{ 1U << 4 };
export constexpr auto d_prflEdictScale = uint32_t{ 1U << 5 };
export constexpr auto d_prflAlphaSanity = uint32_t{ 1U << 6 };  // cleanup insanity with alpha
export constexpr auto d_prflInt32Coord = uint32_t{ 1U << 7 };
export constexpr auto d_prflMoreFlags = uint32_t{ 1U << 31 };  // not supported

// if the high bit of the servercmd is set, the low bits are fast update flags:
export constexpr auto d_uMoreBits = uint32_t{ 1U << 0 };
export constexpr auto d_uOrigin1 = uint32_t{ 1U << 1 };
export constexpr auto d_uOrigin2 = uint32_t{ 1U << 2 };
export constexpr auto d_uOrigin3 = uint32_t{ 1U << 3 };
export constexpr auto d_uAngle2 = uint32_t{ 1U << 4 };
export constexpr auto d_uStep =
    uint32_t{ 1U << 5 };  //johnfitz -- was U_NOLERP, renamed since it's only used for MOVETYPE_STEP
export constexpr auto d_uFrame = uint32_t{ 1U << 6 };
export constexpr auto d_uSignal = uint32_t{ 1U << 7 };  // just differentiates from other updates

// svc_update can pass all of the fast update bits, plus more
export constexpr auto d_uAngle1 = uint32_t{ 1U << 8 };
export constexpr auto d_uAngle3 = uint32_t{ 1U << 9 };
export constexpr auto d_uModel = uint32_t{ 1U << 10 };
export constexpr auto d_uColormap = uint32_t{ 1U << 11 };
export constexpr auto d_uSkin = uint32_t{ 1U << 12 };
export constexpr auto d_uEffects = uint32_t{ 1U << 13 };
export constexpr auto d_uLongEntity = uint32_t{ 1U << 14 };
//johnfitz -- PROTOCOL_FITZQUAKE -- new bits
export constexpr auto d_uExtend1 = uint32_t{ 1U << 15 };
export constexpr auto d_uAlpha = uint32_t{ 1U << 16 };  // 1 byte, uses entityAlphaEncode, not sent if equal to baseline
export constexpr auto d_uFrame2 = uint32_t{ 1U << 17 };  // 1 byte, this is .frame & 0xFF00 (second byte)
export constexpr auto d_uModel2 = uint32_t{ 1U << 18 };  // 1 byte, this is .modelindex & 0xFF00 (second byte)
export constexpr auto d_uLerpFinish = uint32_t{
    1U
    << 19 };  // 1 byte, 0.0-1.0 maps to 0-255, not sent if exactly 0.1, this is ent->v.nextthink - sv.time, used for lerping
export constexpr auto d_uScale = uint32_t{ 1U << 20 };  // 1 byte, for PROTOCOL_RMQ PRFL_EDICTSCALE
export constexpr auto d_uUnused21 = uint32_t{ 1U << 21 };
export constexpr auto d_uUnused22 = uint32_t{ 1U << 22 };
export constexpr auto d_uExtend2 = uint32_t{ 1U << 23 };  // another byte to follow, future expansion
//johnfitz

//johnfitz -- PROTOCOL_NEHAHRA transparency
export constexpr auto d_uTrans = uint32_t{ 1U << 15 };
//johnfitz

export constexpr auto d_suViewHeight = uint32_t{ 1U << 0 };
export constexpr auto d_suIdealPitch = uint32_t{ 1U << 1 };
export constexpr auto d_suPunch1 = uint32_t{ 1U << 2 };
export constexpr auto d_suPunch2 = uint32_t{ 1U << 3 };
export constexpr auto d_suPunch3 = uint32_t{ 1U << 4 };
export constexpr auto d_suVelocity1 = uint32_t{ 1U << 5 };
export constexpr auto d_suVelocity2 = uint32_t{ 1U << 6 };
export constexpr auto d_suVelocity3 = uint32_t{ 1U << 7 };
export constexpr auto d_suUnused8 = uint32_t{ 1U << 8 };  //AVAILABLE BIT
export constexpr auto d_suItems = uint32_t{ 1U << 9 };
export constexpr auto d_suOnGround = uint32_t{ 1U << 10 };  // no data follows, the bit is it
export constexpr auto d_suInWater = uint32_t{ 1U << 11 };   // no data follows, the bit is it
export constexpr auto d_suWeaponFrame = uint32_t{ 1U << 12 };
export constexpr auto d_suArmor = uint32_t{ 1U << 13 };
export constexpr auto d_suWeapon = uint32_t{ 1U << 14 };
//johnfitz -- PROTOCOL_FITZQUAKE -- new bits
export constexpr auto d_suExtend1 = uint32_t{ 1U << 15 };       // another byte to follow
export constexpr auto d_suWeapon2 = uint32_t{ 1U << 16 };       // 1 byte, this is .weaponmodel & 0xFF00 (second byte)
export constexpr auto d_suArmor2 = uint32_t{ 1U << 17 };        // 1 byte, this is .armorvalue & 0xFF00 (second byte)
export constexpr auto d_suAmmo2 = uint32_t{ 1U << 18 };         // 1 byte, this is .currentammo & 0xFF00 (second byte)
export constexpr auto d_suShells2 = uint32_t{ 1U << 19 };       // 1 byte, this is .ammo_shells & 0xFF00 (second byte)
export constexpr auto d_suNails2 = uint32_t{ 1U << 20 };        // 1 byte, this is .ammo_nails & 0xFF00 (second byte)
export constexpr auto d_suRockets2 = uint32_t{ 1U << 21 };      // 1 byte, this is .ammo_rockets & 0xFF00 (second byte)
export constexpr auto d_suCells2 = uint32_t{ 1U << 22 };        // 1 byte, this is .ammo_cells & 0xFF00 (second byte)
export constexpr auto d_suExtend2 = uint32_t{ 1U << 23 };       // another byte to follow
export constexpr auto d_suWeaponFrame2 = uint32_t{ 1U << 24 };  // 1 byte, this is .weaponframe & 0xFF00 (second byte)
export constexpr auto d_suWeaponAlpha = uint32_t{
    1U << 25 };  // 1 byte, this is alpha for weaponmodel, uses entityAlphaEncode, not sent if d_entAlphaDefault
export constexpr auto d_suUnused26 = uint32_t{ 1U << 26 };
export constexpr auto d_suUnused27 = uint32_t{ 1U << 27 };
export constexpr auto d_suUnused28 = uint32_t{ 1U << 28 };
export constexpr auto d_suUnused29 = uint32_t{ 1U << 29 };
export constexpr auto d_suUnused30 = uint32_t{ 1U << 30 };
export constexpr auto d_suExtend3 = uint32_t{ 1U << 31 };  // another byte to follow, future expansion
//johnfitz

// a sound with no channel is a local only sound
export constexpr auto d_sndVolume = uint32_t{ 1U << 0 };       // a byte
export constexpr auto d_sndAttenuation = uint32_t{ 1U << 1 };  // a byte
export constexpr auto d_sndLooping = uint32_t{ 1U << 2 };      // a long

//johnfitz -- PROTOCOL_FITZQUAKE -- new bits
export constexpr auto d_sndLargeEntity = uint32_t{ 1U << 3 };  // a short + byte (instead of just a short)
export constexpr auto d_sndLargeSound = uint32_t{ 1U << 4 };   // a short soundindex (instead of a byte)
//johnfitz

//johnfitz -- PROTOCOL_FITZQUAKE -- flags for entity baseline messages
export constexpr auto d_bLargeModel = uint32_t{ 1U << 0 };  // modelindex is short instead of byte
export constexpr auto d_bLargeFrame = uint32_t{ 1U << 1 };  // frame is short instead of byte
export constexpr auto d_bAlpha = uint32_t{ 1U << 2 };  // 1 byte, uses entityAlphaEncode, not sent if d_entAlphaDefault
export constexpr auto d_bScale = uint32_t{ 1U << 3 };
//johnfitz

//==================
// note that there are some defs.qc that mirror to these numbers
// also related to svc_strings[] in cl_parse
//==================

//
// server to client
//
export constexpr auto d_svcBad = uint8_t{ 0 };
export constexpr auto d_svcNop = uint8_t{ 1 };
export constexpr auto d_svcDisconnect = uint8_t{ 2 };
export constexpr auto d_svcUpdateStat = uint8_t{ 3 };     // [byte] [long]
export constexpr auto d_svcVersion = uint8_t{ 4 };        // [long] server version
export constexpr auto d_svcSetView = uint8_t{ 5 };        // [short] entity number
export constexpr auto d_svcSound = uint8_t{ 6 };          // <see code>
export constexpr auto d_svcTime = uint8_t{ 7 };           // [float] server time
export constexpr auto d_svcPrint = uint8_t{ 8 };          // [string] null terminated string
export constexpr auto d_svcStuffText = uint8_t{ 9 };      // [string] stuffed into client's console buffer
                                                          // the string should be \n terminated
export constexpr auto d_svcSetAngle = uint8_t{ 10 };      // [angle3] set the view angle to this absolute value
export constexpr auto d_svcServerInfo = uint8_t{ 11 };    // [long] version
                                                          // [string] signon string
                                                          // [string]..[0]model cache
                                                          // [string]...[0]sounds cache
export constexpr auto d_svcLightStyle = uint8_t{ 12 };    // [byte] [string]
export constexpr auto d_svcUpdateName = uint8_t{ 13 };    // [byte] [string]
export constexpr auto d_svcUpdateFrags = uint8_t{ 14 };   // [byte] [short]
export constexpr auto d_svcClientData = uint8_t{ 15 };    // <shortbits + data>
export constexpr auto d_svcStopSound = uint8_t{ 16 };     // <see code>
export constexpr auto d_svcUpdateColors = uint8_t{ 17 };  // [byte] [byte]
export constexpr auto d_svcParticle = uint8_t{ 18 };      // [vec3] <variable>
export constexpr auto d_svcDamage = uint8_t{ 19 };
export constexpr auto d_svcSpawnStatic = uint8_t{ 20 };
//#define svc_spawnbinary		21
export constexpr auto d_svcSpawnBaseline = uint8_t{ 22 };
export constexpr auto d_svcTempEntity = uint8_t{ 23 };
export constexpr auto d_svcSetPause = uint8_t{ 24 };     // [byte] on / off
export constexpr auto d_svcSignonNum = uint8_t{ 25 };    // [byte]  used for the signon sequence
export constexpr auto d_svcCenterPrint = uint8_t{ 26 };  // [string] to put in center of the screen
export constexpr auto d_svcKilledMonster = uint8_t{ 27 };
export constexpr auto d_svcFoundSecret = uint8_t{ 28 };
export constexpr auto d_svcSpawnStaticSound = uint8_t{ 29 };  // [coord3] [byte] samp [byte] vol [byte] aten
export constexpr auto d_svcIntermission = uint8_t{ 30 };      // [string] music
export constexpr auto d_svcFinale = uint8_t{ 31 };            // [string] music [string] text
export constexpr auto d_svcCdTrack = uint8_t{ 32 };           // [byte] track [byte] looptrack
export constexpr auto d_svcSellScreen = uint8_t{ 33 };
export constexpr auto d_svcCutscene = uint8_t{ 34 };

//johnfitz -- PROTOCOL_FITZQUAKE -- new server messages
export constexpr auto d_svcSkybox = uint8_t{ 37 };  // [string] name
export constexpr auto d_svcBf = uint8_t{ 40 };
export constexpr auto d_svcFog = uint8_t{ 41 };  // [byte] density [byte] red [byte] green [byte] blue [float] time
export constexpr auto d_svcSpawnBaseline2 =
    uint8_t{ 42 };  // support for large modelindex, large framenum, alpha, using flags
export constexpr auto d_svcSpawnStatic2 =
    uint8_t{ 43 };  // support for large modelindex, large framenum, alpha, using flags
export constexpr auto d_svcSpawnStaticSound2 = uint8_t{ 44 };  // [coord3] [short] samp [byte] vol [byte] aten
//johnfitz

// 2021 re-release server messages - see:
// https://steamcommunity.com/sharedfiles/filedetails/?id=2679459726
export constexpr auto d_svcBotChat = uint8_t{ 38 };
export constexpr auto d_svcSetViews = uint8_t{ 45 };
export constexpr auto d_svcUpdatePing = uint8_t{ 46 };
export constexpr auto d_svcUpdateSocial = uint8_t{ 47 };
export constexpr auto d_svcUpdatePlInfo = uint8_t{ 48 };
export constexpr auto d_svcRawPrint = uint8_t{ 49 };
export constexpr auto d_svcServerVars = uint8_t{ 50 };
export constexpr auto d_svcSeq = uint8_t{ 51 };
// Note: svc_achievement has same value as svcdp_effect!
export constexpr auto d_svcAchievement = uint8_t{ 52 };  // [string] id
export constexpr auto d_svcChat = uint8_t{ 53 };
export constexpr auto d_svcLevelCompleted = uint8_t{ 54 };
export constexpr auto d_svcBackToLobby = uint8_t{ 55 };
export constexpr auto d_svcLocalSound = uint8_t{ 56 };

//
// client to server
//
export constexpr auto d_clcBad = uint8_t{ 0 };
export constexpr auto d_clcNop = uint8_t{ 1 };
export constexpr auto d_clcDisconnect = uint8_t{ 2 };
export constexpr auto d_clcMove = uint8_t{ 3 };       // [usercmd_t]
export constexpr auto d_clcStringCmd = uint8_t{ 4 };  // [string] message

//
// temp entity events
//
export constexpr auto d_teSpike = uint8_t{ 0 };
export constexpr auto d_teSuperSpike = uint8_t{ 1 };
export constexpr auto d_teGunshot = uint8_t{ 2 };
export constexpr auto d_teExplosion = uint8_t{ 3 };
export constexpr auto d_teTarExplosion = uint8_t{ 4 };
export constexpr auto d_teLightning1 = uint8_t{ 5 };
export constexpr auto d_teLightning2 = uint8_t{ 6 };
export constexpr auto d_teWizSpike = uint8_t{ 7 };
export constexpr auto d_teKnightSpike = uint8_t{ 8 };
export constexpr auto d_teLightning3 = uint8_t{ 9 };
export constexpr auto d_teLavaSplash = uint8_t{ 10 };
export constexpr auto d_teTeleport = uint8_t{ 11 };
export constexpr auto d_teExplosion2 = uint8_t{ 12 };

// PGM 01/21/97
export constexpr auto d_teBeam = uint8_t{ 13 };
// PGM 01/21/97

struct entity_state_s {
    vector3f origin;
    vector3f angles;
    unsigned short modelindex;  //johnfitz -- was int
    unsigned short frame;       //johnfitz -- was int
    unsigned char colormap;     //johnfitz -- was int
    unsigned char skin;         //johnfitz -- was int
    unsigned char alpha;        //johnfitz -- added
    unsigned char scale;        //Quakespasm: for model scale support.
    int effects;
};

export using entity_state_t = entity_state_s;

struct usercmd_s {
    vector3f viewangles;

    // intended velocities
    float forwardmove;
    float sidemove;
    float upmove;
};

using usercmd_t = usercmd_s;

}  // namespace tire
