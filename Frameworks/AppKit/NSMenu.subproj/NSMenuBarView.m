/* NSMenuBarView — menu-bar background and titles (macOS 26.0 metrics: 30 pt height,
 * abutting hitboxes with 10 pt L/R padding, 24 pt full-capsule active pill). */

#import "NSMenuBarView.h"
#import <AppKit/NSMenu.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSBezierPath.h>

static const CGFloat NSMenuBarViewLeft = 10.0;
static const CGFloat NSMenuBarViewPadX = 10.0;
static const CGFloat NSMenuBarViewTitleSize = 13.0;

static NSColor *NSMenuBarColor(CGFloat v) {
    return [NSColor colorWithCalibratedWhite:v alpha:1.0];
}

@implementation NSMenuBarView

- (id)initWithMenu:(NSMenu *)menu {
    self = [super initWithFrame:NSMakeRect(0, 0, 1, [NSAppearance _harmonyMenuBarHeight])];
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
    return [NSAppearance _harmonyMenuBarHeight];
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
        CGFloat w = size.width + NSMenuBarViewPadX * 2.0;
        if (w < 28.0)
            w = 28.0;
        if (i == index)
            return NSMakeRect(x, 0.0, w, [self menuBarHeight]);
        x += w;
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
    for (i = 0; i < count; i++) {
        CGFloat w = [self titleSizeAtIndex:i].width + NSMenuBarViewPadX * 2.0;
        if (w < 28.0)
            w = 28.0;
        x += w;
    }
    return x;
}

-(void)drawRect:(NSRect)rect {
    NSRect bounds = [self bounds];
    CGFloat menuBarHeight = [self menuBarHeight];
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSInteger i;

    NSHarmonyControlTheme ct;
    [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
    [[NSColor colorWithCalibratedRed:ct.menuBarTop[0]
                               green:ct.menuBarTop[1]
                                blue:ct.menuBarTop[2]
                               alpha:ct.menuBarTop[3]] setFill];
    NSRectFill(bounds);
    if (ct.menuBarSep[3] > 0.0) {
        [[NSColor colorWithCalibratedRed:ct.menuBarSep[0]
                                   green:ct.menuBarSep[1]
                                    blue:ct.menuBarSep[2]
                                   alpha:ct.menuBarSep[3]] setFill];
        NSRectFill(NSMakeRect(NSMinX(bounds), NSMinY(bounds), NSWidth(bounds), 1.0));
    }

    NSColor *labelInk = [NSColor colorWithCalibratedRed:ct.menuBarLabel[0]
                                                  green:ct.menuBarLabel[1]
                                                   blue:ct.menuBarLabel[2]
                                                  alpha:ct.menuBarLabel[3]];
    NSColor *selFill = [NSColor colorWithCalibratedRed:ct.menuBarSelTop[0]
                                                 green:ct.menuBarSelTop[1]
                                                  blue:ct.menuBarSelTop[2]
                                                 alpha:ct.menuBarSelTop[3]];
    NSColor *selInk = [NSColor colorWithCalibratedRed:ct.menuBarSelText[0]
                                                green:ct.menuBarSelText[1]
                                                 blue:ct.menuBarSelText[2]
                                                alpha:ct.menuBarSelText[3]];

    for (i = 0; i < count; i++) {
        NSMenuItem *item = [_menu itemAtIndex:i];
        NSString *title = [item title];
        if ([title length] == 0)
            continue;

        NSRect itemRect = [self rectForMenuAtIndex:i];
        NSColor *ink = labelInk;
        if (i == _highlightedIndex) {
            [selFill setFill];
            CGFloat insetY = [NSAppearance _harmonyMenuBarSelectionInsetY];
            CGFloat radius = [NSAppearance _harmonyMenuBarSelectionRadius];
            if (insetY < 0.0)
                insetY = 0.0;
            if (radius < 0.0)
                radius = 0.0;
            CGFloat pillHeight = menuBarHeight - 2.0 * insetY;
            if (pillHeight < 0.0)
                pillHeight = 0.0;
            NSRect pill = NSMakeRect(NSMinX(itemRect), insetY, NSWidth(itemRect), pillHeight);
            [[NSBezierPath bezierPathWithRoundedRect:pill xRadius:radius yRadius:radius] fill];
            ink = selInk;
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
        [label drawAtPoint:NSMakePoint(NSMinX(itemRect) + (NSWidth(itemRect) - size.width) * 0.5,
            (menuBarHeight - size.height) * 0.5)];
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
