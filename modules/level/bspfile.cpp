module;

#include <array>
#include <cstdint>

export module level : bspfile;

namespace tire {

export constexpr auto kMaxMapHulls{ 4 };

export constexpr auto kMaxMapModels{ 256 };
export constexpr auto kMaxMapBrushes{ 4096 };
export constexpr auto kMaxMapEntities{ 1024 };
export constexpr auto kMaxMapEntString{ 65536 };

export constexpr auto kMaxMapPlanes{ 32767 };
export constexpr auto kMaxMapNodes{ 32767 };  // because negative shorts are contents
export constexpr auto kMaxMapClipNodes{ 32767 };
// kMaxMapLeafs 80000, johnfitz -- was 8192
export constexpr auto kMaxMapVerts{ 65535 };
export constexpr auto kMaxMapFaces{ 65535 };
export constexpr auto kMaxMapMarkSurfaces{ 65535 };
export constexpr auto kMaxMapTexInfo{ 4096 };
export constexpr auto kMaxMapEdges{ 256000 };
export constexpr auto kMaxMapSurfEdges{ 512000 };
export constexpr auto kMaxMapTextures{ 512 };
export constexpr auto kMaxMapMiptex{ 0x200000 };
export constexpr auto kMaxMapLighting{ 0x100000 };
export constexpr auto kMaxMapVisibility{ 0x100000 };

export constexpr auto kMaxMapPortals{ 65536 };

// key / value pair sizes

export constexpr auto kMaxKey{ 32 };
export constexpr auto kMaxValue{ 1024 };

//=============================================================================

export constexpr auto kBspVersion{ 29 };

/* RMQ support (2PSB). 32bits instead of shorts for all but bbox sizes (which
   still use shorts) */
export constexpr auto kBsp2Version2Psb = []() -> int32_t {
    return ( 'B' << 24 ) | ( 'S' << 16 ) | ( 'P' << 8 ) | '2';
}();

/* BSP2 support. 32bits instead of shorts for everything (bboxes use floats) */
export constexpr auto kBsp2VersionBsp2 = []() -> int32_t {
    return ( 'B' << 0 ) | ( 'S' << 8 ) | ( 'P' << 16 ) | ( '2' << 24 );
}();

// Quake64
export constexpr auto kBspVersionQuake64 = []() -> int32_t {
    return ( 'Q' << 24 ) | ( '6' << 16 ) | ( '4' << 8 ) | ' ';
}();

export constexpr auto kToolVersion{ 2 };

export constexpr auto kLumpEntities{ 0 };
export constexpr auto kLumpPlanes{ 1 };
export constexpr auto kLumpTextures{ 2 };
export constexpr auto kLumpVertexes{ 3 };
export constexpr auto kLumpVisibility{ 4 };
export constexpr auto kLumpNodes{ 5 };
export constexpr auto kLumpTexInfo{ 6 };
export constexpr auto kLumpFaces{ 7 };
export constexpr auto kLumpLighting{ 8 };
export constexpr auto kLumpClipNodes{ 9 };
export constexpr auto kLumpLeafs{ 10 };
export constexpr auto kLumpMarkSurfaces{ 11 };
export constexpr auto kLumpEdges{ 12 };
export constexpr auto kLumpSurfEdges{ 13 };
export constexpr auto kLumpModels{ 14 };

export constexpr auto kHeaderLumps{ 15 };

/* Sub-model with its own BSP tree, bounds and hull roots */
export struct DModel {
    std::array<float, 3> _mins{};
    std::array<float, 3> _maxs{};
    std::array<float, 3> _origin{};
    std::array<int32_t, kMaxMapHulls> _headnode{};
    int32_t _visLeafs{};  // not including the solid leaf 0
    int32_t _firstFace{};
    int32_t _numFaces{};
};

/* Texture lump directory, offsets to miptex structs */
export struct DMiptexLump {
    int32_t _numMiptex{};
    std::array<int32_t, 4> _dataOfs{};  // [nummiptex]
};

export constexpr auto kMipLevels{ 4 };

/* Texture with four mip levels */
export struct Miptex {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    std::array<uint32_t, kMipLevels> _offsets{};  // four mip maps stored
};

/* Quake64 texture with four mip levels and a mipmap shift */
export struct Miptex64 {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    uint32_t _shift{};
    std::array<uint32_t, kMipLevels> _offsets{};  // four mip maps stored
};

/* Vertex position */
export struct DVertex {
    std::array<float, 3> _point{};
};

// 0-2 are axial planes
export constexpr auto kPlaneX{ 0 };
export constexpr auto kPlaneY{ 1 };
export constexpr auto kPlaneZ{ 2 };

// 3-5 are non-axial planes snapped to the nearest
export constexpr auto kPlaneAnyX{ 3 };
export constexpr auto kPlaneAnyY{ 4 };
export constexpr auto kPlaneAnyZ{ 5 };

/* Plane definition */
export struct DPlane {
    std::array<float, 3> _normal{};
    float _dist{};
    int32_t _type{};  // kPlaneX - kPlaneAnyZ ?remove? trivial to regenerate
};

export constexpr auto kContentsEmpty{ -1 };
export constexpr auto kContentsSolid{ -2 };
export constexpr auto kContentsWater{ -3 };
export constexpr auto kContentsSlime{ -4 };
export constexpr auto kContentsLava{ -5 };
export constexpr auto kContentsSky{ -6 };
export constexpr auto kContentsOrigin{ -7 };  // removed at csg time
export constexpr auto kContentsClip{ -8 };    // changed to contents_solid

export constexpr auto kContentsCurrent0{ -9 };
export constexpr auto kContentsCurrent90{ -10 };
export constexpr auto kContentsCurrent180{ -11 };
export constexpr auto kContentsCurrent270{ -12 };
export constexpr auto kContentsCurrentUp{ -13 };
export constexpr auto kContentsCurrentDown{ -14 };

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
