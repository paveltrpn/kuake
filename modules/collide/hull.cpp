module;

#include <array>
#include <cstddef>
#include <cstdint>

export module collide : hull;

import bspfile;
import : data;

namespace tire {

// Near-side midpoint offset for the trace crossing point (world.c parity).
constexpr auto d_distEpsilon = float{ 0.03125f };

// Plane hit by a trace, unit normal and plane distance.
export struct TracePlaneSct {
    std::array<float, 3> _normal{};
    float _dist{};
};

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

    std::array<float, 3> _endPos{};

    TracePlaneSct _plane{};
};

// Dot product of two 3-vectors.
auto dot3( const std::array<float, 3>& a, const std::array<float, 3>& b ) -> float {
    //
    return ( a[0] * b[0] ) + ( a[1] * b[1] ) + ( a[2] * b[2] );
}

// Contents at a point inside the hull (SV_HullPointContents parity): walks
// the clipnode tree down to the first negative contents value.
auto hullPointContents( const HullSct& hull, int32_t num, const std::array<float, 3>& p ) -> int32_t {
    while ( num >= 0 ) {
        const auto& node = hull._clipNodes[static_cast<size_t>( num )];
        const auto& plane = hull._planes[static_cast<size_t>( node._planeNum )];

        const auto d = dot3( plane._normal, p ) - plane._dist;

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
auto recursiveHullCheck( const HullSct& hull, int32_t num, float p1f, float p2f,
                         const std::array<float, 3>& p1, const std::array<float, 3>& p2, TraceSct trace )
    -> TraceSct {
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

    const auto t1 = dot3( plane._normal, p1 ) - plane._dist;
    const auto t2 = dot3( plane._normal, p2 ) - plane._dist;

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

    auto mid = std::array<float, 3>{};

    for ( size_t i = 0; i < 3; ++i ) {
        mid[i] = p1[i] + ( ( p2[i] - p1[i] ) * frac );
    }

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
        for ( size_t i = 0; i < 3; ++i ) {
            trace._plane._normal[i] = -plane._normal[i];
        }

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

        for ( size_t i = 0; i < 3; ++i ) {
            mid[i] = p1[i] + ( ( p2[i] - p1[i] ) * frac );
        }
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
export auto traceBox( const HullSct& hull, const std::array<float, 3>& start, const std::array<float, 3>& mins,
                      const std::array<float, 3>& maxs, const std::array<float, 3>& end ) -> TraceSct {
    (void)maxs;

    auto trace = TraceSct{};
    trace._allSolid = true;
    trace._endPos = end;

    auto offset = std::array<float, 3>{};
    auto startLocal = std::array<float, 3>{};
    auto endLocal = std::array<float, 3>{};

    for ( size_t i = 0; i < 3; ++i ) {
        offset[i] = hull._clipMins[i] - mins[i];
        startLocal[i] = start[i] - offset[i];
        endLocal[i] = end[i] - offset[i];
    }

    trace = recursiveHullCheck( hull, hull._firstClipNode, 0.0f, 1.0f, startLocal, endLocal, trace );

    if ( trace._fraction != 1.0f ) {
        for ( size_t i = 0; i < 3; ++i ) {
            trace._endPos[i] += offset[i];
        }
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
