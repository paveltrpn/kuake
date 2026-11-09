
module;

#include <array>
#include <cstdint>
#include <vector>

export module mdl : datastructures;

namespace tire {

export inline constexpr size_t mdlNameSize{ 16 };

/* 0 = synchron, 1 = random */
export enum class MdlSyncType : std::int32_t {
    SYNC = 0,
    RANDOM = 1,
};

/* 0 = single, 1 = group */
export enum class MdlSkinType : std::int32_t {
    SINGLE = 0,
    GROUP = 1,
};

/* 0 = simple, !0 = group */
export enum class MdlFrameType : std::int32_t {
    SIMPLE = 0,
    GROUP = 1,
};

/* MDL header */
export struct MdlHeader {
    std::int32_t _ident{};    // magic number: "IDPO"
    std::int32_t _version{};  // version: 6

    std::array<float, 3> _scale{};      // scale factor
    std::array<float, 3> _translate{};  // translation vector
    float _boundingRadius{};
    std::array<float, 3> _eyePosition{};  // eyes' position

    std::int32_t _numSkins{};    // number of textures
    std::int32_t _skinWidth{};   // texture width
    std::int32_t _skinHeight{};  // texture height

    std::int32_t _numVerts{};   // number of vertices
    std::int32_t _numTris{};    // number of triangles
    std::int32_t _numFrames{};  // number of frames

    MdlSyncType _syncType{};  // 0 = synchron, 1 = random
    std::int32_t _flags{};    // state flag
    float _size{};
};

/* Skin */
export struct MdlSkin {
    MdlSkinType _group{};               // 0 = single, 1 = group
    std::vector<std::uint8_t> _data{};  // texture data
};

/* Group of pictures */
export struct MdlGroupSkin {
    MdlSkinType _group{};                            // 1 = group
    std::int32_t _nb{};                              // number of pics
    std::vector<float> _time{};                      // time duration for each pic
    std::vector<std::vector<std::uint8_t>> _data{};  // texture data
};

/* Texture coords */
export struct MdlTexCoord {
    std::int32_t _onseam{};  // vertex lies on the texture seam
    std::int32_t _s{};       // s coordinate, 0 to skinwidth
    std::int32_t _t{};       // t coordinate, 0 to skinheight
};

/* Triangle info */
export struct MdlTriangle {
    std::int32_t _facesFront{};             // 0 = backface, 1 = frontface
    std::array<std::int32_t, 3> _vertex{};  // vertex indices
};

/* Compressed vertex */
export struct MdlVertex {
    std::array<std::uint8_t, 3> _v{};  // vertex position, packed
    std::uint8_t _normalIndex{};       // index into the normal table
};

/* Simple frame */
export struct MdlSimpleFrame {
    MdlVertex _bboxMin{};                   // bounding box min
    MdlVertex _bboxMax{};                   // bounding box max
    std::array<char, mdlNameSize> _name{};  // frame name
    std::vector<MdlVertex> _verts{};        // vertex list of the frame
};

/* Model frame */
export struct MdlFrame {
    MdlFrameType _type{};     // 0 = simple, !0 = group
    MdlSimpleFrame _frame{};  // this program can't read models composed of group frames!
};

/* Group of simple frames */
export struct MdlGroupFrame {
    MdlFrameType _type{};                   // !0 = group
    std::int32_t _nb{};                     // number of frames in group
    MdlVertex _min{};                       // min pos in all simple frames
    MdlVertex _max{};                       // max pos in all simple frames
    std::vector<float> _time{};             // time duration for each frame
    std::vector<MdlSimpleFrame> _frames{};  // simple frame list
};

}  // namespace tire
