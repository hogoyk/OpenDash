#/****************************************************************************
# Copyright (c) 2013-2014 cocos2d-x.org
# Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).
#
# https://axmol.dev/
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:

# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.

# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
# ****************************************************************************/

cmake_minimum_required(VERSION 3.20)

set(APP_NAME OpenDash)

project(${APP_NAME})

# Engine feature set, only when the engine is built from source here. AX_EXT_HINT=OFF leaves every optional
# extension out unless named: OpenDash draws its own UI and uses only imgui (debug overlay), the GUI widgets and the
# inspector. No 3D, no websocket client, no system media players / webview.
if (NOT AX_PREBUILT_DIR)
    set(AX_EXT_HINT OFF)
    foreach(_ext IMGUI GUI INSPECTOR)
        set(AX_ENABLE_EXT_${_ext} ON)
    endforeach()
    foreach(_feature 3D WEBSOCKET MSEDGE_WEBVIEW2 MFMEDIA VLC_MEDIA)
        set(AX_ENABLE_${_feature} OFF)
    endforeach()
endif()

if(XCODE)
    set(CMAKE_XCODE_GENERATE_TOP_LEVEL_PROJECT_ONLY TRUE)
endif()

set(_is_axmol_embed FALSE)
if (IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/axmol")
    set(_AX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/axmol")
    set(_is_axmol_embed TRUE)
    message(STATUS "Building isolated project: ${APP_NAME}")
else()
    set(_AX_ROOT "$ENV{AX_ROOT}")
    if(NOT (_AX_ROOT STREQUAL ""))
        file(TO_CMAKE_PATH ${_AX_ROOT} _AX_ROOT)
        message(STATUS "Using system env var _AX_ROOT=${_AX_ROOT}")
    else()
        message(FATAL_ERROR "Please run setup.ps1 add system env var 'AX_ROOT' to specific the engine root")
    endif()
endif()

set(CMAKE_MODULE_PATH ${_AX_ROOT}/cmake/Modules/)

include(AXBuildSet)

set(_AX_USE_PREBUILT FALSE)

if(NOT _is_axmol_embed)
    if ((WIN32 OR LINUX) AND DEFINED AX_PREBUILT_DIR AND IS_DIRECTORY ${_AX_ROOT}/${AX_PREBUILT_DIR})
        set(_AX_USE_PREBUILT TRUE)
    endif()
endif()

# Axmol v3+ moved the engine from core/ to axmol/ (and prefixes includes with axmol/).
# Detect the layout so this project builds against both 2.x (core/) and v3 (axmol/).
set(_AX_ENGINE_DIR "core")
if (IS_DIRECTORY "${_AX_ROOT}/axmol")
    set(_AX_ENGINE_DIR "axmol")
endif()

# Default render backend: Vulkan on every platform except Apple (which uses Metal via the
# engine's "auto" path). Only axmol v3 has AX_RENDER_API. Override with -DAX_RENDER_API=gl|vk|d3d12|d3d11.
# Android keeps the engine's "auto" default (GLES 3.0) - the most reliable backend across phones;
# pass -DAX_RENDER_API=vk (gradle: -P_1K_AX_RENDER_API=vk) to try Vulkan there.
if (_AX_ENGINE_DIR STREQUAL "axmol" AND NOT DEFINED AX_RENDER_API AND NOT APPLE AND NOT ANDROID AND NOT WASM)   # (wasm: WebGL)
    set(AX_RENDER_API "vk" CACHE STRING "axmol render backend (OpenDash default: Vulkan on non-Apple)")
    message(STATUS "OpenDash: defaulting AX_RENDER_API=vk (Vulkan)")
endif()

if (NOT _AX_USE_PREBUILT)
    add_subdirectory(${_AX_ROOT}/${_AX_ENGINE_DIR} ${ENGINE_BINARY_PATH}/axmol/core)
endif()

# The common cross-platforms source files and header files. CONFIGURE_DEPENDS: every build re-checks the globs and
# re-runs CMake (keeping the built objects) when a file was added or removed - no manual reconfigure / .cxx reset
file(GLOB_RECURSE GAME_HEADER CONFIGURE_DEPENDS
    Source/*.h Source/*.hpp
    )
file(GLOB_RECURSE GAME_SOURCE CONFIGURE_DEPENDS
    Source/*.cpp Source/*.c
    )
# GD 2.2091's object (de)serialisers ported from pseudocode (tools/gd_port_objcode.py): type-punned field access on a
# GD-layout buffer, one very large generated unit
if (MSVC)
    set_source_files_properties(Source/editor/GDObjectCode.gen.cpp Source/editor/GDObjectCode.cpp
        PROPERTIES COMPILE_OPTIONS "/bigobj")
else()
    set_source_files_properties(Source/editor/GDObjectCode.gen.cpp Source/editor/GDObjectCode.cpp
        PROPERTIES COMPILE_OPTIONS "-fno-strict-aliasing")
endif()

set(GAME_INC_DIRS
  "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)

# Axmol v3 restructured the engine (core/ -> axmol/, headers normally "axmol/2d/X.h",
# some moved/renamed). Make this project's existing 2.x-style includes resolve without
# rewriting them: a compat-shim layer (v3compat/) redirects moved/renamed headers, and the
# engine subdirs are added so bare-name includes (Director.h, AudioEngine.h, ...) resolve.
if (_AX_ENGINE_DIR STREQUAL "axmol")
    list(APPEND GAME_INC_DIRS
        "${CMAKE_CURRENT_SOURCE_DIR}/v3compat"
        "${_AX_ROOT}/axmol"
        "${_AX_ROOT}/axmol/base"
        "${_AX_ROOT}/axmol/2d"
        "${_AX_ROOT}/axmol/scene"
        "${_AX_ROOT}/axmol/platform"
        "${_AX_ROOT}/axmol/audio"
        "${_AX_ROOT}/axmol/ui"
        "${_AX_ROOT}/axmol/renderer"
        "${_AX_ROOT}/3rdparty/fmt/include"
        "${_AX_ROOT}/3rdparty/fmt/include/fmt"
    )
endif()

set(content_folder
    "${CMAKE_CURRENT_SOURCE_DIR}/Content"
    )
# the web build bundles a filtered copy (tools/make_web_content.py: -hd textures only)
if(WASM AND DEFINED OPENDASH_WEB_CONTENT)
    set(content_folder "${OPENDASH_WEB_CONTENT}")
    # NOT --preload-file'd into the link: emcc's inline file-list pre-js trips Windows Defender's ML
    # (Trojan:Script/ObfusScript.A!ml, the link fails). tools/build_web.sh packs it as pack_core (separate metadata).
    set(_APP_RES_FOLDER "")
endif()

if(APPLE)
    ax_mark_multi_resources(common_content_files RES_TO "Resources" FOLDERS ${content_folder})
elseif(WINDOWS)
    ax_mark_multi_resources(common_content_files RES_TO "Content" FOLDERS ${content_folder})
endif()

if(ANDROID)
    # the APP_NAME should match on AndroidManifest.xml
    list(APPEND GAME_SOURCE
         proj.android/app/jni/main.cpp
         )
elseif(LINUX)
    list(APPEND GAME_SOURCE
         proj.linux/main.cpp
         )
    list(APPEND GAME_SOURCE ${common_content_files})
elseif(WASM)
    list(APPEND GAME_SOURCE
         proj.wasm/main.cpp
         )
    list(APPEND GAME_SOURCE ${common_content_files})
elseif(WINDOWS)
    if(NOT WINRT)
        list(APPEND GAME_HEADER
            proj.win32/main.h
            proj.win32/resource.h
            )
        list(APPEND GAME_SOURCE
            proj.win32/main.cpp
            proj.win32/game.rc
            )
    else()
        ax_setup_winrt_sources()
    endif()
    list(APPEND GAME_SOURCE ${common_content_files})
elseif(APPLE)
    if(IOS)
        list(APPEND GAME_HEADER
             proj.ios_mac/ios/GameAppController.h
             proj.ios_mac/ios/GameViewController.h
             )

        if (TVOS)
            set(APP_UI_RES
                proj.ios_mac/ios/targets/tvos/LaunchScreenBackground.png
                proj.ios_mac/ios/targets/tvos/LaunchScreen.storyboard
                proj.ios_mac/ios/targets/tvos/Images.xcassets
                )
        else()
            set(APP_UI_RES
                proj.ios_mac/ios/targets/ios/LaunchScreenBackground.png
                proj.ios_mac/ios/targets/ios/LaunchScreen.storyboard
                proj.ios_mac/ios/targets/ios/Images.xcassets
                )
        endif()

        list(APPEND GAME_SOURCE
             proj.ios_mac/ios/main.mm
             proj.ios_mac/ios/GameAppController.mm
             proj.ios_mac/ios/GameViewController.mm
             proj.ios_mac/ios/Prefix.pch
             ${APP_UI_RES}
             )
    elseif(MACOSX)
        set(APP_UI_RES
            proj.ios_mac/mac/Icon.icns
            )
        list(APPEND GAME_SOURCE
             proj.ios_mac/mac/main.cpp
             proj.ios_mac/mac/Prefix.pch
             ${APP_UI_RES}
             )
    endif()
    list(APPEND GAME_SOURCE ${common_content_files})
endif()

# mark app complie info and libs info
set(APP_SOURCES
    ${GAME_HEADER}
    ${GAME_SOURCE}
    )
if(NOT ANDROID)
    add_executable(${APP_NAME} ${APP_SOURCES})
else()
    add_library(${APP_NAME} SHARED ${APP_SOURCES})
    # whole archive for jni when not building engine as shared libs, otherwise libaxmol.so is archived with it.
    if(NOT BUILD_SHARED_LIBS)
        target_link_libraries(${APP_NAME} -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive)
    endif()
    config_android_shared_libs("dev.axmol.lib" "${CMAKE_CURRENT_SOURCE_DIR}/proj.android/app/src")
endif()

if (NOT _AX_USE_PREBUILT)
    target_link_libraries(${APP_NAME} ${_AX_CORE_LIB})
endif()

target_include_directories(${APP_NAME} PRIVATE ${GAME_INC_DIRS})

# mark app resources, resource will be copy auto after mark
ax_setup_app_config(${APP_NAME})

if(APPLE)
    set_target_properties(${APP_NAME} PROPERTIES RESOURCE "${APP_UI_RES}")
    set_xcode_property(${APP_NAME} INSTALL_PATH "\$(LOCAL_APPS_DIR)")
    set_xcode_property(${APP_NAME} PRODUCT_BUNDLE_IDENTIFIER "com.opendash.app")

    if(MACOSX)
        set_target_properties(${APP_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/proj.ios_mac/mac/Info.plist")
    elseif(TVOS)
        set_target_properties(${APP_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/proj.ios_mac/ios/targets/tvos/Info.plist")
        set_xcode_property(${APP_NAME} ASSETCATALOG_COMPILER_APPICON_NAME "Brand Assets")
    elseif(IOS)
        set_target_properties(${APP_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/proj.ios_mac/ios/targets/ios/Info.plist")
        set_xcode_property(${APP_NAME} ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
        set_xcode_property(${APP_NAME} TARGETED_DEVICE_FAMILY "1,2")
    endif()

    # For code-signing, set the DEVELOPMENT_TEAM:
    #set_xcode_property(${APP_NAME} DEVELOPMENT_TEAM "GRLXXXX2K9")
elseif(WINDOWS)
    if(NOT _AX_USE_PREBUILT)
        ax_sync_target_dlls(${APP_NAME})
    endif()
endif()

if ((NOT APPLE) AND (NOT WINRT))
    ax_get_resource_path(APP_RES_DIR ${APP_NAME})
    ax_sync_target_res(${APP_NAME} LINK_TO ${APP_RES_DIR} FOLDERS ${content_folder} SYM_LINK 1)

    if((WINDOWS AND (NOT (CMAKE_GENERATOR MATCHES "Ninja"))))
        set_property(TARGET ${APP_NAME} PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${content_folder}")
        if(NOT DEFINED BUILD_ENGINE_DONE)
            set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ${APP_NAME})
        endif()
    endif()
elseif(WINRT)
    if(NOT DEFINED BUILD_ENGINE_DONE)
        set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ${APP_NAME})
    endif()
endif()

if (_AX_USE_PREBUILT) # support windows and linux
    use_ax_compile_define(${APP_NAME})

    include(AXLinkHelpers)
    ax_link_cxx_prebuilt(${APP_NAME} ${_AX_ROOT} ${AX_PREBUILT_DIR})
endif()

ax_setup_app_props(${APP_NAME})
# OPENDASH_ASAN=ON (MSVC): AddressSanitizer on OpenDash's own sources (use-after-free hunting; axmol stays as is)
option(OPENDASH_ASAN "AddressSanitizer for the OpenDash target (MSVC)" OFF)
if(OPENDASH_ASAN AND MSVC)
    target_compile_options(${APP_NAME} PRIVATE /fsanitize=address /Zi)
    target_compile_definitions(${APP_NAME} PRIVATE _DISABLE_VECTOR_ANNOTATION _DISABLE_STRING_ANNOTATION)   # (axmol is not instrumented)
    target_link_options(${APP_NAME} PRIVATE /INCREMENTAL:NO /DEBUG)
endif()
if(WASM)
    # no function names in the .wasm (a quarter of it: 5.9 of 24 MB, every visitor downloads them). wasm-function[N] in a
    # browser stack trace = line N of OpenDash.html.symbols, kept next to the build (tools/deploy_web.py does not publish it)
    target_link_options(${APP_NAME} PRIVATE "--emit-symbol-map")
    # wasm32's whole 4 GB for big levels (the default growth limit is 2 GB)
    target_link_options(${APP_NAME} PRIVATE "-sMAXIMUM_MEMORY=4GB")
    # (the page template is an input of the link: editing only the shell must regenerate the page)
    if(AX_WASM_SHELL_FILE)
        set_property(TARGET ${APP_NAME} APPEND PROPERTY LINK_DEPENDS "${AX_WASM_SHELL_FILE}")
    endif()
endif()