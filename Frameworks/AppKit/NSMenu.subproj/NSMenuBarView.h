
#import <AppKit/NSView.h>

@class NSMenu;

@interface NSMenuBarView : NSView {
    NSInteger _highlightedIndex;
}

- (id)initWithMenu:(NSMenu *)menu;

- (NSMenu *)menu;
- (void)setMenu:(NSMenu *)menu;

- (CGFloat)menuBarHeight;
- (NSInteger)highlightedIndex;
- (void)setHighlightedIndex:(NSInteger)index;

- (NSRect)rectForMenuAtIndex:(NSInteger)index;
- (NSInteger)menuIndexAtPoint:(NSPoint)point;
- (CGFloat)requiredWidth;

@end
