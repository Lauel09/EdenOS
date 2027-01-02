/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
   Copyright (C) 2022-2024 Zoe Knox <zoe@ravynsoft.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE. */

#import <AppKit/NSDisplay.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSDraggingManager.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSAlert.h>
#import <AppKit/NSSound.h>
#import <unistd.h>
static NSMutableDictionary *sEdenSystemColors = nil;
#import <AppKit/NSColorList.h>
#import <AppKit/NSFontTypeface.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSCursor.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSButton.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSTableView.h>
#import <AppKit/NSScrollView.h>
#import <AppKit/NSTableColumn.h>
#import <AppKit/NSOpenPanel.h>
#import <AppKit/NSSavePanel.h>
#import <AppKit/NSScreen.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#import <CoreText/CoreText.h>
#import <Onyx2D/O2Font.h>
#import <SkyLight/SkyLight.h>
#import <CoreFoundation/CoreFoundation.h>
#include "../../CoreServices/SkyLightServer/CARenderProto.h"
#include <eden/HarmonyMetrics.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#import <AppKit/NSPasteboard.h>
#import <AppKit/NSApplication.h>

@interface NSPasteboard (EdenDisplayPrivate)
+ (NSPasteboard *)_edenPasteboardWithName:(NSString *)name;
@end

@interface NSApplication (EdenDisplayPrivate)
- (NSSelectInputSource *)inputSource;
- (int)_drainPipe;
@end


@interface NSApplication (EdenIdleWakePrivate)
-(int)_wakeUp;
-(CFRunLoopSourceRef)_wakeRunLoopSource;
@end

static NSUInteger _displayModifierFlags = 0;

/* Cursor state: hide count and the last shape handed to SkyLightServer, so
 * repeated -setCursor: from cursor-rect updates do not resend the bitmap. */
static int _cursorHideCount = 0;
static int _lastCursorShape = -1;
static int _lastCursorSent = 0;


/* A20: _eventQueue is appended on the mach service thread (postEvent:)
 * while the main thread dequeues/discards it here - concurrent
 * NSMutableArray mutation corrupts the heap (pool-drain crash family,
 * R14-R22). One static lock serializes queue access; the runMode wait
 * itself stays outside the lock. */
static pthread_mutex_t _eventQueueLock = PTHREAD_MUTEX_INITIALIZER;

// Fixed duplicate NSEvent doubleClickInterval category to use the primary implementation in NSEvent.m because the primary class owns the method.

/* Cursor bitmaps: -[NSDisplay cursorWithName:] builds a small RGBA bitmap and
 * -setCursor: sends it to SkyLightServer, which composites it at the pointer.
 * The artwork is Eden's own; the arrow keeps the 14x20 shape and tip hotspot
 * the compositor has always drawn. */

#define W10CursorMax 32

typedef struct {
    uint8_t m[W10CursorMax][W10CursorMax];
    int w, h, hx, hy;
} W10Mask;

static void W10MaskSet(W10Mask *k, int x, int y) {
    if (x >= 0 && x < k->w && y >= 0 && y < k->h)
        k->m[y][x] = 1;
}

static void __attribute__((unused)) W10MaskLine(W10Mask *k, int x0, int y0, int x1, int y1) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        W10MaskSet(k, x0, y0);
        if (x0 == x1 && y0 == y1)
            break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

static void W10MaskThickLine(W10Mask *k, int x0, int y0, int x1, int y1, int radius) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        int ox, oy;
        for (oy = -radius; oy <= radius; oy++)
            for (ox = -radius; ox <= radius; ox++)
                W10MaskSet(k, x0 + ox, y0 + oy);
        if (x0 == x1 && y0 == y1)
            break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

static void W10MaskRect(W10Mask *k, int x0, int y0, int x1, int y1) {
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            W10MaskSet(k, x, y);
}

static void W10MaskTri(W10Mask *k, int ax, int ay, int bx, int by, int cx, int cy) {
    int minx = ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx);
    int maxx = ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx);
    int miny = ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy);
    int maxy = ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy);
    int x, y;
    for (y = miny; y <= maxy; y++)
        for (x = minx; x <= maxx; x++) {
            int d1 = (x - bx) * (ay - by) - (ax - bx) * (y - by);
            int d2 = (x - cx) * (by - cy) - (bx - cx) * (y - cy);
            int d3 = (x - ax) * (cy - ay) - (cx - ax) * (y - ay);
            int neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
            int pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
            if (!(neg && pos))
                W10MaskSet(k, x, y);
        }
}

static const char *const W10ArrowArt[20] = {
    "#.............",
    "##............",
    "#@#...........",
    "#@@#..........",
    "#@@@#.........",
    "#@@@@#........",
    "#@@@@@#.......",
    "#@@@@@@#......",
    "#@@@@@@@#.....",
    "#@@@@@@@@#....",
    "#@@@@@@@@@#...",
    "#@@@@@#####...",
    "#@@#@@#.......",
    "#@##@@#.......",
    "##..#@@#......",
    "....#@@#......",
    ".....#@@#.....",
    ".....#@@#.....",
    "......##......",
    "..............",
};

static void W10MaskShape(W10Mask *k, int shape) {
    memset(k, 0, sizeof(*k));
    k->hx = 0;
    k->hy = 0;
    switch (shape) {
    case 1: /* I-beam */
        k->w = 24; k->h = 24; k->hx = 12; k->hy = 12;
        W10MaskRect(k, 7, 4, 17, 5);
        W10MaskRect(k, 7, 18, 17, 19);
        W10MaskRect(k, 11, 4, 13, 19);
        break;
    case 2: /* resize left-right */
        k->w = 24; k->h = 24; k->hx = 12; k->hy = 12;
        W10MaskThickLine(k, 4, 12, 19, 12, 1);
        W10MaskTri(k, 1, 12, 9, 5, 9, 19);
        W10MaskTri(k, 22, 12, 14, 5, 14, 19);
        break;
    case 3: /* resize up-down */
        k->w = 24; k->h = 24; k->hx = 12; k->hy = 12;
        W10MaskThickLine(k, 12, 4, 12, 19, 1);
        W10MaskTri(k, 12, 1, 5, 9, 19, 9);
        W10MaskTri(k, 12, 22, 5, 14, 19, 14);
        break;
    case 4: /* crosshair */
        k->w = 24; k->h = 24; k->hx = 12; k->hy = 12;
        W10MaskThickLine(k, 12, 2, 12, 21, 1);
        W10MaskThickLine(k, 2, 12, 21, 12, 1);
        break;
    default: { /* arrow */
        int x, y;
        k->w = 14; k->h = 20;
        for (y = 0; y < 20; y++)
            for (x = 0; x < 14; x++)
                if (W10ArrowArt[y][x] != '.')
                    k->m[y][x] = 1;
        break;
    }
    }
}

static void W10RenderMask(const W10Mask *k, uint8_t *rgba) {
    int x, y;
    memset(rgba, 0, W10CursorMax * W10CursorMax * 4);
    for (y = 0; y < k->h; y++)
        for (x = 0; x < k->w; x++) {
            uint8_t *p;
            int edge;
            if (!k->m[y][x])
                continue;
            edge = (x == 0 || !k->m[y][x - 1]) || (x + 1 == k->w || !k->m[y][x + 1]) ||
                   (y == 0 || !k->m[y - 1][x]) || (y + 1 == k->h || !k->m[y + 1][x]);
            p = rgba + ((size_t)y * k->w + x) * 4;
            if (edge) {
                p[0] = 0xF8; p[1] = 0xF8; p[2] = 0xF6; p[3] = 255;
            } else {
                p[0] = 0x14; p[1] = 0x17; p[2] = 0x16; p[3] = 255;
            }
        }
}

static NSImage *W10CursorImage(const uint8_t *rgba, int w, int h) {
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w * 4 bitsPerPixel:32];
    NSImage *image;
    if (rep == nil)
        return nil;
    memcpy([rep bitmapData], rgba, (size_t)w * h * 4);
    image = [[NSImage alloc] initWithSize:NSMakeSize(w, h)];
    [image addRepresentation:rep];
    [rep release];
    return image;
}

@interface W10Cursor : NSCursor {
@public
    int _shape;
    int _width, _height, _hotX, _hotY;
    uint8_t _rgba[W10CursorMax * W10CursorMax * 4];
}
- (id)initWithShape:(int)shape;
@end

@implementation W10Cursor
- (id)initWithShape:(int)shape {
    self = [super init];
    if (self != nil) {
        W10Mask k;
        _shape = shape;
        W10MaskShape(&k, shape);
        _width = k.w;
        _height = k.h;
        _hotX = k.hx;
        _hotY = k.hy;
        _hotSpot = NSMakePoint(k.hx, k.hy);
        W10RenderMask(&k, _rgba);
        _image = W10CursorImage(_rgba, _width, _height);
    }
    return self;
}
@end


/* File panels: the directory browser behind -[NSDisplay openPanel:...] and
 * -[NSDisplay savePanel:...].  Styled like the macOS save/open panel: a
 * borderless panel (no title bar or traffic lights), sidebar of favorite
 * places, icon rows, filename field at the top and Cancel/primary buttons at
 * the bottom right.  It runs modally for runModalFor... and as a sheet for
 * beginSheetFor... so the client's didEndSelector runs on the main thread. */

@interface NSSavePanel (W10PanelPrivate)
- (void)_setFilename:(NSString *)filename;
- (void)_setActiveW10Panel:(id)panel;
@end

@interface NSOpenPanel (W10PanelPrivate)
- (void)_setFilenames:(NSArray *)filenames;
@end

static NSImage *W10SymbolImage(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || symbolName.length == 0)
        return nil;
    if (![NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)])
        return nil;
    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName
                              accessibilityDescription:symbolName];
    if (!base)
        return nil;
    if ([base respondsToSelector:@selector(imageWithSymbolConfiguration:)]) {
        NSImageSymbolConfiguration *cfg =
            [NSImageSymbolConfiguration configurationWithPointSize:pointSize
                                                            weight:NSFontWeightMedium];
        if (tintColor) {
            SEL hierSel = NSSelectorFromString(@"configurationWithHierarchicalColor:");
            if ([NSImageSymbolConfiguration respondsToSelector:hierSel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                NSImageSymbolConfiguration *colorCfg =
                    [NSImageSymbolConfiguration performSelector:hierSel withObject:tintColor];
#pragma clang diagnostic pop
                if (colorCfg) {
                    SEL applySel = NSSelectorFromString(@"configurationByApplyingConfiguration:");
                    if ([cfg respondsToSelector:applySel]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                        NSImageSymbolConfiguration *merged =
                            [cfg performSelector:applySel withObject:colorCfg];
#pragma clang diagnostic pop
                        if (merged)
                            cfg = merged;
                    }
                }
            }
        }
        NSImage *configured = [base imageWithSymbolConfiguration:cfg];
        if (configured)
            return configured;
    }
    return base;
}

/* Table name cell with a small vector folder/document glyph. */
@interface W10NameCell : NSTextFieldCell
@property (nonatomic, assign) int w10IconKind; /* 0 doc, 1 folder, 2 parent, 3 app */
@end

@implementation W10NameCell

- (id)copyWithZone:(NSZone *)zone {
    W10NameCell *copy = [super copyWithZone:zone];
    copy.w10IconKind = self.w10IconKind;
    return copy;
}

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
    CGFloat iconSz = 16.0;
    NSRect ir = NSMakeRect(cellFrame.origin.x + 5.0,
                           floor(cellFrame.origin.y + (cellFrame.size.height - iconSz) * 0.5),
                           iconSz, iconSz);
    CGContextRef iconCtx = [[NSGraphicsContext currentContext] graphicsPort];
    BOOL flipIcon = (controlView != nil && [controlView isFlipped] && iconCtx != NULL);
    if (flipIcon) {
        /* Icons are authored in a y-up coordinate system; mirror around the
         * glyph rect so folder/.. /app icons stay upright in a flipped table. */
        CGContextSaveGState(iconCtx);
        CGContextTranslateCTM(iconCtx, 0.0, 2.0 * ir.origin.y + ir.size.height);
        CGContextScaleCTM(iconCtx, 1.0, -1.0);
    }
    if (self.w10IconKind == 1) { /* folder */
        [[NSColor systemBlueColor] setFill];
        NSBezierPath *back = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(ir.origin.x, ir.origin.y + 7.0, 8.0, 7.0) xRadius:1.5 yRadius:1.5];
        [back fill];
        NSColor *front = [NSColor colorWithCalibratedRed:0.28 green:0.68 blue:0.98 alpha:1.0];
        [front setFill];
        NSBezierPath *body = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(ir.origin.x, ir.origin.y + 2.0, 16.0, 10.0) xRadius:2.0 yRadius:2.0];
        [body fill];
    } else if (self.w10IconKind == 3) { /* application */
        NSBezierPath *sq = [NSBezierPath bezierPathWithRoundedRect:ir xRadius:4.0 yRadius:4.0];
        [[NSColor controlAccentColor] setFill];
        [sq fill];
        [[NSColor whiteColor] setFill];
        NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(ir.origin.x + 5.0, ir.origin.y + 5.0, 6.0, 6.0)];
        [dot fill];
    } else if (self.w10IconKind == 2) { /* parent folder */
        [[NSColor secondaryLabelColor] setFill];
        NSBezierPath *arrow = [NSBezierPath bezierPath];
        [arrow moveToPoint:NSMakePoint(ir.origin.x + 3.0, ir.origin.y + 11.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 8.0, ir.origin.y + 15.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 13.0, ir.origin.y + 11.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 13.0, ir.origin.y + 8.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 9.0, ir.origin.y + 11.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 9.0, ir.origin.y + 2.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 7.0, ir.origin.y + 2.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 7.0, ir.origin.y + 11.0)];
        [arrow lineToPoint:NSMakePoint(ir.origin.x + 3.0, ir.origin.y + 8.0)];
        [arrow closePath];
        [arrow fill];
    } else { /* document */
        NSRect page = NSMakeRect(ir.origin.x + 2.0, ir.origin.y + 1.0, 12.0, 14.0);
        [[NSColor whiteColor] setFill];
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:page xRadius:1.5 yRadius:1.5];
        [p fill];
        [[NSColor separatorColor] setStroke];
        [p setLineWidth:1.0];
        [p stroke];
        [[NSColor controlAccentColor] setFill];
        NSRectFill(NSMakeRect(page.origin.x + 2.5, page.origin.y + 4.0, 7.0, 1.2));
        NSRectFill(NSMakeRect(page.origin.x + 2.5, page.origin.y + 7.0, 7.0, 1.2));
        NSRectFill(NSMakeRect(page.origin.x + 2.5, page.origin.y + 10.0, 4.5, 1.2));
    }
    if (flipIcon)
        CGContextRestoreGState(iconCtx);

    CGFloat textX = NSMaxX(ir) + 7.0;
    CGFloat availW = NSMaxX(cellFrame) - textX - 4.0;
    if (availW <= 4.0)
        return;
    NSString *val = [self stringValue] ?: @"";
    NSFont *font = [self font] ?: [NSFont systemFontOfSize:13.0];
    NSColor *fg = [self textColor] ?: [NSColor labelColor];
    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setLineBreakMode:NSLineBreakByTruncatingTail];
    NSDictionary *attrs = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : fg,
        NSParagraphStyleAttributeName : ps
    };
    NSSize textSize = [val sizeWithAttributes:attrs];
    CGFloat textY = cellFrame.origin.y;
    if (textSize.height > 0.0 && textSize.height < cellFrame.size.height)
        textY += floor((cellFrame.size.height - textSize.height) * 0.5);
    NSRect textRect = NSMakeRect(textX, textY, availW, cellFrame.size.height - (textY - cellFrame.origin.y));
    [val drawInRect:textRect withAttributes:attrs];
    [ps release];
}

@end

/* Sidebar with structured FAVORITES and DEVICES sections (Atlas style). */
@interface W10SidebarView : NSView {
    NSArray *_sections; /* each item: @{ @"header": ..., @"titles": ..., @"paths": ..., @"symbols": ... } */
    NSString *_currentPath;
    id _target;
    SEL _action;
}
- (id)initWithFrame:(NSRect)frame sections:(NSArray *)sections;
- (void)setCurrentPath:(NSString *)path;
- (void)setTarget:(id)target action:(SEL)action;
@end

@implementation W10SidebarView

- (id)initWithFrame:(NSRect)frame sections:(NSArray *)sections {
    self = [super initWithFrame:frame];
    if (self) {
        _sections = [sections copy];
        _currentPath = [@"" copy];
    }
    return self;
}

- (void)dealloc {
    [_sections release];
    [_currentPath release];
    [super dealloc];
}

- (BOOL)isFlipped {
    return YES;
}

- (void)setCurrentPath:(NSString *)path {
    NSString *norm = [path stringByStandardizingPath];
    if (!norm) norm = @"";
    if (![_currentPath isEqualToString:norm]) {
        [_currentPath release];
        _currentPath = [norm copy];
        [self setNeedsDisplay:YES];
    }
}

- (void)setTarget:(id)target action:(SEL)action {
    _target = target;
    _action = action;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    [[NSColor controlBackgroundColor] setFill];
    NSRectFill(b);
    [[NSColor separatorColor] setFill];
    NSRectFill(NSMakeRect(b.size.width - 1.0, 0.0, 1.0, b.size.height));

    CGFloat y = 10.0;
    NSDictionary *headerAttrs = @{
        NSFontAttributeName : [NSFont boldSystemFontOfSize:10.5],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor]
    };

    for (NSDictionary *sec in _sections) {
        NSString *header = sec[@"header"];
        NSArray *titles = sec[@"titles"];
        NSArray *paths = sec[@"paths"];
        NSArray *symbols = sec[@"symbols"];

        if (header.length > 0) {
            [header drawInRect:NSMakeRect(12.0, y, b.size.width - 20.0, 16.0) withAttributes:headerAttrs];
            y += 20.0;
        }

        for (NSUInteger i = 0; i < titles.count; i++) {
            NSRect row = NSMakeRect(8.0, y, b.size.width - 16.0, 25.0);
            BOOL selected = [paths[i] isEqualToString:_currentPath];
            if (selected) {
                NSBezierPath *rp = [NSBezierPath bezierPathWithRoundedRect:row xRadius:5.0 yRadius:5.0];
                [[[NSColor controlAccentColor] colorWithAlphaComponent:0.20] setFill];
                [rp fill];
            }
            NSColor *tint = selected ? [NSColor controlAccentColor] : [NSColor secondaryLabelColor];
            NSImage *sym = W10SymbolImage(symbols[i], 14.0, tint);
            CGFloat textX = row.origin.x + 8.0;
            if (sym) {
                NSRect ir = NSMakeRect(row.origin.x + 6.0,
                                       floor(row.origin.y + (row.size.height - 15.0) * 0.5),
                                       15.0, 15.0);
                CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
                if (ctx != NULL) {
                    CGContextSaveGState(ctx);
                    CGContextTranslateCTM(ctx, 0.0, 2.0 * ir.origin.y + ir.size.height);
                    CGContextScaleCTM(ctx, 1.0, -1.0);
                    [sym drawInRect:ir fromRect:NSZeroRect
                          operation:NSCompositingOperationSourceOver fraction:1.0];
                    CGContextRestoreGState(ctx);
                } else {
                    [sym drawInRect:ir fromRect:NSZeroRect
                          operation:NSCompositingOperationSourceOver fraction:1.0];
                }
                textX = NSMaxX(ir) + 6.0;
            }
            NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
            [ps setLineBreakMode:NSLineBreakByTruncatingTail];
            NSDictionary *attrs = @{
                NSFontAttributeName : [NSFont systemFontOfSize:12.5],
                NSForegroundColorAttributeName : [NSColor labelColor],
                NSParagraphStyleAttributeName : ps
            };
            NSSize textSize = [titles[i] sizeWithAttributes:attrs];
            CGFloat textY = row.origin.y + floor((row.size.height - textSize.height) * 0.5);
            NSRect tr = NSMakeRect(textX, textY, NSMaxX(row) - textX - 4.0, textSize.height);
            [titles[i] drawInRect:tr withAttributes:attrs];
            [ps release];
            y += 26.0;
        }
        y += 10.0;
    }
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    CGFloat y = 10.0;
    for (NSDictionary *sec in _sections) {
        NSString *header = sec[@"header"];
        NSArray *paths = sec[@"paths"];
        if (header.length > 0) y += 20.0;
        for (NSUInteger i = 0; i < paths.count; i++) {
            if (p.y >= y && p.y < y + 26.0) {
                if (_target && _action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                    [_target performSelector:_action withObject:paths[i]];
#pragma clang diagnostic pop
                }
                return;
            }
            y += 26.0;
        }
        y += 10.0;
    }
}

@end

/* Lightweight Icon Grid view for the Icon mode of the Open/Save panel. */
@interface W10IconGridView : NSView {
    NSArray *_entries;
    NSString *_directory;
    NSInteger _selectedIndex;
    id _target;
    SEL _selectAction;
    SEL _doubleAction;
}
- (void)setEntries:(NSArray *)entries directory:(NSString *)directory;
- (void)setTarget:(id)target selectAction:(SEL)selAct doubleAction:(SEL)dblAct;
- (NSInteger)selectedIndex;
@end

@implementation W10IconGridView

- (id)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        _selectedIndex = -1;
    }
    return self;
}

- (void)dealloc {
    [_entries release];
    [_directory release];
    [super dealloc];
}

- (BOOL)isFlipped { return YES; }
- (NSInteger)selectedIndex { return _selectedIndex; }

- (void)setTarget:(id)target selectAction:(SEL)selAct doubleAction:(SEL)dblAct {
    _target = target;
    _selectAction = selAct;
    _doubleAction = dblAct;
}

- (void)setEntries:(NSArray *)entries directory:(NSString *)directory {
    [_entries release];
    _entries = [entries copy];
    [_directory release];
    _directory = [directory copy];
    _selectedIndex = -1;

    CGFloat cellW = 96.0, cellH = 84.0;
    NSInteger cols = MAX(1, (NSInteger)floor([self frame].size.width / cellW));
    NSInteger rows = ((NSInteger)_entries.count + cols - 1) / cols;
    CGFloat minH = MAX(280.0, (CGFloat)rows * cellH + 16.0);
    [self setFrameSize:NSMakeSize([self frame].size.width, minH)];
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor textBackgroundColor] setFill];
    NSRectFill([self bounds]);

    CGFloat cellW = 96.0, cellH = 84.0;
    NSInteger cols = MAX(1, (NSInteger)floor([self bounds].size.width / cellW));
    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setAlignment:NSTextAlignmentCenter];
    [ps setLineBreakMode:NSLineBreakByTruncatingTail];

    for (NSUInteger i = 0; i < _entries.count; i++) {
        NSInteger col = (NSInteger)i % cols;
        NSInteger row = (NSInteger)i / cols;
        NSRect cell = NSMakeRect(8.0 + (CGFloat)col * cellW, 8.0 + (CGFloat)row * cellH, cellW - 8.0, cellH - 8.0);
        BOOL sel = ((NSInteger)i == _selectedIndex);
        if (sel) {
            NSBezierPath *hl = [NSBezierPath bezierPathWithRoundedRect:cell xRadius:6.0 yRadius:6.0];
            [[[NSColor controlAccentColor] colorWithAlphaComponent:0.22] setFill];
            [hl fill];
        }

        NSString *name = _entries[i];
        BOOL isDir = NO;
        if ([name isEqualToString:@".."]) {
            isDir = YES;
        } else if (_directory) {
            [[NSFileManager defaultManager] fileExistsAtPath:[_directory stringByAppendingPathComponent:name] isDirectory:&isDir];
        }

        NSRect ir = NSMakeRect(floor(NSMidX(cell) - 20.0), cell.origin.y + 8.0, 40.0, 36.0);
        if (isDir && [[name pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame) {
            [[NSColor controlAccentColor] setFill];
            [[NSBezierPath bezierPathWithRoundedRect:ir xRadius:8.0 yRadius:8.0] fill];
        } else if (isDir) {
            [[NSColor systemBlueColor] setFill];
            [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(ir.origin.x, ir.origin.y + 2.0, 18.0, 10.0) xRadius:2.5 yRadius:2.5] fill];
            [[NSColor colorWithCalibratedRed:0.28 green:0.68 blue:0.98 alpha:1.0] setFill];
            [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(ir.origin.x, ir.origin.y + 8.0, 40.0, 26.0) xRadius:4.0 yRadius:4.0] fill];
        } else {
            NSRect page = NSMakeRect(ir.origin.x + 6.0, ir.origin.y + 2.0, 28.0, 34.0);
            [[NSColor whiteColor] setFill];
            NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:page xRadius:3.0 yRadius:3.0];
            [p fill];
            [[NSColor separatorColor] setStroke];
            [p setLineWidth:1.0];
            [p stroke];
            [[NSColor controlAccentColor] setFill];
            NSRectFill(NSMakeRect(page.origin.x + 5.0, page.origin.y + 9.0, 18.0, 2.0));
            NSRectFill(NSMakeRect(page.origin.x + 5.0, page.origin.y + 15.0, 18.0, 2.0));
            NSRectFill(NSMakeRect(page.origin.x + 5.0, page.origin.y + 21.0, 12.0, 2.0));
        }

        NSDictionary *attrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:11.5],
            NSForegroundColorAttributeName : [NSColor labelColor],
            NSParagraphStyleAttributeName : ps
        };
        [name drawInRect:NSMakeRect(cell.origin.x + 2.0, NSMaxY(ir) + 6.0, cell.size.width - 4.0, 16.0) withAttributes:attrs];
    }
    [ps release];
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    CGFloat cellW = 96.0, cellH = 84.0;
    NSInteger cols = MAX(1, (NSInteger)floor([self bounds].size.width / cellW));
    NSInteger col = (NSInteger)floor((p.x - 8.0) / cellW);
    NSInteger row = (NSInteger)floor((p.y - 8.0) / cellH);
    NSInteger idx = row * cols + col;
    if (col < 0 || col >= cols || row < 0 || idx < 0 || (NSUInteger)idx >= _entries.count) {
        _selectedIndex = -1;
        [self setNeedsDisplay:YES];
        return;
    }
    _selectedIndex = idx;
    [self setNeedsDisplay:YES];
    if (_target && _selectAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [_target performSelector:_selectAction withObject:_entries[(NSUInteger)idx]];
#pragma clang diagnostic pop
    }
    if ([event clickCount] >= 2 && _target && _doubleAction) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [_target performSelector:_doubleAction withObject:_entries[(NSUInteger)idx]];
#pragma clang diagnostic pop
    }
}

@end

/* Rounded panel surface.  The window is non-opaque so SkyLight derives both
 * the rounded clip and the alpha-shape drop shadow from this opaque rounded
 * background; the old square full-window fill is replaced. */
@interface W10PanelContentView : NSView
@end

@implementation W10PanelContentView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    CGFloat radius = HM_CORNER_RADIUS_WINDOW_PT;
    NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:b xRadius:radius yRadius:radius];
    [[NSColor windowBackgroundColor] setFill];
    [p fill];
    [[NSColor separatorColor] setStroke];
    NSRect strokeRect = NSInsetRect(b, 0.5, 0.5);
    NSBezierPath *strokePath = [NSBezierPath bezierPathWithRoundedRect:strokeRect
                                                               xRadius:radius
                                                               yRadius:radius];
    [strokePath setLineWidth:1.0];
    [strokePath stroke];
}

@end

@interface W10FilePanel : NSPanel {
@public
    NSSavePanel *_client;
    BOOL _saveMode;
    BOOL _isSheet;
    NSString *_directory;
    NSMutableArray *_entries;
    NSMutableArray *_parentEntries;
    NSMutableArray *_backStack;
    NSMutableArray *_forwardStack;
    NSString *_searchQuery;
    NSInteger _viewMode; /* 0 = Icon, 1 = List, 2 = Column */
    BOOL _sortDescending;
    BOOL _optionsExpanded;

    NSTextField *_titleLabel;
    NSTextField *_searchField;
    NSButton *_backButton;
    NSButton *_forwardButton;
    NSSegmentedControl *_viewModeControl;
    NSPopUpButton *_sortButton;

    NSTextField *_nameField;
    NSTextField *_nameLabel;
    NSScrollView *_listScroll;
    NSTableView *_table;
    NSScrollView *_parentColScroll;
    NSTableView *_parentTable;
    NSScrollView *_iconScroll;
    W10IconGridView *_iconGrid;

    NSView *_accessoryHost;
    NSButton *_newDocButton;
    NSButton *_optionsButton;
    NSButton *_okButton;
    NSButton *_cancelButton;
    W10SidebarView *_sidebar;
    NSPopUpButton *_whereButton;
    NSArray *_sidebarPaths;
    BOOL _readyToLog;
    int _result;
    id _sheetDelegate;
    SEL _sheetSelector;
    void *_sheetInfo;
}
- (id)initWithClient:(NSSavePanel *)client saveMode:(BOOL)save
           directory:(NSString *)directory file:(NSString *)file;
- (int)runModal;
- (void)beginSheetForWindow:(NSWindow *)window modalDelegate:(id)delegate
            didEndSelector:(SEL)selector contextInfo:(void *)info;
- (void)accept:(id)sender;
- (void)cancel:(id)sender;
- (void)loadDirectory:(NSString *)directory;
@end

@implementation W10FilePanel

- (id)initWithClient:(NSSavePanel *)client saveMode:(BOOL)save
           directory:(NSString *)directory file:(NSString *)file {
    CGFloat W = 740.0, H = 472.0;
    [super initWithContentRect:NSMakeRect(100, 100, W, H)
                     styleMask:NSWindowStyleMaskBorderless
                       backing:NSBackingStoreBuffered
                         defer:NO];
    [self setOpaque:NO];
    [self setBackgroundColor:[NSColor clearColor]];
    W10PanelContentView *panelContent =
        [[W10PanelContentView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
    [self setContentView:panelContent];
    NSView *content = panelContent;
    [panelContent release];
    NSTableColumn *column;

    _client = [client retain];
    _saveMode = save;
    _directory = [@"." copy];
    _entries = [[NSMutableArray alloc] init];
    _parentEntries = [[NSMutableArray alloc] init];
    _backStack = [[NSMutableArray alloc] init];
    _forwardStack = [[NSMutableArray alloc] init];
    _searchQuery = [@"" copy];
    _viewMode = save ? 1 : 2; /* Save defaults to List; Open defaults to Column (Atlas) */
    _sortDescending = NO;
    _optionsExpanded = NO;
    _result = NSCancelButton;

    [self setTitle:save ? @"Save" : @"Open"];
    [self setHasShadow:YES];
    [self setMovableByWindowBackground:YES];

    /* Top header bar (y = 434..472): App — Folder title + Search field */
    _titleLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(180, 444, 340, 20)];
    [_titleLabel setStringValue:save ? @"Save" : @"Open"];
    [_titleLabel setEditable:NO];
    [_titleLabel setBordered:NO];
    [_titleLabel setBezeled:NO];
    [_titleLabel setDrawsBackground:NO];
    [_titleLabel setAlignment:NSTextAlignmentCenter];
    [_titleLabel setFont:[NSFont boldSystemFontOfSize:13.0]];
    [_titleLabel setTextColor:[NSColor labelColor]];
    [content addSubview:_titleLabel];

    _searchField = [[NSTextField alloc] initWithFrame:NSMakeRect(W - 204, 441, 190, 24)];
    [_searchField setEditable:YES];
    [_searchField setBezeled:YES];
    [_searchField setFont:[NSFont systemFontOfSize:12.0]];
    if ([_searchField respondsToSelector:@selector(setPlaceholderString:)])
        [_searchField setPlaceholderString:@"Search"];
    [_searchField setTarget:self];
    [_searchField setAction:@selector(searchChanged:)];
    [content addSubview:_searchField];

    /* Second toolbar row (y = 400..434): Back/Forward, View switcher, Sort, or Save As field */
    _backButton = [[NSButton alloc] initWithFrame:NSMakeRect(14, 405, 28, 24)];
    [_backButton setTitle:@"◀"];
    [_backButton setBezelStyle:NSRoundedBezelStyle];
    [_backButton setTarget:self];
    [_backButton setAction:@selector(goBack:)];
    [_backButton setEnabled:NO];
    [content addSubview:_backButton];

    _forwardButton = [[NSButton alloc] initWithFrame:NSMakeRect(44, 405, 28, 24)];
    [_forwardButton setTitle:@"▶"];
    [_forwardButton setBezelStyle:NSRoundedBezelStyle];
    [_forwardButton setTarget:self];
    [_forwardButton setAction:@selector(goForward:)];
    [_forwardButton setEnabled:NO];
    [content addSubview:_forwardButton];

    _viewModeControl = [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(162, 405, 168, 24)];
    [_viewModeControl setSegmentCount:3];
    [_viewModeControl setLabel:@"Icons" forSegment:0];
    [_viewModeControl setLabel:@"List" forSegment:1];
    [_viewModeControl setLabel:@"Columns" forSegment:2];
    [_viewModeControl setWidth:54 forSegment:0];
    [_viewModeControl setWidth:50 forSegment:1];
    [_viewModeControl setWidth:62 forSegment:2];
    [_viewModeControl setSelectedSegment:_viewMode];
    [_viewModeControl setTarget:self];
    [_viewModeControl setAction:@selector(viewModeChanged:)];
    [content addSubview:_viewModeControl];

    _sortButton = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(340, 404, 126, 26) pullsDown:NO];
    [_sortButton addItemWithTitle:@"Sort: A–Z"];
    [_sortButton addItemWithTitle:@"Sort: Z–A"];
    [_sortButton setTarget:self];
    [_sortButton setAction:@selector(sortChanged:)];
    [content addSubview:_sortButton];

    _nameLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(474, 407, 64, 20)];
    [_nameLabel setStringValue:save ? @"Save As:" : @"Name:"];
    [_nameLabel setEditable:NO];
    [_nameLabel setBordered:NO];
    [_nameLabel setBezeled:NO];
    [_nameLabel setDrawsBackground:NO];
    [_nameLabel setAlignment:NSTextAlignmentRight];
    [_nameLabel setFont:[NSFont systemFontOfSize:12.5]];
    [_nameLabel setTextColor:[NSColor secondaryLabelColor]];
    [content addSubview:_nameLabel];

    _nameField = [[NSTextField alloc] initWithFrame:NSMakeRect(542, 405, W - 556, 24)];
    [_nameField setEditable:YES];
    [_nameField setBezeled:YES];
    [_nameField setTarget:self];
    [_nameField setAction:@selector(accept:)];
    [_nameField setFont:[NSFont systemFontOfSize:12.5]];
    [content addSubview:_nameField];
    if (!save) {
        [_nameLabel setHidden:YES];
        [_nameField setHidden:YES];
    }

    /* Structured Atlas-style Sidebar: FAVORITES + DEVICES */
    NSArray *favPaths = @[
        @"/Applications",
        [NSHomeDirectory() stringByAppendingPathComponent:@"Desktop"],
        [NSHomeDirectory() stringByAppendingPathComponent:@"Documents"],
        [NSHomeDirectory() stringByAppendingPathComponent:@"Downloads"],
        NSHomeDirectory()
    ];
    NSArray *devPaths = @[ @"/" ];
    _sidebarPaths = [[favPaths arrayByAddingObjectsFromArray:devPaths] retain];

    NSArray *sections = @[
        @{
            @"header" : @"FAVORITES",
            @"titles" : @[ @"Applications", @"Desktop", @"Documents", @"Downloads", @"Home" ],
            @"paths"  : favPaths,
            @"symbols": @[ @"app.badge", @"desktopcomputer", @"doc.text", @"arrow.down.circle", @"house" ]
        },
        @{
            @"header" : @"DEVICES",
            @"titles" : @[ @"EdenOS" ],
            @"paths"  : devPaths,
            @"symbols": @[ @"externaldrive" ]
        }
    ];
    _sidebar = [[W10SidebarView alloc] initWithFrame:NSMakeRect(0, 52, 154, H - 52 - 74)
                                            sections:sections];
    [_sidebar setTarget:self action:@selector(sidebarClicked:)];
    [content addSubview:_sidebar];

    /* Parent directory column (for Column / Miller view) */
    _parentColScroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(155, 52, 195, H - 52 - 74)];
    [_parentColScroll setHasVerticalScroller:YES];
    [_parentColScroll setHasHorizontalScroller:NO];
    [_parentColScroll setBorderType:NSBezelBorder];
    _parentTable = [[NSTableView alloc] initWithFrame:[[_parentColScroll contentView] bounds]];
    NSTableColumn *pcol = [[NSTableColumn alloc] initWithIdentifier:@"parent"];
    [pcol setWidth:180];
    W10NameCell *pcell = [[W10NameCell alloc] initTextCell:@""];
    [pcell setEditable:NO];
    [pcell setFont:[NSFont systemFontOfSize:12.5]];
    [pcell setLineBreakMode:NSLineBreakByTruncatingTail];
    [pcol setDataCell:pcell];
    [pcell release];
    [_parentTable addTableColumn:pcol];
    [pcol release];
    [_parentTable setDataSource:self];
    [_parentTable setDelegate:self];
    [_parentTable setRowHeight:23.0];
    [_parentTable setAllowsEmptySelection:YES];
    [_parentColScroll setDocumentView:_parentTable];
    [content addSubview:_parentColScroll];

    /* Primary file list table */
    _listScroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(155, 52, W - 165, H - 52 - 74)];
    [_listScroll setHasVerticalScroller:YES];
    [_listScroll setHasHorizontalScroller:NO];
    [_listScroll setBorderType:NSBezelBorder];
    _table = [[NSTableView alloc] initWithFrame:[[_listScroll contentView] bounds]];
    column = [[NSTableColumn alloc] initWithIdentifier:@"name"];
    [column setWidth:W - 185];
    W10NameCell *nameCell = [[W10NameCell alloc] initTextCell:@""];
    [nameCell setEditable:NO];
    [nameCell setFont:[NSFont systemFontOfSize:13.0]];
    [nameCell setLineBreakMode:NSLineBreakByTruncatingTail];
    [column setDataCell:nameCell];
    [nameCell release];
    [_table addTableColumn:column];
    [column release];
    [_table setDataSource:self];
    [_table setDelegate:self];
    [_table setTarget:self];
    [_table setDoubleAction:@selector(tableDoubleClick:)];
    [_table setRowHeight:24.0];
    [_table setAllowsEmptySelection:YES];
    if (!save && [client isKindOfClass:[NSOpenPanel class]]) {
        [_table setAllowsMultipleSelection:[(NSOpenPanel *)client allowsMultipleSelection]];
    }
    [_listScroll setDocumentView:_table];
    [content addSubview:_listScroll];

    /* Icon grid view (for Icons mode) */
    _iconScroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(155, 52, W - 165, H - 52 - 74)];
    [_iconScroll setHasVerticalScroller:YES];
    [_iconScroll setHasHorizontalScroller:NO];
    [_iconScroll setBorderType:NSBezelBorder];
    _iconGrid = [[W10IconGridView alloc] initWithFrame:NSMakeRect(0, 0, W - 182, H - 52 - 74)];
    [_iconGrid setTarget:self selectAction:@selector(iconSelected:) doubleAction:@selector(iconDoubleClicked:)];
    [_iconScroll setDocumentView:_iconGrid];
    [content addSubview:_iconScroll];

    /* Optional accessory view container (disclosed via Options button) */
    _accessoryHost = [[NSView alloc] initWithFrame:NSMakeRect(155, 52, W - 165, 0)];
    [_accessoryHost setHidden:YES];
    [content addSubview:_accessoryHost];

    /* Bottom bar (y = 0..52): New Document / Options / Where on left, Cancel / Open on right */
    if (!save) {
        _newDocButton = [[NSButton alloc] initWithFrame:NSMakeRect(14, 12, 118, 28)];
        [_newDocButton setTitle:@"New Document"];
        [_newDocButton setBezelStyle:NSRoundedBezelStyle];
        [_newDocButton setTarget:self];
        [_newDocButton setAction:@selector(newDocumentClicked:)];
        [content addSubview:_newDocButton];

        if ([client accessoryView] != nil) {
            _optionsButton = [[NSButton alloc] initWithFrame:NSMakeRect(142, 12, 82, 28)];
            [_optionsButton setTitle:@"Options"];
            [_optionsButton setBezelStyle:NSRoundedBezelStyle];
            [_optionsButton setTarget:self];
            [_optionsButton setAction:@selector(toggleOptions:)];
            [content addSubview:_optionsButton];
        }
    } else {
        NSTextField *whereLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(160, 17, 48, 18)];
        [whereLabel setStringValue:@"Where:"];
        [whereLabel setEditable:NO];
        [whereLabel setBordered:NO];
        [whereLabel setBezeled:NO];
        [whereLabel setDrawsBackground:NO];
        [whereLabel setFont:[NSFont systemFontOfSize:13.0]];
        [whereLabel setTextColor:[NSColor labelColor]];
        [content addSubview:whereLabel];
        [whereLabel release];

        _whereButton = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(210, 12, 252, 28) pullsDown:NO];
        [_whereButton setTarget:self];
        [_whereButton setAction:@selector(whereChanged:)];
        [content addSubview:_whereButton];
    }

    _cancelButton = [[NSButton alloc] initWithFrame:NSMakeRect(W - 178, 12, 78, 28)];
    [_cancelButton setTitle:@"Cancel"];
    [_cancelButton setTarget:self];
    [_cancelButton setAction:@selector(cancel:)];
    [_cancelButton setBezelStyle:NSRoundedBezelStyle];
    [_cancelButton setKeyEquivalent:@"\033"];
    [content addSubview:_cancelButton];

    NSString *okTitle = save ? @"Save" : @"Open";
    if ([client respondsToSelector:@selector(prompt)]) {
        NSString *p = [client prompt];
        if (p.length > 0) okTitle = p;
    }
    _okButton = [[NSButton alloc] initWithFrame:NSMakeRect(W - 92, 12, 78, 28)];
    [_okButton setTitle:okTitle];
    [_okButton setTarget:self];
    [_okButton setAction:@selector(accept:)];
    [_okButton setBezelStyle:NSRoundedBezelStyle];
    [content addSubview:_okButton];

    [self setDefaultButtonCell:[_okButton cell]];
    [_client _setActiveW10Panel:self];
    [self _layoutBrowserViews];
    [self _navigateToDirectory:([directory length] > 0) ? directory : NSHomeDirectory() recordHistory:NO];
    if ([file length] > 0) {
        NSString *initial = file;
        if (save && [initial pathExtension].length == 0) {
            NSString *pext = [self _preferredExtensionForSave];
            if (pext.length > 0)
                initial = [initial stringByAppendingPathExtension:pext];
        }
        [_nameField setStringValue:initial];
    }
    [self makeFirstResponder:save ? (NSResponder *)_nameField : (NSResponder *)_table];
    _readyToLog = YES;
    return self;
}

- (void)_layoutBrowserViews {
    NSRect b = [[self contentView] bounds];
    CGFloat W = b.size.width;
    CGFloat H = b.size.height;
    CGFloat topY = H - 74.0;
    CGFloat bottomY = 52.0;

    NSView *acc = [_client accessoryView];
    if (_optionsExpanded && acc != nil) {
        CGFloat accH = MAX(48.0, [acc frame].size.height + 12.0);
        [_accessoryHost setFrame:NSMakeRect(155, bottomY, W - 165, accH)];
        if ([acc superview] != _accessoryHost) {
            [acc removeFromSuperview];
            [acc setFrameOrigin:NSMakePoint(8, 6)];
            [_accessoryHost addSubview:acc];
        }
        [_accessoryHost setHidden:NO];
        bottomY += accH + 4.0;
    } else {
        [_accessoryHost setHidden:YES];
    }

    CGFloat browserH = MAX(120.0, topY - bottomY);
    [_sidebar setFrame:NSMakeRect(0, 52, 154, topY - 52.0)];

    if (_viewMode == 0) { /* Icon mode */
        [_parentColScroll setHidden:YES];
        [_listScroll setHidden:YES];
        [_iconScroll setHidden:NO];
        [_iconScroll setFrame:NSMakeRect(155, bottomY, W - 165, browserH)];
        [_iconGrid setEntries:_entries directory:_directory];
    } else if (_viewMode == 2) { /* Column (Miller) mode */
        [_iconScroll setHidden:YES];
        [_parentColScroll setHidden:NO];
        [_listScroll setHidden:NO];
        CGFloat col1W = 196.0;
        [_parentColScroll setFrame:NSMakeRect(155, bottomY, col1W, browserH)];
        [_listScroll setFrame:NSMakeRect(155 + col1W + 1, bottomY, W - 166 - col1W, browserH)];
        NSTableColumn *col = [[_table tableColumns] firstObject];
        [col setWidth:MAX(160.0, W - 186 - col1W)];
    } else { /* List mode */
        [_iconScroll setHidden:YES];
        [_parentColScroll setHidden:YES];
        [_listScroll setHidden:NO];
        [_listScroll setFrame:NSMakeRect(155, bottomY, W - 165, browserH)];
        NSTableColumn *col = [[_table tableColumns] firstObject];
        [col setWidth:MAX(200.0, W - 185)];
    }
}

- (void)viewModeChanged:(id)sender {
    _viewMode = [(NSSegmentedControl *)sender selectedSegment];
    [self _layoutBrowserViews];
}

- (void)sortChanged:(id)sender {
    _sortDescending = ([(NSPopUpButton *)sender indexOfSelectedItem] == 1);
    [self _reloadDirectoryEntries];
}

- (void)searchChanged:(id)sender {
    NSString *q = [[(NSTextField *)sender stringValue] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    [_searchQuery release];
    _searchQuery = [(q ?: @"") copy];
    [self _reloadDirectoryEntries];
}

- (void)goBack:(id)sender {
    (void)sender;
    if ([_backStack count] == 0) return;
    NSString *prev = [[[_backStack lastObject] retain] autorelease];
    [_backStack removeLastObject];
    if (_directory.length > 0)
        [_forwardStack addObject:_directory];
    [self _navigateToDirectory:prev recordHistory:NO];
}

- (void)goForward:(id)sender {
    (void)sender;
    if ([_forwardStack count] == 0) return;
    NSString *next = [[[_forwardStack lastObject] retain] autorelease];
    [_forwardStack removeLastObject];
    if (_directory.length > 0)
        [_backStack addObject:_directory];
    [self _navigateToDirectory:next recordHistory:NO];
}

- (void)toggleOptions:(id)sender {
    (void)sender;
    _optionsExpanded = !_optionsExpanded;
    [self _layoutBrowserViews];
}

- (void)newDocumentClicked:(id)sender {
    (void)sender;
    [self cancel:nil];
    [[NSDocumentController sharedDocumentController] newDocument:nil];
}

- (void)iconSelected:(NSString *)name {
    if (!name || [name isEqualToString:@".."]) return;
    BOOL isDir = NO;
    NSString *full = [_directory stringByAppendingPathComponent:name];
    if ([[NSFileManager defaultManager] fileExistsAtPath:full isDirectory:&isDir] && !isDir) {
        [_nameField setStringValue:name];
    }
}

- (void)iconDoubleClicked:(NSString *)name {
    if (!name) return;
    NSString *path = [[_directory stringByAppendingPathComponent:name] stringByStandardizingPath];
    BOOL isDir = NO;
    if ([[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir] && isDir) {
        [self loadDirectory:path];
    } else {
        [_nameField setStringValue:name];
        [self accept:nil];
    }
}

- (BOOL)canBecomeKeyWindow {
    return YES;
}

- (BOOL)canBecomeMainWindow {
    return NO;
}

- (NSPoint)_qmpPointInWindow:(NSPoint)p {
    NSSize disp = [[NSScreen mainScreen] frame].size;

    p = [self convertBaseToScreen:p];
    return NSMakePoint(p.x, disp.height - p.y);
}

- (NSPoint)_qmpCenterOf:(NSView *)view {
    NSPoint p = [view convertPoint:NSMakePoint(NSMidX([view bounds]), NSMidY([view bounds]))
                            toView:nil];

    return [self _qmpPointInWindow:p];
}

/* Gate driver (W10-panel-qmp.py) clicks these; one line per shown panel. */
- (void)_logGeometry {
    NSMutableString *rows = [NSMutableString string];
    NSPoint ok = [self _qmpCenterOf:_okButton];
    NSPoint name = [self _qmpCenterOf:_nameField];
    NSUInteger i, count = [_entries count];

    for (i = 0; i < count && i < 50; i++) {
        NSRect r = [_table rectOfRow:(NSInteger)i];
        NSPoint p = [_table convertPoint:NSMakePoint(NSMidX(r), NSMidY(r)) toView:nil];

        p = [self _qmpPointInWindow:p];
        [rows appendFormat:@" row%lu=%@:%d,%d", (unsigned long)i,
            [[_entries objectAtIndex:i] stringByReplacingOccurrencesOfString:@" " withString:@"_"],
            (int)p.x, (int)p.y];
    }
    NSLog(@"W10PANEL kind=%@ dir=%@ ok=%d,%d name=%d,%d rows=%lu%@",
          _saveMode ? @"save" : @"open", _directory,
          (int)ok.x, (int)ok.y, (int)name.x, (int)name.y,
          (unsigned long)count, rows);
}

- (void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)relativeTo {
    [super orderWindow:place relativeTo:relativeTo];
    if (place != NSWindowOut && _readyToLog)
        [self _logGeometry];
}

- (void)dealloc {
    [_client _setActiveW10Panel:nil];
    [_client release];
    [_directory release];
    [_entries release];
    [_parentEntries release];
    [_backStack release];
    [_forwardStack release];
    [_searchQuery release];
    [_titleLabel release];
    [_searchField release];
    [_backButton release];
    [_forwardButton release];
    [_viewModeControl release];
    [_sortButton release];
    [_nameField release];
    [_nameLabel release];
    [_listScroll release];
    [_table release];
    [_parentColScroll release];
    [_parentTable release];
    [_iconScroll release];
    [_iconGrid release];
    [_accessoryHost release];
    [_newDocButton release];
    [_optionsButton release];
    [_okButton release];
    [_cancelButton release];
    [_sidebar release];
    [_whereButton release];
    [_sidebarPaths release];
    [super dealloc];
}

- (BOOL)_fileMatchesAllowedTypes:(NSString *)filename {
    if ([_client respondsToSelector:@selector(allowsOtherFileTypes)] &&
        [_client allowsOtherFileTypes])
        return YES;
    NSArray *allowed = [_client allowedFileTypes];
    if ((allowed == nil || [allowed count] == 0) &&
        [_client respondsToSelector:@selector(allowedContentTypes)]) {
        allowed = [_client performSelector:@selector(allowedContentTypes)];
    }
    if (allowed == nil || [allowed count] == 0)
        return YES;
    NSString *ext = [[filename pathExtension] lowercaseString];
    for (id item in allowed) {
        NSString *token = nil;
        NSString *prefExt = nil;
        if ([item isKindOfClass:[NSString class]]) {
            token = (NSString *)item;
        } else {
            if ([item respondsToSelector:@selector(identifier)])
                token = [item performSelector:@selector(identifier)];
            if ([item respondsToSelector:@selector(preferredFilenameExtension)])
                prefExt = [item performSelector:@selector(preferredFilenameExtension)];
        }
        if (prefExt != nil && [prefExt length] > 0 &&
            [[prefExt lowercaseString] isEqualToString:ext])
            return YES;
        if (token == nil)
            continue;
        NSString *lt = [token lowercaseString];
        if ([lt length] == 0 || [lt isEqualToString:@"*"] || [lt isEqualToString:@".*"] ||
            [lt isEqualToString:@"public.data"] || [lt isEqualToString:@"public.item"] ||
            [lt isEqualToString:@"public.content"] ||
            [lt isEqualToString:@"public.composite-content"])
            return YES;
        if ([lt isEqualToString:ext])
            return YES;
        if ([lt hasPrefix:@"."] && [[lt substringFromIndex:1] isEqualToString:ext])
            return YES;
        if (([lt isEqualToString:@"public.plain-text"] || [lt isEqualToString:@"public.text"]) &&
            ([ext isEqualToString:@"txt"] || [ext isEqualToString:@"text"] ||
             [ext isEqualToString:@"md"] || [ext isEqualToString:@"log"]))
            return YES;
        if ([lt isEqualToString:@"public.png"] && [ext isEqualToString:@"png"])
            return YES;
        if (([lt isEqualToString:@"public.jpeg"] || [lt isEqualToString:@"public.jpg"]) &&
            ([ext isEqualToString:@"jpg"] || [ext isEqualToString:@"jpeg"]))
            return YES;
        if (([lt isEqualToString:@"com.adobe.pdf"] || [lt isEqualToString:@"public.pdf"]) &&
            [ext isEqualToString:@"pdf"])
            return YES;
        if ([lt isEqualToString:@"public.json"] && [ext isEqualToString:@"json"])
            return YES;
        if ([lt isEqualToString:@"public.xml"] && [ext isEqualToString:@"xml"])
            return YES;
        if ([lt isEqualToString:@"public.html"] &&
            ([ext isEqualToString:@"html"] || [ext isEqualToString:@"htm"]))
            return YES;
    }
    return NO;
}

/* Preferred extension for save panels whose document type declares one.
 * Returns nil when the client allows arbitrary/extensionless names (Hex Fiend). */
- (NSString *)_preferredExtensionForSave {
    if ([_client respondsToSelector:@selector(requiredFileType)]) {
        NSString *rt = [_client requiredFileType];
        if (rt.length > 0) {
            if ([rt hasPrefix:@"."])
                rt = [rt substringFromIndex:1];
            if (rt.length > 0 && [rt rangeOfString:@"/"].location == NSNotFound)
                return rt;
        }
    }
    NSArray *allowed = [_client respondsToSelector:@selector(allowedContentTypes)]
                           ? [_client allowedContentTypes]
                           : nil;
    for (id item in allowed) {
        NSString *pext = nil;
        if ([item isKindOfClass:[NSString class]]) {
            pext = (NSString *)item;
        } else if ([item respondsToSelector:@selector(preferredFilenameExtension)]) {
            pext = [item performSelector:@selector(preferredFilenameExtension)];
        }
        if (pext.length == 0)
            continue;
        if ([pext rangeOfString:@"."].location != NSNotFound)
            continue;
        if ([pext isEqualToString:@"*"])
            continue;
        return pext;
    }
    return nil;
}

- (void)syncWhereButton {
    NSString *appName = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"];
    if (appName.length == 0) appName = @"Atlas";
    NSString *folderLabel = [_directory lastPathComponent];
    if (folderLabel.length == 0 || [_directory isEqualToString:@"/"]) folderLabel = @"EdenOS";
    [_titleLabel setStringValue:[NSString stringWithFormat:@"%@ — %@", appName, folderLabel]];

    if (!_whereButton) return;
    [_whereButton removeAllItems];
    NSArray *titles = @[ @"Applications", @"Desktop", @"Documents", @"Downloads", @"Home", @"EdenOS" ];
    NSInteger selected = -1;
    for (NSUInteger i = 0; i < titles.count; i++) {
        [_whereButton addItemWithTitle:titles[i]];
        NSMenuItem *it = [_whereButton itemAtIndex:(NSInteger)i];
        [it setRepresentedObject:_sidebarPaths[i]];
        if ([_sidebarPaths[i] isEqualToString:_directory]) {
            selected = (NSInteger)i;
        }
    }
    if (selected < 0) {
        [_whereButton addItemWithTitle:folderLabel];
        NSMenuItem *it = [_whereButton lastItem];
        [it setRepresentedObject:_directory];
        selected = (NSInteger)titles.count;
    }
    [_whereButton selectItemAtIndex:selected];
}

- (void)_reloadDirectoryEntries {
    NSMutableArray *dirs = [NSMutableArray array];
    NSMutableArray *files = [NSMutableArray array];
    NSArray *names;
    NSUInteger i, count;
    BOOL allowFiles = _saveMode || ![_client isKindOfClass:[NSOpenPanel class]] || [(NSOpenPanel *)_client canChooseFiles];
    BOOL showHidden = [_client respondsToSelector:@selector(showsHiddenFiles)] &&
                      [_client showsHiddenFiles];

    names = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:_directory error:NULL];
    count = [names count];
    for (i = 0; i < count; i++) {
        NSString *name = [names objectAtIndex:i];
        NSString *full;
        BOOL isDir = NO;

        if (!showHidden && [name hasPrefix:@"."])
            continue;
        if (_searchQuery.length > 0 &&
            [name rangeOfString:_searchQuery options:NSCaseInsensitiveSearch].location == NSNotFound)
            continue;
        full = [_directory stringByAppendingPathComponent:name];
        if ([[NSFileManager defaultManager] fileExistsAtPath:full isDirectory:&isDir] && isDir)
            [dirs addObject:name];
        else if (allowFiles && [self _fileMatchesAllowedTypes:name])
            [files addObject:name];
    }

    NSComparator cmp = ^NSComparisonResult(NSString *a, NSString *b) {
        NSComparisonResult r = [a caseInsensitiveCompare:b];
        return _sortDescending ? -r : r;
    };
    [dirs sortUsingComparator:cmp];
    [files sortUsingComparator:cmp];

    [_entries removeAllObjects];
    if (![_directory isEqualToString:@"/"] && _searchQuery.length == 0)
        [_entries addObject:@".."];
    [_entries addObjectsFromArray:dirs];
    [_entries addObjectsFromArray:files];

    /* Populate parent directory column for Miller/Column view */
    [_parentEntries removeAllObjects];
    NSString *parentDir = [_directory stringByDeletingLastPathComponent];
    if (parentDir.length > 0 && ![parentDir isEqualToString:_directory]) {
        NSArray *pnames = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:parentDir error:NULL];
        NSMutableArray *pdirs = [NSMutableArray array];
        for (NSString *pn in pnames) {
            if (!showHidden && [pn hasPrefix:@"."]) continue;
            BOOL pd = NO;
            if ([[NSFileManager defaultManager] fileExistsAtPath:[parentDir stringByAppendingPathComponent:pn] isDirectory:&pd] && pd)
                [pdirs addObject:pn];
        }
        [pdirs sortUsingSelector:@selector(caseInsensitiveCompare:)];
        [_parentEntries addObjectsFromArray:pdirs];
    }

    [_table reloadData];
    [_table deselectAll:nil];
    [_parentTable reloadData];
    NSString *curLeaf = [_directory lastPathComponent];
    NSUInteger pIdx = [_parentEntries indexOfObject:curLeaf];
    if (pIdx != NSNotFound) {
        [_parentTable selectRowIndexes:[NSIndexSet indexSetWithIndex:pIdx] byExtendingSelection:NO];
    } else {
        [_parentTable deselectAll:nil];
    }
    [_iconGrid setEntries:_entries directory:_directory];
    [_sidebar setCurrentPath:_directory];
    [self syncWhereButton];
    [_backButton setEnabled:[_backStack count] > 0];
    [_forwardButton setEnabled:[_forwardStack count] > 0];
    if (_readyToLog)
        [self _logGeometry];
}

- (void)_navigateToDirectory:(NSString *)directory recordHistory:(BOOL)record {
    directory = [directory stringByStandardizingPath];
    if (record && _directory.length > 0 && ![_directory isEqualToString:@"."] && ![_directory isEqualToString:directory]) {
        [_backStack addObject:_directory];
        [_forwardStack removeAllObjects];
    }
    [directory retain];
    [_directory release];
    _directory = directory;
    [self _reloadDirectoryEntries];
}

- (void)loadDirectory:(NSString *)directory {
    [self _navigateToDirectory:directory recordHistory:YES];
}

- (void)sidebarClicked:(NSString *)path {
    if (path.length == 0)
        return;
    [self loadDirectory:path];
}

- (void)whereChanged:(id)sender {
    (void)sender;
    NSMenuItem *it = [_whereButton selectedItem];
    NSString *path = [it representedObject];
    if ([path isKindOfClass:[NSString class]] && [path length] > 0) {
        [self loadDirectory:path];
    }
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    if (tableView == _parentTable)
        return (NSInteger)[_parentEntries count];
    return (NSInteger)[_entries count];
}

- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
    (void)column;
    if (tableView == _parentTable)
        return [_parentEntries objectAtIndex:(NSUInteger)row];
    return [_entries objectAtIndex:(NSUInteger)row];
}

- (void)tableView:(NSTableView *)tableView
    willDisplayCell:(id)cell
     forTableColumn:(NSTableColumn *)tableColumn
                row:(NSInteger)row {
    (void)tableColumn;
    if (![cell isKindOfClass:[W10NameCell class]])
        return;
    W10NameCell *nc = (W10NameCell *)cell;
    if (tableView == _parentTable) {
        if (row < 0 || row >= (NSInteger)[_parentEntries count]) return;
        NSString *pname = [_parentEntries objectAtIndex:(NSUInteger)row];
        nc.w10IconKind = ([[pname pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame) ? 3 : 1;
        BOOL selected = [tableView isRowSelected:(int)row];
        [nc setTextColor:selected ? [NSColor whiteColor] : [NSColor labelColor]];
        return;
    }
    if (row < 0 || row >= (NSInteger)[_entries count])
        return;
    NSString *name = [_entries objectAtIndex:(NSUInteger)row];
    int kind = 0;
    if ([name isEqualToString:@".."]) {
        kind = 2;
    } else {
        NSString *full = [_directory stringByAppendingPathComponent:name];
        BOOL isDir = NO;
        [[NSFileManager defaultManager] fileExistsAtPath:full isDirectory:&isDir];
        if (isDir) {
            kind = ([[name pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame) ? 3 : 1;
        } else {
            kind = 0;
        }
    }
    nc.w10IconKind = kind;
    BOOL selected = [tableView isRowSelected:(int)row];
    [nc setTextColor:selected ? [NSColor whiteColor] : [NSColor labelColor]];
}

- (void)tableViewSelectionDidChange:(NSNotification *)note {
    NSTableView *tv = [note object];
    if (tv == _parentTable) {
        NSInteger prow = [_parentTable selectedRow];
        if (prow < 0 || prow >= (NSInteger)[_parentEntries count]) return;
        NSString *parentDir = [_directory stringByDeletingLastPathComponent];
        NSString *picked = [parentDir stringByAppendingPathComponent:[_parentEntries objectAtIndex:(NSUInteger)prow]];
        if (![picked isEqualToString:_directory]) {
            [self loadDirectory:picked];
        }
        return;
    }
    NSInteger row = [_table selectedRow];
    if (row < 0 || row >= (NSInteger)[_entries count])
        return;
    NSString *entry = [_entries objectAtIndex:(NSUInteger)row];
    if ([entry isEqualToString:@".."])
        return;
    BOOL isDir = NO;
    NSString *full = [_directory stringByAppendingPathComponent:entry];
    if ([[NSFileManager defaultManager] fileExistsAtPath:full isDirectory:&isDir] && isDir)
        return;
    [_nameField setStringValue:entry];
}

- (void)tableDoubleClick:(id)sender {
    NSInteger row=[_table clickedRow];
    NSString *name, *path;
    BOOL isDir=NO;

    if(row<0 || row>=(NSInteger)[_entries count])
        return;
    name=[_entries objectAtIndex:(NSUInteger)row];
    path=[[_directory stringByAppendingPathComponent:name] stringByStandardizingPath];
    if([[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir] && isDir){
        [self loadDirectory:path];
    } else {
        [_nameField setStringValue:name];
        [self accept:nil];
    }
}

- (void)cancelOperation:(id)sender {
    [self cancel:sender];
}

- (BOOL)performKeyEquivalent:(NSEvent *)event {
    if ([event type] == NSKeyDown) {
        NSString *chars = [event charactersIgnoringModifiers];
        unsigned short kc = [event keyCode];
        NSUInteger mods = [event modifierFlags];
        if (kc == 0x35 || ([chars length] == 1 && [chars characterAtIndex:0] == 0x1B) ||
            ((mods & NSCommandKeyMask) && [chars isEqualToString:@"."])) {
            [self cancel:self];
            return YES;
        }
    }
    return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent *)event {
    NSString *chars = [event charactersIgnoringModifiers];
    unsigned short kc = [event keyCode];
    if (kc == 0x35 || ([chars length] == 1 && [chars characterAtIndex:0] == 0x1B)) {
        [self cancel:self];
        return;
    }
    [super keyDown:event];
}

- (void)accept:(id)sender {
    NSString *name = [_nameField stringValue];
    NSString *path;
    BOOL isDir = NO;
    BOOL exists;
    BOOL canChooseDirs = (!_saveMode && [_client isKindOfClass:[NSOpenPanel class]] && [(NSOpenPanel *)_client canChooseDirectories]);
    BOOL canChooseFiles = (_saveMode || ![_client isKindOfClass:[NSOpenPanel class]] || [(NSOpenPanel *)_client canChooseFiles]);

    if (!_saveMode && [_client isKindOfClass:[NSOpenPanel class]] && [(NSOpenPanel *)_client allowsMultipleSelection]) {
        NSIndexSet *sel = [_table selectedRowIndexes];
        if ([sel count] > 1) {
            NSMutableArray *picked = [NSMutableArray array];
            NSUInteger idx = [sel firstIndex];
            while (idx != NSNotFound) {
                if (idx < [_entries count]) {
                    NSString *entry = [_entries objectAtIndex:idx];
                    if (![entry isEqualToString:@".."]) {
                        NSString *full = [[_directory stringByAppendingPathComponent:entry] stringByStandardizingPath];
                        BOOL d = NO;
                        if ([[NSFileManager defaultManager] fileExistsAtPath:full isDirectory:&d]) {
                            if ((d && canChooseDirs) || (!d && canChooseFiles))
                                [picked addObject:full];
                        }
                    }
                }
                idx = [sel indexGreaterThanIndex:idx];
            }
            if ([picked count] > 0) {
                [_client _setFilename:[picked objectAtIndex:0]];
                [(NSOpenPanel *)_client _setFilenames:picked];
                _result = NSOKButton;
                [_client _setActiveW10Panel:nil];
                if (_isSheet)
                    [NSApp endSheet:self returnCode:NSOKButton];
                else {
                    [NSApp stopModalWithCode:NSOKButton];
                    [self orderOut:nil];
                }
                return;
            }
        }
    }

    if ([name length] == 0) {
        if (canChooseDirs) {
            path = [_directory stringByStandardizingPath];
            [_client _setFilename:path];
            [(NSOpenPanel *)_client _setFilenames:[NSArray arrayWithObject:path]];
            _result = NSOKButton;
            [_client _setActiveW10Panel:nil];
            if (_isSheet)
                [NSApp endSheet:self returnCode:NSOKButton];
            else {
                [NSApp stopModalWithCode:NSOKButton];
                [self orderOut:nil];
            }
        }
        return;
    }
    if (_saveMode && [name pathExtension].length == 0) {
        NSString *pext = [self _preferredExtensionForSave];
        if (pext.length > 0)
            name = [name stringByAppendingPathExtension:pext];
    }
    if ([name isAbsolutePath])
        path = name;
    else
        path = [_directory stringByAppendingPathComponent:name];
    path = [path stringByStandardizingPath];
    exists = [[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir];

    if (exists && isDir) {
        if (canChooseDirs && (!canChooseFiles || sender == _okButton || sender == nil)) {
            [_client _setFilename:path];
            [(NSOpenPanel *)_client _setFilenames:[NSArray arrayWithObject:path]];
            _result = NSOKButton;
            [_client _setActiveW10Panel:nil];
            if (_isSheet)
                [NSApp endSheet:self returnCode:NSOKButton];
            else {
                [NSApp stopModalWithCode:NSOKButton];
                [self orderOut:nil];
            }
            return;
        }
        [self loadDirectory:path];
        return;
    }
    if (!_saveMode && (!exists || !canChooseFiles))
        return;
    if (_saveMode && exists && !isDir) {
        NSAlert *alert = [[NSAlert alloc] init];
        [alert setMessageText:[NSString stringWithFormat:@"A file named \u201c%@\u201d already exists. Do you want to replace it?",
                                                         [path lastPathComponent]]];
        [alert setInformativeText:@"Replacing it will overwrite its current contents."];
        [alert addButtonWithTitle:@"Replace"];
        [alert addButtonWithTitle:@"Cancel"];
        NSInteger choice = [alert runModal];
        [alert release];
        if (choice != NSAlertFirstButtonReturn)
            return;
    }

    [_client _setFilename:path];
    if (!_saveMode)
        [(NSOpenPanel *)_client _setFilenames:[NSArray arrayWithObject:path]];

    _result = NSOKButton;
    [_client _setActiveW10Panel:nil];
    if (_isSheet)
        [NSApp endSheet:self returnCode:NSOKButton];
    else {
        [NSApp stopModalWithCode:NSOKButton];
        [self orderOut:nil];
    }
}

- (void)cancel:(id)sender {
    _result = NSCancelButton;
    [_client _setActiveW10Panel:nil];
    if (_isSheet)
        [NSApp endSheet:self returnCode:NSCancelButton];
    else {
        [NSApp stopModalWithCode:NSCancelButton];
        [self orderOut:nil];
    }
}

- (int)runModal {
    _isSheet = NO;
    [self center];
    [NSApp runModalForWindow:self];
    return _result;
}

- (void)beginSheetForWindow:(NSWindow *)window modalDelegate:(id)delegate
            didEndSelector:(SEL)selector contextInfo:(void *)info {
    _isSheet = YES;
    _sheetDelegate = delegate;
    _sheetSelector = selector;
    _sheetInfo = info;
    /* Keep the borderless style: NSApp marks the window as a sheet via
     * NSDocModalWindowMask, which is also chromeless in NSThemeFrame. */
    [NSApp beginSheet:self modalForWindow:window modalDelegate:self
       didEndSelector:@selector(_sheetDidEnd:returnCode:contextInfo:) contextInfo:NULL];
    [self _logGeometry];
}

- (void)_sheetDidEnd:(NSWindow *)sheet returnCode:(int)code contextInfo:(void *)info {
    typedef void (*endfn)(id, SEL, NSSavePanel *, int, void *);
    endfn function;

    _result = code;
    function = (endfn)[_sheetDelegate methodForSelector:_sheetSelector];
    if (function != NULL)
        function(_sheetDelegate, _sheetSelector, _client, code, _sheetInfo);
    [self autorelease];
}

@end

@interface NSScreen (EdenRefresh)
- (void)_edenRefreshWithFrame:(NSRect)frame visibleFrame:(NSRect)visibleFrame
                         mode:(CGDisplayModeRef)mode colorSpace:(CGColorSpaceRef)cs
                    displayID:(CGDirectDisplayID)displayID;
@end

@interface NSDisplay ()
- (void)_refreshScreens;
@end

@implementation NSDisplay

+(void)initialize {
   if(self==[NSDisplay class]){
    NSDictionary *map=[NSDictionary dictionaryWithObjectsAndKeys:
     @"Command",@"LeftControl",
     @"Alt",@"LeftAlt",
     @"Control",@"RightControl",
     @"Alt",@"RightAlt",
     nil];
    NSDictionary *modifierMapping=[NSDictionary dictionaryWithObject:map forKey:@"NSModifierFlagMapping"];

    [[NSUserDefaults standardUserDefaults] registerDefaults:modifierMapping];
   }
}

+(NSDisplay *)currentDisplay {
   return NSThreadSharedInstance(@"NSDisplay");
}

-(id)init {
    _eventQueue=[NSMutableArray new];
    _screens = [NSMutableArray new];
    _depth = 32;
    [self _refreshScreens];
    return self;
}

-(BOOL)isReady {
    /* Display geometry is obtained synchronously from WindowServer in -init
     * (CGMainDisplayID / CGDisplayCopyDisplayMode), so by the time this object
     * exists the connection is live.  GNUstep's original asynchronous
     * CODE_DISPLAY_INFO handshake does not exist in ravynOS. */
    return YES;
}

-(NSArray *)screens {
    return [NSArray arrayWithArray:_screens];
}

-(void)_refreshScreens {
    CGDirectDisplayID cgDisplays[8];
    uint32_t count = 0;
    CGDirectDisplayID mainDisplay = SLMainDisplayID();
    if (mainDisplay == 0)
        mainDisplay = CGMainDisplayID();
    CGGetActiveDisplayList(8, cgDisplays, &count);

    CGDirectDisplayID ordered[9];
    uint32_t orderedCount = 0;
    ordered[orderedCount++] = mainDisplay;
    for (uint32_t i = 0; i < count && orderedCount < 9; i++) {
        if (cgDisplays[i] != mainDisplay)
            ordered[orderedCount++] = cgDisplays[i];
    }

    for (uint32_t i = 0; i < orderedCount; i++) {
        CGDirectDisplayID did = ordered[i];
        CGDisplayModeRef mode = CGDisplayCopyDisplayMode(did);
        CGColorSpaceRef cs = CGDisplayCopyColorSpace(mainDisplay);
        size_t dispW = SLDisplayPixelsWide(did);
        size_t dispH = SLDisplayPixelsHigh(did);
        if ((dispW == 0 || dispH == 0) && mode != NULL) {
            dispW = CGDisplayModeGetWidth(mode);
            dispH = CGDisplayModeGetHeight(mode);
        }
        if (did == mainDisplay && (dispW == 0 || dispH == 0)) {
            dispW = 1280;
            dispH = 800;
        }
        NSRect frame = NSMakeRect(0, 0, (CGFloat)dispW, (CGFloat)dispH);
        NSRect visFrame = frame;
        if (did == mainDisplay)
            visFrame.size.height -= (CGFloat)[NSAppearance _harmonyMenuBarHeight];
        NSScreen *screen = nil;
        if (i < [_screens count]) {
            screen = [_screens objectAtIndex:i];
        } else {
            screen = [[NSScreen alloc] initWithFrame:frame visibleFrame:visFrame];
            [_screens addObject:screen];
            [screen release];
        }
        [screen _edenRefreshWithFrame:frame visibleFrame:visFrame
                                 mode:mode colorSpace:cs displayID:did];
        if (mode != NULL)
            CGDisplayModeRelease(mode);
        if (cs != NULL)
            CGColorSpaceRelease(cs);
    }
    while ([_screens count] > orderedCount)
        [_screens removeLastObject];
}

-(uint32_t)depth { return _depth; }

-(NSPasteboard *)pasteboardWithName:(NSString *)name {
   return [NSPasteboard _edenPasteboardWithName:name];
}

-(NSDraggingManager *)draggingManager {
   if(_draggingManager == nil)
      _draggingManager=[[NSDraggingManager alloc] init];
   return _draggingManager;
}

-(NSColor *)colorWithName:(NSString *)colorName {
   NSColor *added=[sEdenSystemColors objectForKey:colorName];
   if(added!=nil)
      return added;
   if([colorName isEqual:@"controlColor"])
      return [NSColor lightGrayColor];
   if([colorName isEqual:@"disabledControlTextColor"])
      return [NSColor grayColor];
   if([colorName isEqual:@"controlTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"menuBackgroundColor"])
      return [NSColor lightGrayColor];
   if([colorName isEqual:@"controlShadowColor"])
      return [NSColor darkGrayColor];
   if([colorName isEqual:@"selectedControlColor"])
      return [NSColor cyanColor];
   if([colorName isEqual:@"controlBackgroundColor"])
      return [NSColor whiteColor];
   if([colorName isEqual:@"controlLightHighlightColor"])
      return [NSColor lightGrayColor];

   if([colorName isEqual:@"textBackgroundColor"])
      return [NSColor whiteColor];
   if([colorName isEqual:@"textColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"menuItemTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"selectedMenuItemTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"selectedMenuItemColor"])
      return [NSColor cyanColor];
   if([colorName isEqual:@"selectedControlTextColor"])
      return [NSColor blackColor];
   
   return nil;
}

-(void)_addSystemColor:(NSColor *) result forName:(NSString *)colorName {
   if(colorName==nil || result==nil)
      return;
   if(sEdenSystemColors==nil)
      sEdenSystemColors=[[NSMutableDictionary alloc] init];
   [sEdenSystemColors setObject:result forKey:colorName];
 }


-(NSTimeInterval)textCaretBlinkInterval {
   return 0.5;
}

-(void)hideCursor {
   _cursorHideCount++;
   SLSSetCursorVisible(SLSMainConnectionID(), 0);
}

-(void)unhideCursor {
   if(_cursorHideCount>0) {
    _cursorHideCount--;
    SLSSetCursorVisible(SLSMainConnectionID(), 1);
   }
}

// Arrow, IBeam, HorizontalResize, VerticalResize (shape ids shared with the
// SkyLightServer cursor message; other names fall back to the arrow).
-(id)cursorWithName:(NSString *)name {
   int shape=0;
   if([name isEqualToString:@"IBeamCursor"])
    shape=1;
   else if([name isEqualToString:@"resizeLeftRightCursor"] ||
           [name isEqualToString:@"resizeLeftCursor"] ||
           [name isEqualToString:@"resizeRightCursor"])
    shape=2;
   else if([name isEqualToString:@"resizeUpDownCursor"] ||
           [name isEqualToString:@"resizeUpCursor"] ||
           [name isEqualToString:@"resizeDownCursor"])
    shape=3;
   else if([name isEqualToString:@"crosshairCursor"])
    shape=4;
   else if([name isEqualToString:@"pointingHandCursor"])
    shape=5;
   return [[[W10Cursor alloc] initWithShape:shape] autorelease];
}

-(void)setCursor:(id)cursor {
   W10Cursor *c;
   CGSConnectionID cid;
   if(![cursor isKindOfClass:[W10Cursor class]])
    return;
   c=(W10Cursor *)cursor;
   if(_lastCursorSent && _lastCursorShape==c->_shape && c->_shape==0)
    return;
   cid=SLSMainConnectionID();
   int caShape = -1;
   if(c->_shape == 0) caShape = 0;       /* CA_CURSOR_ARROW */
   else if(c->_shape == 1) caShape = 1;  /* CA_CURSOR_IBEAM */
   else if(c->_shape == 5) caShape = 2;  /* CA_CURSOR_POINTING_HAND */
   else if(c->_shape == 2) caShape = 3;  /* CA_CURSOR_RESIZE_EW */
   else if(c->_shape == 3) caShape = 4;  /* CA_CURSOR_RESIZE_NS */
   if(caShape >= 0) {
    static const uint8_t kShapeSentinel[4] = {0, 0, 0, 0};
    if(SLSSetCursorBitmap(cid, kShapeSentinel, 1, 1, -(caShape + 1), -1)==kSLSErrorSuccess) {
     _lastCursorShape=c->_shape;
     _lastCursorSent=1;
    }
    return;
   }
   if(SLSSetCursorBitmap(cid, c->_rgba, c->_width, c->_height, c->_hotX, c->_hotY)==kSLSErrorSuccess) {
    _lastCursorShape=c->_shape;
    _lastCursorSent=1;
   }
}

-(NSEvent *)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue {
    NSEvent *result=nil;

    pthread_mutex_lock(&_eventQueueLock);
    NSDate *waitDate = untilDate;
    BOOL hasMatching = NO;
    for (NSUInteger i = 0; i < [_eventQueue count]; i++) {
        NSEvent *check = [_eventQueue objectAtIndex:i];
        if (NSEventMaskFromType([check type]) & mask) {
            hasMatching = YES;
            break;
        }
    }
    if(hasMatching || waitDate == nil)
        waitDate=[NSDate date];
    /* A24-H4 (A20-owned file, marker only): queue depth on entry. */
    if(getenv("A24_TRACE") != NULL)
        NSLog(@"A24-H4 enter count=%d mask=0x%lx", (int)[_eventQueue count], (unsigned long)mask);
    pthread_mutex_unlock(&_eventQueueLock);

    CFRunLoopRef cfRL = CFRunLoopGetCurrent();
    CFStringRef cfMode = (mode == nil || [mode isEqualToString:NSDefaultRunLoopMode])
                             ? kCFRunLoopDefaultMode
                             : (CFStringRef)mode;
    CFRunLoopSourceRef wakeSrc = (NSApp != nil) ? [NSApp _wakeRunLoopSource] : NULL;
    BOOL addedWakeSrc = NO;
    if(cfRL != NULL && wakeSrc != NULL && !CFRunLoopContainsSource(cfRL, wakeSrc, cfMode)) {
        CFRunLoopAddSource(cfRL, wakeSrc, cfMode);
        addedWakeSrc = YES;
    }

    [[NSRunLoop currentRunLoop] addInputSource:(NSInputSource *)[NSApp inputSource] forMode:mode];
    [[NSRunLoop currentRunLoop] runMode:mode beforeDate:waitDate];
    [NSApp _drainPipe];
    [[NSRunLoop currentRunLoop] removeInputSource:(NSInputSource *)[NSApp inputSource] forMode:mode];

    if(addedWakeSrc)
        CFRunLoopRemoveSource(cfRL, wakeSrc, cfMode);

    pthread_mutex_lock(&_eventQueueLock);
    for (NSUInteger i = 0; i < [_eventQueue count]; i++) {
        NSEvent *check = [_eventQueue objectAtIndex:i];

        if(!(NSEventMaskFromType([check type])&mask)) {
            continue;
        }
        result=[[check retain] autorelease];
        if(getenv("A24_TRACE") != NULL)
            NSLog(@"A24-H4 dequeue type=%d win=%s", (int)[result type],
                  [[result window] ? NSStringFromClass([[result window] class]) : @"nil" UTF8String]);

        if(dequeue)
            [_eventQueue removeObjectAtIndex:i];
        break;
    }

    pthread_mutex_unlock(&_eventQueueLock);

    if(result==nil)
        result=[[[NSEvent alloc] initWithType:NSAppKitSystem location:NSMakePoint(0,0) modifierFlags:0 window:nil] autorelease];
   
    return result;
}

-(void)discardEventsMatchingMask:(NSUInteger)mask beforeEvent:(NSEvent *)event {
   pthread_mutex_lock(&_eventQueueLock);
   int count=[_eventQueue count];

   while(--count>=0){
    NSEvent *check=[_eventQueue objectAtIndex:count];

    if(check==event)
     break;
   }

   while(--count>=0){
    NSEvent *check=[_eventQueue objectAtIndex:count];
    if(NSEventMaskFromType([check type])&mask)
     [_eventQueue removeObjectAtIndex:count];
   }
   pthread_mutex_unlock(&_eventQueueLock);
}

-(void)postEvent:(NSEvent *)event atStart:(BOOL)atStart {
   pthread_mutex_lock(&_eventQueueLock);
   if(atStart) {
    [_eventQueue insertObject:event atIndex:0];
   } else {
    NSEventType et = [event type];
    BOOL coalesced = NO;
    if ((et == NSMouseMoved || et == NSLeftMouseDragged || et == NSRightMouseDragged) &&
        [_eventQueue count] > 0) {
     NSEvent *last = [_eventQueue lastObject];
     if ([last type] == et && [last window] == [event window]) {
      [_eventQueue replaceObjectAtIndex:([_eventQueue count] - 1) withObject:event];
      coalesced = YES;
     }
    }
    if (!coalesced)
     [_eventQueue addObject:event];
   }
   pthread_mutex_unlock(&_eventQueueLock);
   if(NSApp != nil)
    [NSApp _wakeUp];
}

-(BOOL)containsAndRemovePeriodicEvents {
   pthread_mutex_lock(&_eventQueueLock);
   BOOL result=NO;
   int  count=[_eventQueue count];

   while(--count>=0){
    if([(NSEvent *)[_eventQueue objectAtIndex:count] type]==NSPeriodic){
     result=YES;
     [_eventQueue removeObjectAtIndex:count];
    }
   }

   pthread_mutex_unlock(&_eventQueueLock);
   return result;
}

-(unsigned)modifierForDefault:(NSString *)key standard:(unsigned)standard {
   NSDictionary *modmap=[[NSUserDefaults standardUserDefaults] dictionaryForKey:@"NSModifierFlagMapping"];
   NSString     *remap=[modmap objectForKey:key];

   if([remap isEqualToString:@"Command"])
    return NSCommandKeyMask;
   if([remap isEqualToString:@"Alt"])
    return NSAlternateKeyMask;
   if([remap isEqualToString:@"Control"])
    return NSControlKeyMask;

   return standard;
}

-(void)beep {
   NSSound *sound=[NSSound soundNamed:@"Beep"];
   if(sound==nil || ![sound play])
      write(STDERR_FILENO,"\a",1);
}

+(NSSet *)fontFamilyNames {
   NSMutableSet *ret = [NSMutableSet set];
   CFArrayRef families = CTFontManagerCopyAvailableFontFamilyNames();
   if (families != NULL) {
      CFIndex count = CFArrayGetCount(families);
      for (CFIndex i = 0; i < count; i++) {
         NSString *family = (NSString *)CFArrayGetValueAtIndex(families, i);
         if (family != nil && [family length] > 0) {
            [ret addObject:family];
         }
      }
      CFRelease(families);
   }
   return ret;
}

+(NSArray *)fontTypefacesForFamilyName:(NSString *)familyName {
   NSMutableArray *ret = [NSMutableArray array];
   if (familyName == nil || [familyName length] == 0) {
      return ret;
   }

   NSDictionary *attrs = [NSDictionary dictionaryWithObject:familyName
                                                     forKey:(id)kCTFontFamilyNameAttribute];
   CTFontDescriptorRef query = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)attrs);
   if (query == NULL) {
      return ret;
   }

   CFArrayRef matches = CTFontDescriptorCreateMatchingFontDescriptors(query, NULL);
   CFRelease(query);
   if (matches == NULL) {
      return ret;
   }

   CFIndex count = CFArrayGetCount(matches);
   NSMutableSet *seen = [NSMutableSet setWithCapacity:(NSUInteger)count];
   for (CFIndex i = 0; i < count; i++) {
      CTFontDescriptorRef desc = (CTFontDescriptorRef)CFArrayGetValueAtIndex(matches, i);
      NSString *psName = [(NSString *)CTFontDescriptorCopyAttribute(desc, kCTFontNameAttribute) autorelease];
      NSString *styleName = [(NSString *)CTFontDescriptorCopyAttribute(desc, kCTFontStyleNameAttribute) autorelease];
      if (styleName == nil || [styleName length] == 0) {
         styleName = @"Regular";
      }
      if (psName == nil || [psName length] == 0) {
         psName = [NSString stringWithFormat:@"%@-%@", familyName, styleName];
      }
      if ([seen containsObject:psName]) {
         continue;
      }
      [seen addObject:psName];

      NSFontTraitMask traits = 0;
      NSDictionary *traitDict = [(NSDictionary *)CTFontDescriptorCopyAttribute(desc, kCTFontTraitsAttribute) autorelease];
      if ([traitDict isKindOfClass:[NSDictionary class]]) {
         NSNumber *symNum = [traitDict objectForKey:(id)kCTFontSymbolicTrait];
         CTFontSymbolicTraits sym = (symNum != nil) ? [symNum unsignedIntValue] : 0;
         if (sym & kCTFontTraitItalic) {
            traits |= NSItalicFontMask;
         }
         if (sym & kCTFontTraitBold) {
            traits |= NSBoldFontMask;
         }
         if (sym & kCTFontTraitCondensed) {
            traits |= NSNarrowFontMask;
         }
         if (sym & kCTFontTraitExpanded) {
            traits |= NSExpandedFontMask;
         }
         if (sym & kCTFontTraitMonoSpace) {
            traits |= NSFixedPitchFontMask;
         }
      }

      NSFontTypeface *face = [[NSFontTypeface alloc] initWithName:psName traitName:styleName traits:traits];
      [ret addObject:face];
      [face release];
   }
   CFRelease(matches);
   return ret;
}

-(NSSet *)allFontFamilyNames {
   return [[self class] fontFamilyNames];
}

-(NSArray *)fontTypefacesForFamilyName:(NSString *)name {
   return [[self class] fontTypefacesForFamilyName:name];
}

-(float)scrollerWidth {
   return 15.0;
}

-(float)doubleClickInterval {
   return 0.5;
}


-(NSInteger)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo {
   NSAlert *alert=[[NSAlert alloc] init];
   NSDictionary *printAttributes=[printInfo dictionary];
   [alert setMessageText:@"Page Setup"];
   [alert setInformativeText:[NSString stringWithFormat:@"Paper size: %@\nOrientation: %@",
      [printAttributes objectForKey:NSPrintPaperSize] != nil ? [printAttributes objectForKey:NSPrintPaperSize] : @"Default",
      [[printAttributes objectForKey:NSPrintOrientation] intValue]==NSLandscapeOrientation ? @"Landscape" : @"Portrait"]];
   [alert addButtonWithTitle:@"OK"];
   [alert addButtonWithTitle:@"Cancel"];
   NSInteger result=[alert runModal];
   [alert release];
   return result==NSAlertFirstButtonReturn ? NSOKButton : NSCancelButton;
}

-(NSInteger)runModalPrintPanelWithPrintInfoDictionary:(NSMutableDictionary *)attributes {
   NSAlert *alert=[[NSAlert alloc] init];
   [alert setMessageText:@"Print"];
   [alert setInformativeText:[NSString stringWithFormat:@"Print settings (%lu entries)",(unsigned long)[attributes count]]];
   [alert addButtonWithTitle:@"Print"];
   [alert addButtonWithTitle:@"Cancel"];
   NSInteger result=[alert runModal];
   [alert release];
   return result==NSAlertFirstButtonReturn ? NSOKButton : NSCancelButton;
}

-(CGContextRef)graphicsPortForPrintOperationWithView:(NSView *)view printInfo:(NSPrintInfo *)printInfo pageRange:(NSRange)pageRange {
   (void)pageRange;
   NSSize paper=[printInfo paperSize];
   if(paper.width<=0.0)
      paper.width=612.0;
   if(paper.height<=0.0)
      paper.height=792.0;
   CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
   CGContextRef context=CGBitmapContextCreate(NULL,(size_t)paper.width,(size_t)paper.height,8,0,space,kCGImageAlphaPremultipliedLast);
   CGColorSpaceRelease(space);
   if(view!=nil && context!=NULL){
      NSGraphicsContext *graphicsContext=[NSGraphicsContext graphicsContextWithGraphicsPort:context flipped:NO];
      [NSGraphicsContext saveGraphicsState];
      [NSGraphicsContext setCurrentContext:graphicsContext];
      [view drawRect:[view bounds]];
      [NSGraphicsContext restoreGraphicsState];
   }
   return context;
}

-(NSInteger)savePanel:(NSSavePanel *)savePanel runModalForDirectory:(NSString *)directory file:(NSString *)file {
   W10FilePanel *panel=[[W10FilePanel alloc] initWithClient:savePanel saveMode:YES directory:directory file:file];
   NSInteger result=[panel runModal];

   [panel release];
   return result;
}

-(NSInteger)openPanel:(NSOpenPanel *)openPanel runModalForDirectory:(NSString *)directory file:(NSString *)file types:(NSArray *)types {
   if (types != nil && [types count] > 0 && [[openPanel allowedFileTypes] count] == 0)
      [openPanel setAllowedFileTypes:types];
   W10FilePanel *panel=[[W10FilePanel alloc] initWithClient:openPanel saveMode:NO directory:directory file:file];
   NSInteger result;

   result=[panel runModal];
   [panel release];
   return result;
}

-(void)beginSheetForSavePanel:(NSSavePanel *)savePanel modalForWindow:(NSWindow *)window modalDelegate:(id)delegate didEndSelector:(SEL)selector contextInfo:(void *)info {
   W10FilePanel *panel=[[W10FilePanel alloc] initWithClient:savePanel saveMode:YES directory:[savePanel directory] file:[savePanel filename]];

   [panel beginSheetForWindow:window modalDelegate:delegate didEndSelector:selector contextInfo:info];
}

-(void)beginSheetForOpenPanel:(NSOpenPanel *)openPanel modalForWindow:(NSWindow *)window modalDelegate:(id)delegate didEndSelector:(SEL)selector contextInfo:(void *)info {
   W10FilePanel *panel=[[W10FilePanel alloc] initWithClient:openPanel saveMode:NO directory:[openPanel directory] file:[openPanel filename]];

   [panel beginSheetForWindow:window modalDelegate:delegate didEndSelector:selector contextInfo:info];
}

-(NSPoint)mouseLocation {
    SLSPointerState p;
    if (SLSGetPointerState(&p) != kSLSErrorSuccess)
        return NSZeroPoint;
    /* AppKit screen coordinates are logical points with a bottom-left origin. */
    return NSMakePoint(p.x, p.display_height - p.y);
}

-(NSUInteger)currentModifierFlags {
    pthread_mutex_lock(&_eventQueueLock);
    NSUInteger flags = _displayModifierFlags;
    pthread_mutex_unlock(&_eventQueueLock);
    return flags;
}

-(void)_setModifierFlags:(NSUInteger)flags {
    pthread_mutex_lock(&_eventQueueLock);
    _displayModifierFlags = flags;
    pthread_mutex_unlock(&_eventQueueLock);
}

@end

void NSColorSetCatalogColor(NSString *catalogName,NSString *colorName,NSColor *color);
void NSColorSetCatalogColor(NSString *catalogName,NSString *colorName,NSColor *color){
    NSColorList *list = [NSColorList colorListNamed:catalogName];
    if(list)
        [list setColor:color forKey:colorName];
}

NSColor *NSColorGetCatalogColor(NSString *catalogName,NSString *colorName);
NSColor *NSColorGetCatalogColor(NSString *catalogName,NSString *colorName){
    return [NSColor colorWithCatalogName:catalogName colorName:colorName];
}

#import <AppKit/NSGraphicsStyle.h>

@implementation NSGraphicsStyle (Overrides) 
-(void)drawMenuBranchArrowInRect:(NSRect)rect selected:(BOOL)selected {
    NSImage* arrow=[NSImage imageNamed:@"NSMenuArrow"];
    // ??? magic numbers
    rect.origin.y+=5;
    rect.origin.x-=2;
    [arrow drawInRect:rect fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1.0];
}
@end
