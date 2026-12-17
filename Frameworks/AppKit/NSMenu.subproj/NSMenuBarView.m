/* NSMenuBarView — menu-bar background and titles.
 *
 * Metrics are the ones WindowServer draws today (Docs/arm64/A14.md §2,
 * WindowServer.m drawMenuBarIntoContext:): bar height 24, first title at
 * x=14, 18 px between titles, 13 pt titles and a heavier app name.  The
 * drawing is plain NSColor/NSAttributedString on the current context, so it
 * works in NSBitmapImageRep without WindowServer and inside a client that
 * draws the bar itself.
 */

#import "NSMenuBarView.h"
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSAttributedString.h>

static const CGFloat NSMenuBarViewHeight = 24.0;
static const CGFloat NSMenuBarViewLeft = 14.0;
static const CGFloat NSMenuBarViewGap = 18.0;
static const CGFloat NSMenuBarViewTitleSize = 13.0;

static NSColor *NSMenuBarColor(CGFloat v) {
    return [NSColor colorWithCalibratedWhite:v alpha:1.0];
}

@implementation NSMenuBarView

- initWithMenu:(NSMenu *)menu {
    self = [super initWithFrame:NSMakeRect(0, 0, 1, NSMenuBarViewHeight)];
    if (self != nil) {
        _menu = menu;
        _highlightedIndex = -1;
    }
    return self;
}

-(void)dealloc {
    [super dealloc];
}

-(NSMenu *)menu {
    return _menu;
}

-(void)setMenu:(NSMenu *)menu {
    if (_menu != menu) {
        _menu = menu;
        _highlightedIndex = -1;
        [self setNeedsDisplay:YES];
    }
}

-(CGFloat)menuBarHeight {
    return NSMenuBarViewHeight;
}

-(NSInteger)highlightedIndex {
    return _highlightedIndex;
}

-(void)setHighlightedIndex:(NSInteger)index {
    if (_highlightedIndex != index) {
        _highlightedIndex = index;
        [self setNeedsDisplay:YES];
    }
}

-(NSFont *)titleFontAtIndex:(NSInteger)index {
    if (index == 0) {
        NSFont *bold = [NSFont fontWithName:@"Inter-Medium" size:NSMenuBarViewTitleSize];
        if (bold != nil)
            return bold;
    }
    return [NSFont systemFontOfSize:NSMenuBarViewTitleSize];
}

-(NSSize)titleSizeAtIndex:(NSInteger)index {
    NSMenuItem *item = [_menu itemAtIndex:index];
    NSString *title = [item title];
    NSFont *font = [self titleFontAtIndex:index];
    if ([title length] == 0 || font == nil)
        return NSZeroSize;
    NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
        font, NSFontAttributeName, nil];
    NSAttributedString *label = [[[NSAttributedString alloc]
        initWithString:title attributes:attrs] autorelease];
    return [label size];
}

-(NSRect)rectForMenuAtIndex:(NSInteger)index {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    CGFloat x = NSMenuBarViewLeft;
    NSInteger i;
    for (i = 0; i < count; i++) {
        NSSize size = [self titleSizeAtIndex:i];
        if (i == index)
            return NSMakeRect(x - 4.0, 0.0, size.width + 8.0, NSMenuBarViewHeight);
        x += size.width + NSMenuBarViewGap;
    }
    return NSZeroRect;
}

-(NSInteger)menuIndexAtPoint:(NSPoint)point {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSInteger i;
    for (i = 0; i < count; i++) {
        if (NSMouseInRect(point, [self rectForMenuAtIndex:i], NO))
            return i;
    }
    return -1;
}

-(CGFloat)requiredWidth {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    CGFloat x = NSMenuBarViewLeft;
    NSInteger i;
    for (i = 0; i < count; i++)
        x += [self titleSizeAtIndex:i].width + NSMenuBarViewGap;
    return x;
}

-(void)drawRect:(NSRect)rect {
    NSRect bounds = [self bounds];
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSInteger i;

    [NSMenuBarColor(0.95) setFill];
    NSRectFill(bounds);
    [NSMenuBarColor(0.55) setFill];
    NSRectFill(NSMakeRect(NSMinX(bounds), NSMinY(bounds), NSWidth(bounds), 1.0));

    for (i = 0; i < count; i++) {
        NSMenuItem *item = [_menu itemAtIndex:i];
        NSString *title = [item title];
        if ([title length] == 0)
            continue;

        NSRect itemRect = [self rectForMenuAtIndex:i];
        NSColor *ink = NSMenuBarColor(0.13);
        if (i == _highlightedIndex) {
            [[NSColor colorWithCalibratedRed:0.2020 green:0.3643 blue:0.9444
                alpha:1.0] setFill];
            NSRectFill(itemRect);
            ink = [NSColor whiteColor];
        }

        NSFont *font = [self titleFontAtIndex:i];
        if (font == nil)
            continue;
        NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
            font, NSFontAttributeName,
            ink, NSForegroundColorAttributeName, nil];
        NSAttributedString *label = [[NSAttributedString alloc]
            initWithString:title attributes:attrs];
        NSSize size = [label size];
        [label drawAtPoint:NSMakePoint(NSMinX(itemRect) + 4.0,
            (NSMenuBarViewHeight - size.height) * 0.5)];
        [label release];
    }
}

-(void)mouseDown:(NSEvent *)event {
    NSPoint local = [self convertPoint:[event locationInWindow] fromView:nil];
    NSInteger idx = [self menuIndexAtPoint:local];
    if (idx >= 0 && _menu != nil) {
        [self setHighlightedIndex:idx];
        [[self window] display];
        [_menu _trackMenuBarItemAtIndex:idx withEvent:event];
        [self setHighlightedIndex:-1];
        [[self window] display];
    }
}

@end
