## kuake
  
`kuake` is an attempt to reimplement a Quake 1 engine in modern C++.  
  
- Full C++20 modules project.  
- libuv coroutine based wrapper as network layer.  
- Vulkan for rendering.  

## Dependencies

- CMake >= 4.0.  
- clang / clang++ with C++26 module support. Clang explicetely uses as main compiler becasue of excelent (sort of...) C++20 modules support  
- Ninja generator. Only ninja build system provides a modules cmpatibility by now.  
- Vulkan SDK.  
- Vulkan Memory Allocator.  
- glslang >= 15.0, also provides the linked targets `SPIRV`, `SPIRV-Tools`, `SPIRV-Tools-opt`, `glslang-default-resource-limits`.  
- GLFW >= 3.3.  
- libuv.  

