cmake_minimum_required(VERSION 3.24)

project(WindowsCostumeTheme VERSION 1.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "Windows is the only supported target")
endif()

option(COSTUME_BUILD_TOOLS "Build the snapshot tool and the unit tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(costume_options INTERFACE)
target_compile_definitions(costume_options INTERFACE
    UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A00000C)
target_include_directories(costume_options INTERFACE src resources)
if(MSVC)
    target_compile_options(costume_options INTERFACE
        /W4 /permissive- /utf-8 /guard:cf $<$<CONFIG:Release>:/Gy /Gw>)
    target_link_options(costume_options INTERFACE
        /guard:cf /CETCOMPAT $<$<CONFIG:Release>:/OPT:REF /OPT:ICF>)
else()
    target_compile_options(costume_options INTERFACE
        -Wall -Wextra -Wno-unknown-pragmas -ffunction-sections -fdata-sections)
    target_link_options(costume_options INTERFACE
        -static -Wl,--gc-sections $<$<CONFIG:Release>:-s>)
endif()

add_library(costume_core STATIC
    src/audio/BeatTracker.cpp
    src/audio/Spectrum.cpp
    src/core/Image.cpp
    src/core/Resource.cpp
    src/core/Settings.cpp
    src/core/Strings.cpp
    src/core/Text.cpp
    src/core/UserDefaults.cpp
    src/render/Crystal.cpp
    src/render/GraphicsDevice.cpp
    src/render/MusicCard.cpp
    src/render/ParticlePool.cpp
    src/render/SceneRenderer.cpp
    src/render/ShaderCompiler.cpp
    src/render/ShapeBaker.cpp
    src/render/SnowField.cpp
    src/render/SnowLedge.cpp
    src/render/SnowPile.cpp
    src/render/Snowballs.cpp
    src/render/TextOutliner.cpp)
target_link_libraries(costume_core PUBLIC
    costume_options d3d11 dxgi dxguid dwrite windowscodecs ole32 secur32 shell32 uuid)

set_source_files_properties(resources/assets.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_SOURCE_DIR}/shaders/common.hlsli;${CMAKE_SOURCE_DIR}/shaders/scene.hlsl;${CMAKE_SOURCE_DIR}/shaders/particles.hlsl;${CMAKE_SOURCE_DIR}/shaders/snow.hlsl;${CMAKE_SOURCE_DIR}/shaders/snowmen.hlsl;${CMAKE_SOURCE_DIR}/shaders/overlay.hlsl;${CMAKE_SOURCE_DIR}/shaders/bake.hlsl;${CMAKE_SOURCE_DIR}/assets/base.jpg;${CMAKE_SOURCE_DIR}/assets/ribbons.jpg;${CMAKE_SOURCE_DIR}/assets/control.png;${CMAKE_SOURCE_DIR}/assets/orbitron.ttf;${CMAKE_SOURCE_DIR}/assets/app.png;${CMAKE_SOURCE_DIR}/assets/company.png")
set_source_files_properties(resources/app.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_SOURCE_DIR}/resources/app.ico;${CMAKE_SOURCE_DIR}/resources/app.manifest")
include_directories(${CMAKE_SOURCE_DIR})

configure_file(src/version.h.in ${CMAKE_BINARY_DIR}/generated/version.h @ONLY)

add_executable(WindowsCostumeTheme WIN32
    src/app/main.cpp
    src/app/Application.cpp
    src/app/DisplaySurface.cpp
    src/app/Timing.cpp
    src/app/WallpaperWindow.cpp
    src/audio/SoundMonitor.cpp
    src/desktop/ActivityMonitor.cpp
    src/desktop/AppWindows.cpp
    src/desktop/Autostart.cpp
    src/desktop/DesktopHost.cpp
    src/desktop/DesktopIcons.cpp
    src/desktop/Displays.cpp
    src/desktop/HotspotWindow.cpp
    src/desktop/TrayIcon.cpp
    src/media/MediaMonitor.cpp
    src/ui/Canvas.cpp
    src/ui/Controls.cpp
    src/ui/SettingsWindow.cpp
    resources/app.rc
    resources/assets.rc)
target_include_directories(WindowsCostumeTheme PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(WindowsCostumeTheme PRIVATE costume_core d2d1 dwmapi runtimeobject shcore wtsapi32 advapi32 user32 gdi32)
if(MSVC)
    # The manifest is part of the resources, a second one from the linker would conflict.
    target_link_options(WindowsCostumeTheme PRIVATE /MANIFEST:NO)
else()
    target_link_options(WindowsCostumeTheme PRIVATE -municode)
endif()

if(COSTUME_BUILD_TOOLS)
    add_executable(snapshot tools/snapshot.cpp resources/assets.rc)
    target_link_libraries(snapshot PRIVATE costume_core)
    if(MINGW)
        target_link_options(snapshot PRIVATE -mconsole)
    endif()

    if(MSVC)
        # Uses C++/WinRT, which other compilers do not provide.
        add_executable(media_probe tests/media_probe.cpp src/media/MediaMonitor.cpp)
        target_link_libraries(media_probe PRIVATE costume_core runtimeobject shcore windowsapp)
    endif()

    enable_testing()
    add_executable(unit_tests tests/unit_tests.cpp resources/assets.rc)
    target_link_libraries(unit_tests PRIVATE costume_core)
    add_test(NAME unit_tests COMMAND unit_tests)
endif()
