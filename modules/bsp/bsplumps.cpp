module;

#include <cstdint>
#include <array>
#include <expected>
#include <string>
#include <vector>
#include <format>
#include <span>
#include <cstring>

export module bsp : bsplumps;

import algebra;

import : bspdef;
import : bspheader;

namespace tire {

using namespace algebra;

// === Texture related data ===

// Texture mapping info for a face.
struct TexInfo {
    // Two vector4f rows ([s/t][xyz offset]): texture axes.
    // Each row is the texture's S or T unit vector in world space.
    // The 4th component is the projection offset.
    // So:
    // u = dot(vertex, s_vec) + s_offset,
    // v = dot(vertex, t_vec) + t_offset
    // gives texture coordinates.
    std::array<vector4f, 2> _vecs{};

    // Index into the miptex lump (the texture directory),
    // identifying which Miptex (name, size, mip offsets) this face uses.
    int32_t _miptex{};

    // surface/texture flags (e.g. sky, liquid, turbulence — engine-specific semantics).
    int32_t _flags{};
};

// Texture with four mip levels.
struct Miptex {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};

    // four mip maps stored
    std::array<uint32_t, d_mipLevels> _offsets{};
};

// Texture lump directory, offsets to miptex structs.
struct BspMiptexLump {
    int32_t _numMiptex{};

    // [nummiptex]
    std::array<int32_t, 4> _dataOfs{};
};

// Raw palettized texture data, all four mip levels are kept.
export struct BspTexture {
    // Masked '{' prefix stripped.
    std::string _name{};

    // True when the original name had that { prefix.
    // Such textures use the palette's last entry as transparent.
    bool _masked{};

    // Dimensions of mip level 0.
    // Each deeper mip level is quarter the pixels of the previous one.
    uint32_t _width{};
    uint32_t _height{};

    std::array<std::vector<std::byte>, d_mipLevels> _pixels{};
};

// === Geometry related data ===

// Vertex position.
export struct BspVertex {
    vector3f _point{};
};

// Plane definition.
export struct BspPlane {
    vector3f _normal{};
    float _dist{};
    int32_t _type{};
};

// Sub-model with its own BSP tree, bounds and hull roots.
export struct BspModel {
    vector3f _mins{};
    vector3f _maxs{};
    vector3f _origin{};
    std::array<int32_t, d_maxMapHulls> _headnode{};

    // not including the solid leaf 0
    int32_t _visLeafs{};

    int32_t _firstFace{};
    int32_t _numFaces{};
};

template <typename IT>
struct BspFace {
    IT _planeNum{};
    IT _side{};

    // we must support > 64k edges
    int32_t _firstEdge{};

    IT _numEdges{};
    IT _texInfo{};

    // lighting info
    std::array<uint8_t, d_maxLightmaps> _styles{};

    // start of [numstyles*surfsize] samples
    int32_t _lightOffset{};
};

// Vanilla 16-bit fields.
export using BspFaceShort = BspFace<int16_t>;
// 32-bit fields.
export using BspFaceInt = BspFace<int32_t>;

template <typename IT>
struct BspClipNode {
    int32_t _planeNum{};

    // negative numbers are contents
    std::array<IT, 2> _children{};
};

// Vanilla 16-bit children.
export using BspClipNodeShort = BspClipNode<uint16_t>;
// 32-bit children.
export using BspClipNodeInt = BspClipNode<uint32_t>;

// Edge, a vertex pair. Edge 0 is never used, because negative edge nums
// are used for counterclockwise use of the edge in a face.
template <typename IT>
struct BspEdge {
    // vertex numbers
    std::array<IT, 2> _v{};
};

// Vanilla edge, 16-bit vertex pair.
export using BspEdgeShort = BspEdge<uint16_t>;
// Edge, 32-bit vertex pair.
export using BspEdgeInt = BspEdge<uint32_t>;

// Leaf 0 is the generic CONTENTS_SOLID leaf, used for all solid areas, all
// other leafs need visibility info.
template <typename IT, typename BT>
struct BspLeaf {
    int32_t _contents{};

    // -1 = no visibility info
    int32_t _visOffset{};

    // for frustum culling
    BT _mins{};
    BT _maxs{};

    IT _firstMarkSurface{};
    IT _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// Vanilla.
export using BspLeafShort = BspLeaf<int16_t, vector3i16>;
// BSP tree leaf, 32-bit indices.
export using BspLeafInt = BspLeaf<int32_t, vector3i16>;
// BSP tree leaf, 32-bit indices, float bounds.
export using BspLeafIntFloat = BspLeaf<int32_t, vector3f>;

// BSP tree node.
template <typename IT, typename BT>
struct BspNode {
    int32_t _planeNum{};

    // negative numbers are -(leafs+1), not nodes
    std::array<IT, 2> _children{};

    // for sphere culling
    BT _mins{};
    BT _maxs{};

    IT _firstFace{};

    // counting both sides
    IT _numFaces{};
};

// Vanilla.
export using BspNodeShort = BspNode<int16_t, vector3i16>;
// BSP tree node, 32-bit indices and counts.
export using BspNodeInt = BspNode<int32_t, vector3i16>;
// BSP tree node, 32-bit indices and counts, float bounds.
export using BspNodeIntFloat = BspNode<int32_t, vector3f>;

// Parse failure reasons of the Bsp blob loader, reported through
// bspParseErrorMessage.
export enum class BspParseError {
    //
    SUCCESS = 0,
    DATA_TOO_SMALL,
    BAD_VERSION,
    TRUNCATED_DATA,
    BAD_LUMP_SIZE,
    BAD_REFERENCE,
};

// Reads one lump of T elements out of the raw BSP data blob: bounds are
// checked against the data size, the lump size must be a multiple of the
// element size and the bytes are copied into a fresh vector.
export template <typename T>
auto readLump( std::span<const std::byte> data, const BspLumpEntry& entry )
    -> std::expected<std::vector<T>, BspParseError> {
    if ( ( entry._offset < 0 ) || ( entry._size < 0 ) ) {
        return std::unexpected( BspParseError::TRUNCATED_DATA );
    }

    const auto offset = static_cast<size_t>( entry._offset );
    const auto size = static_cast<size_t>( entry._size );

    if ( ( offset > data.size() ) || ( size > data.size() - offset ) ) {
        return std::unexpected( BspParseError::TRUNCATED_DATA );
    }

    if ( ( size % sizeof( T ) ) != 0 ) {
        return std::unexpected( BspParseError::BAD_LUMP_SIZE );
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
        case BspParseError::DATA_TOO_SMALL: {
            return std::format( "bsp: data too small: header requires {} bytes", sizeof( BspHeader ) );
        }

        case BspParseError::BAD_VERSION: {
            return std::format( "bsp: unsupported version: {}, expected {}", version, d_bspVersion );
        }

        case BspParseError::TRUNCATED_DATA: {
            return std::format( "bsp: truncated data, lump or texture data exceeds file bounds" );
        }

        case BspParseError::BAD_LUMP_SIZE: {
            return std::format( "bsp: lump size is not a multiple of the element size" );
        }

        case BspParseError::BAD_REFERENCE: {
            return std::format( "bsp: index reference out of range" );
        }

        default: {
            return std::format( "bsp: unknown parsing error" );
        }
    }
}

}  // namespace tire
