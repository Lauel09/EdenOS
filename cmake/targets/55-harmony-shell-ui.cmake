# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

if(EDEN_TARGET_ARCH STREQUAL "arm64")
    set(_harmony_theme_arch "arm64")
else()
    set(_harmony_theme_arch "amd64")
endif()
set(_harmony_theme_car "${EDEN_SYSROOT}/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car")
add_custom_command(
    OUTPUT "${_harmony_theme_car}"
    COMMAND python3 "${CMAKE_SOURCE_DIR}/tools/build-harmony-theme.py"
        --arch "${_harmony_theme_arch}"
        --sysroot "${EDEN_SYSROOT}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/tools/build-harmony-theme.py"
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/harmony-tokens.json"
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Compiling and staging HarmonyTheme.car"
)
add_custom_target(eden-harmony-theme DEPENDS "${_harmony_theme_car}")

# The component Makefile is the single source of truth for HarmonyShellUI's
# files; CMake only tracks the directory so edits and additions rebuild it.
file(GLOB_RECURSE _hsui_srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/*")
set(_hsui_lib "${EDEN_SYSROOT}/usr/lib/libHarmonyShellUI.a")
set(_hsui_hdr "${EDEN_SYSROOT}/usr/include/HarmonyShellUI/HarmonyShellUI.h")
set(_hsui_deps ${_hsui_srcs})
if(NOT EXISTS "${_eden_target_sdkroot}/usr/lib/libSystem.B.dylib")
    list(APPEND _hsui_deps eden-libraries)
endif()
if(NOT EXISTS "${EDEN_SYSROOT}/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI")
    list(APPEND _hsui_deps CoreFoundation Foundation CoreGraphics CoreText IOSurface SkyLight CoreUI)
endif()

add_custom_command(
    OUTPUT "${_hsui_lib}" "${_hsui_hdr}"
    COMMAND ${EDEN_GMAKE} -C "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI"
        "EDEN_BUILD_DIR=${EDEN_BUILD_DIR}"
        "EDEN_ARCH=${EDEN_TARGET_ARCH}"
        "HSUI_SDKROOT=${_eden_target_sdkroot}"
        "HSUI_SYSROOT=${EDEN_SYSROOT}"
        install
    DEPENDS ${_hsui_deps}
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Building and staging libHarmonyShellUI.a"
)
add_custom_target(eden-harmony-shell-ui DEPENDS "${_hsui_lib}" "${_hsui_hdr}")

# SystemUIServer's files live only in its component Makefile; track the tree.
file(GLOB_RECURSE _sui_srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/*")
add_custom_command(
    OUTPUT "${EDEN_SYSROOT}/System/Library/CoreServices/SystemUIServer"
    APPEND
    DEPENDS
        "${_hsui_lib}"
        "${_hsui_hdr}"
        ${_sui_srcs}
)
