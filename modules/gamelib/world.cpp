module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

export module gamelib : world;

import algebra;
import models;

namespace tire {

using namespace algebra;

// Near-side midpoint offset for the trace crossing point (world.c parity).
constexpr auto d_distEpsilon = float{ 0.03125f };

// Plane hit by a trace, unit normal and plane distance.
export struct TracePlaneSct {
    vector3f _normal{};
    float _dist{};
};

// Collision hull descriptor.
export struct HullSct {
    int32_t _firstClipNode{};

    std::span<const BspClipNodeShort> _clipNodes{};
    std::span<const BspPlane> _planes{};

    vector3f _clipMins{};
    vector3f _clipMaxs{};
};

export struct WorldVisibilitySct {
    std::span<const BspPlane> _planes{};
    std::span<const BspNodeShort> _nodes{};
    std::span<const BspLeafShort> _leaves{};
    std::span<const std::byte> _visibility{};
};

// Спускается по BSP-дереву от корня, выбирая дочерний узел по положению точки относительно разделяющей плоскости.
// Возвращает индекс содержащего точку листа или std::nullopt при некорректных данных.
export auto queryPointLeaf( const WorldVisibilitySct& world, const vector3f& point ) -> std::optional<size_t> {
    if ( world._nodes.empty() ) {
        return std::nullopt;
    }

    auto nodeIndex = size_t{};
    for ( size_t traversed{}; traversed < world._nodes.size(); ++traversed ) {
        if ( nodeIndex >= world._nodes.size() ) {
            return std::nullopt;
        }

        const auto& node = world._nodes[nodeIndex];
        if ( node._planeNum < 0 || static_cast<size_t>( node._planeNum ) >= world._planes.size() ) {
            return std::nullopt;
        }

        const auto& plane = world._planes[static_cast<size_t>( node._planeNum )];
        const auto distance = plane._normal.dot( point ) - plane._dist;
        auto child = int32_t{};
        if ( distance > 0.0f ) {
            child = node._children[0];
        } else {
            child = node._children[1];
        }

        if ( child >= 0 ) {
            nodeIndex = static_cast<size_t>( child );
            continue;
        }

        const auto leafIndex = static_cast<size_t>( -child - 1 );
        if ( leafIndex >= world._leaves.size() ) {
            return std::nullopt;
        }

        return leafIndex;
    }

    return std::nullopt;
}

// Формирует битовую PVS-маску потенциально видимых листьев, распаковывая сжатые нулевые последовательности.
// Обрабатывает нулевой лист и отсутствие данных видимости как полную видимость.
// Возвращает std::nullopt при некорректных индексах или данных.
export auto queryLeafPvs( const WorldVisibilitySct& world, size_t leafIndex ) -> std::optional<std::vector<uint8_t>> {
    if ( world._leaves.empty() || leafIndex >= world._leaves.size() ) {
        return std::nullopt;
    }

    const auto leafCount = world._leaves.size() - 1;
    const auto row = ( leafCount + 7 ) >> 3;
    auto pvs = std::vector<uint8_t>{};
    pvs.resize( row );

    const auto& leaf = world._leaves[leafIndex];
    if ( leafIndex == 0 || leaf._visOffset == -1 ) {
        std::fill( pvs.begin(), pvs.end(), uint8_t{ 0xff } );
        return pvs;
    }

    if ( leaf._visOffset < 0 ) {
        return std::nullopt;
    }

    auto input = static_cast<size_t>( leaf._visOffset );
    if ( input >= world._visibility.size() ) {
        return std::nullopt;
    }

    auto output = size_t{};
    while ( output < row ) {
        if ( input >= world._visibility.size() ) {
            return std::nullopt;
        }

        const auto value = std::to_integer<uint8_t>( world._visibility[input] );
        if ( value != 0 ) {
            pvs[output] = value;
            ++input;
            ++output;
            continue;
        }

        if ( world._visibility.size() - input < 2 ) {
            return std::nullopt;
        }

        const auto run = std::to_integer<uint8_t>( world._visibility[input + 1] );
        input += 2;
        output += std::min( static_cast<size_t>( run ), row - output );
    }

    return pvs;
}

// Result of one hull trace.
export struct TraceSct {
    bool _allSolid{ false };
    bool _startSolid{ false };
    bool _inOpen{ false };
    bool _inWater{ false };

    float _fraction{ 1.0f };

    vector3f _endPos{};

    TracePlaneSct _plane{};

    int32_t _entity{};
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

// Проверяет корневой узел халла и возвращает содержимое в заданной точке или std::nullopt при некорректных данных.
export auto queryPointContents( const HullSct& hull, const vector3f& point ) -> std::optional<int32_t> {
    if ( hull._firstClipNode >= 0 ) {
        const auto root = static_cast<size_t>( hull._firstClipNode );
        if ( root >= hull._clipNodes.size() ) {
            return std::nullopt;
        }

        const auto plane = hull._clipNodes[root]._planeNum;
        if ( plane < 0 || static_cast<size_t>( plane ) >= hull._planes.size() ) {
            return std::nullopt;
        }
    }

    return hullPointContents( hull, hull._firstClipNode, point );
}

// Recurses the clipnode tree from p1 to p2 (SV_RecursiveHullCheck parity):
// negative children are leaf contents, the crossing midpoint is offset
// d_distEpsilon into the near side and a solid impact records the plane.
// Each result carries the trace and whether recursion should continue.
auto recursiveHullCheck( const HullSct& hull, int32_t num, float p1f, float p2f, const vector3f& p1, const vector3f& p2,
                         TraceSct trace ) -> std::pair<TraceSct, bool> {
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

        return { trace, true };  // Hit the empty (or solid) leaf side.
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
    const auto nearResult =
        recursiveHullCheck( hull, node._children[static_cast<size_t>( side )], p1f, midf, p1, mid, trace );

    if ( !nearResult.second ) {
        return nearResult;
    }

    trace = nearResult.first;

    // Pass the plane when the far side is not solid at the crossing point.
    if ( hullPointContents( hull, node._children[static_cast<size_t>( side ^ 1 )], mid ) != d_contentsSolid ) {
        return recursiveHullCheck( hull, node._children[static_cast<size_t>( side ^ 1 )], midf, p2f, mid, p2, trace );
    }

    // The other side of the node is solid: this is the impact point.
    if ( trace._allSolid ) {
        return { trace, false };  // Never got out of the solid area.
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

            return { trace, false };
        }

        midf = p1f + ( ( p2f - p1f ) * frac );

        mid = p1 + ( ( p2 - p1 ) * frac );
    }

    trace._fraction = midf;
    trace._endPos = mid;

    return { trace, false };
}

// Трассирует отрезок через халл, смещая его концы в локальное пространство халла.
// Корректирует конечную точку и долю пройденного пути при столкновении или старте в твёрдой области.
auto traceHull( const HullSct& hull, const vector3f& start, const vector3f& end, const vector3f& offset ) -> TraceSct {
    auto trace = TraceSct{};
    trace._allSolid = true;
    trace._endPos = end;

    const auto startLocal = start - offset;
    const auto endLocal = end - offset;

    const auto checkResult = recursiveHullCheck( hull, hull._firstClipNode, 0.0f, 1.0f, startLocal, endLocal, trace );
    trace = checkResult.first;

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

// Traces a box through the hull (SV_ClipMoveToEntity parity): both
// endpoints are shifted by the hull size offset (hull clip_mins minus the
// traced box mins, zero for the standing player box against hull 1). A
// pass-through trace reports the full endpoint, an impact reports the
// crossing point shifted back to world space.
export auto traceBox( const HullSct& hull, const vector3f& start, const vector3f& mins, const vector3f& maxs,
                      const vector3f& end ) -> TraceSct {
    (void)maxs;

    return traceHull( hull, start, end, hull._clipMins - mins );
}

// Трассирует бокс через брашевую модель, выбирая халл по его ширине и учитывая положение сущности.
// Возвращает std::nullopt при некорректном корневом узле выбранного халла.
export auto traceBrushModel( const BspModel& model, std::span<const BspClipNodeShort> clipNodes,
                             std::span<const BspPlane> planes, const vector3f& entityOrigin, const vector3f& mins,
                             const vector3f& maxs, const vector3f& start, const vector3f& end )
    -> std::optional<TraceSct> {
    const auto width = maxs[0] - mins[0];
    auto hullIndex = int32_t{ 2 };

    if ( width < 3.0f ) {
        hullIndex = 0;
    } else if ( width <= 32.0f ) {
        hullIndex = 1;
    }

    auto hull = HullSct{
        ._firstClipNode = model._headnode[static_cast<size_t>( hullIndex )],
        ._clipNodes = clipNodes,
        ._planes = planes,
        ._clipMins = {},
        ._clipMaxs = {},
    };

    if ( hullIndex == 1 ) {
        hull._clipMins = { -16.0f, -16.0f, -24.0f };
        hull._clipMaxs = { 16.0f, 16.0f, 32.0f };
    } else if ( hullIndex == 2 ) {
        hull._clipMins = { -32.0f, -32.0f, -24.0f };
        hull._clipMaxs = { 32.0f, 32.0f, 64.0f };
    }

    if ( hull._firstClipNode >= 0 && static_cast<size_t>( hull._firstClipNode ) >= clipNodes.size() ) {
        return std::nullopt;
    }

    const auto offset = entityOrigin + hull._clipMins - mins;

    return traceHull( hull, start, end, offset );
}

// Строит халл из габаритов сущности, расширенных размерами движущегося бокса.
// Трассирует через него заданный отрезок с учётом положения сущности.
export auto traceEntityBox( const vector3f& entityOrigin, const vector3f& entityMins, const vector3f& entityMaxs,
                            const vector3f& mins, const vector3f& maxs, const vector3f& start, const vector3f& end )
    -> TraceSct {
    const auto hullMins = entityMins - maxs;
    const auto hullMaxs = entityMaxs - mins;

    auto clipNodes = std::array<BspClipNodeShort, 6>{};
    auto planes = std::array<BspPlane, 6>{};

    for ( size_t i{}; i < clipNodes.size(); ++i ) {
        const auto axis = i / 2;
        const auto side = i & 1U;
        const auto oppositeSide = side ^ 1U;

        clipNodes[i]._planeNum = static_cast<int32_t>( i );
        clipNodes[i]._children[side] = static_cast<int16_t>( d_contentsEmpty );

        if ( i + 1 < clipNodes.size() ) {
            clipNodes[i]._children[oppositeSide] = static_cast<int16_t>( i + 1 );
        } else {
            clipNodes[i]._children[oppositeSide] = static_cast<int16_t>( d_contentsSolid );
        }

        planes[i]._type = static_cast<int32_t>( axis );
        planes[i]._normal[axis] = 1.0f;
    }

    planes[0]._dist = hullMaxs[0];
    planes[1]._dist = hullMins[0];
    planes[2]._dist = hullMaxs[1];
    planes[3]._dist = hullMins[1];
    planes[4]._dist = hullMaxs[2];
    planes[5]._dist = hullMins[2];

    const auto hull = HullSct{
        ._firstClipNode = 0,
        ._clipNodes = clipNodes,
        ._planes = planes,
        ._clipMins = hullMins,
        ._clipMaxs = hullMaxs,
    };

    return traceHull( hull, start, end, entityOrigin );
}

}  // namespace tire
