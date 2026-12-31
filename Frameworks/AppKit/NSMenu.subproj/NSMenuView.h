
#import <AppKit/NSWindow.h>

@class NSMenu, NSMenuItem;

@interface NSMenuView : NSView {
    NSInteger _highlightedIndex;
    CGFloat _minimumWidth;
}

- (id)initWithMenu:(NSMenu *)menu;

- (NSMenu *)menu;
- (void)setMenu:(NSMenu *)menu;

- (NSInteger)highlightedIndex;
- (void)setHighlightedIndex:(NSInteger)index;
- (NSMenuItem *)highlightedItem;

- (id)itemAtPoint:(NSPoint)point;
- (NSInteger)indexOfItemAtPoint:(NSPoint)point;
- (NSRect)rectForItemAtIndex:(NSInteger)index;

- (void)sizeToFit;

@end

/* The popup window hosting a menu while it tracks the mouse.  Internal, like
 * NSMenuView: menu tracking is reached through NSMenu / NSApplication. */
@interface NSMenuWindow : NSWindow {
}

- (id)initWithMenu:(NSMenu *)menu;
- (NSMenuView *)menuView;

@end
