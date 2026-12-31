// SPDX-License-Identifier: MPL-2.0
//
// NSAccessibilityServer.h
// EdenOS AppKit — Per-process Accessibility IPC Server & Cocoa AX Bridge
//

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSGeometry.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSAccessibility.h>

APPKIT_EXPORT void NSAccessibilityServerStart(void);
APPKIT_EXPORT void NSAccessibilityServerMarkFocused(void);
