# SPDX-License-Identifier: GPL-3.0-or-later
# CCDigitalRainScreenSaver - Copyright (c) 2026 Markus Debus

cmake_minimum_required(VERSION 3.16)
project(CCDigitalRainScreenSaver VERSION 1.4.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(CCDigitalRainScreenSaver WIN32
    src/main.cpp
    src/settings.cpp
    src/matrix_view.cpp
    src/saver.cpp
    src/config_dialog.cpp
    src/i18n.cpp
    src/CCDigitalRainScreenSaver.rc
)

target_include_directories(CCDigitalRainScreenSaver PRIVATE src)
target_compile_definitions(CCDigitalRainScreenSaver PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(CCDigitalRainScreenSaver PRIVATE d2d1 dwrite windowscodecs dwmapi comctl32 comdlg32 winmm ole32)

# A screen saver is an .exe with the extension .scr
set_target_properties(CCDigitalRainScreenSaver PROPERTIES SUFFIX ".scr")

if(MSVC)
    target_compile_options(CCDigitalRainScreenSaver PRIVATE /W4 /utf-8)
    # Embed the manifest from the .rc file only
    target_link_options(CCDigitalRainScreenSaver PRIVATE /MANIFEST:NO)
    set_property(TARGET CCDigitalRainScreenSaver PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(CCDigitalRainScreenSaver PRIVATE -Wall -Wextra)
    target_link_options(CCDigitalRainScreenSaver PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()
