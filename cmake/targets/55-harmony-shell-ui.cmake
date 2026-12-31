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
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/accents.json"
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/classic.json"
        "${CMAKE_SOURCE_DIR}/Resources/HarmonyTheme/modern.json"
    COMMENT "[EdenOS/${EDEN_TARGET_ARCH}] Compiling and staging HarmonyTheme.car"
)
add_custom_target(eden-harmony-theme DEPENDS "${_harmony_theme_car}")

set(_hsui_lib "${EDEN_SYSROOT}/usr/lib/libHarmonyShellUI.a")
set(_hsui_hdr "${EDEN_SYSROOT}/usr/include/HarmonyShellUI/HarmonyShellUI.h")
set(_hsui_deps
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/Makefile"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HarmonyShellUI.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUITheme.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUITheme.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUICanvas.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUICanvas.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUISurfaceWindow.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUISurfaceWindow.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUIControls.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUIControls.m"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUIOverlayCoordinator.h"
    "${CMAKE_SOURCE_DIR}/CoreServices/HarmonyShellUI/HSUIOverlayCoordinator.m"
)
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

add_custom_command(
    OUTPUT "${EDEN_SYSROOT}/System/Library/CoreServices/SystemUIServer"
    APPEND
    DEPENDS
        "${_hsui_lib}"
        "${_hsui_hdr}"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/main.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIAppState.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIAppState.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIClockTimer.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIClockTimer.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIMenuGrabState.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIMenuGrabState.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIStatusStrip.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/SUIStatusStrip.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIPopoverHost.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIPopoverHost.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUISoundPopover.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUISoundPopover.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIWiFiPopover.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIWiFiPopover.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIClockPopover.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIClockPopover.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIAppearancePopover.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/SystemUIServer/Popups/SUIAppearancePopover.m"
)
