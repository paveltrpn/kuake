## kuake
  
`kuake` is an attempt to reimplement a Quake 1 engine in modern C++. One of goals of this project is keep code as simple as possible. I try to tame a raw Quake 1 c-lang code mess, organize a opaque objects structure, use vulkan based scene graph with visitor pattern based traversal to process and render entities. Use libuv as networking layer instead of hand written os dependent drivers. Skip all complicated optimisations and so on....
  
- Full C++20 modules project.  
- libuv coroutine based wrapper as network layer.  
- Vulkan for rendering.  

## Dependencies

- CMake >= 4.0.  
- clang / clang++ with C++26 module support. Clang explicitly uses as main compiler because of excellent (sort of...) C++20 modules support  
- Ninja generator. Only ninja build system provides a modules compatibility by now.  
- Vulkan SDK.  
- Vulkan Memory Allocator.  
- glslang >= 15.0, also provides the linked targets `SPIRV`, `SPIRV-Tools`, `SPIRV-Tools-opt`, `glslang-default-resource-limits`.  
- GLFW >= 3.3.  
- libuv.  

