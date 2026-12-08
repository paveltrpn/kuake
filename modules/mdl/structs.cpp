
module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

export module mdl : structs;

import algebra;

namespace tire {

using namespace algebra;

export constexpr auto d_mdlNameSize = size_t{ 16 };

// Magic number: "IDPO".
constexpr auto d_mdlMagic = int32_t{ ( 'O' << 24 ) + ( 'P' << 16 ) + ( 'D' << 8 ) + 'I' };

export enum class MdlSyncType : int32_t {
    SYNC = 0,
    RANDOM = 1,
};

export enum class MdlSkinType : int32_t {
    SINGLE = 0,
    GROUP = 1,
};

export enum class MdlFrameType : int32_t {
    SIMPLE = 0,
    GROUP = 1,
};

// Header flags: bits 0-7 are the id EF_* bits, HOLEY (0x4000) is the
// Ironwail/QuakeSpasm MF_HOLEY extension.
export enum class MdlFlag : int32_t {
    ROCKET = 1,
    GRENADE = 2,
    GIB = 4,
    ROTATE = 8,
    TRACER = 16,
    ZOMGIB = 32,
    TRACER2 = 64,
    TRACER3 = 128,
    HOLEY = 0x4000,
};

export struct MdlHeader {
    // magic number: "IDPO"
    int32_t _ident{};

    // version: 6
    int32_t _version{};

    // Scale and translate are needed to obtain the real vertex coordinates of the model. scale is
    // a scale factor and translate a translation vector (or the origin of the model). You have to first multiply the
    // respective value of scale with the vertex coordinate and then, add the respective value of translate to the result:
    //
    // vreal[i] = (scale[i] * vertex[i]) + translate[i];
    // where i ranges from 0 ou 2 (x, y and z coordinates).
    vector3f _scale{};
    vector3f _translate{};

    float _boundingRadius{};
    vector3f _eyePosition{};

    int32_t _numSkins{};
    int32_t _skinWidth{};
    int32_t _skinHeight{};

    int32_t _numVerts{};
    int32_t _numTris{};
    int32_t _numFrames{};

    // 0 = synchron, 1 = random
    MdlSyncType _syncType{};

    // state flag
    int32_t _flags{};
    float _size{};
};

// Skin entry: single image or animated group of images, each image is
// skinWidth * skinHeight palette indices.
export struct MdlSkin {
    // SINGLE, or GROUP (any non-zero raw type)
    MdlSkinType _type{};

    // cumulative end times, GROUP only
    std::vector<float> _intervals{};

    // 1 image SINGLE, n images GROUP
    std::vector<std::vector<std::byte>> _images{};
};

export struct MdlTexCoord {
    // vertex lies on the texture seam
    int32_t _onseam{};

    // 0 to skinwidth
    int32_t _s{};

    // 0 to skinheight
    int32_t _t{};
};

export struct MdlTriangle {
    // 0 = backface, 1 = frontface
    int32_t _facesFront{};
    vector3i _vertex{};
};

// Compressed vertex.
export struct MdlVertex {
    // vertex position, packed
    vector3u8 _v{};

    // index into the normal table
    uint8_t _normalIndex{};
};

// Simple frame.
export struct MdlSimpleFrame {
    MdlVertex _bboxMin{};
    MdlVertex _bboxMax{};

    // frame name
    std::array<char, d_mdlNameSize> _name{};

    // vertex list of the frame
    std::vector<MdlVertex> _verts{};
};

// Frame entry: single pose or animated group of poses.
export struct MdlFrame {
    // SIMPLE, or GROUP (any non-zero raw type)
    MdlFrameType _type{};

    // GROUP only
    MdlVertex _min{};
    MdlVertex _max{};
    std::vector<float> _intervals{};

    // 1 pose SIMPLE, n poses GROUP
    std::vector<MdlSimpleFrame> _frames{};
};

}  // namespace tire
