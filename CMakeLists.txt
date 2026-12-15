cmake_minimum_required(VERSION 3.24)
project(Gta6CustomRadio LANGUAGES C CXX)

# VISE SDK: installed package (CMAKE_PREFIX_PATH) or a VISE checkout (VISE_ROOT).
set(VISE_ROOT "" CACHE PATH "Path to a VISE repository checkout")
find_package(VISE 0.1 CONFIG QUIET)
if(NOT TARGET vise::sdk_cpp)
    if(NOT EXISTS "${VISE_ROOT}/sdk/include/vise_game.hpp")
        message(FATAL_ERROR "VISE SDK not found. Pass -DCMAKE_PREFIX_PATH=<sdk-install> or -DVISE_ROOT=<VISE checkout>.")
    endif()
    add_library(vise_sdk_local INTERFACE)
    target_include_directories(vise_sdk_local INTERFACE "${VISE_ROOT}/sdk/include")
    target_compile_features(vise_sdk_local INTERFACE cxx_std_20)
    add_library(vise::sdk_cpp ALIAS vise_sdk_local)
endif()

# The repo's own decoders (dr_mp3 / dr_flac / dr_wav / stb_vorbis), compiled as C.
add_library(gta6fm_decoders STATIC src/decoders_impl.c src/vorbis_impl.c)
if(MSVC)
    target_compile_options(gta6fm_decoders PRIVATE /W0)
    target_compile_definitions(gta6fm_decoders PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_library(gta6-custom-radio MODULE src/plugin.cpp src/radio_engine.cpp src/tags.cpp src/wheel_probe.cpp src/text_hook.cpp src/song_hook.cpp src/overlay.cpp src/radio_volume_hook.cpp src/ds_pad.cpp src/youtube.cpp src/wheel_stations.cpp src/wheel_feed.cpp src/wheel_logo.cpp src/logo_watch.cpp src/wheel_tray.cpp)
target_link_libraries(gta6-custom-radio PRIVATE vise::sdk_cpp gta6fm_decoders winmm winhttp ole32 gdi32 user32 windowsapp windowscodecs oleaut32 d3d11 dxgi)
target_compile_features(gta6-custom-radio PRIVATE cxx_std_20)
target_compile_definitions(gta6-custom-radio PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
set_target_properties(gta6-custom-radio PROPERTIES
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    PREFIX ""
    SUFFIX ".asi"
    MSVC_RUNTIME_LIBRARY "MultiThreaded"   # static CRT: no VC++ redist needed
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules")
set_target_properties(gta6fm_decoders PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(MSVC)
    target_compile_options(gta6-custom-radio PRIVATE /W3 /permissive- /utf-8)
endif()
