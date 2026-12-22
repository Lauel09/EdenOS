/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSearchToolbarItem.h -- Modern macOS toolbar item managing an expandable
 * NSSearchField with focus/cancel interaction lifecycle.
 */

#import <AppKit/NSToolbarItem.h>

@class NSSearchField;

APPKIT_EXPORT
@interface NSSearchToolbarItem : NSToolbarItem {
    NSSearchField *_searchField;
    BOOL _resignsFirstResponderWithCancel;
    CGFloat _preferredWidthForSearchField;
    BOOL _isSearchInteractionActive;
    CGFloat _collapsedWidth;
}

@property (retain) NSSearchField *searchField;
@property BOOL resignsFirstResponderWithCancel;
@property CGFloat preferredWidthForSearchField;

- (void)beginSearchInteraction;
- (void)endSearchInteraction;

@end
