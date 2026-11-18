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
  cmake_parse_arguments(M "" "" "DEPS" ${ARGN})
  file(GLOB_RECURSE srcs CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/modules/${name}/*.cpp")
  add_library(${name} STATIC)
  target_sources(${name} PUBLIC
    FILE_SET CXX_MODULES TYPE CXX_MODULES
      BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/modules"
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

kuake_module(algebra)

kuake_module(io       DEPS log
                            uv
)

kuake_module(log)

kuake_module(config       DEPS log)

kuake_module(image         DEPS log
                                 algebra
)

kuake_module(event         DEPS log)

kuake_module(context       DEPS log 
                                config 
                                image 
                                vulkan
)

kuake_module(mesh         DEPS log 
                                algebra 
                                context
)

kuake_module(ui           DEPS log 
                                algebra
                                image
)

kuake_module(program      DEPS log 
                                config
                                context
                                vulkan
                                glslang
                                glslang-default-resource-limits
                                SPIRV-Tools-opt
                                SPIRV-Tools
                                SPIRV
)

kuake_module(vkresources  DEPS context
                                image
)

kuake_module(pipeline     DEPS log
                                context
                                program
                                algebra
)

kuake_module(graph        DEPS vkresources
                                pipeline
                                algebra
                                mesh
                                context
                                mdl
)

kuake_module(render       DEPS log 
                                event
                                config 
                                vulkan 
                                context 
                                program 
                                ui 
                                algebra
                                vkresources 
                                graph 
                                pipeline
)

kuake_module(pak)
kuake_module(mdl          DEPS log
                                context
                                pipeline
                                algebra
                                image
                                vkresources
)
kuake_module(level)

kuake_module(transport DEPS io
                              uv
)

kuake_module(engcontrol)

kuake_module(console)

kuake_module(client       DEPS log
                                engcontrol
                                config 
                                graph 
                                event
                                context
                                algebra
                                mesh
                                program
                                pipeline
                                render
                                glfw
                                vulkan
                                pak
                                level
                                mdl
                                image
                                io
                                transport
                                uv
)

kuake_module(server         DEPS log
                                engcontrol
                                io
                                transport
)

# =================================================
# kuake client executable
# =================================================

file(GLOB_RECURSE CLIENT_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kuake/kc/src/*.cpp")
target_sources(client PUBLIC FILE_SET CXX_MODULES TYPE CXX_MODULES
  BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/kuake/kc" FILES ${CLIENT_SRC})

add_executable(kc kuake/kc/main.cpp)
target_compile_features(kc PRIVATE cxx_std_26)
target_link_libraries(kc PRIVATE client)

# =================================================
# kuake server executable
# =================================================

file(GLOB_RECURSE SERVER_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kuake/ks/src/*.cpp")
target_sources(server PUBLIC FILE_SET CXX_MODULES TYPE CXX_MODULES
  BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/kuake/ks" FILES ${SERVER_SRC})

add_executable(ks kuake/ks/main.cpp)
target_compile_features(ks PRIVATE cxx_std_26)
target_link_libraries(ks PRIVATE server)
