module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

export module transport : protocol;

namespace tire {

// Quake network protocol constants and wire structures.

export enum GameMsgType : uint8_t {
    //
    MOVE = 1,
    SNAPSHOT = 2,
    KEEPALIVE = 3,
    HANDSHAKE = 4,
};

/* Protocol version numbers negotiated during signon */
export enum class ProtocolVersion : int32_t {
    NETQUAKE = 15,    // Standard quake protocol, johnfitz.
    FITZQUAKE = 666,  // New protocol added for fitzquake 0.85, johnfitz.
    RMQ = 999,
};

/* RMQ protocol feature flags */
export enum ProtocolRmqFlags : uint32_t {
    SHORTANGLE = 1u << 1,
    FLOATANGLE = 1u << 2,
    COORD24BIT = 1u << 3,
    FLOATCOORD = 1u << 4,
    EDICTSCALE = 1u << 5,
    ALPHASANITY = 1u << 6,  // Cleanup insanity with alpha.
    INT32COORD = 1u << 7,
    MOREFLAGS = 1u << 31,  // Not supported.
};

/* Entity update fast bits, if the high bit of the server command byte is
   set, the low bits are fast update flags */
export enum EntityUpdateBits : uint32_t {
    MOREBITS = 1u << 0,
    ORIGIN1 = 1u << 1,
    ORIGIN2 = 1u << 2,
    ORIGIN3 = 1u << 3,
    ANGLE2 = 1u << 4,
    STEP = 1u << 5,  // Was U_NOLERP, renamed since it is only used for MOVETYPE_STEP, johnfitz.
    FRAME = 1u << 6,
    SIGNAL = 1u << 7,  // Just differentiates from other updates.

    // The svc_update message can pass all of the fast update bits, plus more.
    ANGLE1 = 1u << 8,
    ANGLE3 = 1u << 9,
    MODEL = 1u << 10,
    COLORMAP = 1u << 11,
    SKIN = 1u << 12,
    EFFECTS = 1u << 13,
    LONGENTITY = 1u << 14,

    // New bits for the fitzquake protocol, johnfitz.
    EXTEND1 = 1u << 15,
    ALPHA = 1u << 16,   // 1 byte, uses entity alpha encoding, not sent if equal to baseline.
    FRAME2 = 1u << 17,  // 1 byte, this is .frame & 0xFF00 (second byte).
    MODEL2 = 1u << 18,  // 1 byte, this is .modelindex & 0xFF00 (second byte).
    LERPFINISH = 1u
        << 19,  // 1 byte, 0.0-1.0 maps to 0-255, not sent if exactly 0.1, this is ent->v.nextthink - sv.time, used for lerping.
    SCALE = 1u << 20,  // 1 byte, for the RMQ protocol EDICTSCALE flag.
    UNUSED21 = 1u << 21,
    UNUSED22 = 1u << 22,
    EXTEND2 = 1u << 23,  // Another byte to follow, future expansion.

    // Nehahra transparency, johnfitz.
    TRANS = 1u << 15,  // Shares the EXTEND1 value.
};

/* Client data fast update bits sent with the svc_clientdata message */
export enum ClientDataBits : uint32_t {
    VIEWHEIGHT = 1u << 0,
    IDEALPITCH = 1u << 1,
    PUNCH1 = 1u << 2,
    PUNCH2 = 1u << 3,
    PUNCH3 = 1u << 4,
    VELOCITY1 = 1u << 5,
    VELOCITY2 = 1u << 6,
    VELOCITY3 = 1u << 7,
    UNUSED8 = 1u << 8,  // Available bit.
    ITEMS = 1u << 9,
    ONGROUND = 1u << 10,  // No data follows, the bit is it.
    INWATER = 1u << 11,   // No data follows, the bit is it.
    WEAPONFRAME = 1u << 12,
    ARMOR = 1u << 13,
    WEAPON = 1u << 14,

    // New bits for the fitzquake protocol, johnfitz, the SU_ prefix is kept
    // on the extend flags because the bare EXTEND names are taken by the
    // EntityUpdateBits enumerators, unscoped enums share the namespace scope.
    SU_EXTEND1 = 1u << 15,    // Another byte to follow.
    WEAPON2 = 1u << 16,       // 1 byte, this is .weaponmodel & 0xFF00 (second byte).
    ARMOR2 = 1u << 17,        // 1 byte, this is .armorvalue & 0xFF00 (second byte).
    AMMO2 = 1u << 18,         // 1 byte, this is .currentammo & 0xFF00 (second byte).
    SHELLS2 = 1u << 19,       // 1 byte, this is .ammo_shells & 0xFF00 (second byte).
    NAILS2 = 1u << 20,        // 1 byte, this is .ammo_nails & 0xFF00 (second byte).
    ROCKETS2 = 1u << 21,      // 1 byte, this is .ammo_rockets & 0xFF00 (second byte).
    CELLS2 = 1u << 22,        // 1 byte, this is .ammo_cells & 0xFF00 (second byte).
    SU_EXTEND2 = 1u << 23,    // Another byte to follow.
    WEAPONFRAME2 = 1u << 24,  // 1 byte, this is .weaponframe & 0xFF00 (second byte).
    WEAPONALPHA = 1u << 25,   // 1 byte, this is alpha for weaponmodel, uses entity alpha encoding, not sent if default.
    UNUSED26 = 1u << 26,
    UNUSED27 = 1u << 27,
    UNUSED28 = 1u << 28,
    UNUSED29 = 1u << 29,
    UNUSED30 = 1u << 30,
    SU_EXTEND3 = 1u << 31,  // Another byte to follow, future expansion.
};

/* Sound message flags, a sound with no channel is a local only sound */
export enum SoundBits : uint32_t {
    VOLUME = 1u << 0,       // A byte.
    ATTENUATION = 1u << 1,  // A byte.
    LOOPING = 1u << 2,      // A long.

    // New bits for the fitzquake protocol, johnfitz.
    LARGEENTITY = 1u << 3,  // A short + byte (instead of just a short).
    LARGESOUND = 1u << 4,   // A short sound index (instead of a byte).
};

/* Entity baseline message flags for the fitzquake protocol, johnfitz, the
   B_ prefix is kept because the bare ALPHA and SCALE names are taken by the
   EntityUpdateBits enumerators */
export enum BaselineBits : uint32_t {
    B_LARGEMODEL = 1u << 0,  // Modelindex is short instead of byte.
    B_LARGEFRAME = 1u << 1,  // Frame is short instead of byte.
    B_ALPHA = 1u << 2,       // 1 byte, uses entity alpha encoding, not sent if default.
    B_SCALE = 1u << 3,
};

/* Encoded entity alpha byte values, default means the entity alpha is
   "default" (i.e. water obeys r_wateralpha) and must be zero so zeroed out
   memory works */
export enum class EntityAlpha : uint8_t {
    DEFAULT = 0,
    ZERO = 1,   // Entity is invisible (lowest possible alpha).
    ONE = 255,  // Entity is fully opaque (highest possible alpha).
};

export constexpr auto kEntScaleDefault{ 16 };  // Equivalent to float 1.0f due to byte packing.
export constexpr auto kDefaultSoundPacketVolume{ 255 };
export constexpr auto kDefaultSoundPacketAttenuation{ 1.0f };
export constexpr auto kDefaultViewHeight{ 22 };  // Defaults for clientinfo messages.

// Entity alpha and entity scale conversion helpers.

// True if the entity is opaque (alpha is default or 255).
export auto entityAlphaOpaque( const EntityAlpha alpha ) -> bool {
    const auto raw = static_cast<uint8_t>( alpha );
    const auto shifted = static_cast<uint8_t>( raw - 1 );  // Wraps 0 to 255.
    return shifted >= 254;
}

// Server converts alpha to byte to send to client.
export auto entityAlphaEncode( const float alpha ) -> EntityAlpha {
    if ( alpha == 0.0f ) {
        return EntityAlpha::DEFAULT;
    }

    const auto clamped = std::clamp( alpha * 254.0f + 1.0f, 1.0f, 255.0f );
    return static_cast<EntityAlpha>( static_cast<uint8_t>( std::floor( clamped + 0.5f ) ) );
}

// Client converts alpha to float for rendering.
export auto entityAlphaDecode( const EntityAlpha alpha ) -> float {
    const auto raw = static_cast<uint8_t>( alpha );
    if ( raw == static_cast<uint8_t>( EntityAlpha::DEFAULT ) ) {
        return 1.0f;
    }

    return ( static_cast<float>( raw ) - 1.0f ) / 254.0f;
}

// Server converts alpha to float for savegame.
export auto entityAlphaToSave( const EntityAlpha alpha ) -> float {
    const auto raw = static_cast<uint8_t>( alpha );
    if ( raw == static_cast<uint8_t>( EntityAlpha::DEFAULT ) ) {
        return 0.0f;
    }

    if ( raw == static_cast<uint8_t>( EntityAlpha::ZERO ) ) {
        return -1.0f;
    }

    return ( static_cast<float>( raw ) - 1.0f ) / 254.0f;
}

// Convert entity scale to byte.
export auto entScaleEncode( const float scale ) -> float {
    if ( scale == 0.0f ) {
        return kEntScaleDefault;
    }

    return scale * static_cast<float>( kEntScaleDefault );
}

// Convert entity scale to float for rendering.
export auto entScaleDecode( const uint8_t scale ) -> float {
    return static_cast<float>( scale ) / static_cast<float>( kEntScaleDefault );
}

/* Game types sent by serverinfo, they select the intermission screen */
export enum class GameType : uint8_t {
    COOP = 0,
    DEATHMATCH = 1,
};

/* Server to client command values, related to svc_strings[] in cl_parse and
   mirrored by some defs.qc numbers */
export enum class ServerCommand : uint8_t {
    BAD = 0,
    NOP = 1,
    DISCONNECT = 2,
    UPDATESTAT = 3,  // Payload: [byte] [long].
    VERSION = 4,     // Payload: [long] server version.
    SETVIEW = 5,     // Payload: [short] entity number.
    SOUND = 6,       // Payload: <see code>.
    TIME = 7,        // Payload: [float] server time.
    PRINT = 8,       // Payload: [string] null terminated string.
    STUFFTEXT = 9,   // Payload: [string] stuffed into client's console buffer, the string should be \n terminated.
    SETANGLE = 10,   // Payload: [angle3] set the view angle to this absolute value.
    SERVERINFO =
        11,  // Payload: [long] version, [string] signon string, [string]..[0] model cache, [string]...[0] sounds cache.
    LIGHTSTYLE = 12,    // Payload: [byte] [string].
    UPDATENAME = 13,    // Payload: [byte] [string].
    UPDATEFRAGS = 14,   // Payload: [byte] [short].
    CLIENTDATA = 15,    // Payload: <shortbits + data>.
    STOPSOUND = 16,     // Payload: <see code>.
    UPDATECOLORS = 17,  // Payload: [byte] [byte].
    PARTICLE = 18,      // Payload: [vec3] <variable>.
    DAMAGE = 19,
    SPAWNSTATIC = 20,

    // Value 21 is skipped, it is reserved by the removed svc_spawnbinary.
    SPAWNBASELINE = 22,
    TEMPENTITY = 23,
    SETPAUSE = 24,     // Payload: [byte] on / off.
    SIGNONNUM = 25,    // Payload: [byte] used for the signon sequence.
    CENTERPRINT = 26,  // Payload: [string] to put in center of the screen.
    KILLEDMONSTER = 27,
    FOUNDSECRET = 28,
    SPAWNSTATICSOUND = 29,  // Payload: [coord3] [byte] samp [byte] vol [byte] aten.
    INTERMISSION = 30,      // Payload: [string] music.
    FINALE = 31,            // Payload: [string] music [string] text.
    CDTRACK = 32,           // Payload: [byte] track [byte] looptrack.
    SELLSCREEN = 33,
    CUTSCENE = 34,

    // New server messages for the fitzquake protocol, johnfitz.
    SKYBOX = 37,  // Payload: [string] name.

    // 2021 re-release server messages, see https://steamcommunity.com/sharedfiles/filedetails/?id=2679459726.
    BOTCHAT = 38,
    BF = 40,
    FOG = 41,                // Payload: [byte] density [byte] red [byte] green [byte] blue [float] time.
    SPAWNBASELINE2 = 42,     // Support for large modelindex, large framenum, alpha, using flags.
    SPAWNSTATIC2 = 43,       // Support fqor large modelindex, large framenum, alpha, using flags.
    SPAWNSTATICSOUND2 = 44,  // Payload: [coord3] [short] samp [byte] vol [byte] aten.
    SETVIEWS = 45,
    UPDATEPING = 46,
    UPDATESOCIAL = 47,
    UPDATEPLINFO = 48,
    RAWPRINT = 49,
    SERVERVARS = 50,
    SEQ = 51,
    ACHIEVEMENT = 52,  // Payload: [string] id, note the value collides with the DarkPlaces svcdp_effect.
    CHAT = 53,
    LEVELCOMPLETED = 54,
    BACKTOLOBBY = 55,
    LOCALSOUND = 56,
};

/* Client to server command values */
export enum class ClientCommand : uint8_t {
    BAD = 0,
    NOP = 1,
    DISCONNECT = 2,
    MOVE = 3,       // Payload: [UserCmdSct].
    STRINGCMD = 4,  // Payload: [string] message.
};

/* Temp entity event codes */
export enum class TempEntityEvent : uint8_t {
    SPIKE = 0,
    SUPERSPIKE = 1,
    GUNSHOT = 2,
    EXPLOSION = 3,
    TAREXPLOSION = 4,
    LIGHTNING1 = 5,
    LIGHTNING2 = 6,
    WIZSPIKE = 7,
    KNIGHTSPIKE = 8,
    LIGHTNING3 = 9,
    LAVASPLASH = 10,
    TELEPORT = 11,
    EXPLOSION2 = 12,
    BEAM = 13,  // PGM 01/21/97.
};

/* Entity state as transmitted by spawnbaseline and delta updates */
export struct EntityStateSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _angles{};

    uint16_t _modelIndex{};  // Was int, johnfitz.
    uint16_t _frame{};       // Was int, johnfitz.

    uint8_t _colormap{};  // Was int, johnfitz.
    uint8_t _skin{};      // Was int, johnfitz.
    uint8_t _alpha{};     // Added, johnfitz.
    uint8_t _scale{};     // Quakespasm, for model scale support.

    int32_t _effects{};
};

/* User movement command payload of the clc_move message */
export struct UserCmdSct {
    std::array<float, 3> _viewAngles{};

    // Intended velocities.
    float _forwardMove{};
    float _sideMove{};
    float _upMove{};
};

}  // namespace tire
