module;

#include <cstdint>

export module models : bspheader;

namespace tire {

export struct BspLumpEntry {
    // Offset to entry, in bytes, from start of file
    int32_t _offset{};

    // Size of entry in file, in bytes
    int32_t _size{};
};

export struct BspHeader {
    // Model version, must be (29)
    int32_t _version{};

    // List of Entities
    BspLumpEntry _entities{};

    // Map Planes. numplanes = size/sizeof(Plane)
    BspLumpEntry _planes{};

    // Wall Textures
    BspLumpEntry _miptex{};

    // Map Vertices. numvertices = size/sizeof(Vertex)
    BspLumpEntry _vertices{};

    // Leaves Visibility lists
    BspLumpEntry _visilist{};

    // BSP Nodes. numnodes = size/sizeof(Node)
    BspLumpEntry _nodes{};

    // Texture Info for faces. numtexinfo = size/sizeof(TexInfo)
    BspLumpEntry _texinfo{};

    // Faces of each surface. numfaces = size/sizeof(Face)
    BspLumpEntry _faces{};

    // Wall Light Maps
    BspLumpEntry _lightmaps{};

    // Clip nodes, for Models. numclips = size/sizeof(ClipNode)
    BspLumpEntry _clipnodes{};

    // BSP Leaves. numleaves = size/sizeof(Leaf)
    BspLumpEntry _leaves{};

    // List of Faces
    BspLumpEntry _lface{};

    // Edges of faces. numedges = size/sizeof(Edge)
    BspLumpEntry _edges{};

    // List of Edges
    BspLumpEntry _ledges{};

    // List of Models. nummodels = size/sizeof(Model)
    BspLumpEntry _models{};
};

}  // namespace tire
