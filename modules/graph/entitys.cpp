module;

#include <cstdint>

export module graph : entitys;

import common;
import protocol;

namespace tire {

constexpr auto d_maxClipPlanes = int32_t{ 11 };

// soldier uniform colors
constexpr auto d_topRange = int32_t{ 16 };

constexpr auto d_bottomRange = int32_t{ 96 };

//=============================================================================

struct lightcache_s {
    // < 0: black surface; == 0: no cache; > 0: 1+index of surface
    int surfidx;

    vec3_t pos;
    short ds;
    short dt;
};

using lightcache_t = lightcache_s;

//johnfitz -- for lerping
//
// this is a MOVETYPE_STEP entity, enable movement lerp
constexpr auto d_lerpMoveStep = uint8_t{ 1U << 0 };

//disable anim lerping until next anim frame
constexpr auto d_lerpResetAnim = uint8_t{ 1U << 1 };

//set this and previous flag to disable anim lerping for two anim frames
constexpr auto d_lerpResetAnim2 = uint8_t{ 1U << 2 };

//disable movement lerping until next origin/angles change
constexpr auto d_lerpResetMove = uint8_t{ 1U << 3 };

//use lerpfinish time from server update instead of assuming interval of 0.1
constexpr auto d_lerpFinish = uint8_t{ 1U << 4 };

//johnfitz

struct entity_s {
    qboolean forcelink;  // model changed

    int update_type;

    entity_state_t baseline;  // to fill in defaults in updates

    double msgtime;         // time of last update
    vec3_t msg_origins[2];  // last two updates (0 is newest)
    vec3_t origin;
    vec3_t msg_angles[2];  // last two updates (0 is newest)
    vec3_t angles;
    struct qmodel_s* model;  // NULL = no model
    int frame;
    float syncbase;  // for client-side animations
    byte* colormap;
    int effects;  // light, particles, etc
    int skinnum;  // for Alias models

    int firstleaf;  // for sorting static entities

    // FIXME: could turn these into a union
    // TIRE: Into variant!!!

    byte alpha;  //johnfitz -- alpha
    byte scale;
    byte lerpflags;         //johnfitz -- lerping
    float lerpstart;        //johnfitz -- animation lerping
    float lerptime;         //johnfitz -- animation lerping
    float lerpfinish;       //johnfitz -- lerping -- server sent us a more accurate interval, use it instead of 0.1
    short previouspose;     //johnfitz -- animation lerping
    short currentpose;      //johnfitz -- animation lerping
                            //	short					futurepose;		//johnfitz -- animation lerping
    float movelerpstart;    //johnfitz -- transform lerping
    vec3_t previousorigin;  //johnfitz -- transform lerping
    vec3_t currentorigin;   //johnfitz -- transform lerping
    vec3_t previousangles;  //johnfitz -- transform lerping
    vec3_t currentangles;   //johnfitz -- transform lerping

    lightcache_t lightcache;  // alias light trace cache

    float traildelay;  // time left until next particle trail update
    vec3_t trailorg;   // previous particle trail point
};

export using entity_t = entity_s;

// !!! if this is changed, it must be changed in asm_draw.h too !!!
struct refdef_s {
    vrect_t vrect;  // subwindow in video for refresh
                    // FIXME: not need vrect next field here?
    vec3_t vieworg;
    vec3_t viewangles;

    float basefov;
    float fov_x, fov_y;
    int scale;
};

using refdef_t = refdef_s;

}  // namespace tire
