/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTrackingSeparatorToolbarItem.h -- Toolbar separator that tracks a target
 * NSSplitView divider index to align toolbar chrome across panes.
 */

#import <AppKit/NSToolbarItem.h>

@class NSSplitView;

APPKIT_EXPORT
@interface NSTrackingSeparatorToolbarItem : NSToolbarItem {
    NSSplitView *_splitView;
    NSInteger _dividerIndex;
}

+ (instancetype)trackingSeparatorToolbarItemWithIdentifier:(NSToolbarItemIdentifier)identifier
                                                 splitView:(NSSplitView *)splitView
                                              dividerIndex:(NSInteger)dividerIndex;

@property (retain) NSSplitView *splitView;
@property NSInteger dividerIndex;

@end
