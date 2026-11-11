cmake_minimum_required(VERSION 4.4)

set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)

project(kuake)

include_directories("modules")

set(CMAKE_BUILD_TYPE Debug)
set(CMAKE_EXPORT_COMPILE_COMMANDS true)
set(CXX_STANDART -std=c++26)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wno-nullability-completeness)

if (DEFINED ENV{VULKAN_SDK} AND NOT "$ENV{VULKAN_SDK}" STREQUAL "")
    message( "VULKAN_SDK is set to $ENV{VULKAN_SDK}")
    include_directories($ENV{VULKAN_SDK}/include)
else()
    message(SEND_ERROR "VULKAN_SDK is not set")
endif()

if (DEFINED ENV{VMA_DIR} AND NOT "$ENV{VMA_DIR}" STREQUAL "")
    message( "VMA_DIR is set to $ENV{VMA_DIR}")
    include_directories($ENV{VMA_DIR}/include)
else()
    message(SEND_ERROR "VMA_DIR is not set")
endif()

find_package(glslang 15.0 REQUIRED)
find_package(glfw3 3.3 REQUIRED)

# ================================
# Module algebra
# ================================
file(GLOB_RECURSE MOD_ALGEBRA_SRC "modules/algebra/*.h")
add_library(algebra ${MOD_ALGEBRA_SRC})
target_compile_options(algebra PRIVATE "${CXX_STANDART}")
set_target_properties(algebra PROPERTIES LINKER_LANGUAGE CXX)

# ================================
# Module log
# ================================
file(GLOB MOD_LOG_SRC "modules/log/*.cpp")
add_library(log)
target_sources(log
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_LOG_SRC}
)
target_compile_features(log PUBLIC cxx_std_26)
target_compile_options(log PRIVATE "${CXX_STANDART}")

# ================================
# Module config
# ================================
file(GLOB MOD_CONFIG_SRC modules/config/*.cpp)
add_library(config)
target_sources(config
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_CONFIG_SRC}
)
target_compile_features(config PUBLIC cxx_std_26)
target_compile_options(config PRIVATE "${CXX_STANDART}")
target_include_directories(config PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/json/include
)
target_link_libraries(config log)

# ================================
# Module pak
# ================================
file(GLOB MOD_PAK_SRC modules/pak/*.cpp)
add_library(pak)
target_sources(pak
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_PAK_SRC}
)
target_compile_features(pak PUBLIC cxx_std_26)
target_compile_options(pak PRIVATE "${CXX_STANDART}")

# ================================
# Module mesh
# ================================
file(GLOB MOD_MESH_SRC modules/mesh/*.cpp)
add_library(mesh)
target_sources(mesh
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_MESH_SRC}
)
target_compile_features(mesh PUBLIC cxx_std_26)
target_compile_options(mesh PRIVATE "${CXX_STANDART}")
target_link_libraries(mesh
   algebra
   log
   context
)

# ================================
# Module context
# ================================
file(GLOB_RECURSE MOD_CONTEXT_SRC "modules/context/*.cpp" "src/context/*.h")
add_library(context ${MOD_CONTEXT_SRC})
target_compile_options(context PRIVATE "${CXX_STANDART}")
target_link_libraries(context
    vulkan
    config
    image
    log
)

# ================================
# Module ui
# ================================
file(GLOB MOD_UI_SRC modules/ui/*.cpp)
add_library(ui)
target_sources(ui
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_UI_SRC}
)
target_compile_features(ui PUBLIC cxx_std_26)
target_compile_options(ui PRIVATE "${CXX_STANDART}")
target_link_libraries(ui log algebra image)

# ================================
# Module render
# ================================
file(GLOB_RECURSE MOD_RENDER_SRC "modules/render/*.cpp" "modules/render/*.h")
add_library(render ${MOD_RENDER_SRC})
target_compile_options(render PRIVATE "${CXX_STANDART}")
target_link_libraries(render
    log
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

# ================================
# Module image
# ================================
file(GLOB_RECURSE MOD_IMAGE_SRC "modules/image/*.cpp" "modules/image/*.h")
add_library(image ${MOD_IMAGE_SRC})
target_compile_options(image PRIVATE "${CXX_STANDART}")
target_link_libraries(image
    log
)

# ================================
# Module event
# ================================
file(GLOB_RECURSE MOD_EVENT_SRC "modules/event/*.cpp" "modules/event/*.h")
add_library(event ${MOD_EVENT_SRC})
target_compile_options(event PRIVATE "${CXX_STANDART}")
target_link_libraries(event
    log
)

# ================================
# Module program
# ================================
file(GLOB MOD_PROGRAM_SRC  modules/program/*.cpp )
add_library(program)
target_sources(program
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_PROGRAM_SRC}
)
target_compile_features(program PUBLIC cxx_std_26)
target_link_libraries(program
    log
    config
    context
    vulkan
    glslang
    glslang-default-resource-limits
    SPIRV-Tools-opt
    SPIRV-Tools
    SPIRV-Tools-diff
    SPIRV-Tools-link
    SPIRV-Tools-lint
    SPIRV-Tools-reduce
    SPIRV
)

# ================================
# Module vkresources
# ================================
file(GLOB MOD_VKRESOURCES_SRC  modules/vkresources/*.cpp )
add_library(vkresources)
target_sources(vkresources
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_VKRESOURCES_SRC}
)
target_compile_features(vkresources PUBLIC cxx_std_26)
target_link_libraries(vkresources
    context
)

# ================================
# Module pipeline
# ================================
file(GLOB MOD_PIPELINE_SRC  modules/pipeline/*.cpp )
add_library(pipeline)
target_sources(pipeline
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_PIPELINE_SRC}
)
target_compile_features(pipeline PUBLIC cxx_std_26)
target_link_libraries(pipeline
    log
    context
    program
)

# ================================
# Module graph
# ================================
file(GLOB MOD_GRAPH_SRC  modules/graph/*.cpp )
add_library(graph)
target_sources(graph
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_GRAPH_SRC}
)
target_compile_features(graph PUBLIC cxx_std_26)
target_link_libraries(graph
    vkresources
)

# ================================
# Module mdl
# ================================
file(GLOB MOD_MDL_SRC modules/mdl/*.cpp)
add_library(mdl)
target_sources(mdl
  PUBLIC
    FILE_SET CXX_MODULES FILES
    ${MOD_MDL_SRC}
)
target_compile_features(mdl PUBLIC cxx_std_26)
target_compile_options(mdl PRIVATE "${CXX_STANDART}")

# ================================
# Module barewindow
# ================================
file(GLOB_RECURSE EXE_BAREWINDOW_SRC "kuake/src/*.cpp")
add_library(barewindow)
target_sources(barewindow
    PUBLIC
    FILE_SET CXX_MODULES
    FILES ${EXE_BAREWINDOW_SRC}
)
target_compile_features(barewindow PUBLIC cxx_std_26)
target_link_libraries(barewindow
    log
    config
    graph
    event
    context
    algebra
    render
    glfw
    vulkan
    pak
)

# ================================
# kuake executable
# ================================
set(KUAKE_EXE kuake)
add_executable(${KUAKE_EXE})
target_sources(${KUAKE_EXE} PUBLIC "kuake/main.cpp")
target_compile_features(${KUAKE_EXE} PUBLIC cxx_std_26)
target_compile_options(${KUAKE_EXE} PRIVATE "${CXX_STANDART}")
target_link_libraries(${KUAKE_EXE}
    barewindow
)

