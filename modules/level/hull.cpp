module;

#include <cstddef>
#include <cstdint>
#include <span>

export module level : hull;

import algebra;
import bsp;

import : collideworld;

namespace tire {

using namespace algebra;

// Near-side midpoint offset for the trace crossing point (world.c parity).
constexpr auto d_distEpsilon = float{ 0.03125f };

// Plane hit by a trace, unit normal and plane distance.
export struct TracePlaneSct {
    vector3f _normal{};
    float _dist{};
};

// ============================================================================
// ============== HullSct =====================================================
// ============================================================================

// Collision hull descriptor: one clipnode tree root plus the pre-expanded
// hull size box used for trace offsets. The spans read into the owning
// world, traces never write through them.
export struct HullSct {
    int32_t _firstClipNode{};

    std::span<const BspClipNodeShort> _clipNodes{};
    std::span<const BspPlane> _planes{};

    vector3f _clipMins{};
    vector3f _clipMaxs{};
};

// Player collision hull: hull 1 of the world model, pre-expanded by the
// standing player box (clip_mins / clip_maxs parity). The hull spans into
// the given world, the world must outlive every use of the hull.
export auto worldHull( const CollideWorld& world ) -> HullSct {
    return HullSct{
        ._firstClipNode = world._models.front()._headnode[1],
        ._clipNodes = std::span<const BspClipNodeShort>{ world._clipNodes.data(), world._clipNodes.size() },
        ._planes = std::span<const BspPlane>{ world._planes.data(), world._planes.size() },
        ._clipMins = { -16.0f, -16.0f, -24.0f },
        ._clipMaxs = { 16.0f, 16.0f, 32.0f },
    };
}

// ============================================================================
// ============== TraceSct ====================================================
// ============================================================================

// Result of one hull trace (trace_t parity): starts all-solid until the
// recursion reaches a non-solid leaf, fraction 1 means nothing was hit.
export struct TraceSct {
    bool _allSolid{ false };
    bool _startSolid{ false };
    bool _inOpen{ false };
    bool _inWater{ false };

    float _fraction{ 1.0f };

    vector3f _endPos{};

    TracePlaneSct _plane{};
};

// Contents at a point inside the hull (SV_HullPointContents parity): walks
// the clipnode tree down to the first negative contents value.
auto hullPointContents( const HullSct& hull, int32_t num, const vector3f& p ) -> int32_t {
    while ( num >= 0 ) {
        const auto& node = hull._clipNodes[static_cast<size_t>( num )];
        const auto& plane = hull._planes[static_cast<size_t>( node._planeNum )];

        const auto d = plane._normal.dot( p ) - plane._dist;

        if ( d < 0.0f ) {
            num = node._children[1];
        } else {
            num = node._children[0];
        }
    }

    return num;
}

// Recurses the clipnode tree from p1 to p2 (SV_RecursiveHullCheck parity):
// negative children are leaf contents, the crossing midpoint is offset
// d_distEpsilon into the near side and a solid impact records the plane.
// The updated trace is returned through every recursion level.
auto recursiveHullCheck( const HullSct& hull, int32_t num, float p1f, float p2f, const vector3f& p1, const vector3f& p2,
                         TraceSct trace ) -> TraceSct {
    if ( num < 0 ) {
        if ( num != d_contentsSolid ) {
            trace._allSolid = false;

            if ( num == d_contentsEmpty ) {
                trace._inOpen = true;
            } else {
                trace._inWater = true;
            }
        } else {
            trace._startSolid = true;
        }

        return trace;  // Hit the empty (or solid) leaf side.
    }

    const auto& node = hull._clipNodes[static_cast<size_t>( num )];
    const auto& plane = hull._planes[static_cast<size_t>( node._planeNum )];

    const auto t1 = plane._normal.dot( p1 ) - plane._dist;
    const auto t2 = plane._normal.dot( p2 ) - plane._dist;

    if ( ( t1 >= 0.0f ) && ( t2 >= 0.0f ) ) {
        return recursiveHullCheck( hull, node._children[0], p1f, p2f, p1, p2, trace );
    }

    if ( ( t1 < 0.0f ) && ( t2 < 0.0f ) ) {
        return recursiveHullCheck( hull, node._children[1], p1f, p2f, p1, p2, trace );
    }

    // Put the crosspoint d_distEpsilon units on the near side.
    auto frac = 0.0f;

    if ( t1 < 0.0f ) {
        frac = ( t1 + d_distEpsilon ) / ( t1 - t2 );
    } else {
        frac = ( t1 - d_distEpsilon ) / ( t1 - t2 );
    }

    if ( frac < 0.0f ) {
        frac = 0.0f;
    }

    if ( frac > 1.0f ) {
        frac = 1.0f;
    }

    auto midf = p1f + ( ( p2f - p1f ) * frac );

    auto mid = p1 + ( ( p2 - p1 ) * frac );

    auto side = int32_t{ 0 };

    if ( t1 < 0.0f ) {
        side = 1;
    }

    // Move up to the node plane.
    trace = recursiveHullCheck( hull, node._children[static_cast<size_t>( side )], p1f, midf, p1, mid, trace );

    // Pass the plane when the far side is not solid at the crossing point.
    if ( hullPointContents( hull, node._children[static_cast<size_t>( side ^ 1 )], mid ) != d_contentsSolid ) {
        return recursiveHullCheck( hull, node._children[static_cast<size_t>( side ^ 1 )], midf, p2f, mid, p2, trace );
    }

    // The other side of the node is solid: this is the impact point.
    if ( trace._allSolid ) {
        return trace;  // Never got out of the solid area.
    }

    if ( side == 1 ) {
        trace._plane._normal = -plane._normal;
        trace._plane._dist = -plane._dist;
    } else {
        trace._plane._normal = plane._normal;
        trace._plane._dist = plane._dist;
    }

    // Walk the crossing point back off the solid surface, this can
    // occasionally happen with the epsilon offset.
    while ( hullPointContents( hull, hull._firstClipNode, mid ) == d_contentsSolid ) {
        frac -= 0.1f;

        if ( frac < 0.0f ) {
            trace._allSolid = true;
            trace._fraction = 0.0f;

            return trace;
        }

        midf = p1f + ( ( p2f - p1f ) * frac );

        mid = p1 + ( ( p2 - p1 ) * frac );
    }

    trace._fraction = midf;
    trace._endPos = mid;

    return trace;
}

// Traces a box through the hull (SV_ClipMoveToEntity parity): both
// endpoints are shifted by the hull size offset (hull clip_mins minus the
// traced box mins, zero for the standing player box against hull 1). A
// pass-through trace reports the full endpoint, an impact reports the
// crossing point shifted back to world space.
export auto traceBox( const HullSct& hull, const vector3f& start, const vector3f& mins, const vector3f& maxs,
                      const vector3f& end ) -> TraceSct {
    (void)maxs;

    auto trace = TraceSct{};
    trace._allSolid = true;
    trace._endPos = end;

    const auto offset = hull._clipMins - mins;
    const auto startLocal = start - offset;
    const auto endLocal = end - offset;

    trace = recursiveHullCheck( hull, hull._firstClipNode, 0.0f, 1.0f, startLocal, endLocal, trace );

    if ( trace._fraction != 1.0f ) {
        trace._endPos += offset;
    }

    if ( trace._allSolid ) {
        trace._startSolid = true;
    }

    if ( trace._startSolid ) {
        trace._fraction = 0.0f;
    }

    return trace;
}

}  // namespace tire
