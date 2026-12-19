# x360.cmake - Xbox 360 (Xenon, PowerPC) build branch for OptiCraft, on xsdk.
#
# Included from the top of CMakeLists.txt when OPTICRAFT_X360 is set (the
# x360-* presets do that and also select xsdk's cmake/xsdk.cmake as the
# toolchain file). Mirrors cmake/wii.cmake: builds its own target and the caller
# return()s, so none of the desktop SDL2/glad/OpenGL configuration runs.
#
# Today only the bring-up target exists. It proves, on the console and in this
# order, that: the xsdk toolchain links a title that mixes C and C++; the byte
# order is what the port assumes (big-endian); the C++ runtime works (STL,
# new/delete, optionally exceptions); and the GPU/display come up. The full game
# needs the X360 backends listed in docs/X360_PORT.md first.
#
#   cmake --preset x360-bringup      (XSDK_DIR and XSDK_TOOLCHAIN in the env)
#   cmake --build --preset x360-bringup
#
# Output: build/x360-bringup/oc_bringup.xex (its log is oc_bringup.log, beside it
# on the console).

cmake_minimum_required(VERSION 3.25)

option(X360_BRINGUP "Build only the Xbox 360 toolchain smoke test instead of the game" ON)
# Exceptions are what the game's std::bad_alloc handling needs, but a
# bare-metal GCC/newlib build may not ship a working unwinder. Off for the first
# .xex; turn it on once the plain bring-up runs, and the link says if it can't.
option(X360_PROBE_EXCEPTIONS "Probe C++ exceptions in the bring-up title" OFF)

if(NOT X360_BRINGUP)
    message(FATAL_ERROR
        "The full Xbox 360 game is not wired up yet: it needs the *_X360 platform "
        "backends (render, input, storage, sound, network). Use the x360-bringup "
        "preset for now; docs/X360_PORT.md lists what is missing.")
endif()

message(STATUS "Xbox 360 build: BRINGUP (toolchain smoke test only)")

add_executable(oc_bringup
    "${CMAKE_SOURCE_DIR}/src/x360/tools/X360Bringup.c"
    "${CMAKE_SOURCE_DIR}/src/x360/tools/X360CxxProbe.cpp"
)
set_target_properties(oc_bringup PROPERTIES
    C_STANDARD 17
    C_EXTENSIONS ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
# No -Werror: xsdk's headers have only been checked as C.
target_compile_options(oc_bringup PRIVATE -Wall -Wextra)
if(X360_PROBE_EXCEPTIONS)
    target_compile_definitions(oc_bringup PRIVATE X360_PROBE_EXCEPTIONS=1)
else()
    target_compile_options(oc_bringup PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
endif()

xsdk_add_xex(oc_bringup)
