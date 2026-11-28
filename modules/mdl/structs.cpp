
module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

export module mdl : structs;

namespace tire {

export constexpr auto d_mdlNameSize = size_t{ 16 };

/* magic number: "IDPO" */
constexpr auto d_mdlMagic = int32_t{ ( 'O' << 24 ) + ( 'P' << 16 ) + ( 'D' << 8 ) + 'I' };

/* 0 = synchron, 1 = random */
export enum class MdlSyncType : int32_t {
    SYNC = 0,
    RANDOM = 1,
};

/* 0 = single, 1 = group */
export enum class MdlSkinType : int32_t {
    SINGLE = 0,
    GROUP = 1,
};

/* 0 = simple, !0 = group */
export enum class MdlFrameType : int32_t {
    SIMPLE = 0,
    GROUP = 1,
};

/* Header flags: bits 0-7 are the id EF_* bits, HOLEY (0x4000) is the
   Ironwail/QuakeSpasm MF_HOLEY extension */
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

// MDL header
//
// ident is the magic number of the file. It is used to identify the file type. ident must be equal to 1330660425 or to
// the string “IDPO”. We can obtain this number with the expression (('2'<<24) + ('P'<<16) + ('D'<<8) + 'I').
//
// version is the version number of the file format and must be equal to 6.
//
// scale and translate are needed to obtain the real vertex coordinates of the model. scale is
// a scale factor and translate a translation vector (or the origin of the model). You have to first multiply the
// respective value of scale with the vertex coordinate and then, add the respective value of translate to the result:
//
// vreal[i] = (scale[i] * vertex[i]) + translate[i];
// where i ranges from 0 ou 2 (x, y and z coordinates).
//
// boundingradius is the radius of a sphere in which the whole model can fit (used for collision detection for exemple).
//
// eyeposition is... eyes' position (if the model is for a monster or other NPC). Make what you want of it.
//
// num_skins is the number of textures present in the file. skinwidth and skinheight are respectively
// the with and height of the textures. All textures must have the same size.
//
// num_verts is the number of vertices of one frame.
// num_tris is the number of triangles of the model.
// num_frames is the number of frames of the model.
export struct MdlHeader {
    int32_t _ident{};    // magic number: "IDPO"
    int32_t _version{};  // version: 6

    std::array<float, 3> _scale{};      // scale factor
    std::array<float, 3> _translate{};  // translation vector
    float _boundingRadius{};
    std::array<float, 3> _eyePosition{};  // eyes' position

    int32_t _numSkins{};    // number of textures
    int32_t _skinWidth{};   // texture width
    int32_t _skinHeight{};  // texture height

    int32_t _numVerts{};   // number of vertices
    int32_t _numTris{};    // number of triangles
    int32_t _numFrames{};  // number of frames

    MdlSyncType _syncType{};  // 0 = synchron, 1 = random
    int32_t _flags{};         // state flag
    float _size{};
};

/* Skin entry: single image or animated group of images, each image is
   skinWidth * skinHeight palette indices */
export struct MdlSkin {
    MdlSkinType _type{};                            // SINGLE, or GROUP (any non-zero raw type)
    std::vector<float> _intervals{};                // cumulative end times, GROUP only
    std::vector<std::vector<std::byte>> _images{};  // 1 image SINGLE, n images GROUP
};

/* Texture coords */
export struct MdlTexCoord {
    int32_t _onseam{};  // vertex lies on the texture seam
    int32_t _s{};       // s coordinate, 0 to skinwidth
    int32_t _t{};       // t coordinate, 0 to skinheight
};

/* Triangle info */
export struct MdlTriangle {
    int32_t _facesFront{};             // 0 = backface, 1 = frontface
    std::array<int32_t, 3> _vertex{};  // vertex indices
};

/* Compressed vertex */
export struct MdlVertex {
    std::array<uint8_t, 3> _v{};  // vertex position, packed
    uint8_t _normalIndex{};       // index into the normal table
};

/* Simple frame */
export struct MdlSimpleFrame {
    MdlVertex _bboxMin{};                   // bounding box min
    MdlVertex _bboxMax{};                   // bounding box max
    std::array<char, d_mdlNameSize> _name{};  // frame name
    std::vector<MdlVertex> _verts{};        // vertex list of the frame
};

/* Frame entry: single pose or animated group of poses */
export struct MdlFrame {
    MdlFrameType _type{};                   // SIMPLE, or GROUP (any non-zero raw type)
    MdlVertex _min{};                       // group-level bbox min, GROUP only
    MdlVertex _max{};                       // group-level bbox max, GROUP only
    std::vector<float> _intervals{};        // cumulative end times, GROUP only
    std::vector<MdlSimpleFrame> _frames{};  // 1 pose SIMPLE, n poses GROUP
};

}  // namespace tire
