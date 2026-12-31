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
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockBridge.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockTypes.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockIPC.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/Info.plist"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/Resources/default.plist"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/com.apple.Dock.agent.plist"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockModel.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockPreferences.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockLayout.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockAnimation.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockVisibility.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockCore/DockMenuBuilder.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockApp/DockFrameClock.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockApp/DockController.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockApp/DockRenderFrameBuilder.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockApp/DockInteraction.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockApp/main.swift"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockHost.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockHost.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockHarmony.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockHarmony.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockRenderService.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockWorkspaceService.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockWorkspaceService.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockFileService.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockFileService.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockMenuService.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockMenuService.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockStackScanner.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockStackScanner.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockInputService.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockInputService.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockIPCServer.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockAdapters/DockIPCServer.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockSkyLight.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockSkyLight.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockRenderService.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockTexture.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockTexture.m"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockTextMetrics.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockIcons.h"
        "${CMAKE_SOURCE_DIR}/CoreServices/Dock/DockRender/DockIcons.m"
)
