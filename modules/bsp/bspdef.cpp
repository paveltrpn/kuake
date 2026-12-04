module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <vector>

export module bsp : bspdef;

import algebra;

namespace tire {

using namespace algebra;

// Directory entry.
// Size 8 bytes, alignment 4, trivially copyable.
export struct DEntry {
    int32_t _offset{};  // Offset to entry, in bytes, from start of file
    int32_t _size{};    // Size of entry in file, in bytes
};

// BSP file header.
// Size 124 bytes, alignment 4, trivially copyable.
export struct DHeader {
    int32_t _version{};  // Model version, must be 0x17 (23)

    DEntry _entities{};   // List of Entities
    DEntry _planes{};     // Map Planes. numplanes = size/sizeof(Plane)
    DEntry _miptex{};     // Wall Textures
    DEntry _vertices{};   // Map Vertices. numvertices = size/sizeof(Vertex)
    DEntry _visilist{};   // Leaves Visibility lists
    DEntry _nodes{};      // BSP Nodes. numnodes = size/sizeof(Node)
    DEntry _texinfo{};    // Texture Info for faces. numtexinfo = size/sizeof(TexInfo)
    DEntry _faces{};      // Faces of each surface. numfaces = size/sizeof(Face)
    DEntry _lightmaps{};  // Wall Light Maps
    DEntry _clipnodes{};  // Clip nodes, for Models. numclips = size/sizeof(ClipNode)
    DEntry _leaves{};     // BSP Leaves. numleaves = size/sizeof(Leaf)
    DEntry _lface{};      // List of Faces
    DEntry _edges{};      // Edges of faces. numedges = size/sizeof(Edge)
    DEntry _ledges{};     // List of Edges
    DEntry _models{};     // List of Models. nummodels = size/sizeof(Model)
};

export constexpr auto d_maxMapHulls = int32_t{ 4 };

export constexpr auto d_maxMapModels = int32_t{ 256 };
export constexpr auto d_maxMapBrushes = int32_t{ 4096 };
export constexpr auto d_maxMapEntities = int32_t{ 1024 };
export constexpr auto d_maxMapEntString = int32_t{ 65536 };

export constexpr auto d_maxMapPlanes = int32_t{ 32767 };
export constexpr auto d_maxMapNodes = int32_t{ 32767 };  // because negative shorts are contents
export constexpr auto d_maxMapClipNodes = int32_t{ 32767 };
// kMaxMapLeafs 80000, johnfitz -- was 8192
export constexpr auto d_maxMapVerts = int32_t{ 65535 };
export constexpr auto d_maxMapFaces = int32_t{ 65535 };
export constexpr auto d_maxMapMarkSurfaces = int32_t{ 65535 };
export constexpr auto d_maxMapTexInfo = int32_t{ 4096 };
export constexpr auto d_maxMapEdges = int32_t{ 256000 };
export constexpr auto d_maxMapSurfEdges = int32_t{ 512000 };
export constexpr auto d_maxMapTextures = int32_t{ 512 };
export constexpr auto d_maxMapMiptex = int32_t{ 0x200000 };
export constexpr auto d_maxMapLighting = int32_t{ 0x100000 };
export constexpr auto d_maxMapVisibility = int32_t{ 0x100000 };

export constexpr auto d_maxMapPortals = int32_t{ 65536 };

// key / value pair sizes

export constexpr auto d_maxKey = int32_t{ 32 };
export constexpr auto d_maxValue = int32_t{ 1024 };

//=============================================================================

export constexpr auto d_bspVersion = int32_t{ 29 };

// RMQ support (2PSB). 32bits instead of shorts for all but bbox sizes (which
// still use shorts).
export constexpr auto d_Bsp2Version2Psb = []() -> int32_t {
    return ( 'B' << 24 ) | ( 'S' << 16 ) | ( 'P' << 8 ) | '2';
}();

// BSP2 support. 32bits instead of shorts for everything (bboxes use floats).
export constexpr auto d_Bsp2VersionBsp2 = []() -> int32_t {
    return ( 'B' << 0 ) | ( 'S' << 8 ) | ( 'P' << 16 ) | ( '2' << 24 );
}();

// Quake64
export constexpr auto d_BspVersionQuake64 = []() -> int32_t {
    return ( 'Q' << 24 ) | ( '6' << 16 ) | ( '4' << 8 ) | ' ';
}();

export constexpr auto d_toolVersion = int32_t{ 2 };

export constexpr auto d_lumpEntities = int32_t{ 0 };
export constexpr auto d_lumpPlanes = int32_t{ 1 };
export constexpr auto d_lumpTextures = int32_t{ 2 };
export constexpr auto d_lumpVertexes = int32_t{ 3 };
export constexpr auto d_lumpVisibility = int32_t{ 4 };
export constexpr auto d_lumpNodes = int32_t{ 5 };
export constexpr auto d_lumpTexInfo = int32_t{ 6 };
export constexpr auto d_lumpFaces = int32_t{ 7 };
export constexpr auto d_lumpLighting = int32_t{ 8 };
export constexpr auto d_lumpClipNodes = int32_t{ 9 };
export constexpr auto d_lumpLeafs = int32_t{ 10 };
export constexpr auto d_lumpMarkSurfaces = int32_t{ 11 };
export constexpr auto d_lumpEdges = int32_t{ 12 };
export constexpr auto d_lumpSurfEdges = int32_t{ 13 };
export constexpr auto d_lumpModels = int32_t{ 14 };

export constexpr auto d_headerLumps = int32_t{ 15 };

// Sub-model with its own BSP tree, bounds and hull roots.
// Size 64 bytes, alignment 4, trivially copyable.
export struct DModel {
    vector3f _mins{};
    vector3f _maxs{};
    vector3f _origin{};
    std::array<int32_t, d_maxMapHulls> _headnode{};
    int32_t _visLeafs{};  // not including the solid leaf 0
    int32_t _firstFace{};
    int32_t _numFaces{};
};

// Texture lump directory, offsets to miptex structs.
export struct DMiptexLump {
    int32_t _numMiptex{};
    std::array<int32_t, 4> _dataOfs{};  // [nummiptex]
};

export constexpr auto d_mipLevels = int32_t{ 4 };

// Texture with four mip levels.
// Size 40 bytes, alignment 4, trivially copyable.
export struct Miptex {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    std::array<uint32_t, d_mipLevels> _offsets{};  // four mip maps stored
};

// Quake64 texture with four mip levels and a mipmap shift.
export struct Miptex64 {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    uint32_t _shift{};
    std::array<uint32_t, d_mipLevels> _offsets{};  // four mip maps stored
};

// Vertex position.
// Size 12 bytes, alignment 4, trivially copyable.
export struct DVertex {
    vector3f _point{};
};

// 0-2 are axial planes
export constexpr auto d_planeX = int32_t{ 0 };
export constexpr auto d_planeY = int32_t{ 1 };
export constexpr auto d_planeZ = int32_t{ 2 };

// 3-5 are non-axial planes snapped to the nearest
export constexpr auto d_planeAnyX = int32_t{ 3 };
export constexpr auto d_planeAnyY = int32_t{ 4 };
export constexpr auto d_planeAnyZ = int32_t{ 5 };

// Plane definition.
// Size 20 bytes, alignment 4, trivially copyable.
export struct DPlane {
    vector3f _normal{};
    float _dist{};
    int32_t _type{};  // d_planeX - d_planeAnyZ ?remove? trivial to regenerate
};

export constexpr auto d_contentsEmpty = int32_t{ -1 };
export constexpr auto d_contentsSolid = int32_t{ -2 };
export constexpr auto d_contentsWater = int32_t{ -3 };
export constexpr auto d_contentsSlime = int32_t{ -4 };
export constexpr auto d_contentsLava = int32_t{ -5 };
export constexpr auto d_contentsSky = int32_t{ -6 };
export constexpr auto d_contentsOrigin = int32_t{ -7 };  // removed at csg time
export constexpr auto d_contentsClip = int32_t{ -8 };    // changed to contents_solid

export constexpr auto d_contentsCurrent0 = int32_t{ -9 };
export constexpr auto d_contentsCurrent90 = int32_t{ -10 };
export constexpr auto d_contentsCurrent180 = int32_t{ -11 };
export constexpr auto d_contentsCurrent270 = int32_t{ -12 };
export constexpr auto d_contentsCurrentUp = int32_t{ -13 };
export constexpr auto d_contentsCurrentDown = int32_t{ -14 };

// BSP tree node, 16-bit fields.
// Size 24 bytes, alignment 4, trivially copyable.
export struct DsNode {
    int32_t _planeNum{};
    std::array<int16_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    std::array<int16_t, 3> _mins{};      // for sphere culling
    std::array<int16_t, 3> _maxs{};
    uint16_t _firstFace{};
    uint16_t _numFaces{};  // counting both sides
};

// BSP tree node, 32-bit indices and counts.
export struct Dl1Node {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    std::array<int16_t, 3> _mins{};      // for sphere culling
    std::array<int16_t, 3> _maxs{};
    uint32_t _firstFace{};
    uint32_t _numFaces{};  // counting both sides
};

// BSP tree node, 32-bit indices and counts, float bounds.
export struct Dl2Node {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are -(leafs+1), not nodes
    vector3f _mins{};                    // for sphere culling
    vector3f _maxs{};
    uint32_t _firstFace{};
    uint32_t _numFaces{};  // counting both sides
};

// Clip tree node, 16-bit children.
// Size 8 bytes, alignment 4, trivially copyable.
export struct DsClipNode {
    int32_t _planeNum{};
    std::array<int16_t, 2> _children{};  // negative numbers are contents
};

// Clip tree node, 32-bit children.
export struct DlClipNode {
    int32_t _planeNum{};
    std::array<int32_t, 2> _children{};  // negative numbers are contents
};

// Texture mapping info for a face.
// Size 40 bytes, alignment 4, trivially copyable.
export struct TexInfo {
    std::array<vector4f, 2> _vecs{};  // [s/t][xyz offset]
    int32_t _miptex{};
    int32_t _flags{};
};

export constexpr auto d_texSpecial = int32_t{ 1 };  // sky or slime, no lightmap or 256 subdivision
export constexpr auto d_texMissing = int32_t{ 2 };  // johnfitz -- this texinfo does not have a texture

// Edge, 16-bit vertex pair. Edge 0 is never used, because negative edge nums
// are used for counterclockwise use of the edge in a face.
// Size 4 bytes, alignment 2, trivially copyable.
export struct DsEdge {
    std::array<uint16_t, 2> _v{};  // vertex numbers
};

// Edge, 32-bit vertex pair.
export struct DlEdge {
    std::array<uint32_t, 2> _v{};  // vertex numbers
};

export constexpr auto d_maxLightmaps = int32_t{ 4 };

// Luxel grid size in quake world units, one lightmap sample per grid cell.
export constexpr auto d_bspLuxelSize = float{ 16.0f };

// Face, 16-bit fields.
// Size 20 bytes, alignment 4, trivially copyable.
export struct DsFace {
    int16_t _planeNum{};
    int16_t _side{};

    int32_t _firstEdge{};  // we must support > 64k edges
    int16_t _numEdges{};
    int16_t _texInfo{};

    // lighting info
    std::array<uint8_t, d_maxLightmaps> _styles{};
    int32_t _lightOffset{};  // start of [numstyles*surfsize] samples
};

// Face, 32-bit fields.
export struct DlFace {
    int32_t _planeNum{};
    int32_t _side{};

    int32_t _firstEdge{};  // we must support > 64k edges
    int32_t _numEdges{};
    int32_t _texInfo{};

    // lighting info
    std::array<uint8_t, d_maxLightmaps> _styles{};
    int32_t _lightOffset{};  // start of [numstyles*surfsize] samples
};

export constexpr auto d_ambientWater = int32_t{ 0 };
export constexpr auto d_ambientSky = int32_t{ 1 };
export constexpr auto d_ambientSlime = int32_t{ 2 };
export constexpr auto d_ambientLava = int32_t{ 3 };

export constexpr auto d_numAmbients = int32_t{ 4 };  // automatic ambient sounds

// Leaf 0 is the generic CONTENTS_SOLID leaf, used for all solid areas, all
// other leafs need visibility info.
// Size 28 bytes, alignment 4, trivially copyable.
export struct DsLeaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    std::array<int16_t, 3> _mins{};  // for frustum culling
    std::array<int16_t, 3> _maxs{};

    uint16_t _firstMarkSurface{};
    uint16_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// BSP tree leaf, 32-bit indices.
export struct Dl1Leaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    std::array<int16_t, 3> _mins{};  // for frustum culling
    std::array<int16_t, 3> _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// BSP tree leaf, 32-bit indices, float bounds.
export struct Dl2Leaf {
    int32_t _contents{};
    int32_t _visOffset{};  // -1 = no visibility info

    vector3f _mins{};  // for frustum culling
    vector3f _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// Vertex of an expanded face, position is transformed to GL orientation and
// texture coordinates are mapped from the raw quake position.
export struct BspVertex {
    vector3f _position{};
    vector2f _texCoord{};
    vector3f _normal{};
};

// Expanded face geometry, index aligned with the parsed DsFace array, faces
// that are skipped keep an empty vertex list.
export struct BspFace {
    std::vector<BspVertex> _vertices{};
    int32_t _texInfo{};
};

// Raw palettized texture, only the level 0 mip bytes are kept.
export struct BspTexture {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    std::vector<std::byte> _pixels{};
};

// Per-face lightmap block placement inside the shared lightmap atlas, index
// aligned with the expanded face geometry; entries with _lit == false use
// the shared white texel.
export struct BspLightmapBlock {
    bool _lit{ false };

    uint32_t _atlasX{};
    uint32_t _atlasY{};

    uint32_t _smax{};
    uint32_t _tmax{};

    float _minsS{};
    float _minsT{};

    int32_t _lightOffset{};
};

// Lightmap atlas computed from the parsed face geometry, RGBA pixels for
// the lightmap texture upload plus per-face block placement for the vertex
// stream.
export struct BspLightmapAtlas {
    uint32_t _width{};
    uint32_t _height{};
    std::vector<uint8_t> _pixels{};           // RGBA bytes, width * height * 4.
    std::vector<BspLightmapBlock> _blocks{};  // Index aligned with faceGeometry().
};

// Parse failure reasons of the Bsp blob loader, reported through
// bspParseErrorMessage.
export enum class BspParseError {
    //
    Success = 0,
    DataTooSmall,
    BadVersion,
    TruncatedData,
    BadLumpSize,
    BadReference,
};

// Reads one lump of T elements out of the raw BSP data blob: bounds are
// checked against the data size, the lump size must be a multiple of the
// element size and the bytes are copied into a fresh vector.
export template <typename T>
auto readLump( std::span<const std::byte> data, const DEntry& entry ) -> std::expected<std::vector<T>, BspParseError> {
    if ( ( entry._offset < 0 ) || ( entry._size < 0 ) ) {
        return std::unexpected( BspParseError::TruncatedData );
    }

    const auto offset = static_cast<size_t>( entry._offset );
    const auto size = static_cast<size_t>( entry._size );

    if ( ( offset > data.size() ) || ( size > data.size() - offset ) ) {
        return std::unexpected( BspParseError::TruncatedData );
    }

    if ( ( size % sizeof( T ) ) != 0 ) {
        return std::unexpected( BspParseError::BadLumpSize );
    }

    auto elements = std::vector<T>{};

    // Приёмник — живой и выровненный. elements.resize(...) value-инициализирует
    // элементы, время жизни объектов уже началось. memcpy в уже созданный trivially copyable объект — легальный
    // способ присвоить ему значение по битам.
    elements.resize( size / sizeof( T ) );

    if ( size > 0 ) {
        std::memcpy( elements.data(), data.data() + offset, size );
    }

    return elements;
}

// Human readable parse failure description: canonical "bsp:" wording with
// the parsed header version for the version mismatch case.
export auto bspParseErrorMessage( BspParseError error, int32_t version ) -> std::string {
    switch ( error ) {
        case BspParseError::DataTooSmall: {
            return std::format( "bsp: data too small: header requires {} bytes", sizeof( DHeader ) );
        }

        case BspParseError::BadVersion: {
            return std::format( "bsp: unsupported version: {}, expected {}", version, d_bspVersion );
        }

        case BspParseError::TruncatedData: {
            return std::format( "bsp: truncated data, lump or texture data exceeds file bounds" );
        }

        case BspParseError::BadLumpSize: {
            return std::format( "bsp: lump size is not a multiple of the element size" );
        }

        case BspParseError::BadReference: {
            return std::format( "bsp: index reference out of range" );
        }

        default: {
            return std::format( "bsp: unknown parsing error" );
        }
    }
}

}  // namespace tire
