/* NSMenuBarView — the global menu-bar title row, drawn offscreen or by a
 * client that owns the bar (Apple folds this into SystemUIServer).  Internal
 * class; the metrics match WindowServer's drawMenuBarIntoContext: (14 px
 * start, 18 px gap, 24 px bar, 13 pt title font, app name heavier). */

#import <AppKit/NSView.h>

@class NSMenu;

@interface NSMenuBarView : NSView {
    NSInteger _highlightedIndex;
}

- initWithMenu:(NSMenu *)menu;

- (NSMenu *)menu;
- (void)setMenu:(NSMenu *)menu;

- (CGFloat)menuBarHeight;
- (NSInteger)highlightedIndex;
- (void)setHighlightedIndex:(NSInteger)index;

- (NSRect)rectForMenuAtIndex:(NSInteger)index;
- (NSInteger)menuIndexAtPoint:(NSPoint)point;
- (CGFloat)requiredWidth;

@end
