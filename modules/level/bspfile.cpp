module;

#include <array>
#include <cstdint>

export module level : bspfile;

namespace tire {

/* BSP tree node, 16-bit fields */
export struct DsNode {
    int32_t _planeNum{};
    std::array<int16_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    std::array<int16_t, 3> _mins{};      // for sphere culling
    std::array<int16_t, 3> _maxs{};
    uint16_t _firstFace{};
    uint16_t _numFaces{};  // counting both sides
};

/* BSP tree node, 32-bit indices and counts */
export struct Dl1Node {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    std::array<int16_t, 3> _mins{};      // for sphere culling
    std::array<int16_t, 3> _maxs{};
    uint32_t _firstFace{};
    uint32_t _numFaces{};  // counting both sides
};

/* BSP tree node, 32-bit indices and counts, float bounds */
export struct Dl2Node {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    std::array<float, 3> _mins{};        // for sphere culling
    std::array<float, 3> _maxs{};
    uint32_t _firstFace{};
    uint32_t _numFaces{};  // counting both sides
};

/* Clip tree node, 16-bit children */
export struct DsClipNode {
    int32_t _planeNum{};
    std::array<int16_t, 2> _children{};  // negative numbers are contents
};

/* Clip tree node, 32-bit children */
export struct DlClipNode {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are contents
};

/* Texture mapping info for a face */
export struct TexInfo {
    std::array<std::array<float, 4>, 2> _vecs{};  // [s/t][xyz offset]
    int32_t _miptex{};
    int32_t _flags{};
};

export constexpr auto kTexSpecial{ 1 };  // sky or slime, no lightmap or 256 subdivision
export constexpr auto kTexMissing{ 2 };  // johnfitz -- this texinfo does not have a texture

/* Edge, 16-bit vertex pair. Edge 0 is never used, because negative edge nums
   are used for counterclockwise use of the edge in a face */
export struct DsEdge {
    std::array<uint16_t, 2> _v{};  // vertex numbers
};

/* Edge, 32-bit vertex pair */
export struct DlEdge {
    std::array<uint32_t, 2> _v{};  // vertex numbers
};

export constexpr auto kMaxLightmaps{ 4 };

/* Face, 16-bit fields */
export struct DsFace {
    int16_t _planeNum{};
    int16_t _side{};

    int32_t _firstEdge{};  // we must support > 64k edges
    int16_t _numEdges{};
    int16_t _texInfo{};

    // lighting info
    std::array<uint8_t, kMaxLightmaps> _styles{};
    int32_t _lightOffset{};  // start of [numstyles*surfsize] samples
};

/* Face, 32-bit fields */
export struct DlFace {
    int32_t _planeNum{};
    int32_t _side{};

    int32_t _firstEdge{};  // we must support > 64k edges
    int32_t _numEdges{};
    int32_t _texInfo{};

    // lighting info
    std::array<uint8_t, kMaxLightmaps> _styles{};
    int32_t _lightOffset{};  // start of [numstyles*surfsize] samples
};

export constexpr auto kAmbientWater{ 0 };
export constexpr auto kAmbientSky{ 1 };
export constexpr auto kAmbientSlime{ 2 };
export constexpr auto kAmbientLava{ 3 };

export constexpr auto kNumAmbients{ 4 };  // automatic ambient sounds

/* Leaf 0 is the generic CONTENTS_SOLID leaf, used for all solid areas, all
   other leafs need visibility info */
export struct DsLeaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    std::array<int16_t, 3> _mins{};  // for frustum culling
    std::array<int16_t, 3> _maxs{};

    uint16_t _firstMarkSurface{};
    uint16_t _numMarkSurfaces{};

    std::array<uint8_t, kNumAmbients> _ambientLevel{};
};

/* BSP tree leaf, 32-bit indices */
export struct Dl1Leaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    std::array<int16_t, 3> _mins{};  // for frustum culling
    std::array<int16_t, 3> _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, kNumAmbients> _ambientLevel{};
};

/* BSP tree leaf, 32-bit indices, float bounds */
export struct Dl2Leaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    std::array<float, 3> _mins{};  // for frustum culling
    std::array<float, 3> _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, kNumAmbients> _ambientLevel{};
};

}  // namespace tire
