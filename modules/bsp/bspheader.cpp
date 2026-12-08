module;

#include <cstdint>

export module bsp : bspheader;

namespace tire {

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

}  // namespace tire
