## kuake
  
`kuake` is an attempt to reimplement a Quake 1 engine in modern C++. One of goals of this project is keep code as simple as possible. I try to tame a raw Quake 1 c-lang code mess, organize a opaque objects structure, use vulkan based scene graph with visitor pattern based traversal to process and render entities. Use libuv as networking layer instead of hand written os dependent drivers. Skip all complicated optimisations and so on....
  
- Full C++20 modules project.  
- libuv coroutine based wrapper as network layer.  
- Vulkan for rendering.  

## Implemented by now
  
So far the engine implements a client/server architecture in two separate processes, parsing and loading of the game data and simple BSP + MDL rendering on top of it.  
  
- Client/server architecture: `kc` client and `ks` server as two separate processes, the client spawns the server, they communicate over TCP on localhost (libuv based transport) with a simple keepalive/signon/movement protocol, the server runs physics and player movement.  
- Data parsing and loading: `pak` archives from the `id1` directory, `bsp` maps (geometry, textures, lightmaps, entities) and `mdl` alias models (skins, animation poses).  
- Simple rendering: Vulkan scene graph with visitor traversal renders the BSP world (textured surfaces + lightmap atlas) and animated MDL models.  
- Implement a basic quake console functionality.  

## Dependencies

- CMake >= 4.0.  
- clang / clang++ with C++26 module support. Clang explicitly used as main compiler because of excellent (sort of...) C++20 modules support  
- Ninja generator. Only ninja build system provides a modules compatibility by now.  
- Vulkan SDK.  
- Vulkan Memory Allocator.  
- glslang >= 15.0, also provides the linked targets `SPIRV`, `SPIRV-Tools`, `SPIRV-Tools-opt`, `glslang-default-resource-limits`.  
- GLFW >= 3.3.  
- libuv.  
  
#### How it looks by now

![Application Screenshot](assets/how_it_looks_by_now.png)

