cmake_minimum_required(VERSION 4.0)

set(CMAKE_C_COMPILER   clang)
set(CMAKE_CXX_COMPILER clang++)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(kuake LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

add_compile_options(-Wno-nullability-completeness)
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/modules")

foreach(var VULKAN_SDK VMA_DIR)
  if(DEFINED ENV{${var}} AND NOT "$ENV{${var}}" STREQUAL "")
    include_directories("$ENV{${var}}/include")
  else()
    message(SEND_ERROR "${var} is not set")
  endif()
endforeach()

find_package(glslang 15.0 REQUIRED)
find_package(glfw3 3.3 REQUIRED)

find_path(LIBUV_INCLUDE_DIR NAMES uv.h)
find_library(LIBUV_LIBRARIES NAMES uv libuv)

# =================================================
# C++20 modules helper
# =================================================
function(kuake_module name)
  cmake_parse_arguments(M "" "BASE_DIR" "DEPS" ${ARGN})
  file(GLOB_RECURSE srcs CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/${M_BASE_DIR}/${name}/*.cpp")
  add_library(${name} STATIC)
  target_sources(${name} PUBLIC
    FILE_SET CXX_MODULES TYPE CXX_MODULES
      BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/${M_BASE_DIR}"
      FILES ${srcs})
  target_compile_features(${name} PUBLIC cxx_std_26)
  if(M_DEPS)
    target_link_libraries(${name} PUBLIC ${M_DEPS})
  endif()
endfunction()

# =================================================
# Plain old cpp + h helper
# =================================================
function(kuake_plain name)
  cmake_parse_arguments(P "" "" "DEPS" ${ARGN})
  file(GLOB_RECURSE srcs CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/modules/${name}/*.cpp")
  add_library(${name} STATIC ${srcs})
  target_compile_features(${name} PUBLIC cxx_std_26)
  if(P_DEPS)
    target_link_libraries(${name} PUBLIC ${P_DEPS})
  endif()
endfunction()

# =================================================
# Define modules
# =================================================

kuake_module(algebra BASE_DIR modules)

kuake_module(common BASE_DIR modules)

kuake_module(log BASE_DIR modules
             DEPS common)

kuake_module(io       BASE_DIR modules
                      DEPS log uv
)

kuake_module(progdat BASE_DIR modules
                     DEPS common
                     log
)

kuake_module(gamelib     BASE_DIR modules
                       DEPS log
                       common
                       algebra
                       protocol
                       bsp
                       engcontrol
                       progdat
)

kuake_module(image         BASE_DIR modules
                           DEPS log
                           algebra
)

kuake_module(context       BASE_DIR modules
                           DEPS log
                           engcontrol
                           image
                           vulkan
)

kuake_module(mesh         BASE_DIR modules
                          DEPS log
                          algebra
                          context
)

kuake_module(program      BASE_DIR modules
                          DEPS log
                          engcontrol
                          context
                          vulkan
                          glslang
                          glslang-default-resource-limits
                          SPIRV-Tools-opt
                          SPIRV-Tools
                          SPIRV
)

kuake_module(vkresources  BASE_DIR modules
                          DEPS context
                          image
                          bsp
                          fileres
)

kuake_module(pipeline     BASE_DIR modules
                          DEPS log
                          context
                          program
                          algebra
)

kuake_module(graph        BASE_DIR modules
                          DEPS vkresources
                          pipeline
                          algebra
                          mesh
                          context
                          models
                          bsp
                          protocol
                          fileres
)

kuake_module(fileres BASE_DIR modules
                          DEPS log
                          image
                          common
                          progdat
)

kuake_module(protocol BASE_DIR modules
                          DEPS common
)

kuake_module(models       BASE_DIR modules
                          DEPS log
                          common
                          context
                          pipeline
                          algebra
                          image
                          vkresources
)

kuake_module(bsp BASE_DIR modules
                          DEPS log
                          common
                          engcontrol
                          context
                          image
                          pipeline
)

kuake_module(level BASE_DIR modules
                          DEPS log
                          fileres
                          models
                          graph
                          engcontrol
                          context
                          image
                          vkresources
                          pipeline
                          program
                          bsp
                          gamelib
)

kuake_module(transport BASE_DIR modules
                       DEPS io
                       common
                       time
                       log
)

kuake_module(engcontrol BASE_DIR modules)

kuake_module(time BASE_DIR modules)

kuake_module(console      BASE_DIR modules
                          DEPS log
                          algebra
                          image
                          context
                          engcontrol
                          program
                          pipeline
                          vkresources
                          vulkan
)

kuake_module(client       BASE_DIR kuake/kc
                          DEPS log
                          common
                          time
                          engcontrol
                          graph
                          context
                          algebra
                          mesh
                          program
                          pipeline
                          glfw
                          vulkan
                          fileres
                          level
                          models
                           image
                          io
                          transport
                          console
                           vkresources
                          protocol
                          bsp
)

kuake_module(server         BASE_DIR kuake/ks
                            DEPS log
                            common
                            time
                            engcontrol
                            io
                            transport
                            protocol
                            level
                            fileres
                            bsp
                            gamelib
)


# =================================================
# kuake client executable
# =================================================

add_executable(kc kuake/kc/main.cpp)
target_compile_features(kc PRIVATE cxx_std_26)
target_link_libraries(kc PRIVATE client)

# =================================================
# kuake server executable
# =================================================

add_executable(ks kuake/ks/main.cpp)
target_compile_features(ks PRIVATE cxx_std_26)
target_link_libraries(ks PRIVATE server)
