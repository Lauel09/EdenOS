/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSWindow+ToolbarStyle.h -- Modern macOS NSWindow toolbar style and titlebar
 * appearance properties (toolbarStyle, titlebarAppearsTransparent,
 * titleVisibility, titlebarSeparatorStyle).
 */

#import <AppKit/NSWindow.h>

@interface NSWindow (ToolbarStyle)

@property NSWindowToolbarStyle toolbarStyle;
@property BOOL titlebarAppearsTransparent;
@property NSWindowTitleVisibility titleVisibility;
@property NSTitlebarSeparatorStyle titlebarSeparatorStyle;
@property (readonly) NSRect contentLayoutRect;

@end

typedef NS_ENUM(NSInteger, NSWindowUserTabbingPreference) {
    NSWindowUserTabbingPreferenceManual = 0,
    NSWindowUserTabbingPreferenceAlways = 1,
    NSWindowUserTabbingPreferenceInFullScreen = 2
};

@interface NSWindow (AutomaticWindowTabbing)

@property (class) BOOL allowsAutomaticWindowTabbing;
@property (class, readonly) NSWindowUserTabbingPreference userTabbingPreference;

@end
