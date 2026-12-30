module;

#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <cstdint>
#include <optional>
#include <span>

export module models : bspdef;

import algebra;

namespace tire {

using namespace algebra;

export constexpr auto d_maxMapHulls = int32_t{ 4 };

export constexpr auto d_maxMapModels = int32_t{ 256 };
export constexpr auto d_maxMapBrushes = int32_t{ 4096 };
export constexpr auto d_maxMapEntities = int32_t{ 1024 };
export constexpr auto d_maxMapEntString = int32_t{ 65536 };

export constexpr auto d_maxMapPlanes = int32_t{ 32767 };

// because negative shorts are contents
export constexpr auto d_maxMapNodes = int32_t{ 32767 };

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

// edicts key / value pair sizes
export constexpr auto d_maxKey = size_t{ 32 };
export constexpr auto d_maxValue = size_t{ 1024 };

// Quake 1 BSP format version.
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

// 0-2 are axial planes
export constexpr auto d_planeX = int32_t{ 0 };
export constexpr auto d_planeY = int32_t{ 1 };
export constexpr auto d_planeZ = int32_t{ 2 };

// 3-5 are non-axial planexport constexpr auto d_mipLevels = int32_t{ 4 };
// es snapped to the nearest
export constexpr auto d_planeAnyX = int32_t{ 3 };
export constexpr auto d_planeAnyY = int32_t{ 4 };
export constexpr auto d_planeAnyZ = int32_t{ 5 };

export constexpr auto d_contentsEmpty = int32_t{ -1 };
export constexpr auto d_contentsSolid = int32_t{ -2 };
export constexpr auto d_contentsWater = int32_t{ -3 };
export constexpr auto d_contentsSlime = int32_t{ -4 };
export constexpr auto d_contentsLava = int32_t{ -5 };
export constexpr auto d_contentsSky = int32_t{ -6 };

// removed at csg time
export constexpr auto d_contentsOrigin = int32_t{ -7 };

// changed to contents_solid
export constexpr auto d_contentsClip = int32_t{ -8 };

export constexpr auto d_contentsCurrent0 = int32_t{ -9 };
export constexpr auto d_contentsCurrent90 = int32_t{ -10 };
export constexpr auto d_contentsCurrent180 = int32_t{ -11 };
export constexpr auto d_contentsCurrent270 = int32_t{ -12 };
export constexpr auto d_contentsCurrentUp = int32_t{ -13 };
export constexpr auto d_contentsCurrentDown = int32_t{ -14 };

// sky or slime, no lightmap or 256 subdivision
export constexpr auto d_texSpecial = int32_t{ 1 };

// johnfitz -- this texinfo does not have a texture
export constexpr auto d_texMissing = int32_t{ 2 };

export constexpr auto d_maxLightmaps = int32_t{ 4 };

// Luxel grid size in quake world units, one lightmap sample per grid cell.
export constexpr auto d_bspLuxelSize = float{ 16.0f };

export constexpr auto d_ambientWater = int32_t{ 0 };
export constexpr auto d_ambientSky = int32_t{ 1 };
export constexpr auto d_ambientSlime = int32_t{ 2 };
export constexpr auto d_ambientLava = int32_t{ 3 };

// automatic ambient sounds
export constexpr auto d_numAmbients = int32_t{ 4 };

export constexpr auto d_mipLevels = int32_t{ 4 };

// Vertex of an expanded face, position is transformed to GL orientation and
// texture coordinates are mapped from the raw quake position, lightmap
// coordinates address the face lightmap block in the shared atlas, texture
// index addresses the bindless base texture array of BrushDrawable.
export struct BspFaceVertex {
    vector3f _position{};
    vector2f _texCoord{};
    vector3f _normal{};
    vector2f _lmCoord{};

    uint32_t _textureIndex{};
};

// Expanded face geometry baked at parse time, index aligned with the parsed
// BspFaceShort array; _vertices is a processed flat triangle list, three
// consecutive vertices per triangle, faces skipped by the parser keep an
// empty list.
export struct BspFaceGeometry {
    std::vector<BspFaceVertex> _vertices{};

    // Index into BspTexInfo array.
    int32_t _texInfo{};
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

// One parsed entity block.
// Ordered key/value pairs from one brace block.
export struct EntityRawData {
    EntityRawData() = default;

    EntityRawData( const EntityRawData& other ) = default;
    EntityRawData( EntityRawData&& other ) = default;

    auto operator=( const EntityRawData& other ) -> EntityRawData& = default;
    auto operator=( EntityRawData&& other ) -> EntityRawData& = default;

    ~EntityRawData() = default;

    // Value of the first matching key, nullopt when the key is absent.
    [[nodiscard]]
    auto getValue( std::string_view key ) const -> std::optional<std::string> {
        for ( const auto& [name, value] : _pairs ) {
            if ( name == key ) {
                return value;
            }
        }

        return std::nullopt;
    }

    [[nodiscard]]
    auto pairs() const -> std::span<const std::pair<std::string, std::string>> {
        return _pairs;
    }

    auto append( std::string key, std::string value ) -> void {
        _pairs.emplace_back( std::move( key ), std::move( value ) );
    }

private:
    std::vector<std::pair<std::string, std::string>> _pairs{};
};

}  // namespace tire
