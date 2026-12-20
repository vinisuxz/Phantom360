# x360.cmake - Xbox 360 (Xenon, PowerPC) build branch for OptiCraft, on xsdk.
#
# Included from the top of CMakeLists.txt when OPTICRAFT_X360 is set (the
# x360-* presets do that and also select xsdk's cmake/xsdk.cmake as the
# toolchain file). Mirrors cmake/wii.cmake: builds its own targets and the
# caller return()s, so none of the desktop SDL2/glad/OpenGL configuration runs.
#
# Targets
#   oc_bringup          (default) smoke test .xex: byte order, C++ runtime, GPU.
#                       Name becomes oc_bringup_exc with -DX360_PROBE_EXCEPTIONS=ON.
#   oc_compile_check    (-DX360_COMPILE_CHECK=ON, EXCLUDE_FROM_ALL) syntax-only pass
#                       over the shared game code with the xsdk compiler. Produces
#                       no binary: its output is the error list, which is the work
#                       list for the port. Build with `ninja -k 0 oc_compile_check`.
#
#   cmake --preset x360-bringup      (XSDK_DIR and XSDK_TOOLCHAIN in the env)
#   cmake --build --preset x360-bringup
#
# The full game needs the X360 backends listed in docs/X360_PORT.md first.

cmake_minimum_required(VERSION 3.25)

include(${CMAKE_SOURCE_DIR}/cmake/SourceSelection.cmake)

option(X360_BRINGUP "Build only the Xbox 360 toolchain smoke test instead of the game" ON)
# Exceptions are what the game's std::bad_alloc handling needs, but a
# bare-metal GCC/newlib build may not ship a working unwinder. Off for the first
# .xex; the CI builds a second one with it on, and the link says if it can't.
option(X360_PROBE_EXCEPTIONS "Probe C++ exceptions in the bring-up title" OFF)
option(X360_COMPILE_CHECK "Add the oc_compile_check target (syntax-only, shared game code)" OFF)
option(X360_LINK_PROBE "Add oc_game_probe: really compiles the shared game code and links it, to list the undefined symbols the X360 backends must provide" OFF)

if(NOT X360_BRINGUP)
    message(FATAL_ERROR
        "The full Xbox 360 game is not wired up yet: it needs the *_X360 platform "
        "backends (render, input, storage, sound, network). Use the x360-bringup "
        "preset for now; docs/X360_PORT.md lists what is missing.")
endif()

message(STATUS "Xbox 360 build: BRINGUP (toolchain smoke test only)")

# --- Bring-up title -----------------------------------------------------------
if(X360_PROBE_EXCEPTIONS)
    set(X360_BRINGUP_TARGET oc_bringup_exc)
else()
    set(X360_BRINGUP_TARGET oc_bringup)
endif()

add_executable(${X360_BRINGUP_TARGET}
    "${CMAKE_SOURCE_DIR}/src/x360/tools/X360Bringup.c"
    "${CMAKE_SOURCE_DIR}/src/x360/tools/X360CxxProbe.cpp"
)
set_target_properties(${X360_BRINGUP_TARGET} PROPERTIES
    C_STANDARD 17
    C_EXTENSIONS ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
# No -Werror: xsdk's headers have only been checked as C.
target_compile_options(${X360_BRINGUP_TARGET} PRIVATE -Wall -Wextra)
if(X360_PROBE_EXCEPTIONS)
    target_compile_definitions(${X360_BRINGUP_TARGET} PRIVATE X360_PROBE_EXCEPTIONS=1)
else()
    target_compile_options(${X360_BRINGUP_TARGET} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
endif()

xsdk_add_xex(${X360_BRINGUP_TARGET})

# --- Compile check of the shared game code ------------------------------------
if(X360_COMPILE_CHECK)
    # Shared code only: no src/platform (every backend of every console lives
    # there) and no src/external. Desktop-only sources are dropped. The
    # external/zlib and external/stb submodules must be checked out (CI clones
    # them; they are empty in a plain zip of the repository).
    file(GLOB_RECURSE X360_CHECK_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/java/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/java/*.c"
        "${CMAKE_SOURCE_DIR}/src/net/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/util/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/client/*.cpp"
    )
    # SDL_net desktop backend and the desktop stats synchronizer.
    mcbeta_exclude_sources(X360_CHECK_SOURCES "[/\\]java[/\\]JavaNetwork\\.cpp$")
    mcbeta_exclude_remote_stats_sources(X360_CHECK_SOURCES)

    add_library(oc_compile_check OBJECT EXCLUDE_FROM_ALL ${X360_CHECK_SOURCES})
    set_target_properties(oc_compile_check PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_compile_features(oc_compile_check PRIVATE cxx_std_17)
    # -fsyntax-only: parse and type-check, emit nothing. Fast, and the objects
    # are never needed.
    target_compile_options(oc_compile_check PRIVATE
        -fsyntax-only
        $<$<COMPILE_LANGUAGE:CXX>:-frtti>
        -fno-math-errno
        -fno-trapping-math
    )
    target_compile_definitions(oc_compile_check PRIVATE
        X360_PLATFORM
        OC_X360_COMPILE_CHECK=1
        MC_LOG_LEVEL=0
        # minizip's ints.h stops with "no 64-bit integer" in C++ without this one;
        # USE_FILE32API is what the Wii target defines for minizip (no fopen64 in newlib).
        HAVE_STDINT_H=1
        USE_FILE32API
        # Same console overlay the Wii/PS2 builds use, so both sides agree on the ABI.
        MBEDTLS_CONFIG_FILE="OptiCraftConsoleMbedtlsConfig.h"
    )
    target_include_directories(oc_compile_check PRIVATE
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/pc"
        "${CMAKE_SOURCE_DIR}/src/net/minecraft/src"
        "${CMAKE_SOURCE_DIR}/external/stb"
        "${CMAKE_SOURCE_DIR}/external/zlib"
        "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip"
        "${CMAKE_SOURCE_DIR}/external/mbedtls/include"
        "${CMAKE_SOURCE_DIR}/cmake/mbedtls"
    )
    message(STATUS "Xbox 360 compile check: oc_compile_check (syntax-only, shared game code)")
endif()

# --- Link probe of the shared game code ---------------------------------------
# The compile check proves the shared code parses. This one compiles it for real
# and links it with an empty main(): the linker's "undefined reference" list is
# the exact contract the X360 platform backends (render, input, storage, sound,
# network, ...) have to fulfil, and the probe is expected NOT to link until they
# exist. zlib, minizip, mbedtls and stb are not compiled in, so their symbols show
# up in the list too; the CI sorts those into a separate "dependencies" file.
if(X360_LINK_PROBE)
    # Shared game code + the shared platform layer (src/platform, src/mods), then
    # drop every foreign backend and add the *_X360.cpp ones that exist so far.
    # The undefined-symbol list therefore shrinks as backends are written.
    mcbeta_collect_common_sources(X360_PROBE_SOURCES)
    mcbeta_exclude_sources(X360_PROBE_SOURCES
        "[/\\\\](RenderAPI|RenderTerrainAPI)_(PC|GL|GX_WII|GS_PS2|CTR_3DS|PSP)\\.cpp$"
        "[/\\\\](SoundManager|StorageBackend|InputBackend|LegacyControlPromptBackend|Resources|Diagnostics|GameSettingsBackend|PlatformUserSettings|Profiler|ClientProfilerBackend|ClientPlatformPolicy|ScreenshotBackend|RenderLightingProfile|TextureResidencyPolicy|AuthBackend)_(PC|WII|PS2|3DS|PSP)\\.cpp$"
    )
    file(GLOB_RECURSE X360_BACKEND_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/platform/*_X360.cpp"
    )
    list(APPEND X360_PROBE_SOURCES ${X360_BACKEND_SOURCES})
    # Java-layer shims (File, Resource, Runtime); tools/ holds the stand-alone titles.
    file(GLOB_RECURSE X360_SHIM_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/x360/java/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/x360/java/*.c"
        "${CMAKE_SOURCE_DIR}/src/x360/lwjgl/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/x360/minecraft/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/x360/render/*.cpp"
    )
    list(APPEND X360_PROBE_SOURCES ${X360_SHIM_SOURCES})
    # zlib + minizip, built straight from the fetched tree (CI clones v1.3.1).
    # Skipped silently when external/zlib is empty, so a bare checkout still configures.
    if(EXISTS "${CMAKE_SOURCE_DIR}/external/zlib/zlib.h")
        foreach(_z IN ITEMS adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil)
            list(APPEND X360_PROBE_SOURCES "${CMAKE_SOURCE_DIR}/external/zlib/${_z}.c")
        endforeach()
        foreach(_z IN ITEMS ioapi unzip zip)
            list(APPEND X360_PROBE_SOURCES "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip/${_z}.c")
        endforeach()
    endif()
    mcbeta_exclude_sources(X360_PROBE_SOURCES "[/\\]java[/\\]JavaNetwork\\.cpp$")
    mcbeta_exclude_remote_stats_sources(X360_PROBE_SOURCES)

    add_executable(oc_game_probe EXCLUDE_FROM_ALL
        ${X360_PROBE_SOURCES}
        "${CMAKE_SOURCE_DIR}/src/x360/tools/X360ProbeMain.cpp"
    )
    set_target_properties(oc_game_probe PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_compile_features(oc_game_probe PRIVATE cxx_std_17)
    target_compile_options(oc_game_probe PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-frtti>
        -fno-math-errno
        -fno-trapping-math
    )
    target_compile_definitions(oc_game_probe PRIVATE
        X360_PLATFORM
        OC_X360_COMPILE_CHECK=1
        MC_LOG_LEVEL=0
        HAVE_STDINT_H=1
        USE_FILE32API
        MBEDTLS_CONFIG_FILE="OptiCraftConsoleMbedtlsConfig.h"
        OC_X360_SHADER_HEADER="oc_game_probe_shaders.h"
    )
    target_include_directories(oc_game_probe PRIVATE
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/pc"
        "${CMAKE_SOURCE_DIR}/src/net/minecraft/src"
        "${CMAKE_SOURCE_DIR}/external/stb"
        "${CMAKE_SOURCE_DIR}/external/zlib"
        "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip"
        "${CMAKE_SOURCE_DIR}/external/mbedtls/include"
        "${CMAKE_SOURCE_DIR}/cmake/mbedtls"
    )
    # Mbed TLS with the same console overlay the Wii/PS2 builds use.
    if(EXISTS "${CMAKE_SOURCE_DIR}/external/mbedtls/CMakeLists.txt" AND EXISTS "${CMAKE_SOURCE_DIR}/external/mbedtls/framework/CMakeLists.txt")
        set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
        set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
        set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
        set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
        set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
        add_subdirectory("${CMAKE_SOURCE_DIR}/external/mbedtls" "${CMAKE_BINARY_DIR}/mbedtls" EXCLUDE_FROM_ALL)
        foreach(_t IN ITEMS mbedcrypto mbedx509 mbedtls)
            target_compile_definitions(${_t} PRIVATE MBEDTLS_CONFIG_FILE="OptiCraftConsoleMbedtlsConfig.h")
            target_include_directories(${_t} PUBLIC "${CMAKE_SOURCE_DIR}/cmake/mbedtls")
        endforeach()
        target_link_libraries(oc_game_probe PRIVATE mbedtls mbedx509 mbedcrypto)
    endif()
    # Fixed-function stand-in shaders; xsdk writes oc_game_probe_shaders.h.
    xsdk_add_shaders(oc_game_probe
        "${CMAKE_SOURCE_DIR}/src/x360/render/shaders/uber.vert"
        "${CMAKE_SOURCE_DIR}/src/x360/render/shaders/uber.frag")
    xsdk_add_xex(oc_game_probe)
    message(STATUS "Xbox 360 link probe: oc_game_probe (expected to fail linking until the backends exist)")
endif()
