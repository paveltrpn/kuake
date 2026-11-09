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
find_package(nlohmann_json 3.11 REQUIRED)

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
file(GLOB_RECURSE MOD_LOG_SRC "modules/log/*.cpp" "modules/log/*.h")
add_library(log ${MOD_LOG_SRC})
target_compile_options(log PRIVATE "${CXX_STANDART}")
target_link_libraries(log
   algebra
)

# ================================
# kuake executable
# ================================
set(KUAKE_EXE tire)
add_executable(${KUAKE_EXE})
target_sources(${TIRKUAKE_EXEE_EXE} PUBLIC "kuake/main.cpp")
target_compile_features(${KUAKE_EXE} PUBLIC cxx_std_26)
target_compile_options(${TIRE_KUAKE_EXEEXE} PRIVATE "${CXX_STANDART}")
target_link_libraries(${KUAKE_EXE}
    log
    algebra
)
    
