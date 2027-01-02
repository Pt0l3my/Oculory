cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    # Static CRT: matches CommonLibSSE and SkyrimNet (its API passes std::string / std::function across the DLL edge).
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
endif()

project(Oculory VERSION 2.10.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Same dependency set Magelight UI builds CommonLibSSE-NG with (ports/commonlibsse-ng is its pinned overlay port).
find_package(directxtk CONFIG REQUIRED)
find_package(directxmath CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)
find_package(ZLIB REQUIRED)   # 2.0.3: compressed plugin records (Records.cpp)

set(PLUGIN_NAME "${PROJECT_NAME}")
set(PLUGIN_AUTHOR "Oculory contributors")
set(RC_DESCRIPTION "Oculory - SkyrimNet chat window and in-game browser")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/Migrate.cpp
    src/Config.cpp
    src/Profiles.cpp
    src/Chat.cpp
    src/UIState.cpp
    src/Browser.cpp
    src/Hall.cpp
    src/Wall.cpp
    src/Factions.cpp
    src/Meetings.cpp
    src/Jobs.cpp
    src/Store.cpp
    src/HostMagelight.cpp
    src/HostPrisma.cpp
    src/Hosts.cpp
    src/SkyNet.cpp
    src/GameCapture.cpp
    src/Input.cpp
    src/FMR.cpp
    src/Immersion.cpp
    src/Menu.cpp
    src/WorldChat.cpp
    src/Party.cpp
    src/Shop.cpp
    src/Ledger.cpp
    src/Economy.cpp
    src/Deals.cpp
    src/Lexicon.cpp
    src/Offers.cpp
    src/Whereabouts.cpp
    src/Contests.cpp
    src/Curses.cpp
    src/CurseShow.cpp
    src/Dragons.cpp
    src/Moderators.cpp
    src/Studio.cpp
    src/Activity.cpp
    src/Familiarity.cpp
    src/ModernMemes.cpp
    src/Friends.cpp
    src/Minds.cpp
    src/Notices.cpp
    src/OcEvents.cpp
    src/SnLink.cpp
    src/Typing.cpp
    src/Hotkeys.cpp
    src/Pointer.cpp
    src/Probe.cpp
    src/Reshade.cpp
    src/Pictures.cpp
    src/Flare.cpp
    src/Snap.cpp
    src/Share.cpp
    src/Emojis.cpp
    # 2.8.0: pictures out of .zip and .7z files, for many emojis at once; 7-Zip's decoder is public domain (vendor/lzma)
    src/Archive.cpp
    vendor/lzma/7zAlloc.c
    vendor/lzma/7zArcIn.c
    vendor/lzma/7zBuf.c
    vendor/lzma/7zCrc.c
    vendor/lzma/7zCrcOpt.c
    vendor/lzma/7zDec.c
    vendor/lzma/7zStream.c
    vendor/lzma/Bcj2.c
    vendor/lzma/Bra.c
    vendor/lzma/Bra86.c
    vendor/lzma/CpuArch.c
    vendor/lzma/Delta.c
    vendor/lzma/Lzma2Dec.c
    vendor/lzma/LzmaDec.c
    vendor/lzma/Ppmd7.c
    vendor/lzma/Ppmd7Dec.c
    src/PlayerSelfie.cpp
    src/Folders.cpp
    src/Eyes.cpp
    src/Poses.cpp
    src/Slate.cpp
    src/SelfieStudio.cpp
    src/Links.cpp
    src/Selfies.cpp
    src/Undress.cpp
    src/PhotoMode.cpp
    src/Records.cpp
    src/Neural.cpp
    src/Scenes.cpp
    src/OGazeLink.cpp
    src/Sandbox.cpp
    src/ShowPhone.cpp
    src/Music.cpp
    src/Media.cpp
    src/Shorts.cpp
    # 2.1.4: live device screens (src/live): the screen core (no game in it) and the game's side
    src/live/ScreenCore.cpp
    src/live/ScreenApps.cpp
    src/live/LiveScreens.cpp
    # 2.0.8: Phantasm's NR loader and library finder (MIT, vendor/phantasm-nr), for Neural.cpp
    vendor/phantasm-nr/src/NeuralInProc.cpp
    vendor/phantasm-nr/src/NeuralSource.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
)
set_source_files_properties(vendor/phantasm-nr/src/NeuralInProc.cpp vendor/phantasm-nr/src/NeuralSource.cpp
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
file(GLOB OCULORY_LZMA CONFIGURE_DEPENDS vendor/lzma/*.c)
set_source_files_properties(${OCULORY_LZMA} PROPERTIES SKIP_PRECOMPILE_HEADERS ON COMPILE_DEFINITIONS Z7_PPMD_SUPPORT)
set_source_files_properties(src/Archive.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
if(MSVC)
    set_source_files_properties(${OCULORY_LZMA} PROPERTIES COMPILE_OPTIONS "/W3")
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    src
    include/magelight
    include/prismaui
    include/skyrimnet
    include/smf
    include/phantasm
    include/stb
    include
    vendor/phantasm-nr/src/core
    vendor/lzma
)

target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

target_link_libraries(${PROJECT_NAME} PRIVATE
    CommonLibSSE::CommonLibSSE
    nlohmann_json::nlohmann_json
    ZLIB::ZLIB
    delayimp
)

# CommonLib is built VR-capable; nothing here calls OpenVR, but never let a flat install need openvr_api.dll.
target_link_options(${PROJECT_NAME} PRIVATE "/DELAYLOAD:openvr_api.dll" "/IGNORE:4199")

target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUGIN_NAME="${PLUGIN_NAME}"
    PLUGIN_AUTHOR="${PLUGIN_AUTHOR}"
    PLUGIN_VERSION="${PROJECT_VERSION}"
    PLUGIN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    PLUGIN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    PLUGIN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE   # wide-character Windows API
    _UNICODE
    _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
)

if(MSVC)
    get_filename_component(_OC_PARENT "${CMAKE_CURRENT_SOURCE_DIR}" DIRECTORY)
    file(TO_NATIVE_PATH "${_OC_PARENT}/" _OC_PAR_NATIVE)
    target_compile_options(${PROJECT_NAME} PRIVATE
        /W4 /permissive- /utf-8 /Zc:preprocessor /EHsc /wd4100
        "/d1trimfile:${_OC_PAR_NATIVE}"
    )
    target_link_options(${PROJECT_NAME} PRIVATE "/PDBALTPATH:%_PDB%")
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "${PLUGIN_NAME}"
    PREFIX ""
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# 2.0.8: OculoryNR.dll, Oculory's own DLSS NR library: Phantasm's PhantasmNRInProc.dll (vendor/phantasm-nr/nr, MIT)
# built under Oculory's name, loaded by Neural.cpp from SKSE/Plugins/Oculory. It reaches NVIDIA's NGX core by export
# name (nr/Ngx.h), so it holds none of NVIDIA's code and needs none of its SDK, only Khronos's Vulkan headers
# (vulkan/vulkan.h; Apache-2.0 or MIT), which are not in the repository: it is built only when OCULORY_NR_VULKAN names
# the folder that holds them (the CI clones Vulkan-Headers at a pinned tag). Without it Oculory builds as before and
# its neural rendering says OculoryNR.dll is not installed.
set(OCULORY_NR_VULKAN "" CACHE PATH "Folder holding Khronos's Vulkan headers (vulkan/vulkan.h), for OculoryNR.dll")
if(OCULORY_NR_VULKAN)
    add_library(OculoryNR SHARED vendor/phantasm-nr/nr/PhantasmNR.cpp vendor/phantasm-nr/nr/PhantasmNR.def)
    target_include_directories(OculoryNR PRIVATE vendor/phantasm-nr/nr vendor/phantasm-nr/src/core)
    target_include_directories(OculoryNR SYSTEM PRIVATE "${OCULORY_NR_VULKAN}")
    target_compile_definitions(OculoryNR PRIVATE NOMINMAX UNICODE _UNICODE)
    target_link_libraries(OculoryNR PRIVATE advapi32 wintrust)
    set_target_properties(OculoryNR PROPERTIES
        PREFIX ""
        OUTPUT_NAME "OculoryNR"
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
        INTERPROCEDURAL_OPTIMIZATION OFF
    )
    if(MSVC)
        target_compile_options(OculoryNR PRIVATE /W4 /permissive- /utf-8 /EHsc /external:anglebrackets /external:W0)
    endif()
endif()
