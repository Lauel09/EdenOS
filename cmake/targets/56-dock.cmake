# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

set(_dock_hsui_lib "${EDEN_SYSROOT}/usr/lib/libHarmonyShellUI.a")
set(_dock_hsui_hdr "${EDEN_SYSROOT}/usr/include/HarmonyShellUI/HarmonyShellUI.h")

# Dock's files live only in its component Makefile; track the tree.
file(GLOB_RECURSE _dock_srcs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/CoreServices/Dock/*")
add_custom_command(
    OUTPUT "${EDEN_SYSROOT}/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    APPEND
    DEPENDS
        "${_dock_hsui_lib}"
        "${_dock_hsui_hdr}"
        ${_dock_srcs}
)
