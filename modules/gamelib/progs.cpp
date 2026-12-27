module;

#include <cstddef>

export module gamelib : progs;

import common;
import protocol;
import progdat;

namespace tire {

// Vanilla quake limit is something about - 768
constexpr auto d_maxEdicts = size_t{ 1024 };

// NOLINTNEXTLINE
enum showbboxflags_t {
    SHOWBBOX_LINK_NONE = 0,
    SHOWBBOX_LINK_OUTGOING = 1,
    SHOWBBOX_LINK_INCOMING = 2,
    SHOWBBOX_LINK_BOTH = SHOWBBOX_LINK_OUTGOING | SHOWBBOX_LINK_INCOMING,
};

union eval_s {
    // int
    string_t string;

    float _float;
    float vector[3];

    // int
    func_t function;

    int _int;
    int edict;
};

constexpr auto d_maxEntLeafs = size_t{ 32 };

// Каждая сущность на карте или в мире представлена
// структурой edict_t, содержащей служебные поля
// движка и блок полей QuakeC (entvars_t / массив float в конце структуры).
// В QuakeC указатель на сущность (entity) — это смещение edict_t
// относительно начала массива сущностей (pr_edicts).
//
// All objects of this type is stored in preallocated
// array.
//
// Fields defind in this struct is not all of the data that
// will be stored in each cell (or entities list) of entities array,
// other fields (organized as memory past from the `entvars_t v`)
// will be allocated at quake vm initialization time.
//
// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
export struct edict_s {
    // don't modify directly, use ED_AddToFreeList/ED_RemoveFromFreeList.
    bool free;

    link_t freechain;

    // linked to a division node or leaf.
    link_t area;

    int num_leafs;
    int leafnums[d_maxEntLeafs];

    entity_state_t baseline;

    // johnfitz -- hack to support alpha since it's not part of entvars_t.
    unsigned char alpha;

    // Quakespasm: added for model scale support.
    unsigned char scale;

    // Mod overrides waterlevel.
    bool forcewater;

    // Waterlevel override has changed and needs to be sent over to the client.
    bool sendforcewater;

    // johnfitz -- send time until nextthink to client for better lerp timing.
    bool sendinterval;
    float oldframe;
    float oldthinktime;

    // last render frame this entity was highlighted by r_showbboxes & co.
    int showbboxframe;

    // highlighted entity link type.
    showbboxflags_t showbboxflags;

    // sv.time when the object was freed.
    float freetime;

    // C exported fields from progs.
    entvars_t v;

    // Other fields from progs come immediately after.
    // std::byte* progs_data_blob;
};

export using edict_t = edict_s;

}  // namespace tire
