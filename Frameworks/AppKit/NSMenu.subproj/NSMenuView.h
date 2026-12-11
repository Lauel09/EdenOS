/* NSMenuView — an AppKit menu's item list, drawn with Onyx2D through the
 * current NSGraphicsContext.  This is an internal class (Apple does not
 * publish NSMenuView); the public API remains NSMenu. */

#import <AppKit/NSWindow.h>

@class NSMenu, NSMenuItem;

@interface NSMenuView : NSView {
    NSInteger _highlightedIndex;
    CGFloat _minimumWidth;
}

- initWithMenu:(NSMenu *)menu;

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

- initWithMenu:(NSMenu *)menu;
- (NSMenuView *)menuView;

@end
