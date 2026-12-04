module;

#include <cstdint>
#include <span>

export module level : collide;

import algebra;
import bsp;

namespace tire {

using namespace algebra;

// ============================================================================
// ============== HullSct =====================================================
// ============================================================================

// Collision hull descriptor: one clipnode tree root plus the pre-expanded
// hull size box used for trace offsets. The spans read into the owning
// world, traces never write through them.
export struct HullSct {
    int32_t _firstClipNode{};

    std::span<const DsClipNode> _clipNodes{};
    std::span<const DPlane> _planes{};

    vector3f _clipMins{};
    vector3f _clipMaxs{};
};

// Player collision hull: hull 1 of the world model, pre-expanded by the
// standing player box (clip_mins / clip_maxs parity). The hull spans into
// the given world, the world must outlive every use of the hull.
export auto worldHull( const CollideWorld& world ) -> HullSct {
    return HullSct{
        ._firstClipNode = world._models.front()._headnode[1],
        ._clipNodes = std::span<const DsClipNode>{ world._clipNodes.data(), world._clipNodes.size() },
        ._planes = std::span<const DPlane>{ world._planes.data(), world._planes.size() },
        ._clipMins = { -16.0f, -16.0f, -24.0f },
        ._clipMaxs = { 16.0f, 16.0f, 32.0f },
    };
}

}  // namespace tire
