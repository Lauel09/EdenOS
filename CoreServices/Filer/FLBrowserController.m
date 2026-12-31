// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLBrowserController.m -- Main Filer window controller (sidebar, toolbar, list/grid views, path/status bar).

#import "FLBrowserController.h"
#import "FLFileOps.h"
#import "FLSidebarView.h"
#import "FLInspectorPanel.h"
#import <CoreFoundation/CoreFoundation.h>
#include <eden/HarmonyMetrics.h>
#include "FLWindowGeometry.h"
#import <objc/message.h>
#import <objc/runtime.h>
#include <stdio.h>

@interface NSApplication (FLBrowserWakeSupport)
- (void)_wakeUp;
@end

@interface FLSidebarView (FLSidebarClickSupport)
- (BOOL)simulateClickForPath:(NSString *)path;
- (BOOL)simulateHitTestClickForPath:(NSString *)path atPitchGap:(BOOL)atPitchGap;
- (void)syncLayoutAfterWindowMove;
@end

static inline FLRectPt FLRectPtFromNSRect(NSRect r) {
    FLRectPt out = {r.origin.x, r.origin.y, r.size.width, r.size.height};
    return out;
}

static inline NSRect FLNSRectFromRectPt(FLRectPt r) {
    return NSMakeRect(r.x, r.y, r.width, r.height);
}

static NSString *FLSanitizeSearchQuery(NSString *raw) {
    if (!raw || raw.length == 0)
        return @"";
    NSMutableCharacterSet *strip = [NSMutableCharacterSet whitespaceAndNewlineCharacterSet];
    [strip formUnionWithCharacterSet:[NSCharacterSet controlCharacterSet]];
    [strip formUnionWithCharacterSet:[NSCharacterSet illegalCharacterSet]];
    return [raw stringByTrimmingCharactersInSet:strip] ?: @"";
}

/* Draw single-line tail-truncated text using drawAtPoint: (never wraps or justifies in Cocotron) and strict clip rect. */
static void FLDrawSingleLineTruncatedText(NSString *text, NSRect rect, NSFont *font, NSColor *color,
                                          NSTextAlignment alignment) {
    if (!text || text.length == 0 || rect.size.width <= 2.0 || rect.size.height <= 2.0)
        return;
    NSDictionary *attrs = @{
        NSFontAttributeName : font ?: [NSFont systemFontOfSize:12.0],
        NSForegroundColorAttributeName : color ?: [NSColor labelColor],
    };
    NSString *drawStr = text;
    NSSize sz = [drawStr sizeWithAttributes:attrs];
    if (sz.width > rect.size.width) {
        NSString *ell = @"...";
        NSSize ellSz = [ell sizeWithAttributes:attrs];
        if (ellSz.width >= rect.size.width) {
            return;
        }
        NSUInteger lo = 0;
        NSUInteger hi = text.length;
        while (lo < hi) {
            NSUInteger mid = (lo + hi + 1) / 2;
            NSString *cand = [[text substringToIndex:mid] stringByAppendingString:ell];
            if ([cand sizeWithAttributes:attrs].width <= rect.size.width) {
                lo = mid;
            } else {
                hi = mid - 1;
            }
        }
        drawStr = (lo > 0) ? [[text substringToIndex:lo] stringByAppendingString:ell] : ell;
        sz = [drawStr sizeWithAttributes:attrs];
    }
    CGFloat drawX = rect.origin.x;
    if (alignment == NSTextAlignmentRight) {
        drawX = NSMaxX(rect) - sz.width;
    } else if (alignment == NSTextAlignmentCenter) {
        drawX = rect.origin.x + floor((rect.size.width - sz.width) * 0.5);
    }
    if (drawX < rect.origin.x) {
        drawX = rect.origin.x;
    }
    CGFloat drawY = rect.origin.y + floor((rect.size.height - sz.height) * 0.5);
    CGContextRef ctx = (CGContextRef)[[NSGraphicsContext currentContext] graphicsPort];
    if (ctx) {
        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx, NSRectToCGRect(rect));
    }
    [drawStr drawAtPoint:NSMakePoint(drawX, drawY) withAttributes:attrs];
    if (ctx) {
        CGContextRestoreGState(ctx);
    }
}

/* ABI-safe NSTableColumn width setter: EdenOS AppKit uses float, macOS SDK uses CGFloat (double). */
static void FLSetColumnFloatProp(NSTableColumn *col, SEL sel, CGFloat val) {
    if (!col)
        return;
    Method m = class_getInstanceMethod([col class], sel);
    char argType[16] = {0};
    if (m && method_getNumberOfArguments(m) >= 3) {
        method_getArgumentType(m, 2, argType, sizeof(argType));
    }
    if (argType[0] == 'f') {
        ((void (*)(id, SEL, float))objc_msgSend)(col, sel, (float)val);
    } else {
        ((void (*)(id, SEL, double))objc_msgSend)(col, sel, (double)val);
    }
}

/* Clamp sidebar width strictly in logical points (~212pt default, [180..230pt], <=30% of window). */
static CGFloat FLClampedSidebarWidth(CGFloat totalWidth, CGFloat preferredWidth) {
    if (totalWidth <= 0.0)
        return 212.0;
    CGFloat maxByRatio = floor(totalWidth * 0.30);
    CGFloat maxW = MIN(230.0, maxByRatio);
    CGFloat minW = MIN(180.0, maxW);
    CGFloat desired = (preferredWidth > 0.0) ? preferredWidth : 212.0;
    if (desired > maxW)
        desired = MIN(212.0, maxW);
    if (desired < minW)
        desired = minW;
    return floor(desired);
}

/* ---- Hairline 1px SplitView (transparent over frosted sidebar) ---- */

@interface FLSplitView : NSSplitView
@end

@implementation FLSplitView
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (BOOL)isOpaque {
    return NO;
}
- (CGFloat)dividerThickness {
    return 1.0;
}
- (void)drawDividerInRect:(NSRect)rect {
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(rect, NSCompositingOperationSourceOver);
}
- (void)adjustSubviews {
    NSArray *subs = [self subviews];
    if (subs.count < 2) {
        [super adjustSubviews];
        return;
    }
    NSView *left = subs[0];
    NSView *right = subs[1];
    NSRect sb = [self bounds];
    CGFloat div = [self dividerThickness];
    CGFloat leftW = FLClampedSidebarWidth(sb.size.width, left.frame.size.width);
    CGFloat rightW = MAX(360.0, sb.size.width - leftW - div);
    [left setFrame:NSMakeRect(0.0, 0.0, leftW, sb.size.height)];
    [right setFrame:NSMakeRect(leftW + div, 0.0, rightW, sb.size.height)];
}
- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    [self adjustSubviews];
    if ([[self delegate] respondsToSelector:@selector(splitView:resizeSubviewsWithOldSize:)]) {
        [[self delegate] splitView:self resizeSubviewsWithOldSize:oldSize];
    }
}
- (BOOL)performKeyEquivalent:(NSEvent *)event {
    NSEventModifierFlags flags =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    if ((flags & NSEventModifierFlagCommand) != 0 && (flags & NSEventModifierFlagShift) == 0 &&
        (flags & NSEventModifierFlagOption) == 0 && (flags & NSEventModifierFlagControl) == 0) {
        NSString *chars = [[event charactersIgnoringModifiers] lowercaseString];
        if ([chars isEqualToString:@"n"]) {
            return [NSApp sendAction:@selector(menuNewWindow:) to:nil from:self];
        }
        if ([chars isEqualToString:@"i"]) {
            return [NSApp sendAction:@selector(menuGetInfo:) to:nil from:self];
        }
    }
    return [super performKeyEquivalent:event];
}
@end

/* ---- Custom Name Cell (CoreGlyphs icon + truncated filename in NSTableView) ---- */

@interface FLFileNameCell : NSTextFieldCell
@property (nonatomic, strong, nullable) NSImage *iconImage;
@end

@implementation FLFileNameCell

- (id)copyWithZone:(NSZone *)zone {
    FLFileNameCell *copy = [super copyWithZone:zone];
    copy.iconImage = self.iconImage;
    return copy;
}

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    CGFloat iconSz = 16.0;
    CGFloat textX = cellFrame.origin.x + 2.0;

    if (self.iconImage) {
        NSRect iconRect = NSMakeRect(
            cellFrame.origin.x + 2.0,
            floor(cellFrame.origin.y + (cellFrame.size.height - iconSz) * 0.5), iconSz, iconSz);
        if ([self.iconImage respondsToSelector:@selector(drawInRect:fromRect:operation:fraction:
                                                         respectFlipped:hints:)]) {
            [self.iconImage drawInRect:iconRect
                              fromRect:NSZeroRect
                             operation:NSCompositingOperationSourceOver
                              fraction:1.0
                        respectFlipped:YES
                                 hints:nil];
        } else {
            NSGraphicsContext *gc = [NSGraphicsContext currentContext];
            [gc saveGraphicsState];
            if ([controlView isFlipped]) {
                NSAffineTransform *tx = [NSAffineTransform transform];
                [tx translateXBy:0.0 yBy:(iconRect.origin.y * 2.0 + iconRect.size.height)];
                [tx scaleXBy:1.0 yBy:-1.0];
                [tx concat];
            }
            [self.iconImage drawInRect:iconRect
                              fromRect:NSZeroRect
                             operation:NSCompositingOperationSourceOver
                              fraction:1.0];
            [gc restoreGraphicsState];
        }
        textX = NSMaxX(iconRect) + 7.0;
    }

    CGFloat availW = NSMaxX(cellFrame) - textX - 4.0;
    if (availW > 4.0) {
        NSRect textRect = NSMakeRect(textX, cellFrame.origin.y, availW, cellFrame.size.height);
        NSString *val = [self stringValue] ?: @"";
        NSFont *font = [self font] ?: [NSFont systemFontOfSize:13.0];
        NSColor *fg = [self textColor] ?: [NSColor labelColor];
        FLDrawSingleLineTruncatedText(val, textRect, font, fg, NSTextAlignmentLeft);
    }
}

@end

/* ---- Single-Line Clipped Table Text Cell (prevents wrapping/bleed in Date/Size/Kind columns) ---- */

@interface FLTableTextCell : NSTextFieldCell
@end

@implementation FLTableTextCell

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    (void)controlView;
    NSRect textRect = NSInsetRect(cellFrame, 3.0, 0.0);
    if (textRect.size.width <= 4.0)
        return;
    NSString *val = [self stringValue] ?: @"";
    NSFont *font = [self font] ?: [NSFont systemFontOfSize:12.0];
    NSColor *fg = [self textColor] ?: [NSColor secondaryLabelColor];
    FLDrawSingleLineTruncatedText(val, textRect, font, fg, [self alignment]);
}

@end

/* ---- Scroll-wheel-aware NSScrollView subclass ---- */

@interface FLScrollView : NSScrollView
- (void)scrollByDeltaY:(CGFloat)deltaY;
@end

@implementation FLScrollView

- (void)scrollByDeltaY:(CGFloat)deltaY {
    NSClipView *clip = [self contentView];
    NSView *doc = [self documentView];
    if (!clip || !doc)
        return;
    NSRect cb = [clip bounds];
    NSRect df = [doc frame];
    CGFloat maxY = MAX(0.0, df.size.height - cb.size.height);
    CGFloat newY = [doc isFlipped] ? (cb.origin.y - deltaY) : (cb.origin.y + deltaY);
    if (newY < 0.0)
        newY = 0.0;
    if (newY > maxY)
        newY = maxY;
    if (fabs(newY - cb.origin.y) < 0.25)
        return;
    [clip scrollToPoint:NSMakePoint(cb.origin.x, newY)];
    [self reflectScrolledClipView:clip];
    [clip setNeedsDisplay:YES];
    [doc setNeedsDisplay:YES];
    [self setNeedsDisplay:YES];
    if ([self window] && [[self window] isVisible]) {
        [[self window] displayIfNeeded];
    }
}

- (void)scrollWheel:(NSEvent *)event {
    CGFloat dy = 0.0;
    if ([event respondsToSelector:@selector(scrollingDeltaY)]) {
        dy = [event scrollingDeltaY];
        if ([event respondsToSelector:@selector(hasPreciseScrollingDeltas)] &&
            ![event hasPreciseScrollingDeltas]) {
            dy *= 24.0;
        }
    }
    if (fabs(dy) < 0.01) {
        dy = [event deltaY] * 24.0;
    }
    if (fabs(dy) < 0.01)
        return;
    [self scrollByDeltaY:dy];
}

- (nullable NSMenu *)menuForEvent:(NSEvent *)event {
    NSView *doc = [self documentView];
    if (doc && [doc respondsToSelector:@selector(menuForEvent:)]) {
        return [doc menuForEvent:event];
    }
    return [super menuForEvent:event];
}

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [self menuForEvent:event];
    if (menu) {
        NSView *hostView = [[self window] contentView] ?: self;
        [NSMenu popUpContextMenu:menu withEvent:event forView:hostView];
    }
}

@end

/* ---- Keyboard & scroll-wheel-aware NSTableView subclass ---- */

@protocol FLFileTableKeyDelegate <NSObject>
- (void)fileTableDidPressReturn;
- (void)fileTableDidPressDelete;
@optional
- (BOOL)fileTableDidPressEscape;
- (BOOL)fileTableDidPressCloseWindow;
- (nullable NSMenu *)contextMenuForItemAtIndex:(NSInteger)index;
- (nullable NSArray<NSURL *> *)fileTableURLsForDraggingRows:(NSIndexSet *)rows;
- (void)fileTableDidFinishMoveDrag;
@end

@interface FLFileTableView : NSTableView <NSDraggingSource> {
    NSPoint _dragDownPt;
    BOOL _dragTracking;
    BOOL _dragStarted;
}
@property (nonatomic, weak, nullable) id<FLFileTableKeyDelegate> keyDelegate;
- (BOOL)moveSelectionByDelta:(NSInteger)delta;
@end

@implementation FLFileTableView

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint local = [self convertPoint:[event locationInWindow] fromView:nil];
    NSInteger row = [self rowAtPoint:local];
    if (row >= 0 && row < [self numberOfRows]) {
        if (![[self selectedRowIndexes] containsIndex:(NSUInteger)row]) {
            [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row]
              byExtendingSelection:NO];
            [self setNeedsDisplay:YES];
        }
        _dragDownPt = [event locationInWindow];
        _dragTracking = YES;
        _dragStarted = NO;
        if ([event clickCount] >= 2) {
            _dragTracking = NO;
            [super mouseDown:event];
        }
        return;
    }
    _dragTracking = NO;
    _dragStarted = NO;
    [super mouseDown:event];
}

- (void)mouseDragged:(NSEvent *)event {
    if (!_dragTracking || _dragStarted)
        return;
    NSPoint cur = [event locationInWindow];
    CGFloat dx = cur.x - _dragDownPt.x;
    CGFloat dy = cur.y - _dragDownPt.y;
    if ((dx * dx + dy * dy) < 36.0)
        return;
    _dragStarted = YES;
    _dragTracking = NO;

    NSIndexSet *rows = [self selectedRowIndexes];
    if (rows.count == 0 ||
        ![self.keyDelegate respondsToSelector:@selector(fileTableURLsForDraggingRows:)])
        return;
    NSArray<NSURL *> *urls = [self.keyDelegate fileTableURLsForDraggingRows:rows];
    if (urls.count == 0)
        return;

    NSMutableArray<NSDraggingItem *> *items = [NSMutableArray arrayWithCapacity:urls.count];
    NSPoint local = [self convertPoint:cur fromView:nil];
    for (NSURL *u in urls) {
        NSDraggingItem *di = [[NSDraggingItem alloc] initWithPasteboardWriter:u];
        di.draggingFrame = NSMakeRect(local.x - 16.0, local.y - 12.0, 140.0, 24.0);
        [items addObject:di];
    }
    [self beginDraggingSessionWithItems:items event:event source:self];
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
    _dragTracking = NO;
    _dragStarted = NO;
}

- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)session;
    (void)context;
    return NSDragOperationCopy | NSDragOperationMove;
}

- (void)draggingSession:(NSDraggingSession *)session
           endedAtPoint:(NSPoint)screenPoint
              operation:(NSDragOperation)operation {
    (void)session;
    (void)screenPoint;
    if ((operation & NSDragOperationMove) &&
        [self.keyDelegate respondsToSelector:@selector(fileTableDidFinishMoveDrag)]) {
        [self.keyDelegate fileTableDidFinishMoveDrag];
    }
}

- (NSRange)columnsInRect:(NSRect)rect {
    (void)rect;
    return NSMakeRange(0, (NSUInteger)[self numberOfColumns]);
}

- (void)drawRect:(NSRect)dirtyRect {
    NSColor *bg = [self backgroundColor] ?: [NSColor controlBackgroundColor];
    [bg setFill];
    NSRectFill(dirtyRect);
    [super drawRect:dirtyRect];
}

- (BOOL)moveSelectionByDelta:(NSInteger)delta {
    NSInteger numRows = [self numberOfRows];
    if (numRows <= 0)
        return NO;
    NSInteger cur = [self selectedRow];
    NSInteger next = (cur < 0) ? 0 : (cur + delta);
    if (next < 0)
        next = 0;
    if (next >= numRows)
        next = numRows - 1;
    [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)next] byExtendingSelection:NO];
    [self scrollRowToVisible:(int)next];
    [self setNeedsDisplay:YES];
    [[self enclosingScrollView] setNeedsDisplay:YES];
    if ([self window] && [[self window] isVisible]) {
        [[self window] displayIfNeeded];
    }
    return (next != cur || cur < 0);
}

- (void)scrollWheel:(NSEvent *)event {
    NSScrollView *sv = [self enclosingScrollView];
    if (sv) {
        [sv scrollWheel:event];
    } else {
        [super scrollWheel:event];
    }
}

- (nullable NSMenu *)menuForEvent:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    NSInteger row = [self rowAtPoint:pt];
    if (row >= 0 && row < [self numberOfRows]) {
        [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row]
            byExtendingSelection:NO];
        [self setNeedsDisplay:YES];
        if ([self.keyDelegate respondsToSelector:@selector(contextMenuForItemAtIndex:)]) {
            return [self.keyDelegate contextMenuForItemAtIndex:row];
        }
    } else if ([self.keyDelegate respondsToSelector:@selector(contextMenuForItemAtIndex:)]) {
        return [self.keyDelegate contextMenuForItemAtIndex:-1];
    }
    return nil;
}

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [self menuForEvent:event];
    if (menu) {
        NSView *hostView = [[self window] contentView] ?: self;
        [NSMenu popUpContextMenu:menu withEvent:event forView:hostView];
    }
}

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    NSString *rawChars = [event charactersIgnoringModifiers] ?: @"";
    if (kc == 53 || [rawChars isEqualToString:@"\x1b"]) {
        if ([self.keyDelegate respondsToSelector:@selector(fileTableDidPressEscape)] &&
            [self.keyDelegate fileTableDidPressEscape]) {
            return YES;
        }
    }
    NSEventModifierFlags flags =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    if ((flags & NSEventModifierFlagCommand) != 0 && (flags & NSEventModifierFlagShift) == 0 &&
        (flags & NSEventModifierFlagOption) == 0 && (flags & NSEventModifierFlagControl) == 0) {
        NSString *chars = [rawChars lowercaseString];
        if ([chars isEqualToString:@"n"]) {
            return [NSApp sendAction:@selector(menuNewWindow:) to:nil from:self];
        }
        if ([chars isEqualToString:@"i"]) {
            return [NSApp sendAction:@selector(menuGetInfo:) to:nil from:self];
        }
        if ([chars isEqualToString:@"w"] &&
            [self.keyDelegate respondsToSelector:@selector(fileTableDidPressCloseWindow)] &&
            [self.keyDelegate fileTableDidPressCloseWindow]) {
            return YES;
        }
    }
    return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent *)event {
    NSString *chars = [event charactersIgnoringModifiers];
    unichar ch = (chars.length > 0) ? [chars characterAtIndex:0] : 0;
    if ([event keyCode] == 53 || ch == 0x1B) {
        if ([self.keyDelegate respondsToSelector:@selector(fileTableDidPressEscape)] &&
            [self.keyDelegate fileTableDidPressEscape]) {
            return;
        }
    }
    if (ch == NSDownArrowFunctionKey) {
        [self moveSelectionByDelta:1];
        return;
    } else if (ch == NSUpArrowFunctionKey) {
        [self moveSelectionByDelta:-1];
        return;
    } else if (ch == NSPageDownFunctionKey) {
        [self moveSelectionByDelta:10];
        return;
    } else if (ch == NSPageUpFunctionKey) {
        [self moveSelectionByDelta:-10];
        return;
    } else if (ch == NSHomeFunctionKey) {
        NSInteger cur = [self selectedRow];
        [self moveSelectionByDelta:(cur > 0 ? -cur : 0)];
        return;
    } else if (ch == NSEndFunctionKey) {
        NSInteger numRows = [self numberOfRows];
        if (numRows > 0) {
            [self moveSelectionByDelta:numRows];
        }
        return;
    } else if (ch == '\r' || ch == '\n' || ch == 0x03) {
        if ([self.keyDelegate respondsToSelector:@selector(fileTableDidPressReturn)]) {
            [self.keyDelegate fileTableDidPressReturn];
            return;
        }
    } else if ((ch == NSBackspaceCharacter || ch == NSDeleteCharacter || [event keyCode] == 51 ||
                [event keyCode] == 117) &&
               (([event modifierFlags] & NSEventModifierFlagCommand) != 0)) {
        if ([self.keyDelegate respondsToSelector:@selector(fileTableDidPressDelete)]) {
            [self.keyDelegate fileTableDidPressDelete];
            return;
        }
    }
    [super keyDown:event];
}

@end

/* ---- Crisp Non-Flipped Toolbar Icon Button ---- */

@interface FLViewModeSegmentedControl : NSSegmentedControl
@end

@implementation FLViewModeSegmentedControl
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
@end

@interface FLFirstMouseButton : NSButton
@end

@implementation FLFirstMouseButton
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
@end

@interface FLFirstMouseSearchField : NSSearchField
@end

@implementation FLFirstMouseSearchField
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
@end

@interface FLToolbarIconButton : NSView
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, copy) NSString *tooltipText;
@property (nonatomic, assign) BOOL enabled;
@property (nonatomic, assign) BOOL destructive;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation FLToolbarIconButton

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _enabled = YES;
    }
    return self;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    /* Subtle rounded button plate */
    NSRect plate = NSInsetRect(b, 0.5, 0.5);
    NSBezierPath *bp = [NSBezierPath bezierPathWithRoundedRect:plate xRadius:6.0 yRadius:6.0];
    NSColor *fill =
        [[NSColor controlBackgroundColor] colorWithAlphaComponent:self.enabled ? 0.65 : 0.30];
    [fill setFill];
    [bp fill];
    [[[NSColor separatorColor] colorWithAlphaComponent:self.enabled ? 0.85 : 0.40] setStroke];
    [bp setLineWidth:0.75];
    [bp stroke];

    NSColor *tint = self.enabled
                        ? (self.destructive ? [NSColor systemRedColor] : [NSColor labelColor])
                        : [NSColor tertiaryLabelColor];
    NSImage *sym = FLSystemSymbolImage(self.symbolName, 14.0, tint);
    if (sym) {
        CGFloat sz = 15.0;
        NSRect ir =
            NSMakeRect(floor((b.size.width - sz) * 0.5), floor((b.size.height - sz) * 0.5), sz, sz);
        [sym drawInRect:ir
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:self.enabled ? 1.0 : 0.45];
    }
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (!self.enabled)
        return;
    if (self.target && self.action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.action withObject:self];
#pragma clang diagnostic pop
    }
}

@end

/* ---- Top Toolbar Container (draws bottom hairline & title/count) ---- */

@interface FLToolbarContentView : NSView
@property (nonatomic, copy) NSString *folderTitle;
@property (nonatomic, copy) NSString *itemCountText;
@property (nonatomic, assign) CGFloat titleMinX;
@property (nonatomic, assign) CGFloat titleMaxX;
- (CGFloat)effectiveTitleMaxX;
- (NSRect)itemCountRect;
@end

@implementation FLToolbarContentView

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (CGFloat)effectiveTitleMaxX {
    NSRect b = [self bounds];
    CGFloat tx = self.titleMinX > 0.0 ? self.titleMinX : 82.0;
    CGFloat limit = (self.titleMaxX > tx) ? self.titleMaxX : (b.size.width - 12.0);
    for (NSView *sub in [self subviews]) {
        if ([sub isHidden])
            continue;
        CGFloat sx = sub.frame.origin.x;
        if (sx > tx) {
            CGFloat cand = sx - 10.0;
            if (cand < limit)
                limit = cand;
        }
    }
    return MAX(tx + 24.0, limit);
}

- (NSRect)itemCountRect {
    NSRect b = [self bounds];
    CGFloat tx = self.titleMinX > 0.0 ? self.titleMinX : 82.0;
    CGFloat maxX = [self effectiveTitleMaxX];
    CGFloat maxW = MAX(0.0, maxX - tx);
    NSString *s = self.itemCountText ?: @"";
    NSFont *subFont = [NSFont systemFontOfSize:11.0];
    NSDictionary *attrs = @{NSFontAttributeName : subFont};
    CGFloat w = MIN(maxW, ceil([s sizeWithAttributes:attrs].width));
    return NSMakeRect(tx, floor(b.size.height * 0.5) - 16.0, w, 15.0);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    /* Bottom 1px separator hairline */
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(0, 0, b.size.width, 1.0), NSCompositingOperationSourceOver);

    CGFloat tx = self.titleMinX > 0.0 ? self.titleMinX : 82.0;
    CGFloat maxX = [self effectiveTitleMaxX];
    CGFloat tw = MAX(0.0, maxX - tx);
    if (tw <= 4.0)
        return;

    NSFont *titleFont = [NSFont systemFontOfSize:14.0 weight:NSFontWeightSemibold];
    NSFont *subFont = [NSFont systemFontOfSize:11.0];
    NSString *t = self.folderTitle ?: @"Atlas";
    NSString *s = self.itemCountText ?: @"";

    NSRect titleRect = NSMakeRect(tx, floor(b.size.height * 0.5) - 1.0, tw, 19.0);
    NSRect subRect = NSMakeRect(tx, floor(b.size.height * 0.5) - 16.0, tw, 15.0);
    FLDrawSingleLineTruncatedText(t, titleRect, titleFont, [NSColor labelColor],
                                  NSTextAlignmentLeft);
    FLDrawSingleLineTruncatedText(s, subRect, subFont, [NSColor secondaryLabelColor],
                                  NSTextAlignmentLeft);
}

@end

/* ---- Icon Grid Tile (NON-FLIPPED so 40pt CoreGlyphs symbols render upright & crisp) ---- */

@interface FLIconTileView : NSView
@property (nonatomic, strong) FLFileItem *item;
@property (nonatomic, assign) NSInteger index;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL clickAction;
@property (nonatomic, assign) SEL doubleClickAction;
+ (NSRect)pillRectForName:(NSString *)name font:(NSFont *)font inTileBounds:(NSRect)b;
+ (NSRect)labelRectForName:(NSString *)name font:(NSFont *)font inTileBounds:(NSRect)b;
@end

@implementation FLIconTileView

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

+ (NSRect)pillRectForName:(NSString *)name font:(NSFont *)font inTileBounds:(NSRect)b {
    NSDictionary *measureAttrs = @{NSFontAttributeName : font ?: [NSFont systemFontOfSize:11.5]};
    NSSize textSz = [(name ?: @"") sizeWithAttributes:measureAttrs];
    CGFloat maxLabelW = MAX(20.0, b.size.width - 6.0);
    CGFloat pillW = MIN(maxLabelW, MAX(36.0, ceil(textSz.width) + 10.0));
    CGFloat pillH = 19.0;
    CGFloat pillX = MAX(b.origin.x + 3.0, floor(b.origin.x + (b.size.width - pillW) * 0.5));
    return NSMakeRect(pillX, 8.0, pillW, pillH);
}

+ (NSRect)labelRectForName:(NSString *)name font:(NSFont *)font inTileBounds:(NSRect)b {
    NSRect pillRect = [self pillRectForName:name font:font inTileBounds:b];
    CGFloat padX = 4.0;
    CGFloat lx = MAX(b.origin.x + 2.0, pillRect.origin.x + padX);
    CGFloat lw = MAX(4.0, MIN(NSMaxX(b) - 2.0 - lx, pillRect.size.width - 2.0 * padX));
    return NSMakeRect(lx, pillRect.origin.y, lw, pillRect.size.height);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    if (!self.item)
        return;

    /* Icon well (upper region) */
    CGFloat wellW = 58.0, wellH = 54.0;
    NSRect wellRect =
        NSMakeRect(floor((b.size.width - wellW) * 0.5), b.size.height - wellH - 6.0, wellW, wellH);

    if (self.selected) {
        NSBezierPath *wp = [NSBezierPath bezierPathWithRoundedRect:wellRect
                                                           xRadius:10.0
                                                           yRadius:10.0];
        [[[NSColor controlAccentColor] colorWithAlphaComponent:0.16] setFill];
        [wp fill];
        [[[NSColor controlAccentColor] colorWithAlphaComponent:0.45] setStroke];
        [wp setLineWidth:1.0];
        [wp stroke];
    }

    NSColor *tint = FLIconTintColor(self.item.iconCategory);
    NSImage *sym = FLSystemSymbolImage(self.item.symbolName, 38.0, tint);
    if (sym) {
        CGFloat sz = 40.0;
        NSRect ir = NSMakeRect(floor(NSMidX(wellRect) - sz * 0.5),
                               floor(NSMidY(wellRect) - sz * 0.5), sz, sz);
        [sym drawInRect:ir
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }

    /* Centered tail-truncated label in lower region (never left-clips in Cocotron). */
    NSFont *font = self.selected ? [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium]
                                 : [NSFont systemFontOfSize:11.5];
    NSColor *fg = self.selected ? [NSColor whiteColor] : [NSColor labelColor];
    NSString *name = self.item.name ?: @"";
    NSRect pillRect = [FLIconTileView pillRectForName:name font:font inTileBounds:b];

    if (self.selected) {
        NSBezierPath *lp = [NSBezierPath bezierPathWithRoundedRect:pillRect
                                                           xRadius:5.0
                                                           yRadius:5.0];
        [[NSColor selectedContentBackgroundColor] setFill];
        [lp fill];
    }

    NSRect drawRect = [FLIconTileView labelRectForName:name font:font inTileBounds:b];
    FLDrawSingleLineTruncatedText(name, drawRect, font, fg, NSTextAlignmentCenter);
}

- (void)mouseDown:(NSEvent *)event {
    FLIconTileView *keepAlive = self;
    id tgt = keepAlive.target;
    SEL clickSel = keepAlive.clickAction;
    SEL dblSel = keepAlive.doubleClickAction;
    NSInteger clicks = [event clickCount];
    if (tgt && clickSel) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [tgt performSelector:clickSel withObject:keepAlive];
#pragma clang diagnostic pop
    }
    if (clicks >= 2 && tgt && dblSel) {
        __weak id weakTgt = tgt;
        dispatch_async(dispatch_get_main_queue(), ^{
            id strongTgt = weakTgt;
            if (strongTgt) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                [strongTgt performSelector:dblSel withObject:keepAlive];
#pragma clang diagnostic pop
            }
        });
    }
}

- (void)scrollWheel:(NSEvent *)event {
    [[self superview] scrollWheel:event];
}

- (nullable NSMenu *)menuForEvent:(NSEvent *)event {
    if (self.target && self.clickAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.clickAction withObject:self];
#pragma clang diagnostic pop
    }
    NSView *sv = [self superview];
    if (sv && [sv respondsToSelector:@selector(contextMenuForTileIndex:)]) {
        return ((NSMenu * (*)(id, SEL, NSInteger))
                    objc_msgSend)(sv, @selector(contextMenuForTileIndex:), self.index);
    }
    return [sv menuForEvent:event];
}

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [self menuForEvent:event];
    if (menu) {
        NSView *hostView = [[self window] contentView] ?: self;
        [NSMenu popUpContextMenu:menu withEvent:event forView:hostView];
    }
}

@end

/* ---- Icon Grid Document View (flipped top-down flow of non-flipped FLIconTileView) ---- */

@interface FLIconGridView : NSView
@property (nonatomic, strong) NSArray<FLFileItem *> *items;
@property (nonatomic, assign) NSInteger selectedIndex;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL selectionAction;
@property (nonatomic, assign) SEL openAction;
- (void)reloadGridForWidth:(CGFloat)containerWidth;
- (nullable NSMenu *)contextMenuForTileIndex:(NSInteger)index;
@end

@implementation FLIconGridView

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor controlBackgroundColor] setFill];
    NSRectFill(dirtyRect);
}

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    NSString *rawChars = [event charactersIgnoringModifiers] ?: @"";
    if (kc == 53 || [rawChars isEqualToString:@"\x1b"]) {
        if (self.target && [self.target respondsToSelector:@selector(fileTableDidPressEscape)] &&
            [(id<FLFileTableKeyDelegate>)self.target fileTableDidPressEscape]) {
            return YES;
        }
    }
    NSEventModifierFlags flags =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    if ((flags & NSEventModifierFlagCommand) != 0 && (flags & NSEventModifierFlagShift) == 0 &&
        (flags & NSEventModifierFlagOption) == 0 && (flags & NSEventModifierFlagControl) == 0) {
        NSString *chars = [rawChars lowercaseString];
        if ([chars isEqualToString:@"n"]) {
            return [NSApp sendAction:@selector(menuNewWindow:) to:nil from:self];
        }
        if ([chars isEqualToString:@"i"]) {
            return [NSApp sendAction:@selector(menuGetInfo:) to:nil from:self];
        }
        if ([chars isEqualToString:@"w"] && self.target &&
            [self.target respondsToSelector:@selector(fileTableDidPressCloseWindow)] &&
            [(id<FLFileTableKeyDelegate>)self.target fileTableDidPressCloseWindow]) {
            return YES;
        }
    }
    return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent *)event {
    unsigned short kc = [event keyCode];
    NSString *chars = [event charactersIgnoringModifiers] ?: @"";
    unichar ch = (chars.length > 0) ? [chars characterAtIndex:0] : 0;
    if (kc == 53 || [chars isEqualToString:@"\x1b"]) {
        if (self.target && [self.target respondsToSelector:@selector(fileTableDidPressEscape)] &&
            [(id<FLFileTableKeyDelegate>)self.target fileTableDidPressEscape]) {
            return;
        }
    }
    NSEventModifierFlags flags =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    if ((ch == NSBackspaceCharacter || ch == NSDeleteCharacter || kc == 51 || kc == 117) &&
        ((flags & NSEventModifierFlagCommand) != 0)) {
        if (self.target && [self.target respondsToSelector:@selector(fileTableDidPressDelete)]) {
            [(id<FLFileTableKeyDelegate>)self.target fileTableDidPressDelete];
            return;
        }
    }
    [super keyDown:event];
}

- (nullable NSMenu *)contextMenuForTileIndex:(NSInteger)index {
    if (self.target && [self.target respondsToSelector:@selector(contextMenuForItemAtIndex:)]) {
        return [(id<FLFileTableKeyDelegate>)self.target contextMenuForItemAtIndex:index];
    }
    return nil;
}

- (nullable NSMenu *)menuForEvent:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    for (NSView *v in self.subviews) {
        if ([v isKindOfClass:[FLIconTileView class]] && NSPointInRect(pt, [v frame])) {
            FLIconTileView *tile = (FLIconTileView *)v;
            [self _tileClicked:tile];
            return [self contextMenuForTileIndex:tile.index];
        }
    }
    return [self contextMenuForTileIndex:-1];
}

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [self menuForEvent:event];
    if (menu) {
        NSView *hostView = [[self window] contentView] ?: self;
        [NSMenu popUpContextMenu:menu withEvent:event forView:hostView];
    }
}

- (void)scrollWheel:(NSEvent *)event {
    NSScrollView *sv = [self enclosingScrollView];
    if (sv) {
        [sv scrollWheel:event];
    } else {
        [super scrollWheel:event];
    }
}

- (void)reloadGridForWidth:(CGFloat)containerWidth {
    NSArray *subs = [[self subviews] copy];
    for (NSView *v in subs)
        [v removeFromSuperview];

    CGFloat w = MAX(240.0, containerWidth);
    CGFloat tileW = 108.0;
    CGFloat tileH = 94.0;
    CGFloat gapX = 10.0;
    CGFloat gapY = 10.0;
    CGFloat padX = 16.0;
    CGFloat padY = 14.0;

    NSInteger cols = MAX(1, (NSInteger)floor((w - padX * 2.0 + gapX) / (tileW + gapX)));
    NSInteger count = (NSInteger)self.items.count;
    NSInteger rows = (count > 0) ? ((count + cols - 1) / cols) : 1;
    CGFloat totalH = MAX(320.0, padY * 2.0 + rows * tileH + MAX(0, rows - 1) * gapY);

    [self setFrameSize:NSMakeSize(w, totalH)];

    for (NSInteger i = 0; i < count; i++) {
        NSInteger r = i / cols;
        NSInteger c = i % cols;
        CGFloat x = padX + c * (tileW + gapX);
        CGFloat y = padY + r * (tileH + gapY);

        FLIconTileView *tile =
            [[FLIconTileView alloc] initWithFrame:NSMakeRect(x, y, tileW, tileH)];
        tile.item = self.items[(NSUInteger)i];
        tile.index = i;
        tile.selected = (i == self.selectedIndex);
        tile.target = self;
        tile.clickAction = @selector(_tileClicked:);
        tile.doubleClickAction = @selector(_tileDoubleClicked:);
        [self addSubview:tile];
    }
    [self setNeedsDisplay:YES];
}

- (void)setSelectedIndex:(NSInteger)selectedIndex {
    _selectedIndex = selectedIndex;
    for (NSView *v in self.subviews) {
        if ([v isKindOfClass:[FLIconTileView class]]) {
            FLIconTileView *t = (FLIconTileView *)v;
            BOOL sel = (t.index == selectedIndex);
            if (t.selected != sel) {
                t.selected = sel;
                [t setNeedsDisplay:YES];
            }
        }
    }
}

- (void)_tileClicked:(FLIconTileView *)tile {
    self.selectedIndex = tile.index;
    if (self.target && self.selectionAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.selectionAction withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)_tileDoubleClicked:(FLIconTileView *)tile {
    self.selectedIndex = tile.index;
    if (self.target && self.openAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.openAction withObject:self];
#pragma clang diagnostic pop
    }
}

@end

/* ---- Clickable Breadcrumb Path Bar (NON-FLIPPED) ---- */

@interface FLPathBarView : NSView
@property (nonatomic, copy) NSString *currentPath;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL navigateAction;
@property (nonatomic, copy, nullable) NSString *clickedPath;
@end

@interface FLPathBarView ()
@property (nonatomic, strong) NSMutableArray<NSValue *> *segmentRects;
@property (nonatomic, strong) NSMutableArray<NSString *> *segmentPaths;
@end

@implementation FLPathBarView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _segmentRects = [NSMutableArray array];
        _segmentPaths = [NSMutableArray array];
    }
    return self;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(b);

    /* Top 1px separator */
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(0, b.size.height - 1.0, b.size.width, 1.0),
                             NSCompositingOperationSourceOver);

    [self.segmentRects removeAllObjects];
    [self.segmentPaths removeAllObjects];

    NSString *std = [(self.currentPath ?: @"/") stringByStandardizingPath];
    NSMutableArray<NSString *> *parts = [NSMutableArray arrayWithObject:@"/"];
    NSMutableArray<NSString *> *labels = [NSMutableArray arrayWithObject:@"EdenOS"];

    if (![std isEqualToString:@"/"]) {
        NSArray<NSString *> *comps = [std pathComponents];
        NSString *acc = @"/";
        for (NSString *c in comps) {
            if ([c isEqualToString:@"/"] || c.length == 0)
                continue;
            acc = [acc stringByAppendingPathComponent:c];
            [parts addObject:acc];
            [labels addObject:c];
        }
    }

    CGFloat x = 12.0;
    NSFont *font = [NSFont systemFontOfSize:11.5];
    NSFont *lastFont = [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium];
    NSImage *chev = FLSystemSymbolImage(@"chevron.right", 9.0, [NSColor tertiaryLabelColor]);

    for (NSUInteger i = 0; i < parts.count; i++) {
        BOOL isLast = (i + 1 == parts.count);
        NSString *symName = (i == 0) ? @"externaldrive" : @"folder.fill";
        NSColor *iconCol = (i == 0) ? [NSColor secondaryLabelColor] : [NSColor controlAccentColor];
        NSImage *icon = FLSystemSymbolImage(symName, 12.0, iconCol);

        NSString *lbl = labels[i];
        NSDictionary *attrs = @{
            NSFontAttributeName : isLast ? lastFont : font,
            NSForegroundColorAttributeName : isLast ? [NSColor labelColor]
                                                    : [NSColor secondaryLabelColor],
        };
        NSSize sz = [lbl sizeWithAttributes:attrs];
        CGFloat segW = (icon ? 16.0 : 0.0) + ceil(sz.width) + 6.0;
        if (x + segW > b.size.width - 10.0)
            break;

        NSRect segRect = NSMakeRect(x, 1.0, segW, b.size.height - 2.0);
        [self.segmentRects addObject:[NSValue valueWithRect:segRect]];
        [self.segmentPaths addObject:parts[i]];

        if (icon) {
            NSRect ir = NSMakeRect(x, floor((b.size.height - 12.0) * 0.5), 12.0, 12.0);
            [icon drawInRect:ir
                    fromRect:NSZeroRect
                   operation:NSCompositingOperationSourceOver
                    fraction:1.0];
        }
        CGFloat tx = x + (icon ? 16.0 : 0.0);
        CGFloat ty = floor((b.size.height - sz.height) * 0.5);
        [lbl drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];

        x += segW;
        if (!isLast && chev && x + 14.0 < b.size.width - 10.0) {
            NSRect cr = NSMakeRect(x + 1.0, floor((b.size.height - 9.0) * 0.5), 9.0, 9.0);
            [chev drawInRect:cr
                    fromRect:NSZeroRect
                   operation:NSCompositingOperationSourceOver
                    fraction:0.85];
            x += 14.0;
        }
    }
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    for (NSUInteger i = 0; i < self.segmentRects.count; i++) {
        NSRect r = [self.segmentRects[i] rectValue];
        if (NSPointInRect(pt, r)) {
            self.clickedPath = self.segmentPaths[i];
            if (self.target && self.navigateAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                [self.target performSelector:self.navigateAction withObject:self];
#pragma clang diagnostic pop
            }
            return;
        }
    }
}

@end

/* ---- Bottom Status Bar (NON-FLIPPED) ---- */

@interface FLStatusBarView : NSView
@property (nonatomic, copy) NSString *statusText;
@end

@implementation FLStatusBarView

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    [[NSColor underPageBackgroundColor] setFill];
    NSRectFill(b);

    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(0, b.size.height - 1.0, b.size.width, 1.0),
                             NSCompositingOperationSourceOver);

    NSDictionary *attrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.0],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
    };
    NSString *s = self.statusText ?: @"";
    NSSize sz = [s sizeWithAttributes:attrs];
    CGFloat tx = MAX(12.0, floor((b.size.width - sz.width) * 0.5));
    CGFloat ty = floor((b.size.height - sz.height) * 0.5) + 1.0;
    [s drawAtPoint:NSMakePoint(tx, ty) withAttributes:attrs];
}

@end

/* ---- Drag-and-Drop Content Container ---- */

@protocol FLDropTargetDelegate <NSObject>
- (BOOL)handleDroppedFileURLs:(NSArray<NSURL *> *)urls;
@end

@interface FLDropContainerView : NSView
@property (nonatomic, weak, nullable) id<FLDropTargetDelegate> dropDelegate;
@end

@implementation FLDropContainerView

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    NSPasteboard *pb = [sender draggingPasteboard];
    if ([[pb types] containsObject:NSPasteboardTypeFileURL]) {
        return NSDragOperationCopy;
    }
    return NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    NSPasteboard *pb = [sender draggingPasteboard];
    if (![[pb types] containsObject:NSPasteboardTypeFileURL])
        return NO;
    NSArray *urls = [pb readObjectsForClasses:@[ [NSURL class] ] options:nil];
    if (urls.count > 0 &&
        [self.dropDelegate respondsToSelector:@selector(handleDroppedFileURLs:)]) {
        return [self.dropDelegate handleDroppedFileURLs:urls];
    }
    return NO;
}

@end

/* ========================================================================= */
/* FLBrowserController                                                       */
/* ========================================================================= */

@interface FLBrowserController () <FLSidebarViewDelegate, FLFileTableKeyDelegate,
                                   FLDropTargetDelegate, NSMenuDelegate>

@property (nonatomic, readwrite, strong) NSWindow *window;
@property (nonatomic, readwrite, copy) NSString *currentPath;
@property (nonatomic, readwrite, assign) FLViewMode viewMode;
@property (nonatomic, readwrite, strong) NSArray<FLFileItem *> *displayedItems;

@property (nonatomic, strong) NSArray<FLFileItem *> *allItems;
@property (nonatomic, strong) NSMutableArray<NSString *> *history;
@property (nonatomic, assign) NSInteger historyIndex;
@property (nonatomic, assign) FLSortKey sortKey;
@property (nonatomic, assign) BOOL sortAscending;
@property (nonatomic, copy) NSString *searchQuery;

@property (nonatomic, strong) FLSplitView *splitView;
@property (nonatomic, strong) FLSidebarView *sidebarView;
@property (nonatomic, strong) FLDropContainerView *rightContainer;

/* Toolbar */
@property (nonatomic, strong) NSVisualEffectView *toolbarEffectView;
@property (nonatomic, strong) FLToolbarContentView *toolbarContent;
@property (nonatomic, strong) FLToolbarIconButton *backButton;
@property (nonatomic, strong) FLToolbarIconButton *forwardButton;
@property (nonatomic, strong) NSSegmentedControl *viewModeControl;
@property (nonatomic, strong) FLToolbarIconButton *createFolderButton;
@property (nonatomic, strong) FLToolbarIconButton *infoButton;
@property (nonatomic, strong) FLToolbarIconButton *trashButton;
@property (nonatomic, strong) NSButton *emptyTrashButton;
@property (nonatomic, strong) NSSearchField *searchField;

/* Content views */
@property (nonatomic, strong) FLScrollView *listScrollView;
@property (nonatomic, strong) FLFileTableView *tableView;
@property (nonatomic, strong) FLScrollView *gridScrollView;
@property (nonatomic, strong) FLIconGridView *gridView;

/* Bottom bars */
@property (nonatomic, strong) FLPathBarView *pathBarView;
@property (nonatomic, strong) FLStatusBarView *statusBarView;

/* Inspector */
@property (nonatomic, strong) FLInspectorPanel *inspectorPanel;
@property (nonatomic, assign) BOOL isClosing;
@property (nonatomic, assign) BOOL isClampingFrame;
@property (nonatomic, assign) BOOL isDarkMode;
@property (nonatomic, assign) BOOL isApplyingTheme;
@property (nonatomic, assign) BOOL isFlushingDisplay;
@property (nonatomic, assign) BOOL isPresentingWindow;
@property (nonatomic, assign) BOOL isUpdatingItems;
@property (nonatomic, assign) BOOL isNavigating;
@property (nonatomic, assign) NSUInteger synchronousFlushCount;
@property (nonatomic, assign) CFAbsoluteTime lastFocusFlushTime;

@end

@implementation FLBrowserController

- (instancetype)initWithInitialPath:(nullable NSString *)initialPath {
    self = [super init];
    if (self) {
        _history = [NSMutableArray array];
        _historyIndex = -1;
        _sortKey = FLSortKeyName;
        _sortAscending = YES;
        _viewMode = FLViewModeList;
        _searchQuery = @"";
        _allItems = @[];
        _displayedItems = @[];
        _inspectorPanel = [[FLInspectorPanel alloc] init];

        NSString *start = (initialPath.length > 0) ? initialPath : @"/Applications";
        if (![[NSFileManager defaultManager] fileExistsAtPath:start]) {
            start = [FLFileModel homeDirectory];
        }
        [self _buildWindow];
        [self navigateToPath:start pushHistory:YES];
    }
    return self;
}

- (void)dealloc {
    [NSObject cancelPreviousPerformRequestsWithTarget:self];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    if (_window) {
        [_window setDelegate:nil];
    }
}

- (void)_buildWindow {
    CGFloat wx = 160.0, wy = 118.0;
    const char *envX = getenv("ATLAS_WINDOW_X");
    const char *envY = getenv("ATLAS_WINDOW_Y");
    if (envX && envX[0])
        wx = (CGFloat)atof(envX);
    if (envY && envY[0])
        wy = (CGFloat)atof(envY);
    NSRect winRect = NSMakeRect(wx, wy, 960, 584);
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                       NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;

    self.window = [[NSWindow alloc] initWithContentRect:winRect
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [self.window setReleasedWhenClosed:NO];
    if (getenv("FILER_SELFTEST_MODE")) {
        [self.window setAutodisplay:NO];
    }
    [self.window setTitle:@"Atlas"];
    [self.window setMinSize:NSMakeSize(760, 480)];
    [self.window setDelegate:self];
    self.isDarkMode = FLIsDarkMode();
    FLApplyAppearance(self.isDarkMode, self.window);
    [self.window setBackgroundColor:[NSColor windowBackgroundColor]];
    [self.window registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];

    NSView *content = [self.window contentView];
    NSRect cb = [content bounds];

    self.splitView = [[FLSplitView alloc] initWithFrame:cb];
    [self.splitView setVertical:YES];
    [self.splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [self.splitView setDelegate:self];
    [self.splitView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    /* Left frosted sidebar (212pt) */
    CGFloat sidebarW = 212.0;
    self.sidebarView =
        [[FLSidebarView alloc] initWithFrame:NSMakeRect(0, 0, sidebarW, cb.size.height)];
    self.sidebarView.delegate = self;
    [self.sidebarView setAutoresizingMask:NSViewHeightSizable];

    /* Right content container */
    CGFloat rightW = cb.size.width - sidebarW - 1.0;
    self.rightContainer = [[FLDropContainerView alloc]
        initWithFrame:NSMakeRect(sidebarW + 1.0, 0, rightW, cb.size.height)];
    self.rightContainer.dropDelegate = self;
    [self.rightContainer registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    [self.rightContainer setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    [self _buildToolbarInContainer:self.rightContainer];
    [self _buildBottomBarsInContainer:self.rightContainer];
    [self _buildContentViewsInContainer:self.rightContainer];

    [self.splitView addSubview:self.sidebarView];
    [self.splitView addSubview:self.rightContainer];
    [self.splitView setPosition:sidebarW ofDividerAtIndex:0];
    [self.splitView adjustSubviews];
    [self _updateToolbarTitleBounds];
    [content addSubview:self.splitView];
}

- (void)_buildToolbarInContainer:(NSView *)container {
    NSRect cb = [container bounds];
    CGFloat tbH = 50.0;

    self.toolbarEffectView = [[NSVisualEffectView alloc]
        initWithFrame:NSMakeRect(0, cb.size.height - tbH, cb.size.width, tbH)];
    [self.toolbarEffectView setMaterial:NSVisualEffectMaterialHeaderView];
    [self.toolbarEffectView setBlendingMode:NSVisualEffectBlendingModeWithinWindow];
    [self.toolbarEffectView setState:NSVisualEffectStateFollowsWindowActiveState];
    [self.toolbarEffectView setAutoresizingMask:(NSViewWidthSizable | NSViewMinYMargin)];

    self.toolbarContent =
        [[FLToolbarContentView alloc] initWithFrame:[self.toolbarEffectView bounds]];
    [self.toolbarContent setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.toolbarEffectView addSubview:self.toolbarContent];

    /* Back & Forward buttons */
    self.backButton = [[FLToolbarIconButton alloc] initWithFrame:NSMakeRect(12, 11, 28, 28)];
    self.backButton.symbolName = @"chevron.left";
    self.backButton.enabled = NO;
    self.backButton.target = self;
    self.backButton.action = @selector(goBack:);
    [self.toolbarContent addSubview:self.backButton];

    self.forwardButton = [[FLToolbarIconButton alloc] initWithFrame:NSMakeRect(44, 11, 28, 28)];
    self.forwardButton.symbolName = @"chevron.right";
    self.forwardButton.enabled = NO;
    self.forwardButton.target = self;
    self.forwardButton.action = @selector(goForward:);
    [self.toolbarContent addSubview:self.forwardButton];

    /* Right-side controls laid out from right to left */
    CGFloat rightEdge = cb.size.width - 12.0;

    /* Live search field */
    CGFloat searchW = 166.0;
    self.searchField = [[FLFirstMouseSearchField alloc]
        initWithFrame:NSMakeRect(rightEdge - searchW, 12, searchW, 26)];
    [[self.searchField cell] setPlaceholderString:@"Filter"];
    [self.searchField setAutoresizingMask:NSViewMinXMargin];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(_searchFieldAction:)];
    [self.toolbarContent addSubview:self.searchField];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_searchTextDidChange:)
                                                 name:NSControlTextDidChangeNotification
                                               object:self.searchField];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_searchTextDidEndEditing:)
                                                 name:NSControlTextDidEndEditingNotification
                                               object:self.searchField];
    rightEdge -= (searchW + 10.0);

    /* Action buttons: Trash, Info, New Folder */
    self.trashButton =
        [[FLToolbarIconButton alloc] initWithFrame:NSMakeRect(rightEdge - 28, 11, 28, 28)];
    self.trashButton.symbolName = @"trash";
    self.trashButton.destructive = YES;
    self.trashButton.target = self;
    self.trashButton.action = @selector(moveSelectedToTrash:);
    [self.trashButton setAutoresizingMask:NSViewMinXMargin];
    [self.toolbarContent addSubview:self.trashButton];
    rightEdge -= 34.0;

    self.infoButton =
        [[FLToolbarIconButton alloc] initWithFrame:NSMakeRect(rightEdge - 28, 11, 28, 28)];
    self.infoButton.symbolName = @"info.circle";
    self.infoButton.target = self;
    self.infoButton.action = @selector(showGetInfo:);
    [self.infoButton setAutoresizingMask:NSViewMinXMargin];
    [self.toolbarContent addSubview:self.infoButton];
    rightEdge -= 34.0;

    self.createFolderButton =
        [[FLToolbarIconButton alloc] initWithFrame:NSMakeRect(rightEdge - 28, 11, 28, 28)];
    self.createFolderButton.symbolName = @"folder.badge.plus";
    self.createFolderButton.target = self;
    self.createFolderButton.action = @selector(newFolder:);
    [self.createFolderButton setAutoresizingMask:NSViewMinXMargin];
    [self.toolbarContent addSubview:self.createFolderButton];
    rightEdge -= 38.0;

    /* View-mode NSSegmentedControl (List | Grid) */
    CGFloat segW = 92.0;
    self.viewModeControl = [[FLViewModeSegmentedControl alloc]
        initWithFrame:NSMakeRect(rightEdge - segW, 12, segW, 26)];
    [self.viewModeControl setSegmentCount:2];
    [self.viewModeControl setWidth:44.0 forSegment:0];
    [self.viewModeControl setWidth:44.0 forSegment:1];
    [self.viewModeControl setLabel:@"List" forSegment:0];
    [self.viewModeControl setLabel:@"Grid" forSegment:1];
    [self.viewModeControl setSelectedSegment:0];
    [self.viewModeControl setTarget:self];
    [self.viewModeControl setAction:@selector(_viewModeSegmentChanged:)];
    [self.viewModeControl setAutoresizingMask:NSViewMinXMargin];
    [self.toolbarContent addSubview:self.viewModeControl];
    rightEdge -= (segW + 10.0);

    /* Empty Trash button (hidden unless viewing ~/.Trash) */
    self.emptyTrashButton =
        [[FLFirstMouseButton alloc] initWithFrame:NSMakeRect(rightEdge - 86, 12, 86, 26)];
    [self.emptyTrashButton setTitle:@"Empty Trash"];
    [self.emptyTrashButton setBezelStyle:NSBezelStyleRounded];
    [self.emptyTrashButton setTarget:self];
    [self.emptyTrashButton setAction:@selector(emptyTrash:)];
    [self.emptyTrashButton setHidden:YES];
    [self.emptyTrashButton setAutoresizingMask:NSViewMinXMargin];
    [self.toolbarContent addSubview:self.emptyTrashButton];

    self.toolbarContent.titleMinX = 82.0;
    [self _updateToolbarTitleBounds];

    [container addSubview:self.toolbarEffectView];
}

- (void)_updateToolbarTitleBounds {
    if (!self.toolbarContent || !self.viewModeControl)
        return;
    CGFloat rightBound = self.viewModeControl.frame.origin.x - 10.0;
    if (self.emptyTrashButton && ![self.emptyTrashButton isHidden]) {
        rightBound = MIN(rightBound, self.emptyTrashButton.frame.origin.x - 10.0);
    }
    self.toolbarContent.titleMaxX = rightBound;
}

- (void)_buildBottomBarsInContainer:(NSView *)container {
    NSRect cb = [container bounds];

    self.statusBarView =
        [[FLStatusBarView alloc] initWithFrame:NSMakeRect(0, 0, cb.size.width, 26.0)];
    [self.statusBarView setAutoresizingMask:(NSViewWidthSizable | NSViewMaxYMargin)];
    [container addSubview:self.statusBarView];

    self.pathBarView =
        [[FLPathBarView alloc] initWithFrame:NSMakeRect(0, 26.0, cb.size.width, 26.0)];
    self.pathBarView.target = self;
    self.pathBarView.navigateAction = @selector(_pathBarClicked:);
    [self.pathBarView setAutoresizingMask:(NSViewWidthSizable | NSViewMaxYMargin)];
    [container addSubview:self.pathBarView];
}

- (void)_buildContentViewsInContainer:(NSView *)container {
    NSRect cb = [container bounds];
    CGFloat bottomH = 52.0;
    CGFloat topH = 50.0;
    NSRect contentRect =
        NSMakeRect(0, bottomH, cb.size.width, MAX(120.0, cb.size.height - topH - bottomH));

    /* ---- List View (NSTableView) ---- */
    self.listScrollView = [[FLScrollView alloc] initWithFrame:contentRect];
    [self.listScrollView setHasVerticalScroller:YES];
    [self.listScrollView setHasHorizontalScroller:NO];
    [self.listScrollView setAutohidesScrollers:YES];
    [self.listScrollView setBorderType:NSNoBorder];
    [self.listScrollView setDrawsBackground:YES];
    [self.listScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.listScrollView contentView] setDrawsBackground:YES];
    [[self.listScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.listScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    self.tableView = [[FLFileTableView alloc] initWithFrame:[self.listScrollView bounds]];
    self.tableView.keyDelegate = self;
    [self.tableView setRowHeight:26.0];
    [self.tableView setIntercellSpacing:NSMakeSize(6.0, 2.0)];
    [self.tableView setUsesAlternatingRowBackgroundColors:YES];
    [self.tableView setAllowsMultipleSelection:NO];
    [self.tableView setAllowsColumnSelection:NO];
    [self.tableView setAllowsColumnReordering:NO];
    [self.tableView setBackgroundColor:[NSColor controlBackgroundColor]];
    if ([self.tableView respondsToSelector:@selector(setStyle:)]) {
        [self.tableView setStyle:NSTableViewStyleInset];
    }

    NSTableColumn *nameCol = [[NSTableColumn alloc] initWithIdentifier:@"name"];
    [[nameCol headerCell] setStringValue:@"Name ▴"];
    FLSetColumnFloatProp(nameCol, @selector(setMinWidth:), 160.0);
    FLSetColumnFloatProp(nameCol, @selector(setWidth:), 250.0);
    [nameCol setEditable:NO];
    FLFileNameCell *nameCell = [[FLFileNameCell alloc] initTextCell:@""];
    [nameCell setFont:[NSFont systemFontOfSize:13.0]];
    [nameCell setWraps:NO];
    [nameCell setLineBreakMode:NSLineBreakByTruncatingTail];
    if ([nameCell respondsToSelector:@selector(setUsesSingleLineMode:)]) {
        [nameCell setUsesSingleLineMode:YES];
    }
    [nameCol setDataCell:nameCell];
    [self.tableView addTableColumn:nameCol];

    NSTableColumn *modCol = [[NSTableColumn alloc] initWithIdentifier:@"modified"];
    [[modCol headerCell] setStringValue:@"Date Modified"];
    FLSetColumnFloatProp(modCol, @selector(setMinWidth:), 120.0);
    FLSetColumnFloatProp(modCol, @selector(setWidth:), 186.0);
    [modCol setEditable:NO];
    FLTableTextCell *modCell = [[FLTableTextCell alloc] initTextCell:@""];
    [modCell setFont:[NSFont systemFontOfSize:12.0]];
    [modCell setWraps:NO];
    [modCell setLineBreakMode:NSLineBreakByTruncatingTail];
    if ([modCell respondsToSelector:@selector(setUsesSingleLineMode:)]) {
        [modCell setUsesSingleLineMode:YES];
    }
    [modCol setDataCell:modCell];
    [self.tableView addTableColumn:modCol];

    NSTableColumn *sizeCol = [[NSTableColumn alloc] initWithIdentifier:@"size"];
    [[sizeCol headerCell] setStringValue:@"Size"];
    FLSetColumnFloatProp(sizeCol, @selector(setMinWidth:), 64.0);
    FLSetColumnFloatProp(sizeCol, @selector(setWidth:), 84.0);
    [sizeCol setEditable:NO];
    FLTableTextCell *sizeCell = [[FLTableTextCell alloc] initTextCell:@""];
    [sizeCell setFont:[NSFont systemFontOfSize:12.0]];
    [sizeCell setAlignment:NSTextAlignmentRight];
    [sizeCell setWraps:NO];
    [sizeCell setLineBreakMode:NSLineBreakByTruncatingTail];
    if ([sizeCell respondsToSelector:@selector(setUsesSingleLineMode:)]) {
        [sizeCell setUsesSingleLineMode:YES];
    }
    [sizeCol setDataCell:sizeCell];
    [self.tableView addTableColumn:sizeCol];

    NSTableColumn *kindCol = [[NSTableColumn alloc] initWithIdentifier:@"kind"];
    [[kindCol headerCell] setStringValue:@"Kind"];
    FLSetColumnFloatProp(kindCol, @selector(setMinWidth:), 110.0);
    FLSetColumnFloatProp(kindCol, @selector(setWidth:), 164.0);
    [kindCol setEditable:NO];
    FLTableTextCell *kindCell = [[FLTableTextCell alloc] initTextCell:@""];
    [kindCell setFont:[NSFont systemFontOfSize:12.0]];
    [kindCell setWraps:NO];
    [kindCell setLineBreakMode:NSLineBreakByTruncatingTail];
    if ([kindCell respondsToSelector:@selector(setUsesSingleLineMode:)]) {
        [kindCell setUsesSingleLineMode:YES];
    }
    [kindCol setDataCell:kindCell];
    [self.tableView addTableColumn:kindCol];

    [self.tableView setDataSource:self];
    [self.tableView setDelegate:self];
    [self.tableView setTarget:self];
    [self.tableView setDoubleAction:@selector(openSelectedItem:)];
    [self.listScrollView setDocumentView:self.tableView];
    [self.listScrollView tile];
    [container addSubview:self.listScrollView];

    /* ---- Icon Grid View ---- */
    self.gridScrollView = [[FLScrollView alloc] initWithFrame:contentRect];
    [self.gridScrollView setHasVerticalScroller:YES];
    [self.gridScrollView setHasHorizontalScroller:NO];
    [self.gridScrollView setAutohidesScrollers:YES];
    [self.gridScrollView setBorderType:NSNoBorder];
    [self.gridScrollView setDrawsBackground:YES];
    [self.gridScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.gridScrollView contentView] setDrawsBackground:YES];
    [[self.gridScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.gridScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.gridScrollView setHidden:YES];

    self.gridView = [[FLIconGridView alloc]
        initWithFrame:NSMakeRect(0, 0, contentRect.size.width, contentRect.size.height)];
    self.gridView.selectedIndex = -1;
    self.gridView.target = self;
    self.gridView.selectionAction = @selector(_gridSelectionChanged:);
    self.gridView.openAction = @selector(openSelectedItem:);
    [self.gridScrollView setDocumentView:self.gridView];
    [container addSubview:self.gridScrollView];
}

- (CGFloat)_backingScaleForScreen:(nullable NSScreen *)screen {
    NSScreen *scr = screen ?: [self.window screen] ?: [NSScreen mainScreen];
    CGFloat scale = 1.0;
    if (scr && [scr respondsToSelector:@selector(backingScaleFactor)]) {
        scale = [scr backingScaleFactor];
    } else if (self.window && [self.window respondsToSelector:@selector(backingScaleFactor)]) {
        scale = [self.window backingScaleFactor];
    }
    return (CGFloat)hm_clamp_scale(scale);
}

- (NSRect)_workAreaForScreen:(nullable NSScreen *)screen {
    NSScreen *scr = screen ?: [self.window screen] ?: [NSScreen mainScreen];
    NSRect sf = scr ? [scr frame] : NSMakeRect(0.0, 0.0, 1280.0, 800.0);
    NSRect vf = scr ? [scr visibleFrame] : NSZeroRect;
    CGFloat scale = [self _backingScaleForScreen:scr];
    FLRectPt wa = fl_work_area_pt(FLRectPtFromNSRect(sf), FLRectPtFromNSRect(vf),
                                  (scr != nil) ? 1 : 0, (double)scale);
    return FLNSRectFromRectPt(wa);
}

- (NSRect)currentWorkArea {
    return [self _workAreaForScreen:[self.window screen]];
}

- (NSRect)_clampFrameToWorkArea:(NSRect)frame forScreen:(nullable NSScreen *)screen {
    NSRect wa = [self _workAreaForScreen:screen];
    NSSize minSz = self.window ? [self.window minSize]
                               : NSMakeSize(FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT);
    CGFloat scale = [self _backingScaleForScreen:screen];
    FLRectPt clamped =
        fl_clamp_frame_to_work_area(FLRectPtFromNSRect(frame), FLRectPtFromNSRect(wa),
                                    (double)minSz.width, (double)minSz.height, (double)scale);
    return FLNSRectFromRectPt(clamped);
}

- (NSRect)clampedStandardFrame {
    NSScreen *scr = [self.window screen];
    NSRect wa = [self _workAreaForScreen:scr];
    NSSize minSz = self.window ? [self.window minSize]
                               : NSMakeSize(FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT);
    CGFloat scale = [self _backingScaleForScreen:scr];
    FLRectPt target = fl_standard_zoom_frame(FLRectPtFromNSRect(wa), (double)minSz.width,
                                             (double)minSz.height, (double)scale);
    return FLNSRectFromRectPt(target);
}

- (void)_layoutTableColumns {
    CGFloat scrollW = self.listScrollView.bounds.size.width;
    if (scrollW < 420.0)
        scrollW = 740.0;
    /* Account for 4 columns * 6pt intercellSpacing (24pt) + inset/scroller margin (24pt). */
    CGFloat avail = MAX(400.0, scrollW - 48.0);
    CGFloat sizeW = 84.0;
    CGFloat modW = 186.0;
    CGFloat kindW = 164.0;
    CGFloat nameW = MAX(180.0, avail - sizeW - modW - kindW);
    if (nameW + modW + sizeW + kindW > avail) {
        CGFloat excess = (nameW + modW + sizeW + kindW) - avail;
        CGFloat trimMod = MIN(40.0, excess * 0.5);
        modW -= trimMod;
        kindW = MAX(124.0, kindW - (excess - trimMod));
    }

    NSTableColumn *nameCol = [self.tableView tableColumnWithIdentifier:@"name"];
    NSTableColumn *modCol = [self.tableView tableColumnWithIdentifier:@"modified"];
    NSTableColumn *sizeCol = [self.tableView tableColumnWithIdentifier:@"size"];
    NSTableColumn *kindCol = [self.tableView tableColumnWithIdentifier:@"kind"];

    FLSetColumnFloatProp(nameCol, @selector(setWidth:), nameW);
    FLSetColumnFloatProp(modCol, @selector(setWidth:), modW);
    FLSetColumnFloatProp(sizeCol, @selector(setWidth:), sizeW);
    FLSetColumnFloatProp(kindCol, @selector(setWidth:), kindW);

    [self.tableView tile];
    if (kindCol && [kindCol width] < 120.0) {
        FLSetColumnFloatProp(kindCol, @selector(setWidth:), 120.0);
    }
    [self.listScrollView tile];
    [self.tableView setNeedsDisplay:YES];
    [[self.tableView headerView] setNeedsDisplay:YES];
    [[[self.tableView headerView] superview] setNeedsDisplay:YES];
}

- (void)_markViewTreeNeedsDisplay:(nullable NSView *)view {
    if (!view || [view isHidden])
        return;
    [view setNeedsDisplay:YES];
    for (NSView *sub in [view subviews]) {
        [self _markViewTreeNeedsDisplay:sub];
    }
}

- (void)_wakeAppRunLoopNow {
    if (getenv("FILER_SELFTEST_MODE") || !NSApp)
        return;
    if (![NSThread isMainThread]) {
        CFRunLoopWakeUp(CFRunLoopGetMain());
        return;
    }
    NSEvent *wake = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                       location:NSZeroPoint
                                  modifierFlags:0
                                      timestamp:0
                                   windowNumber:0
                                        context:nil
                                        subtype:0
                                          data1:0
                                          data2:0];
    if (wake) {
        [NSApp postEvent:wake atStart:NO];
    }
    if ([NSApp respondsToSelector:@selector(_wakeUp)]) {
        [NSApp _wakeUp];
    }
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

- (void)_settleWindowFlush {
    if (!self.window || self.isClosing || getenv("FILER_SELFTEST_MODE"))
        return;
    if ([self.window isVisible] && [self.window viewsNeedDisplay]) {
        [self.window flushWindow];
    }
}

- (void)_flushWindowDisplayNow {
    if (!self.window || self.isClosing || self.isFlushingDisplay)
        return;
    if (getenv("FILER_SELFTEST_MODE")) {
        [self.window setViewsNeedDisplay:NO];
        return;
    }
    self.isFlushingDisplay = YES;
    NSView *content = [self.window contentView];
    NSView *rootView = [content superview] ?: content;
    [self _markViewTreeNeedsDisplay:rootView];
    [[self.tableView headerView] setNeedsDisplay:YES];
    [[[self.tableView headerView] superview] setNeedsDisplay:YES];
    if ([self.window isVisible]) {
        /* display already presents through the window's disabled-flush cycle;
         * an extra flush here only submits the same full window twice (#149). */
        [self.window display];
        [self.window setViewsNeedDisplay:NO];
        [NSObject cancelPreviousPerformRequestsWithTarget:self
                                                 selector:@selector(_settleWindowFlush)
                                                   object:nil];
        [self performSelector:@selector(_settleWindowFlush) withObject:nil afterDelay:0.08];
    }
    self.isFlushingDisplay = NO;
}

- (void)_flushAndWakeDisplayNow {
    if (!self.window || self.isClosing)
        return;
    self.synchronousFlushCount++;
    [self _flushWindowDisplayNow];
    [self _wakeAppRunLoopNow];
}

- (void)showWindow {
    [self showWindowCascadedFromWindow:nil];
}

- (void)showWindowCascadedFromWindow:(nullable NSWindow *)prevWindow {
    BOOL dark = FLIsDarkMode();
    self.isDarkMode = dark;
    FLApplyAppearance(dark, self.window);
    [self.window setBackgroundColor:[NSColor windowBackgroundColor]];
    [self.listScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.listScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.tableView setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.gridScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.gridScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.sidebarView applyTheme];

    if (self.allItems.count == 0 && self.currentPath.length > 0) {
        [self reloadDirectory];
    }

    NSScreen *targetScreen = prevWindow ? [prevWindow screen] : [self.window screen];
    NSRect wa = [self _workAreaForScreen:targetScreen];
    NSRect f;
    if (prevWindow) {
        const CGFloat kCascadeStep = 28.0;
        NSRect pf = [prevWindow frame];
        f = [self.window frame];
        if (f.size.width > wa.size.width)
            f.size.width = wa.size.width;
        if (f.size.height > wa.size.height)
            f.size.height = wa.size.height;

        CGFloat candX = pf.origin.x + kCascadeStep;
        if (candX + f.size.width > NSMaxX(wa)) {
            candX = NSMinX(wa) + kCascadeStep;
        }
        CGFloat candY = pf.origin.y - kCascadeStep;
        if (candY < NSMinY(wa)) {
            candY = NSMaxY(wa) - f.size.height - 8.0;
        }
        f.origin = NSMakePoint(candX, candY);
        f = [self _clampFrameToWorkArea:f forScreen:targetScreen];
        if (fabs(f.origin.x - pf.origin.x) < 16.0 && fabs(f.origin.y - pf.origin.y) < 16.0) {
            CGFloat altX = (pf.origin.x + kCascadeStep + f.size.width <= NSMaxX(wa))
                               ? (pf.origin.x + kCascadeStep)
                               : MAX(NSMinX(wa), pf.origin.x - kCascadeStep);
            CGFloat altY = (pf.origin.y - kCascadeStep >= NSMinY(wa))
                               ? (pf.origin.y - kCascadeStep)
                               : MIN(NSMaxY(wa) - f.size.height, pf.origin.y + kCascadeStep);
            f.origin = NSMakePoint(altX, altY);
            f = [self _clampFrameToWorkArea:f forScreen:targetScreen];
        }
    } else {
        [self.window center];
        f = [self.window frame];
        if (wa.size.height > f.size.height) {
            f.origin.y = NSMinY(wa) + floor((wa.size.height - f.size.height) * 0.65);
        }
        f = [self _clampFrameToWorkArea:f forScreen:targetScreen];
    }
    [self.window setFrame:f display:NO];
    [self splitView:self.splitView resizeSubviewsWithOldSize:self.splitView.bounds.size];
    [self _updateToolbarTitleBounds];
    if (self.viewMode == FLViewModeGrid) {
        self.gridView.items = self.displayedItems;
        if (self.displayedItems.count > 0 &&
            (self.gridView.selectedIndex < 0 ||
             self.gridView.selectedIndex >= (NSInteger)self.displayedItems.count)) {
            self.gridView.selectedIndex = 0;
        }
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
        [[self.gridScrollView contentView] scrollToPoint:NSZeroPoint];
        [self.gridScrollView reflectScrolledClipView:[self.gridScrollView contentView]];
        [self.gridScrollView tile];
    } else {
        [self _layoutTableColumns];
        [self.tableView reloadData];
        [self.tableView tile];
        [self.listScrollView tile];
        [[self.listScrollView contentView] scrollToPoint:NSZeroPoint];
        [self.listScrollView reflectScrolledClipView:[self.listScrollView contentView]];
        if (self.displayedItems.count > 0) {
            NSInteger curSel = [self.tableView selectedRow];
            if (curSel < 0 || curSel >= (NSInteger)self.displayedItems.count) {
                [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:0]
                            byExtendingSelection:NO];
            }
        }
    }
    [self _updateStatusAndCounts];
    [self.window
        setInitialFirstResponder:(self.viewMode == FLViewModeGrid ? (NSView *)self.gridView
                                                                  : (NSView *)self.tableView)];
    if (getenv("FILER_SELFTEST_MODE")) {
        [self.window setViewsNeedDisplay:NO];
    }
    self.isPresentingWindow = YES;
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeMainWindow];
    [self.window makeFirstResponder:(self.viewMode == FLViewModeGrid ? (NSView *)self.gridView
                                                                     : (NSView *)self.tableView)];
    self.isPresentingWindow = NO;
    if (!getenv("FILER_SELFTEST_MODE") && [self.window isVisible]) {
        [self _flushWindowDisplayNow];
        [self _invalidateTitlebarAndChrome];
        [self performSelector:@selector(_flushWindowDisplayNow) withObject:nil afterDelay:0.25];
        __weak typeof(self) weakSelf = self;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(350 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
                           __strong typeof(weakSelf) strongSelf = weakSelf;
                           if (strongSelf && !strongSelf.isClosing) {
                               [strongSelf _wakeAppRunLoopNow];
                           }
                       });
    }
    [self _emitGateMarker:@"LAUNCH_READY" detail:self.currentPath];
}

- (void)_emitGateMarker:(NSString *)key detail:(NSString *)detail {
    if (getenv("FILER_GATE_READY_MARKER")) {
        fprintf(stderr, "FILER_%s=%s\n", [key UTF8String], [(detail ?: @"") UTF8String]);
        fflush(stderr);
    }
}

- (void)_clearTitlebarBacking {
    if (!self.window || self.isClosing)
        return;
    NSView *themeFrame = [[self.window contentView] superview];
    if (themeFrame && [self.window isVisible] && [themeFrame lockFocusIfCanDraw]) {
        NSRect tb = [themeFrame bounds];
        CGFloat titleH = 34.0;
        NSRect titleBarRect = NSMakeRect(0.0, MAX(0.0, tb.size.height - titleH), tb.size.width,
                                         MIN(titleH, tb.size.height));
        CGContextRef ctx = (CGContextRef)[[NSGraphicsContext currentContext] graphicsPort];
        if (ctx) {
            CGContextClearRect(ctx, NSRectToCGRect(titleBarRect));
        }
        [themeFrame unlockFocus];
    }
}

- (void)_invalidateTitlebarAndChrome {
    if (!self.window || self.isClosing)
        return;
    NSView *themeFrame = [[self.window contentView] superview];
    if (themeFrame) {
        [themeFrame setNeedsDisplay:YES];
    }
    [self.toolbarEffectView setNeedsDisplay:YES];
    [self.toolbarContent setNeedsDisplay:YES];
    [self.sidebarView setNeedsDisplay:YES];
}

/* ========================================================================= */
/* Navigation & Directory Loading                                            */
/* ========================================================================= */

- (BOOL)_ensureStandardFavoriteDirectoryExistsAtPath:(NSString *)stdPath {
    if (stdPath.length == 0)
        return NO;
    NSString *home = [[FLFileModel homeDirectory] stringByStandardizingPath];
    if (home.length == 0)
        return NO;
    NSArray<NSString *> *standardDirs = @[
        home,
        [home stringByAppendingPathComponent:@"Desktop"],
        [home stringByAppendingPathComponent:@"Documents"],
        [home stringByAppendingPathComponent:@"Downloads"],
        [home stringByAppendingPathComponent:@".Trash"],
    ];
    BOOL isStandard = NO;
    for (NSString *cand in standardDirs) {
        if ([stdPath isEqualToString:[cand stringByStandardizingPath]]) {
            isStandard = YES;
            break;
        }
    }
    if (!isStandard)
        return NO;
    NSFileManager *fm = [NSFileManager defaultManager];
    BOOL isDir = NO;
    if ([fm fileExistsAtPath:stdPath isDirectory:&isDir]) {
        return isDir;
    }
    return [fm createDirectoryAtPath:stdPath
         withIntermediateDirectories:YES
                          attributes:nil
                               error:nil];
}

- (void)navigateToPath:(NSString *)path pushHistory:(BOOL)pushHistory {
    if (!path || path.length == 0 || self.isClosing)
        return;
    NSString *std = [[path copy] stringByStandardizingPath];
    BOOL isDir = NO;
    NSFileManager *fm = [NSFileManager defaultManager];
    if (![fm fileExistsAtPath:std isDirectory:&isDir] || !isDir) {
        if (![self _ensureStandardFavoriteDirectoryExistsAtPath:std] ||
            ![fm fileExistsAtPath:std isDirectory:&isDir] || !isDir) {
            if (self.currentPath.length > 0) {
                self.sidebarView.selectedPath = self.currentPath;
                [self _flushAndWakeDisplayNow];
            }
            return;
        }
    }

    self.currentPath = std;
    if (pushHistory) {
        if (self.historyIndex >= 0 && self.historyIndex < (NSInteger)self.history.count - 1) {
            NSRange tail = NSMakeRange((NSUInteger)(self.historyIndex + 1),
                                       self.history.count - (NSUInteger)(self.historyIndex + 1));
            [self.history removeObjectsInRange:tail];
        }
        if (self.history.count == 0 || ![[self.history lastObject] isEqualToString:std]) {
            [self.history addObject:std];
            self.historyIndex = (NSInteger)self.history.count - 1;
        }
    }

    /* Reset filter ivar directly so we do not trigger a premature reload with stale allItems. */
    if (self.window && [self isSearchFieldFirstResponder]) {
        [self.window endEditingFor:self.searchField];
    }
    _searchQuery = @"";
    if (self.searchField && [[self.searchField stringValue] length] > 0) {
        [self.searchField setStringValue:@""];
    }
    self.sidebarView.selectedPath = std;
    self.pathBarView.currentPath = std;
    [self.pathBarView setNeedsDisplay:YES];

    NSString *title = [FLFileModel displayTitleForPath:std];
    [self.window setTitle:[NSString stringWithFormat:@"Atlas — %@", title]];
    self.toolbarContent.folderTitle = title;

    BOOL isTrash = [[std stringByStandardizingPath]
        isEqualToString:[[FLFileModel trashDirectory] stringByStandardizingPath]];
    [self.emptyTrashButton setHidden:!isTrash];
    [self _updateToolbarTitleBounds];

    [self _updateNavigationButtons];
    self.isNavigating = YES;
    [self reloadDirectory];
    self.isNavigating = NO;
    [self _invalidateTitlebarAndChrome];
    [self _flushAndWakeDisplayNow];
    [self _emitGateMarker:@"NAV_READY" detail:std];
}

- (void)_updateNavigationButtons {
    self.backButton.enabled = (self.historyIndex > 0);
    self.forwardButton.enabled =
        (self.historyIndex >= 0 && self.historyIndex < (NSInteger)self.history.count - 1);
    [self.backButton setNeedsDisplay:YES];
    [self.forwardButton setNeedsDisplay:YES];
}

- (void)goBack:(nullable id)sender {
    (void)sender;
    if (self.historyIndex > 0) {
        self.historyIndex--;
        [self navigateToPath:self.history[(NSUInteger)self.historyIndex] pushHistory:NO];
    }
}

- (void)goForward:(nullable id)sender {
    (void)sender;
    if (self.historyIndex >= 0 && self.historyIndex < (NSInteger)self.history.count - 1) {
        self.historyIndex++;
        [self navigateToPath:self.history[(NSUInteger)self.historyIndex] pushHistory:NO];
    }
}

- (void)goEnclosingFolder:(nullable id)sender {
    (void)sender;
    if (!self.currentPath || [self.currentPath isEqualToString:@"/"])
        return;
    NSString *parent = [self.currentPath stringByDeletingLastPathComponent];
    if (parent.length == 0)
        parent = @"/";
    [self navigateToPath:parent pushHistory:YES];
}

- (void)reloadDirectory {
    if (self.isClosing || !self.currentPath)
        return;
    NSError *err = nil;
    self.allItems =
        [FLFileModel contentsOfDirectoryAtPath:self.currentPath showHidden:NO error:&err] ?: @[];
    [self _applyFilterAndSort];
}

- (void)_applyFilterAndSort {
    if (self.isClosing)
        return;
    self.isUpdatingItems = YES;
    if (self.allItems.count == 0 && self.currentPath.length > 0) {
        self.allItems =
            [FLFileModel contentsOfDirectoryAtPath:self.currentPath showHidden:NO error:nil] ?: @[];
    }
    NSString *cleanQuery = FLSanitizeSearchQuery(self.searchQuery);
    NSArray<FLFileItem *> *filtered = [FLFileModel filterItems:self.allItems withQuery:cleanQuery];
    self.displayedItems =
        [FLFileModel sortItems:filtered byKey:self.sortKey ascending:self.sortAscending] ?: @[];

    /* Reload table row count BEFORE scrolling or touching selection so NSTableView never
     * accesses row indices past the new displayedItems count. */
    [self.tableView reloadData];
    [self.tableView tile];
    [[self.listScrollView contentView] scrollToPoint:NSZeroPoint];
    [self.listScrollView reflectScrolledClipView:[self.listScrollView contentView]];

    if (self.displayedItems.count > 0) {
        NSInteger curSel = [self.tableView selectedRow];
        if (curSel < 0 || curSel >= (NSInteger)self.displayedItems.count) {
            [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:0]
                        byExtendingSelection:NO];
        }
    } else {
        [self.tableView deselectAll:nil];
    }

    self.gridView.items = self.displayedItems;
    NSInteger selIdx = [self.tableView selectedRow];
    self.gridView.selectedIndex =
        (selIdx >= 0 && selIdx < (NSInteger)self.displayedItems.count) ? selIdx : -1;
    if (self.viewMode == FLViewModeGrid) {
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
    }

    [self _updateStatusAndCounts];
    [self.listScrollView setNeedsDisplay:YES];
    [[self.listScrollView contentView] setNeedsDisplay:YES];
    [self.tableView setNeedsDisplay:YES];
    [self.toolbarEffectView setNeedsDisplay:YES];
    [self.toolbarContent setNeedsDisplay:YES];
    self.isUpdatingItems = NO;
    if (!self.isNavigating) {
        [self _flushAndWakeDisplayNow];
    }
}

- (void)_updateStatusAndCounts {
    NSUInteger n = self.displayedItems.count;
    NSString *countStr =
        (n == 1) ? @"1 item" : [NSString stringWithFormat:@"%lu items", (unsigned long)n];
    self.toolbarContent.itemCountText = countStr;

    NSString *freeStr = [FLFileModel freeSpaceStringForPath:self.currentPath];
    FLFileItem *sel = [self _selectedItem];
    if (sel) {
        self.statusBarView.statusText =
            [NSString stringWithFormat:@"1 of %@ selected  •  %@", countStr, freeStr];
    } else {
        self.statusBarView.statusText = [NSString stringWithFormat:@"%@, %@", countStr, freeStr];
    }
    [self.statusBarView setNeedsDisplay:YES];
    [self.toolbarEffectView setNeedsDisplay:YES];
    [self.toolbarContent setNeedsDisplay:YES];
}

- (nullable FLFileItem *)_selectedItem {
    NSInteger idx = (self.viewMode == FLViewModeList) ? [self.tableView selectedRow]
                                                      : self.gridView.selectedIndex;
    if (idx >= 0 && idx < (NSInteger)self.displayedItems.count) {
        return self.displayedItems[(NSUInteger)idx];
    }
    return nil;
}

- (NSArray<FLFileItem *> *)_selectedItems {
    NSMutableArray<FLFileItem *> *items = [NSMutableArray array];
    if (self.viewMode == FLViewModeList) {
        NSIndexSet *rows = [self.tableView selectedRowIndexes];
        if (rows.count > 0) {
            [rows enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
                (void)stop;
                if (idx < self.displayedItems.count) {
                    [items addObject:self.displayedItems[idx]];
                }
            }];
        }
    } else if (self.gridView.selectedIndex >= 0 &&
               self.gridView.selectedIndex < (NSInteger)self.displayedItems.count) {
        [items addObject:self.displayedItems[(NSUInteger)self.gridView.selectedIndex]];
    }
    if (items.count == 0) {
        FLFileItem *single = [self _selectedItem];
        if (single) {
            [items addObject:single];
        }
    }
    return items;
}

- (NSArray<NSString *> *)_selectedPaths {
    NSArray<FLFileItem *> *items = [self _selectedItems];
    NSMutableArray<NSString *> *paths = [NSMutableArray arrayWithCapacity:items.count];
    for (FLFileItem *item in items) {
        if (item.path.length > 0) {
            [paths addObject:item.path];
        }
    }
    return paths;
}

- (void)_presentErrorAlert:(NSError *)error title:(NSString *)title {
    if (!error) {
        return;
    }
    NSLog(@"Filer: %@: %@", title ?: @"Error", [error localizedDescription]);
    if (getenv("FILER_SELFTEST_MODE")) {
        return;
    }
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setAlertStyle:NSAlertStyleWarning];
    [alert setMessageText:title ?: @"Operation Failed"];
    [alert setInformativeText:[error localizedDescription] ?: @"An unknown error occurred."];
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
}

- (void)setViewMode:(FLViewMode)mode {
    if (self.isClosing)
        return;
    _viewMode = mode;
    [self.viewModeControl setSelectedSegment:(mode == FLViewModeList ? 0 : 1)];
    if (mode == FLViewModeList) {
        [self.listScrollView setHidden:NO];
        [self.gridScrollView setHidden:YES];
        [self _layoutTableColumns];
        [self.tableView reloadData];
        if (self.gridView.selectedIndex >= 0 &&
            self.gridView.selectedIndex < (NSInteger)self.displayedItems.count) {
            [self.tableView
                    selectRowIndexes:[NSIndexSet
                                         indexSetWithIndex:(NSUInteger)self.gridView.selectedIndex]
                byExtendingSelection:NO];
        } else if (self.displayedItems.count > 0 && [self.tableView selectedRow] < 0) {
            [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:0]
                        byExtendingSelection:NO];
        }
        [self.listScrollView setNeedsDisplay:YES];
        [self.tableView setNeedsDisplay:YES];
    } else {
        [self.listScrollView setHidden:YES];
        [self.gridScrollView setHidden:NO];
        NSInteger r = [self.tableView selectedRow];
        self.gridView.items = self.displayedItems;
        self.gridView.selectedIndex = (r >= 0 && r < (NSInteger)self.displayedItems.count)
                                          ? r
                                          : (self.displayedItems.count > 0 ? 0 : -1);
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
        [self.gridScrollView setNeedsDisplay:YES];
    }
    [self _updateStatusAndCounts];
    [self _flushAndWakeDisplayNow];
    [self _emitGateMarker:@"VIEW_READY" detail:(mode == FLViewModeList ? @"list" : @"grid")];
}

- (void)_viewModeSegmentChanged:(NSSegmentedControl *)sender {
    [self setViewMode:([sender selectedSegment] == 1 ? FLViewModeGrid : FLViewModeList)];
}

- (NSString *)_currentSearchFieldText {
    NSText *editor = [self.searchField currentEditor];
    NSString *raw = editor ? [editor string] : [self.searchField stringValue];
    return FLSanitizeSearchQuery(raw);
}

- (void)setSearchQuery:(NSString *)query {
    NSString *clean = FLSanitizeSearchQuery(query);
    _searchQuery = [clean copy];
    if (![[self.searchField stringValue] isEqualToString:_searchQuery]) {
        [self.searchField setStringValue:_searchQuery];
    }
    [self _applyFilterAndSort];
    [self _emitGateMarker:@"SEARCH_READY"
                   detail:[NSString
                              stringWithFormat:@"%lu", (unsigned long)self.displayedItems.count]];
}

- (void)focusSearchField:(nullable id)sender {
    (void)sender;
    [self.window makeFirstResponder:self.searchField];
    if ([self.searchField respondsToSelector:@selector(selectText:)]) {
        [self.searchField selectText:nil];
    }
    [self _flushAndWakeDisplayNow];
}

- (void)_searchFieldAction:(id)sender {
    (void)sender;
    _searchQuery = [[self _currentSearchFieldText] copy];
    [self _applyFilterAndSort];
}

- (void)_searchTextDidChange:(NSNotification *)note {
    (void)note;
    _searchQuery = [[self _currentSearchFieldText] copy];
    [self _applyFilterAndSort];
}

- (void)_searchTextDidEndEditing:(NSNotification *)note {
    (void)note;
    _searchQuery = [[self _currentSearchFieldText] copy];
    [self _applyFilterAndSort];
}

- (BOOL)isSearchFieldFirstResponder {
    if (!self.window || !self.searchField)
        return NO;
    NSResponder *fr = [self.window firstResponder];
    if (!fr)
        return NO;
    if (fr == self.searchField || fr == [self.searchField currentEditor])
        return YES;
    if ([fr isKindOfClass:[NSText class]]) {
        NSView *tv = (NSView *)fr;
        if ([tv isDescendantOf:self.searchField])
            return YES;
        if ([(NSText *)fr delegate] == (id)self.searchField)
            return YES;
    }
    return NO;
}

- (BOOL)performTextEditAction:(SEL)action sender:(nullable id)sender {
    if (!self.window || !action)
        return NO;
    NSResponder *fr = [self.window firstResponder];
    BOOL isTextResponder = [self isSearchFieldFirstResponder] ||
                           [fr isKindOfClass:[NSText class]] ||
                           [fr isKindOfClass:[NSTextField class]];
    if (!isTextResponder)
        return NO;

    id target = fr;
    if (fr == self.searchField && [self.searchField currentEditor]) {
        target = [self.searchField currentEditor];
    }
    if ([target respondsToSelector:action]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:sender];
#pragma clang diagnostic pop
        if ([self isSearchFieldFirstResponder] &&
            (action == @selector(cut:) || action == @selector(paste:))) {
            _searchQuery = [[self _currentSearchFieldText] copy];
            [self _applyFilterAndSort];
        }
        return YES;
    }
    return [NSApp sendAction:action to:nil from:sender];
}

- (void)selectAllItems:(nullable id)sender {
    if ([self performTextEditAction:@selector(selectAll:) sender:sender]) {
        return;
    }
    if (self.viewMode == FLViewModeList && self.displayedItems.count > 0) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
        [self _updateStatusAndCounts];
    }
}

- (NSRect)toolbarItemCountRect {
    return self.toolbarContent ? [self.toolbarContent itemCountRect] : NSZeroRect;
}

- (NSRect)viewModeControlFrame {
    return self.viewModeControl ? self.viewModeControl.frame : NSZeroRect;
}

- (NSInteger)tableRowCount {
    return self.tableView ? [self.tableView numberOfRows] : 0;
}

- (NSInteger)selectedTableRow {
    return self.tableView ? [self.tableView selectedRow] : -1;
}

- (NSArray<NSTableColumn *> *)tableColumns {
    return self.tableView ? ([self.tableView tableColumns] ?: @[]) : @[];
}

- (BOOL)hasVisibleTableHeader {
    NSView *hdr = [self.tableView headerView];
    if (!hdr || [hdr isHidden])
        return NO;
    NSView *hdrParent = [hdr superview];
    if (!hdrParent || [hdrParent isHidden])
        return NO;
    return ([hdr frame].size.height > 10.0 && [hdrParent frame].size.height > 10.0 &&
            [hdrParent superview] == self.listScrollView);
}

- (BOOL)selectNextRowAndScroll {
    return self.tableView ? [self.tableView moveSelectionByDelta:1] : NO;
}

- (CGFloat)listScrollOriginY {
    return self.listScrollView ? [[self.listScrollView contentView] bounds].origin.y : 0.0;
}

- (void)scrollListByDeltaY:(CGFloat)deltaY {
    [self.listScrollView scrollByDeltaY:deltaY];
}

- (NSRect)gridLabelRectForName:(NSString *)name tileBounds:(NSRect)tileBounds {
    NSFont *font = [NSFont systemFontOfSize:11.5];
    return [FLIconTileView labelRectForName:name font:font inTileBounds:tileBounds];
}

- (NSColor *)selectedRowTextColorForFocused:(BOOL)focused
                                   darkMode:(BOOL)dark
                                    primary:(BOOL)primary {
    if (focused || dark) {
        return [NSColor whiteColor];
    }
    /* Unfocused Light Mode sits on pale beige (#D5CEC3) unemphasized selection fill:
     * use high-contrast Harmony dark ink instead of white. */
    return primary ? [NSColor colorWithSRGBRed:0.11 green:0.11 blue:0.12 alpha:1.0]
                   : [NSColor colorWithSRGBRed:0.24 green:0.24 blue:0.26 alpha:1.0];
}

- (void)_pathBarClicked:(FLPathBarView *)bar {
    if (bar.clickedPath.length > 0) {
        [self navigateToPath:bar.clickedPath pushHistory:YES];
    }
}

- (CGFloat)sidebarWidth {
    return self.sidebarView ? self.sidebarView.frame.size.width : 0.0;
}

- (NSRect)rightPaneFrame {
    return self.rightContainer ? self.rightContainer.frame : NSZeroRect;
}

- (BOOL)viewModeControlAcceptsFirstMouse {
    return self.viewModeControl != nil && [self.viewModeControl acceptsFirstMouse:nil];
}

- (BOOL)toolbarControlsAcceptFirstMouse {
    return self.viewModeControl != nil && [self.viewModeControl acceptsFirstMouse:nil] &&
           self.infoButton != nil && [self.infoButton acceptsFirstMouse:nil] &&
           self.backButton != nil && [self.backButton acceptsFirstMouse:nil] &&
           self.forwardButton != nil && [self.forwardButton acceptsFirstMouse:nil] &&
           self.createFolderButton != nil && [self.createFolderButton acceptsFirstMouse:nil] &&
           self.trashButton != nil && [self.trashButton acceptsFirstMouse:nil] &&
           self.emptyTrashButton != nil && [self.emptyTrashButton acceptsFirstMouse:nil] &&
           self.searchField != nil && [self.searchField acceptsFirstMouse:nil];
}

- (nullable NSString *)sidebarSelectedPath {
    return self.sidebarView.selectedPath;
}

- (nullable NSString *)toolbarFolderTitle {
    return self.toolbarContent.folderTitle;
}

- (nullable NSString *)pathBarCurrentPath {
    return self.pathBarView.currentPath;
}

- (BOOL)simulateSidebarClickForPath:(NSString *)path {
    return self.sidebarView ? [self.sidebarView simulateClickForPath:path] : NO;
}

- (BOOL)simulateSidebarHitTestClickForPath:(NSString *)path atPitchGap:(BOOL)atPitchGap {
    return self.sidebarView
               ? [self.sidebarView simulateHitTestClickForPath:path atPitchGap:atPitchGap]
               : NO;
}

- (void)_gridSelectionChanged:(FLIconGridView *)grid {
    if (grid.selectedIndex >= 0 && grid.selectedIndex < (NSInteger)self.displayedItems.count) {
        [self.tableView
                selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)grid.selectedIndex]
            byExtendingSelection:NO];
    }
    [self _updateStatusAndCounts];
    if (!self.isUpdatingItems && !self.isPresentingWindow) {
        [self _flushAndWakeDisplayNow];
    }
}

/* ========================================================================= */
/* File Actions                                                              */
/* ========================================================================= */

- (void)newFolder:(nullable id)sender {
    (void)sender;
    NSString *created = nil;
    NSError *err = nil;
    if ([FLFileOps createNewFolderInDirectory:self.currentPath
                                     baseName:@"untitled folder"
                                  createdPath:&created
                                        error:&err]) {
        [self reloadDirectory];
        [self _selectItemAtPath:created];
    } else if (err) {
        NSLog(@"Filer: New Folder error: %@", [err localizedDescription]);
    }
}

- (void)_selectItemAtPath:(nullable NSString *)path {
    if (!path)
        return;
    for (NSUInteger i = 0; i < self.displayedItems.count; i++) {
        if ([self.displayedItems[i].path isEqualToString:path]) {
            [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:i]
                        byExtendingSelection:NO];
            [self.tableView scrollRowToVisible:(int)i];
            self.gridView.selectedIndex = (NSInteger)i;
            [self _updateStatusAndCounts];
            break;
        }
    }
}

- (void)openSelectedItem:(nullable id)sender {
    (void)sender;
    FLFileItem *item = [self _selectedItem];
    if (!item)
        return;

    if (item.isDirectory && !item.isPackage) {
        [self navigateToPath:item.path pushHistory:YES];
        return;
    }

    NSError *err = nil;
    if (![FLFileOps openItem:item error:&err] && err) {
        [self _presentErrorAlert:err title:@"Could Not Open Item"];
    }
}

- (NSMenu *)buildOpenWithSubmenuForItem:(nullable FLFileItem *)item {
    NSMenu *sub = [[NSMenu alloc] initWithTitle:@"Open With"];
    [sub setAutoenablesItems:NO];
    [sub setDelegate:self];

    BOOL canOpen = (item != nil && item.path.length > 0);
    if (canOpen) {
        NSURL *defURL = [FLFileOps defaultApplicationURLForItemAtPath:item.path];
        NSString *stdDef = (defURL && defURL.path.length > 0)
                               ? [defURL.path stringByStandardizingPath]
                               : nil;
        NSArray<NSURL *> *apps = [FLFileOps applicationURLsForItemAtPath:item.path];

        for (NSURL *appURL in apps) {
            NSString *stdApp = [appURL.path stringByStandardizingPath];
            NSString *appName = [[appURL.path lastPathComponent] stringByDeletingPathExtension];
            if (appName.length == 0) {
                appName = [appURL.path lastPathComponent];
            }
            BOOL isDefault = (stdDef != nil && [stdApp isEqualToString:stdDef]);
            NSString *title = isDefault
                                  ? [NSString stringWithFormat:@"%@ (default)", appName]
                                  : appName;
            NSMenuItem *mi = [sub addItemWithTitle:title
                                            action:@selector(openWithApplicationMenuItem:)
                                     keyEquivalent:@""];
            [mi setTarget:self];
            [mi setRepresentedObject:appURL];
        }
        if (apps.count == 0) {
            NSMenuItem *noneItem = [sub addItemWithTitle:@"No Applications Found"
                                                  action:NULL
                                           keyEquivalent:@""];
            [noneItem setEnabled:NO];
        }
        [sub addItem:[NSMenuItem separatorItem]];
    }

    NSMenuItem *otherItem = [sub addItemWithTitle:@"Other..."
                                           action:@selector(openWithOtherApplication:)
                                    keyEquivalent:@""];
    [otherItem setTarget:self];
    [otherItem setEnabled:canOpen];
    return sub;
}

- (void)openWithApplicationMenuItem:(NSMenuItem *)sender {
    FLFileItem *item = [self _selectedItem];
    NSURL *appURL = [sender.representedObject isKindOfClass:[NSURL class]]
                        ? (NSURL *)sender.representedObject
                        : nil;
    if (!item || !appURL) {
        return;
    }
    NSError *err = nil;
    if (![FLFileOps openItemAtPath:item.path withApplicationURL:appURL error:&err] && err) {
        [self _presentErrorAlert:err title:@"Could Not Open With Application"];
    }
}

- (void)openWithOtherApplication:(nullable id)sender {
    (void)sender;
    FLFileItem *item = [self _selectedItem];
    if (!item || item.path.length == 0) {
        return;
    }
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    [panel setTitle:@"Choose Application"];
    [panel setPrompt:@"Open"];
    [panel setCanChooseFiles:YES];
    [panel setCanChooseDirectories:NO];
    [panel setAllowsMultipleSelection:NO];
    [panel setAllowedFileTypes:@[ @"app" ]];
    [panel setDirectoryURL:[NSURL fileURLWithPath:@"/Applications"]];

    if ([panel runModal] == NSModalResponseOK) {
        NSURL *appURL = [panel URL];
        if (!appURL) {
            return;
        }
        NSError *err = nil;
        if (![FLFileOps openItemAtPath:item.path withApplicationURL:appURL error:&err] && err) {
            [self _presentErrorAlert:err title:@"Could Not Open With Application"];
        }
    }
}

- (void)showGetInfo:(nullable id)sender {
    (void)sender;
    FLFileItem *item = [self _selectedItem];
    if (!item) {
        item = [FLFileItem itemWithPath:self.currentPath];
    }
    if (item) {
        [self.inspectorPanel inspectItem:item relativeToWindow:self.window];
        if (self.inspectorPanel.panel) {
            if (getenv("FILER_SELFTEST_MODE")) {
                [self.inspectorPanel.panel setViewsNeedDisplay:NO];
            } else if ([self.inspectorPanel.panel isVisible]) {
                [self.inspectorPanel.panel display];
                [self.inspectorPanel.panel flushWindow];
            }
        }
        [self _flushAndWakeDisplayNow];
        [self _emitGateMarker:@"INFO_READY" detail:item.name];
    }
}

- (void)toggleGetInfo:(nullable id)sender {
    FLFileItem *item = [self _selectedItem];
    if (!item) {
        item = [FLFileItem itemWithPath:self.currentPath];
    }
    if ([self.inspectorPanel isVisible] &&
        (!item || [self.inspectorPanel.currentItem.path isEqualToString:item.path])) {
        [self closeGetInfo:sender];
        return;
    }
    [self showGetInfo:sender];
}

- (void)closeGetInfo:(nullable id)sender {
    (void)sender;
    [self.inspectorPanel closePanel];
    [self _flushAndWakeDisplayNow];
    [self _emitGateMarker:@"INFO_CLOSED" detail:@"1"];
}

- (BOOL)isInspectorVisible {
    return [self.inspectorPanel isVisible];
}

- (FLInspectorPanel *)activeInspectorPanel {
    return self.inspectorPanel;
}

- (void)copySelectedPath:(nullable id)sender {
    (void)sender;
    FLFileItem *item = [self _selectedItem];
    NSString *path = item ? item.path : self.currentPath;
    if (path.length == 0)
        return;
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb clearContents];
    [pb declareTypes:@[ NSPasteboardTypeString ] owner:nil];
    [pb setString:path forType:NSPasteboardTypeString];
}

- (void)toggleViewMode:(nullable id)sender {
    (void)sender;
    [self setViewMode:(self.viewMode == FLViewModeList ? FLViewModeGrid : FLViewModeList)];
}

- (void)refreshDirectory:(nullable id)sender {
    (void)sender;
    [self reloadDirectory];
}

- (void)_unregisterPopupMenusFromDraggingManager {
    Class menuWinCls = NSClassFromString(@"NSMenuWindow");
    if (!menuWinCls)
        return;
    Class dragMgrCls = NSClassFromString(@"NSDraggingManager");
    id dragMgr = (dragMgrCls && [dragMgrCls respondsToSelector:@selector(draggingManager)])
                     ? ((id (*)(id, SEL))objc_msgSend)(dragMgrCls, @selector(draggingManager))
                     : nil;
    SEL unregSel = @selector(unregisterWindow:);
    for (NSWindow *win in [[NSApp windows] copy]) {
        if ([win isKindOfClass:menuWinCls]) {
            /* AppKit's NSMenu -_closeTrackingWindow calls both -close and -release on
             * NSMenuWindow while NSDraggingManager still holds it in _registeredWindows.
             * Clear releasedWhenClosed and unregister so popup teardown is balanced with
             * zero dangling NSWindow pointers or leaks. */
            [win setReleasedWhenClosed:NO];
            if (dragMgr && [dragMgr respondsToSelector:unregSel]) {
                ((void (*)(id, SEL, id))objc_msgSend)(dragMgr, unregSel, win);
            }
        }
    }
}

- (void)menuWillOpen:(NSMenu *)menu {
    (void)menu;
    [self _unregisterPopupMenusFromDraggingManager];
}

- (nullable NSMenu *)contextMenuForItemAtIndex:(NSInteger)index {
    if (self.isClosing)
        return nil;
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Context"];
    [menu setAutoenablesItems:NO];
    [menu setDelegate:self];

    if (index >= 0 && index < (NSInteger)self.displayedItems.count) {
        if (self.viewMode == FLViewModeList) {
            NSIndexSet *curSel = [self.tableView selectedRowIndexes];
            if (![curSel containsIndex:(NSUInteger)index]) {
                [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)index]
                            byExtendingSelection:NO];
            }
        } else {
            [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)index]
                        byExtendingSelection:NO];
        }
        self.gridView.selectedIndex = index;
        [self _updateStatusAndCounts];

        FLFileItem *targetItem = self.displayedItems[(NSUInteger)index];

        NSMenuItem *openItem = [menu addItemWithTitle:@"Open"
                                               action:@selector(openSelectedItem:)
                                        keyEquivalent:@""];
        [openItem setTarget:self];

        NSMenuItem *openWithItem = [menu addItemWithTitle:@"Open With"
                                                   action:NULL
                                            keyEquivalent:@""];
        [openWithItem setSubmenu:[self buildOpenWithSubmenuForItem:targetItem]];

        NSMenuItem *infoItem = [menu addItemWithTitle:@"Get Info"
                                               action:@selector(showGetInfo:)
                                        keyEquivalent:@""];
        [infoItem setTarget:self];
        [menu addItem:[NSMenuItem separatorItem]];

        NSMenuItem *renItem = [menu addItemWithTitle:@"Rename..."
                                              action:@selector(renameSelectedItem:)
                                       keyEquivalent:@""];
        [renItem setTarget:self];
        NSMenuItem *dupItem = [menu addItemWithTitle:@"Duplicate"
                                              action:@selector(duplicateSelectedItem:)
                                       keyEquivalent:@""];
        [dupItem setTarget:self];
        NSMenuItem *copyItem = [menu addItemWithTitle:@"Copy"
                                               action:@selector(copySelectedItem:)
                                        keyEquivalent:@""];
        [copyItem setTarget:self];
        NSMenuItem *cutItem = [menu addItemWithTitle:@"Cut"
                                              action:@selector(cutSelectedItem:)
                                       keyEquivalent:@""];
        [cutItem setTarget:self];
        NSMenuItem *pasteItem = [menu addItemWithTitle:@"Paste"
                                                action:@selector(pasteItems:)
                                         keyEquivalent:@""];
        [pasteItem setTarget:self];
        [pasteItem setEnabled:[FLFileOps hasPasteboardFiles]];
        NSMenuItem *moveToItem = [menu addItemWithTitle:@"Move To..."
                                                 action:@selector(moveSelectedItems:)
                                          keyEquivalent:@""];
        [moveToItem setTarget:self];
        NSMenuItem *copyPathItem = [menu addItemWithTitle:@"Copy Path"
                                                   action:@selector(copySelectedPath:)
                                            keyEquivalent:@""];
        [copyPathItem setTarget:self];
        [menu addItem:[NSMenuItem separatorItem]];

        NSMenuItem *trashItem = [menu addItemWithTitle:@"Move to Trash"
                                                action:@selector(moveSelectedToTrash:)
                                         keyEquivalent:@""];
        [trashItem setTarget:self];
    } else {
        NSMenuItem *newFolderItem = [menu addItemWithTitle:@"New Folder"
                                                    action:@selector(newFolder:)
                                             keyEquivalent:@""];
        [newFolderItem setTarget:self];
        NSMenuItem *newWinItem = [menu addItemWithTitle:@"New Atlas Window"
                                                 action:@selector(menuNewWindow:)
                                          keyEquivalent:@""];
        [newWinItem setTarget:nil];
        [menu addItem:[NSMenuItem separatorItem]];

        NSMenuItem *pasteItem = [menu addItemWithTitle:@"Paste"
                                                action:@selector(pasteItems:)
                                         keyEquivalent:@""];
        [pasteItem setTarget:self];
        [pasteItem setEnabled:[FLFileOps hasPasteboardFiles]];
        [menu addItem:[NSMenuItem separatorItem]];

        NSMenuItem *toggleItem = [menu addItemWithTitle:@"Toggle List / Grid"
                                                 action:@selector(toggleViewMode:)
                                          keyEquivalent:@""];
        [toggleItem setTarget:self];
        NSMenuItem *refreshItem = [menu addItemWithTitle:@"Refresh"
                                                  action:@selector(refreshDirectory:)
                                           keyEquivalent:@""];
        [refreshItem setTarget:self];
    }
    return menu;
}

- (nullable NSMenu *)gridContextMenuForIndex:(NSInteger)index {
    return self.gridView ? [self.gridView contextMenuForTileIndex:index] : nil;
}

- (void)renameSelectedItem:(nullable id)sender {
    (void)sender;
    FLFileItem *item = [self _selectedItem];
    if (!item)
        return;

    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:[NSString stringWithFormat:@"Rename \"%@\"", item.name]];
    [alert setInformativeText:@"Enter a new name for this item:"];
    [alert addButtonWithTitle:@"Rename"];
    [alert addButtonWithTitle:@"Cancel"];

    NSTextField *input = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
    [input setStringValue:item.name];
    [alert setAccessoryView:input];

    if ([alert runModal] == NSAlertFirstButtonReturn) {
        NSString *newName = [input stringValue];
        NSString *newPath = nil;
        NSError *err = nil;
        if ([FLFileOps renameItemAtPath:item.path toNewName:newName newPath:&newPath error:&err]) {
            [self reloadDirectory];
            [self _selectItemAtPath:newPath];
        } else if (err) {
            [self _presentErrorAlert:err title:@"Rename Failed"];
        }
    }
}

- (void)duplicateSelectedItem:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *paths = [self _selectedPaths];
    if (paths.count == 0)
        return;
    NSString *firstCreated = nil;
    NSError *firstErr = nil;
    BOOL anyOk = NO;
    for (NSString *path in paths) {
        NSString *newPath = nil;
        NSError *err = nil;
        if ([FLFileOps duplicateItemAtPath:path newPath:&newPath error:&err]) {
            anyOk = YES;
            if (!firstCreated)
                firstCreated = newPath;
        } else if (err && !firstErr) {
            firstErr = err;
        }
    }
    if (anyOk) {
        [self reloadDirectory];
        [self _selectItemAtPath:firstCreated];
    }
    if (firstErr) {
        [self _presentErrorAlert:firstErr title:@"Duplicate Failed"];
    }
}

- (void)copySelectedItem:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *paths = [self _selectedPaths];
    if (paths.count == 0)
        return;
    [FLFileOps copyPathsToPasteboard:paths cut:NO];
}

- (void)cutSelectedItem:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *paths = [self _selectedPaths];
    if (paths.count == 0)
        return;
    [FLFileOps copyPathsToPasteboard:paths cut:YES];
}

- (void)pasteItems:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *created = nil;
    NSError *err = nil;
    if ([FLFileOps pasteItemsIntoDirectory:self.currentPath createdPaths:&created error:&err]) {
        [self reloadDirectory];
        if (created.count > 0)
            [self _selectItemAtPath:created[0]];
    } else if (err) {
        [self _presentErrorAlert:err title:@"Paste Failed"];
    }
}

- (void)moveSelectedItems:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *paths = [self _selectedPaths];
    if (paths.count == 0)
        return;

    NSOpenPanel *panel = [NSOpenPanel openPanel];
    [panel setTitle:(paths.count == 1 ? @"Move Item To..." : @"Move Items To...")];
    [panel setPrompt:@"Move"];
    [panel setCanChooseFiles:NO];
    [panel setCanChooseDirectories:YES];
    [panel setAllowsMultipleSelection:NO];
    [panel setCanCreateDirectories:YES];
    if (self.currentPath.length > 0) {
        [panel setDirectoryURL:[NSURL fileURLWithPath:self.currentPath]];
    }

    if ([panel runModal] == NSModalResponseOK) {
        NSURL *destURL = [panel URL];
        NSString *destDir = [destURL path];
        if (destDir.length == 0)
            return;
        NSArray<NSString *> *moved = nil;
        NSError *err = nil;
        if ([FLFileOps moveItemsAtPaths:paths toDirectory:destDir movedPaths:&moved error:&err]) {
            [self reloadDirectory];
            if (moved.count > 0) {
                [self _selectItemAtPath:moved[0]];
            }
        } else if (err) {
            [self _presentErrorAlert:err title:@"Move Failed"];
        }
    }
}

- (void)moveSelectedToTrash:(nullable id)sender {
    (void)sender;
    NSArray<NSString *> *paths = [self _selectedPaths];
    if (paths.count == 0)
        return;
    NSError *firstErr = nil;
    BOOL anyOk = NO;
    for (NSString *path in paths) {
        NSError *err = nil;
        if ([FLFileOps moveItemToTrash:path trashedPath:NULL error:&err]) {
            anyOk = YES;
        } else if (err && !firstErr) {
            firstErr = err;
        }
    }
    if (anyOk) {
        [self reloadDirectory];
    }
    if (firstErr) {
        [self _presentErrorAlert:firstErr title:@"Move to Trash Failed"];
    }
}

- (void)emptyTrash:(nullable id)sender {
    (void)sender;
    NSError *err = nil;
    if ([FLFileOps emptyTrashWithError:&err]) {
        [self reloadDirectory];
    } else if (err) {
        [self _presentErrorAlert:err title:@"Empty Trash Failed"];
    }
}

/* ========================================================================= */
/* Live Theme Application                                                    */
/* ========================================================================= */

- (void)applyThemeWithDarkMode:(BOOL)dark {
    if (!self.window || self.isClosing || self.isApplyingTheme)
        return;
    self.isApplyingTheme = YES;
    self.isDarkMode = dark;
    FLApplyAppearance(dark, self.window);
    NSAppearance *app =
        [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    if (app) {
        NSView *content = [self.window contentView];
        NSArray<NSView *> *targets = @[
            content ?: (NSView *)self.splitView,
            self.splitView,
            self.sidebarView,
            self.rightContainer,
            self.toolbarEffectView,
            self.listScrollView,
            self.gridScrollView,
        ];
        for (NSView *v in targets) {
            if (v && [v respondsToSelector:@selector(setAppearance:)] &&
                ![[[v appearance] name] isEqualToString:app.name]) {
                [v setAppearance:app];
            }
        }
    }
    [self.window setBackgroundColor:[NSColor windowBackgroundColor]];
    [self.listScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.listScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.tableView setBackgroundColor:[NSColor controlBackgroundColor]];
    [self.gridScrollView setBackgroundColor:[NSColor controlBackgroundColor]];
    [[self.gridScrollView contentView] setBackgroundColor:[NSColor controlBackgroundColor]];

    [self.splitView adjustSubviews];
    [self splitView:self.splitView resizeSubviewsWithOldSize:self.splitView.bounds.size];
    [self.sidebarView applyTheme];
    [self.pathBarView setNeedsDisplay:YES];
    [self.statusBarView setNeedsDisplay:YES];
    [self.toolbarEffectView setNeedsDisplay:YES];
    [self.toolbarContent setNeedsDisplay:YES];
    [self.tableView reloadData];
    [self.tableView tile];
    [self.listScrollView tile];
    if (self.viewMode == FLViewModeGrid) {
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
        [self.gridScrollView tile];
    }
    if ([self.inspectorPanel isVisible]) {
        [self.inspectorPanel applyTheme];
        if (!getenv("FILER_SELFTEST_MODE") && self.inspectorPanel.panel) {
            [self.inspectorPanel.panel flushWindow];
        }
    }
    [self _flushAndWakeDisplayNow];
    self.isApplyingTheme = NO;
    [self _emitGateMarker:@"THEME_READY" detail:(dark ? @"1" : @"0")];
}

/* ========================================================================= */
/* Delegates: Sidebar, Table, Keyboard, SplitView, Drag & Drop               */
/* ========================================================================= */

- (void)sidebarView:(FLSidebarView *)sidebarView didSelectPath:(NSString *)path {
    (void)sidebarView;
    [self navigateToPath:path pushHistory:YES];
}

- (void)sidebarView:(FLSidebarView *)sidebarView didRequestEjectPath:(NSString *)path {
    (void)sidebarView;
    NSError *err = nil;
    if ([FLFileOps ejectVolumeAtPath:path error:&err]) {
        if ([self.currentPath hasPrefix:path]) {
            [self navigateToPath:@"/" pushHistory:YES];
        }
        [self.sidebarView reloadSidebar];
    } else if (err) {
        NSLog(@"Filer: Eject failed for %@: %@", path, [err localizedDescription]);
    }
}

- (void)fileTableDidPressReturn {
    [self openSelectedItem:nil];
}

- (void)fileTableDidPressDelete {
    [self moveSelectedToTrash:nil];
}

- (BOOL)fileTableDidPressEscape {
    if ([self isInspectorVisible]) {
        [self closeGetInfo:nil];
        return YES;
    }
    return NO;
}

- (BOOL)fileTableDidPressCloseWindow {
    if ([self isInspectorVisible]) {
        [self closeGetInfo:nil];
        return YES;
    }
    return NO;
}

- (BOOL)handleDroppedFileURLs:(NSArray<NSURL *> *)urls {
    NSArray<NSString *> *copied = nil;
    NSError *err = nil;
    BOOL ok = [FLFileOps copyDroppedURLs:urls
                           intoDirectory:self.currentPath
                             copiedPaths:&copied
                                   error:&err];
    if (ok) {
        [self reloadDirectory];
        if (copied.count > 0)
            [self _selectItemAtPath:copied[0]];
    }
    return ok;
}

- (nullable NSArray<NSURL *> *)fileTableURLsForDraggingRows:(NSIndexSet *)rows {
    NSMutableArray<NSURL *> *urls = [NSMutableArray array];
    [rows enumerateIndexesUsingBlock:^(NSUInteger idx, BOOL *stop) {
        (void)stop;
        if (idx < self.displayedItems.count) {
            FLFileItem *item = self.displayedItems[idx];
            if (item.path.length > 0) {
                NSURL *u = [NSURL fileURLWithPath:item.path];
                if (u)
                    [urls addObject:u];
            }
        }
    }];
    return urls;
}

- (void)fileTableDidFinishMoveDrag {
    [self reloadDirectory];
}

/* ---- NSTableViewDataSource & NSTableViewDelegate ---- */

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)self.displayedItems.count;
}

- (id)tableView:(NSTableView *)tableView
    objectValueForTableColumn:(NSTableColumn *)tableColumn
                          row:(NSInteger)row {
    (void)tableView;
    if (row < 0 || row >= (NSInteger)self.displayedItems.count)
        return @"";
    FLFileItem *item = self.displayedItems[(NSUInteger)row];
    NSString *cid = [tableColumn identifier];
    if ([cid isEqualToString:@"name"])
        return item.name ?: @"";
    if ([cid isEqualToString:@"modified"])
        return [item formattedModifiedDate];
    if ([cid isEqualToString:@"size"])
        return [item formattedSize];
    if ([cid isEqualToString:@"kind"])
        return item.kind ?: @"";
    return @"";
}

- (void)tableView:(NSTableView *)tableView
    willDisplayCell:(id)cell
     forTableColumn:(NSTableColumn *)tableColumn
                row:(NSInteger)row {
    if (row < 0 || row >= (NSInteger)self.displayedItems.count)
        return;
    FLFileItem *item = self.displayedItems[(NSUInteger)row];
    BOOL selected = [tableView isRowSelected:(int)row];
    BOOL focused = (tableView.window == nil) || [tableView.window isKeyWindow] ||
                   [tableView.window isMainWindow];
    BOOL dark = self.isDarkMode;
    BOOL useLightInkOnSel = (focused || dark);
    NSString *cid = [tableColumn identifier];

    if ([cid isEqualToString:@"name"] && [cell isKindOfClass:[FLFileNameCell class]]) {
        FLFileNameCell *nc = (FLFileNameCell *)cell;
        NSColor *tint = (selected && useLightInkOnSel) ? [NSColor whiteColor]
                                                       : FLIconTintColor(item.iconCategory);
        nc.iconImage = FLSystemSymbolImage(item.symbolName, 15.0, tint);
        [nc setTextColor:selected ? [self selectedRowTextColorForFocused:focused
                                                                darkMode:dark
                                                                 primary:YES]
                                  : [NSColor labelColor]];
    } else if ([cell isKindOfClass:[NSTextFieldCell class]]) {
        [(NSTextFieldCell *)cell setTextColor:selected
                                                  ? [self selectedRowTextColorForFocused:focused
                                                                                darkMode:dark
                                                                                 primary:NO]
                                                  : [NSColor secondaryLabelColor]];
    }
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
    (void)notification;
    NSInteger r = [self.tableView selectedRow];
    self.gridView.selectedIndex = r;
    [self _updateStatusAndCounts];
    if (!self.isUpdatingItems && !self.isPresentingWindow) {
        [self _flushAndWakeDisplayNow];
    }
}

- (void)tableView:(NSTableView *)tableView
    mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn {
    (void)tableView;
    NSString *cid = [tableColumn identifier];
    FLSortKey nextKey = FLSortKeyName;
    if ([cid isEqualToString:@"modified"])
        nextKey = FLSortKeyDateModified;
    else if ([cid isEqualToString:@"size"])
        nextKey = FLSortKeySize;
    else if ([cid isEqualToString:@"kind"])
        nextKey = FLSortKeyKind;

    if (nextKey == self.sortKey) {
        self.sortAscending = !self.sortAscending;
    } else {
        self.sortKey = nextKey;
        self.sortAscending = YES;
    }

    /* Update column header sort triangles */
    NSArray<NSString *> *ids = @[ @"name", @"modified", @"size", @"kind" ];
    NSArray<NSString *> *titles = @[ @"Name", @"Date Modified", @"Size", @"Kind" ];
    for (NSUInteger i = 0; i < ids.count; i++) {
        NSTableColumn *col = [self.tableView tableColumnWithIdentifier:ids[i]];
        if (!col)
            continue;
        if ((FLSortKey)i == self.sortKey) {
            [[col headerCell]
                setStringValue:[NSString stringWithFormat:@"%@ %@", titles[i],
                                                          self.sortAscending ? @"▴" : @"▾"]];
        } else {
            [[col headerCell] setStringValue:titles[i]];
        }
    }
    [self _applyFilterAndSort];
}

/* ---- NSSplitViewDelegate & NSWindowDelegate ---- */

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMinCoordinate:(CGFloat)proposedMinimumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return MAX(proposedMinimumPosition, 180.0);
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)dividerIndex;
    CGFloat maxAllowed = MIN(230.0, floor(splitView.bounds.size.width * 0.30));
    return MIN(proposedMaximumPosition, maxAllowed);
}

- (void)splitView:(NSSplitView *)splitView resizeSubviewsWithOldSize:(NSSize)oldSize {
    (void)oldSize;
    NSArray *subs = [splitView subviews];
    if (subs.count < 2)
        return;
    NSView *left = subs[0];
    NSView *right = subs[1];
    NSRect sb = [splitView bounds];
    CGFloat div = [splitView dividerThickness];
    CGFloat leftW = FLClampedSidebarWidth(sb.size.width, left.frame.size.width);
    CGFloat rightW = MAX(360.0, sb.size.width - leftW - div);
    [left setFrame:NSMakeRect(0.0, 0.0, leftW, sb.size.height)];
    [right setFrame:NSMakeRect(leftW + div, 0.0, rightW, sb.size.height)];
    [self _updateToolbarTitleBounds];
    [self _layoutTableColumns];
    if (self.viewMode == FLViewModeGrid) {
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
    }
}

- (NSRect)windowWillUseStandardFrame:(NSWindow *)window defaultFrame:(NSRect)newFrame {
    (void)newFrame;
    NSScreen *scr = [window screen];
    NSRect wa = [self _workAreaForScreen:scr];
    NSSize minSz =
        window ? [window minSize] : NSMakeSize(FL_MIN_WINDOW_WIDTH_PT, FL_MIN_WINDOW_HEIGHT_PT);
    CGFloat scale = [self _backingScaleForScreen:scr];
    FLRectPt target = fl_standard_zoom_frame(FLRectPtFromNSRect(wa), (double)minSz.width,
                                             (double)minSz.height, (double)scale);
    return FLNSRectFromRectPt(target);
}

- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)frameSize {
    NSRect wa = [self _workAreaForScreen:[sender screen]];
    CGFloat scale = [self _backingScaleForScreen:[sender screen]];
    if (frameSize.width > wa.size.width)
        frameSize.width = wa.size.width;
    if (frameSize.height > wa.size.height)
        frameSize.height = wa.size.height;
    frameSize.width = (CGFloat)hm_pixel_align(frameSize.width, (double)scale);
    frameSize.height = (CGFloat)hm_pixel_align(frameSize.height, (double)scale);
    return frameSize;
}

- (void)_refreshContentForFocusChange {
    if (self.isClosing || !self.window || self.isPresentingWindow || self.isFlushingDisplay)
        return;
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if (self.lastFocusFlushTime > 0.0 && (now - self.lastFocusFlushTime) < 0.15)
        return;
    self.lastFocusFlushTime = now;
    if (self.viewMode == FLViewModeList) {
        if (self.displayedItems.count > 0 && [self.tableView numberOfRows] == 0) {
            [self.tableView reloadData];
        }
        [self.tableView setNeedsDisplay:YES];
    } else {
        if (self.displayedItems.count > 0 && self.gridView.subviews.count == 0) {
            self.gridView.items = self.displayedItems;
            [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
        }
        [self.gridView setNeedsDisplay:YES];
    }
    if (!getenv("FILER_SELFTEST_MODE") && [self.window isVisible]) {
        self.isFlushingDisplay = YES;
        [self.window display];
        [self.window flushWindow];
        [self.window setViewsNeedDisplay:NO];
        self.isFlushingDisplay = NO;
    }
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshContentForFocusChange];
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshContentForFocusChange];
}

- (void)windowDidBecomeMain:(NSNotification *)notification {
    (void)notification;
    [self _refreshContentForFocusChange];
}

- (void)windowDidResignMain:(NSNotification *)notification {
    (void)notification;
    [self _refreshContentForFocusChange];
}

- (void)windowDidMove:(NSNotification *)notification {
    (void)notification;
    if (self.isClosing)
        return;
    self.lastFocusFlushTime = 0.0;
    [self.splitView adjustSubviews];
    [self.sidebarView syncLayoutAfterWindowMove];
    [self _invalidateTitlebarAndChrome];
}

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    if (self.isClosing)
        return;
    if (!self.isClampingFrame && self.window) {
        NSRect cur = [self.window frame];
        NSScreen *scr = [self.window screen];
        CGFloat scale = [self _backingScaleForScreen:scr];
        NSRect clamped = [self _clampFrameToWorkArea:cur forScreen:scr];
        if (fl_frame_needs_clamp(FLRectPtFromNSRect(cur), FLRectPtFromNSRect(clamped),
                                 (double)scale)) {
            self.isClampingFrame = YES;
            [self.window setFrame:clamped display:YES];
            self.isClampingFrame = NO;
        }
    }
    [self.splitView adjustSubviews];
    [self.sidebarView syncLayoutAfterWindowMove];
    [self _updateToolbarTitleBounds];
    [self _layoutTableColumns];
    if (self.viewMode == FLViewModeGrid) {
        [self.gridView reloadGridForWidth:self.gridScrollView.bounds.size.width];
    }
    [self _invalidateTitlebarAndChrome];
    [self _flushWindowDisplayNow];
    if (getenv("FILER_GATE_READY_MARKER") && self.window) {
        NSRect wf = [self.window frame];
        NSScreen *scr = [self.window screen] ?: [NSScreen mainScreen];
        CGFloat scrH = scr ? [scr frame].size.height : 800.0;
        CGFloat scale = [self _backingScaleForScreen:scr];
        int wx = (int)llround(wf.origin.x * scale);
        int wy = (int)llround((scrH - NSMaxY(wf)) * scale);
        int ww = (int)llround(wf.size.width * scale);
        int wh = (int)llround(wf.size.height * scale);
        [self _emitGateMarker:@"FRAME_PX"
                       detail:[NSString stringWithFormat:@"%d,%d,%d,%d", wx, wy, ww, wh]];
    }
}

- (void)windowWillClose:(NSNotification *)notification {
    (void)notification;
    if (self.isClosing)
        return;
    self.isClosing = YES;

    [NSObject cancelPreviousPerformRequestsWithTarget:self];
    [self.inspectorPanel closePanel];
    [[NSNotificationCenter defaultCenter] removeObserver:self];

    if (self.window) {
        [self.window endEditingFor:nil];
        [self.window makeFirstResponder:nil];
        [self.window setDelegate:nil];
    }

    [self.splitView setDelegate:nil];
    self.sidebarView.delegate = nil;
    self.rightContainer.dropDelegate = nil;
    [self.tableView setDataSource:nil];
    [self.tableView setDelegate:nil];
    [self.tableView setTarget:nil];
    self.tableView.keyDelegate = nil;
    self.gridView.target = nil;
    self.pathBarView.target = nil;
    [self.searchField setTarget:nil];
    [self.viewModeControl setTarget:nil];
    [self.emptyTrashButton setTarget:nil];
    self.backButton.target = nil;
    self.forwardButton.target = nil;
    self.createFolderButton.target = nil;
    self.infoButton.target = nil;
    self.trashButton.target = nil;

    void (^cb)(FLBrowserController *) = [self.onWindowWillClose copy];
    self.onWindowWillClose = nil;

    /* Keep NSWindow alive until -[NSWindow close] completes its post-notification
     * SkyLight teardown, then detach controller & release on next runloop turn. */
    NSWindow *closingWindow = self.window;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (cb)
            cb(self);
        self.window = nil;
        (void)closingWindow;
    });
}

@end
