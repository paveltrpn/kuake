module;

#include <cstdint>
#include <array>
#include <expected>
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

// Vertex position.
export struct DVertex {
    vector3f _point{};
};

// Plane definition.
export struct DPlane {
    vector3f _normal{};
    float _dist{};
    int32_t _type{};
};

// Face, 16-bit fields.
export struct DsFace {
    int16_t _planeNum{};
    int16_t _side{};

    // we must support > 64k edges
    int32_t _firstEdge{};

    int16_t _numEdges{};
    int16_t _texInfo{};

    // lighting info
    std::array<uint8_t, d_maxLightmaps> _styles{};

    // start of [numstyles*surfsize] samples
    int32_t _lightOffset{};
};

// Face, 32-bit fields.
export struct DlFace {
    int32_t _planeNum{};
    int32_t _side{};

    // we must support > 64k edges
    int32_t _firstEdge{};

    int32_t _numEdges{};
    int32_t _texInfo{};

    // lighting info
    std::array<uint8_t, d_maxLightmaps> _styles{};

    // start of [numstyles*surfsize] samples
    int32_t _lightOffset{};
};

// Sub-model with its own BSP tree, bounds and hull roots.
export struct DModel {
    vector3f _mins{};
    vector3f _maxs{};
    vector3f _origin{};
    std::array<int32_t, d_maxMapHulls> _headnode{};

    // not including the solid leaf 0
    int32_t _visLeafs{};

    int32_t _firstFace{};
    int32_t _numFaces{};
};

// Texture lump directory, offsets to miptex structs.
export struct DMiptexLump {
    int32_t _numMiptex{};

    // [nummiptex]
    std::array<int32_t, 4> _dataOfs{};
};

// Texture mapping info for a face.
export struct TexInfo {
    // [s/t][xyz offset]
    std::array<vector4f, 2> _vecs{};

    int32_t _miptex{};
    int32_t _flags{};
};

// Texture with four mip levels.
export struct Miptex {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};

    // four mip maps stored
    std::array<uint32_t, d_mipLevels> _offsets{};
};

// BSP tree node, 16-bit fields.
// Size 24 bytes, alignment 4, trivially copyable.
export struct DsNode {
    int32_t _planeNum{};

    // negative numbers are -(leafs+1), not nodes
    std::array<int16_t, 2> _children{};

    // for sphere culling
    std::array<int16_t, 3> _mins{};
    std::array<int16_t, 3> _maxs{};

    uint16_t _firstFace{};

    // counting both sides
    uint16_t _numFaces{};
};

// BSP tree node, 32-bit indices and counts.
export struct Dl1Node {
    int32_t _planeNum{};

    // negative numbers are -(leafs+1), not nodes
    std::array<int32_t, 2> _children{};

    // for sphere culling
    std::array<int16_t, 3> _mins{};
    std::array<int16_t, 3> _maxs{};

    uint32_t _firstFace{};

    // counting both sides
    uint32_t _numFaces{};
};

// BSP tree node, 32-bit indices and counts, float bounds.
export struct Dl2Node {
    int32_t _planeNum{};

    // negative numbers are -(leafs+1), not nodes
    std::array<int32_t, 2> _children{};

    // for sphere culling
    vector3f _mins{};
    vector3f _maxs{};
    uint32_t _firstFace{};

    // counting both sides
    uint32_t _numFaces{};
};

// Clip tree node, 16-bit children.
// Size 8 bytes, alignment 4, trivially copyable.
export struct DsClipNode {
    int32_t _planeNum{};

    // negative numbers are contents
    std::array<int16_t, 2> _children{};
};

// Clip tree node, 32-bit children.
export struct DlClipNode {
    int32_t _planeNum{};

    // negative numbers are contents
    std::array<int32_t, 2> _children{};
};

// Edge, 16-bit vertex pair. Edge 0 is never used, because negative edge nums
// are used for counterclockwise use of the edge in a face.
// Size 4 bytes, alignment 2, trivially copyable.
export struct DsEdge {
    // vertex numbers
    std::array<uint16_t, 2> _v{};
};

// Edge, 32-bit vertex pair.
export struct DlEdge {
    // vertex numbers
    std::array<uint32_t, 2> _v{};
};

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

// Size 28 bytes, alignment 4, trivially copyable.
export struct DsLeaf {
    int32_t _contents{};

    // -1 = no visibility info
    int32_t _visOffset{};

    // for frustum culling
    std::array<int16_t, 3> _mins{};
    std::array<int16_t, 3> _maxs{};

    uint16_t _firstMarkSurface{};
    uint16_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// BSP tree leaf, 32-bit indices.
export struct Dl1Leaf {
    int32_t _contents{};

    // -1 = no visibility info
    int32_t _visOffset{};

    // for frustum culling
    std::array<int16_t, 3> _mins{};
    std::array<int16_t, 3> _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
};

// BSP tree leaf, 32-bit indices, float bounds.
export struct Dl2Leaf {
    int32_t _contents{};

    // -1 = no visibility info
    int32_t _visOffset{};

    // for frustum culling
    vector3f _mins{};
    vector3f _maxs{};

    uint32_t _firstMarkSurface{};
    uint32_t _numMarkSurfaces{};

    std::array<uint8_t, d_numAmbients> _ambientLevel{};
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
auto readLump( std::span<const std::byte> data, const BspLumpEntry& entry )
    -> std::expected<std::vector<T>, BspParseError> {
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
            return std::format( "bsp: data too small: header requires {} bytes", sizeof( BspHeader ) );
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
