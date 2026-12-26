/* NSMenuView — menu item layout, drawing and hit testing.
 *
 * Apple does not publish NSMenuView.h.  The public contract is NSMenu's:
 * its item metrics and highlight follow the menu-bar/title metrics the
 * WindowServer already draws (14 px start, 18 px gap, 13 pt menu font).
 * Drawing uses only NSColor/NSBezierPath/NSAttributedString, which reach
 * Onyx2D through the current NSGraphicsContext; no GPU path is involved.
 */

#import "NSMenuView.h"
#import <AppKit/NSAppearance.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSApplication.h>
#import <CoreUI/HarmonyTheme.h>
#import <SkyLight/SkyLight.h>

@interface NSWindow (EdenShellBackdrop)
- (void)_setShellBackdropMaterial:(int)material
                      appearance:(int)appearance
                     blurRadiusPt:(float)blurRadiusPt
                   cornerRadiusPt:(float)cornerRadiusPt
                      tintOpacity:(float)tintOpacity;
@end

static const CGFloat NSMenuViewTopMargin = 2.0;
static const CGFloat NSMenuViewBottomMargin = 2.0;
static const CGFloat NSMenuViewRowHeight = 22.0;
static const CGFloat NSMenuViewSeparatorHeight = 10.0;
static const CGFloat NSMenuViewGutterWidth = 20.0;
static const CGFloat NSMenuViewRightMargin = 20.0;
static const CGFloat NSMenuViewKeyGap = 18.0;

static NSColor *NSMenuViewSelectionColor(void) {
    return [NSColor selectedContentBackgroundColor];
}

static NSFont *NSMenuViewFont(void) {
    NSFont *font = [NSFont menuFontOfSize:13.0];
    if (font == nil)
        font = [NSFont systemFontOfSize:13.0];
    return font;
}

@implementation NSMenuView

- initWithMenu:(NSMenu *)menu {
    self = [super initWithFrame:NSMakeRect(0, 0, 1, 1)];
    if (self != nil) {
        _menu = menu;
        _highlightedIndex = -1;
        _minimumWidth = 0.0;
        [self sizeToFit];
    }
    return self;
}

-(void)dealloc {
    [super dealloc];
}

-(BOOL)isFlipped {
    return NO;
}

-(NSMenu *)menu {
    return _menu;
}

-(void)setMenu:(NSMenu *)menu {
    if (_menu != menu) {
        _menu = menu;
        _highlightedIndex = -1;
        [self sizeToFit];
        [self setNeedsDisplay:YES];
    }
}

-(NSInteger)highlightedIndex {
    return _highlightedIndex;
}

-(void)setHighlightedIndex:(NSInteger)index {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    if (index < 0 || index >= count)
        index = -1;
    if (index != _highlightedIndex) {
        _highlightedIndex = index;
        [self setNeedsDisplay:YES];
    }
}

-(NSMenuItem *)highlightedItem {
    if (_highlightedIndex < 0 || _menu == nil)
        return nil;
    return [_menu itemAtIndex:_highlightedIndex];
}

-(NSRect)rectForItemAtIndex:(NSInteger)index {
    NSRect bounds = [self bounds];
    CGFloat y = NSHeight(bounds) - NSMenuViewTopMargin;
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSInteger i;
    for (i = 0; i < count; i++) {
        NSMenuItem *item = [_menu itemAtIndex:i];
        CGFloat height = [item isSeparatorItem] ? NSMenuViewSeparatorHeight
                                                : NSMenuViewRowHeight;
        y -= height;
        if (i == index)
            return NSMakeRect(0.0, y, NSWidth(bounds), height);
    }
    return NSZeroRect;
}

-(NSInteger)indexOfItemAtPoint:(NSPoint)point {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSInteger i;
    for (i = 0; i < count; i++) {
        if (NSMouseInRect(point, [self rectForItemAtIndex:i], [self isFlipped]))
            return i;
    }
    return -1;
}

-(id)itemAtPoint:(NSPoint)point {
    NSInteger index = [self indexOfItemAtPoint:point];
    if (index < 0)
        return nil;
    return [_menu itemAtIndex:index];
}

-(void)sizeToFit {
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    CGFloat width = _minimumWidth;
    CGFloat height = NSMenuViewTopMargin + NSMenuViewBottomMargin;
    NSFont *font = NSMenuViewFont();
    NSInteger i;

    for (i = 0; i < count; i++) {
        NSMenuItem *item = [_menu itemAtIndex:i];
        if ([item isSeparatorItem]) {
            height += NSMenuViewSeparatorHeight;
            if (width < 60.0)
                width = 60.0;
            continue;
        }

        height += NSMenuViewRowHeight;

        CGFloat w = NSMenuViewGutterWidth + [item indentationLevel] * 10.0;
        NSString *title = [item title];
        if ([title length] > 0 && font != nil) {
            NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
                font, NSFontAttributeName, nil];
            w += [[[NSAttributedString alloc] initWithString:title
                    attributes:attrs] size].width;
        }
        w += NSMenuViewKeyGap;
        NSString *key = [item keyEquivalent];
        if ([key length] > 0 && font != nil) {
            NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
                font, NSFontAttributeName, nil];
            NSString *display = [NSString stringWithFormat:@"\u2318%@",
                [key uppercaseString]];
            w += [[[NSAttributedString alloc] initWithString:display
                    attributes:attrs] size].width;
        }
        w += NSMenuViewRightMargin;
        if (w > width)
            width = w;
    }

    if (width < 1.0)
        width = 1.0;
    if (height < 1.0)
        height = 1.0;
    [self setFrameSize:NSMakeSize(width, height)];
}

static NSString *NSMenuViewKeyDisplay(NSMenuItem *item) {
    NSString *key = [item keyEquivalent];
    if ([key length] == 0)
        return nil;

    NSEventModifierFlags mask = [item keyEquivalentModifierMask];
    NSMutableString *result = [NSMutableString string];
    if (mask & NSControlKeyMask)
        [result appendString:@"\u2303"]; /* control */
    if (mask & NSAlternateKeyMask)
        [result appendString:@"\u2325"]; /* option */
    if (mask & NSShiftKeyMask)
        [result appendString:@"\u21e7"]; /* shift */
    if (mask & NSCommandKeyMask)
        [result appendString:@"\u2318"]; /* command */
    [result appendString:[key uppercaseString]];
    return result;
}

-(void)drawCheckmarkInRect:(NSRect)rect color:(NSColor *)color {
    CGFloat x = NSMinX(rect) + 5.0;
    CGFloat y = NSMinY(rect) + NSHeight(rect) * 0.5;
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(x, y)];
    [path lineToPoint:NSMakePoint(x + 3.0, y - 4.0)];
    [path lineToPoint:NSMakePoint(x + 9.0, y + 4.0)];
    [path setLineWidth:1.5];
    [color setStroke];
    [path stroke];
}

-(void)drawSubmenuArrowInRect:(NSRect)rect color:(NSColor *)color {
    CGFloat x = NSMaxX(rect) - 12.0;
    CGFloat y = NSMinY(rect) + NSHeight(rect) * 0.5;
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(x, y + 4.0)];
    [path lineToPoint:NSMakePoint(x + 5.0, y)];
    [path lineToPoint:NSMakePoint(x, y - 4.0)];
    [path closePath];
    [color setFill];
    [path fill];
}

-(void)drawRect:(NSRect)rect {
    NSRect bounds = [self bounds];
    NSInteger count = (_menu != nil) ? [_menu numberOfItems] : 0;
    NSFont *font = NSMenuViewFont();
    NSInteger i;

    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    double menuRadius = 9.0, ctrlRadius = 6.0, borderW = 1.0;
    CUIHarmonyThemeGetMetric(family, "menuCornerRadius", &menuRadius);
    CUIHarmonyThemeGetMetric(family, "controlCornerRadius", &ctrlRadius);
    CUIHarmonyThemeGetMetric(family, "borderWidth", &borderW);

    NSBezierPath *bgPath = [NSBezierPath bezierPathWithRoundedRect:bounds
                                                           xRadius:(CGFloat)menuRadius
                                                           yRadius:(CGFloat)menuRadius];
    NSColor *menuBg = [NSColor menuBackgroundColor];
    if (![NSAppearance _harmonyBackdropBlurEnabled]) {
        menuBg = [menuBg colorWithAlphaComponent:1.0];
    }
    [menuBg setFill];
    [bgPath fill];

    [[NSColor separatorColor] setStroke];
    NSBezierPath *border = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(bounds, 0.5, 0.5)
                                                           xRadius:(CGFloat)(menuRadius > 0.5 ? menuRadius - 0.5 : 0.0)
                                                           yRadius:(CGFloat)(menuRadius > 0.5 ? menuRadius - 0.5 : 0.0)];
    [border setLineWidth:(CGFloat)(borderW >= 0.5 ? borderW : 0.5)];
    [border stroke];

    for (i = 0; i < count; i++) {
        NSMenuItem *item = [_menu itemAtIndex:i];
        NSRect row = [self rectForItemAtIndex:i];

        if ([item isSeparatorItem]) {
            CGFloat y = NSMinY(row) + NSHeight(row) * 0.5;
            [[NSColor separatorColor] setStroke];
            NSBezierPath *line = [NSBezierPath bezierPath];
            [line moveToPoint:NSMakePoint(NSMenuViewGutterWidth, y)];
            [line lineToPoint:NSMakePoint(NSMaxX(bounds) - NSMenuViewRightMargin, y)];
            [line setLineWidth:1.0];
            [line stroke];
            continue;
        }

        BOOL enabled = [item isEnabled];
        BOOL selected = (i == _highlightedIndex) && enabled;
        NSColor *textColor;

        if (selected) {
            [NSMenuViewSelectionColor() setFill];
            NSRect selRect = NSInsetRect(row, 4.0, 1.0);
            NSBezierPath *selPath = [NSBezierPath bezierPathWithRoundedRect:selRect
                                                                    xRadius:(CGFloat)ctrlRadius
                                                                    yRadius:(CGFloat)ctrlRadius];
            [selPath fill];
            textColor = [NSColor alternateSelectedControlTextColor];
        } else if (enabled) {
            textColor = [NSColor labelColor];
        } else {
            textColor = [NSColor tertiaryLabelColor];
        }

        if ([item state] == NSOnState)
            [self drawCheckmarkInRect:row color:textColor];

        NSString *title = [item title];
        if ([title length] > 0 && font != nil) {
            NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
                font, NSFontAttributeName, textColor, NSForegroundColorAttributeName, nil];
            NSAttributedString *label = [[NSAttributedString alloc]
                initWithString:title attributes:attrs];
            NSSize size = [label size];
            CGFloat x = NSMenuViewGutterWidth + [item indentationLevel] * 10.0;
            CGFloat y = NSMinY(row) + (NSHeight(row) - size.height) * 0.5;
            [label drawAtPoint:NSMakePoint(x, y)];
            [label release];
        }

        NSString *key = NSMenuViewKeyDisplay(item);
        if (key != nil && font != nil) {
            NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
                font, NSFontAttributeName, textColor, NSForegroundColorAttributeName, nil];
            NSAttributedString *label = [[NSAttributedString alloc]
                initWithString:key attributes:attrs];
            NSSize size = [label size];
            CGFloat x = NSMaxX(bounds) - NSMenuViewRightMargin - size.width;
            CGFloat y = NSMinY(row) + (NSHeight(row) - size.height) * 0.5;
            [label drawAtPoint:NSMakePoint(x, y)];
            [label release];
        }

        if ([item hasSubmenu])
            [self drawSubmenuArrowInRect:row color:textColor];
    }
}

@end

@implementation NSMenuWindow

- initWithMenu:(NSMenu *)menu {
    NSMenuView *view = [[NSMenuView alloc] initWithMenu:menu];
    NSRect frame = [view frame];

    self = [super initWithContentRect:frame
                            styleMask:NSBorderlessWindowMask
                              backing:NSBackingStoreBuffered
                                defer:NO];
    if (self == nil) {
        [view release];
        return nil;
    }
    _menuView = view;
    [self setContentView:view];
    [self setLevel:NSPopUpMenuWindowLevel];
    /* MenuView draws a rounded panel; publish the same shell material and
     * corner radius to the compositor so the tint, content clip, outer rim
     * and drop shadow share one rounded shape instead of a square outline. */
    [self setOpaque:NO];
    [self setHasShadow:YES];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    double menuRadius = 9.0;
    CUIHarmonyThemeGetMetric(family, "menuCornerRadius", &menuRadius);
    [self _setShellBackdropMaterial:SLBackdropMaterialMenu
                         appearance:SLBackdropAppearanceAuto
                       blurRadiusPt:0.0f
                     cornerRadiusPt:(float)menuRadius
                        tintOpacity:-1.0f];
    return self;
}

-(void)dealloc {
    [_menuView release];
    [super dealloc];
}

-(NSMenuView *)menuView {
    return (NSMenuView *)_menuView;
}

@end
