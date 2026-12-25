# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

set(_dock_hsui_lib "${EDEN_SYSROOT}/usr/lib/libHarmonyShellUI.a")
set(_dock_hsui_hdr "${EDEN_SYSROOT}/usr/include/HarmonyShellUI/HarmonyShellUI.h")

add_custom_command(
    OUTPUT "${EDEN_SYSROOT}/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    APPEND
    DEPENDS
        "${_dock_hsui_lib}"
        "${_dock_hsui_hdr}"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockIPC.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockInternal.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLaunchGuard.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLaunchGuard.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockProcessWatcher.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockProcessWatcher.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockEventLoop.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockEventLoop.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockSessionPolicy.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockSessionPolicy.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLayoutMath.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLayoutMath.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockMinimizedMeta.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockMinimizedMeta.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockOverlayBridge.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockOverlayBridge.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockSurfaceDraw.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockSurfaceDraw.c"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLayout.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockLayout.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRenderer.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRenderer.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockProcessTracker.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockProcessTracker.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockWindowTracker.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockWindowTracker.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockTooltip.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockTooltip.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockContextMenu.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockContextMenu.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockStackPopover.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockStackPopover.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockIPCServer.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockIPCServer.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockInput.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockInput.m"
)
