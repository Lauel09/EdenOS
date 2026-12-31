/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockBridge.h -- bridging header for the Swift DockCore/app module.
 *
 * Only Foundation-based service headers and the plain C DockTypes.h are
 * imported here.  EdenOS-only headers (SkyLight, HarmonyShellUI, CoreUI,
 * IOHID, CARenderProto) are confined to the Objective-C implementation files
 * and never enter the Swift Clang importer.
 */

#ifndef DOCK_BRIDGE_H
#define DOCK_BRIDGE_H

#import <Foundation/Foundation.h>
#import "DockTypes.h"
#import "DockTextMetrics.h"
#import "DockHost.h"
#import "DockHarmony.h"
#import "DockRenderService.h"
#import "DockWorkspaceService.h"
#import "DockFileService.h"
#import "DockMenuService.h"
#import "DockStackScanner.h"
#import "DockInputService.h"
#import "DockIPCServer.h"

#endif /* DOCK_BRIDGE_H */
