cmake_minimum_required(VERSION 3.22)
project(AnimatedMojang VERSION 2.3.1 LANGUAGES C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "Animated Mojang is an Android arm64-v8a native mod. Configure with the Android NDK toolchain.")
endif()
if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "Only arm64-v8a is supported by the supplied Minsa binary.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MINSA_SDK_DIR "${CMAKE_SOURCE_DIR}/third_party/minsa" CACHE PATH "Minsa SDK install prefix")
find_package(Minsa CONFIG REQUIRED PATHS "${MINSA_SDK_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

find_library(ANDROID_LOG_LIBRARY log REQUIRED)
find_library(ANDROID_DL_LIBRARY dl REQUIRED)
find_library(ANDROID_EGL_LIBRARY EGL REQUIRED)
find_library(ANDROID_GLES_LIBRARY GLESv3 REQUIRED)
find_package(Threads REQUIRED)

file(GLOB_RECURSE MOD_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_library(AnimatedMojang SHARED ${MOD_SOURCES})

include(CheckIPOSupported)
check_ipo_supported(RESULT AM_IPO_OK OUTPUT AM_IPO_MSG)
if(AM_IPO_OK)
    set_property(TARGET AnimatedMojang PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

target_include_directories(AnimatedMojang PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_options(AnimatedMojang PRIVATE
    $<$<CONFIG:Release>:-O2>
    $<$<CONFIG:Release>:-DNDEBUG>
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-missing-field-initializers
)

target_link_options(AnimatedMojang PRIVATE
    -Wl,--gc-sections
    -Wl,--as-needed
    $<$<CONFIG:Release>:-Wl,--strip-all>
    -Wl,-z,relro
    -Wl,-z,now
    "-Wl,-rpath,\$ORIGIN"
)

target_link_libraries(AnimatedMojang PRIVATE
    minsa::minsa
    "${ANDROID_LOG_LIBRARY}"
    "${ANDROID_DL_LIBRARY}"
    "${ANDROID_GLES_LIBRARY}"
    "${ANDROID_EGL_LIBRARY}"
    Threads::Threads
)

set_target_properties(AnimatedMojang PROPERTIES
    OUTPUT_NAME AnimatedMojang
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
)
