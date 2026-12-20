// SPDX-License-Identifier: MPL-2.0
// VSAppController.m -- Unified Phase 7.0 Design System Gallery (P7-VF5)

#import "VSAppController.h"
#import <CoreText/CoreText.h>
#import <QuartzCore/CALayer.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef int (*SLSMainConnectionIDFn)(void);
typedef int (*SLSSetAppearanceModeFn)(int, int);

static void *vs_resolve_skylight(const char *sym) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/Frameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    return h ? dlsym(h, sym) : NULL;
}

static void vs_free_pixels(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

static void vs_color_rgba(NSColor *c, float out[4]) {
    if (!c) {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        return;
    }
    NSColor *rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (!rgb) rgb = [c colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    CGFloat r = 0, g = 0, b = 0, a = 1;
    if (rgb) [rgb getRed:&r green:&g blue:&b alpha:&a];
    out[0] = (float)r;
    out[1] = (float)g;
    out[2] = (float)b;
    out[3] = (float)a;
}

static inline float vs_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float vs_sdf_rrect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(px - cx) - (hx - r);
    float qy = fabsf(py - cy) - (hy - r);
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float outDist = sqrtf(mx * mx + my * my);
    float inDist = (qx > qy ? qx : qy);
    if (inDist > 0.0f) inDist = 0.0f;
    return outDist + inDist - r;
}

static BOOL vs_is_dark_appearance(NSView *view) {
    NSAppearance *eff = view ? [view effectiveAppearance] : [NSApp effectiveAppearance];
    NSString *name = [eff name];
    return (name != nil && [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound);
}

// Rasterizes a crisp 2x subpixel-antialiased rounded rect into a local-sized CGImage
// and blits it via CGContextDrawImage. Avoids Onyx2D's per-NSBezierPath full-window
// coverage buffer allocation (~11MB per path on a 2x Retina window).
static void vs_draw_rounded_rect(NSRect r, CGFloat radius, NSColor *fillColor, NSColor *strokeColor, CGFloat strokeWidth) {
    if (r.size.width < 1.0 || r.size.height < 1.0) return;
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (!ctx) return;

    const int scale = 2;
    int pw = (int)ceil(r.size.width * scale);
    int ph = (int)ceil(r.size.height * scale);
    if (pw <= 0 || ph <= 0) return;

    uint8_t *buf = (uint8_t *)calloc((size_t)pw * (size_t)ph * 4u, 1);
    if (!buf) return;

    float fc[4], sc[4];
    vs_color_rgba(fillColor, fc);
    vs_color_rgba(strokeColor, sc);
    BOOL hasFill = (fillColor != nil && fc[3] > 0.001f);
    BOOL hasStroke = (strokeColor != nil && sc[3] > 0.001f && strokeWidth > 0.01);

    float cx = (float)pw * 0.5f;
    float cy = (float)ph * 0.5f;
    float hx = (float)pw * 0.5f;
    float hy = (float)ph * 0.5f;
    float rad = (float)(radius * scale);
    float maxR = (hx < hy ? hx : hy);
    if (rad > maxR) rad = maxR;
    if (rad < 0.0f) rad = 0.0f;
    float sw = (float)(strokeWidth * scale);

    uint8_t fillR = 0, fillG = 0, fillB = 0, fillA = 0;
    if (hasFill) {
        fillR = (uint8_t)vs_clampf(fc[0] * fc[3] * 255.0f + 0.5f, 0.0f, 255.0f);
        fillG = (uint8_t)vs_clampf(fc[1] * fc[3] * 255.0f + 0.5f, 0.0f, 255.0f);
        fillB = (uint8_t)vs_clampf(fc[2] * fc[3] * 255.0f + 0.5f, 0.0f, 255.0f);
        fillA = (uint8_t)vs_clampf(fc[3] * 255.0f + 0.5f, 0.0f, 255.0f);
    }
    int innerMargin = (int)ceilf(rad + sw + 2.0f);

    for (int y = 0; y < ph; y++) {
        float py = (float)y + 0.5f;
        uint8_t *row = buf + (size_t)y * (size_t)pw * 4u;
        BOOL innerY = (y >= innerMargin && y < ph - innerMargin);
        for (int x = 0; x < pw; x++) {
            if (innerY && x >= innerMargin && x < pw - innerMargin) {
                if (hasFill) {
                    int xEnd = pw - innerMargin;
                    for (; x < xEnd; x++) {
                        row[x * 4 + 0] = fillR;
                        row[x * 4 + 1] = fillG;
                        row[x * 4 + 2] = fillB;
                        row[x * 4 + 3] = fillA;
                    }
                    x--;
                } else {
                    x = pw - innerMargin - 1;
                }
                continue;
            }
            float px = (float)x + 0.5f;
            float d = vs_sdf_rrect(px, py, cx, cy, hx, hy, rad);
            float outerCov = vs_clampf(0.5f - d, 0.0f, 1.0f);
            if (outerCov <= 0.001f) continue;

            float outR = 0.0f, outG = 0.0f, outB = 0.0f, outA = 0.0f;
            if (hasFill) {
                float fa = fc[3] * outerCov;
                outR = fc[0] * fa;
                outG = fc[1] * fa;
                outB = fc[2] * fa;
                outA = fa;
            }
            if (hasStroke) {
                float innerCov = vs_clampf(0.5f - (d + sw), 0.0f, 1.0f);
                float ringCov = vs_clampf(outerCov - innerCov, 0.0f, 1.0f);
                if (ringCov > 0.001f) {
                    float sa = sc[3] * ringCov;
                    float inv = 1.0f - sa;
                    outR = sc[0] * sa + outR * inv;
                    outG = sc[1] * sa + outG * inv;
                    outB = sc[2] * sa + outB * inv;
                    outA = sa + outA * inv;
                }
            }
            if (outA > 0.001f) {
                row[x * 4 + 0] = (uint8_t)vs_clampf(outR * 255.0f + 0.5f, 0.0f, 255.0f);
                row[x * 4 + 1] = (uint8_t)vs_clampf(outG * 255.0f + 0.5f, 0.0f, 255.0f);
                row[x * 4 + 2] = (uint8_t)vs_clampf(outB * 255.0f + 0.5f, 0.0f, 255.0f);
                row[x * 4 + 3] = (uint8_t)vs_clampf(outA * 255.0f + 0.5f, 0.0f, 255.0f);
            }
        }
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, (size_t)pw * (size_t)ph * 4u, vs_free_pixels);
    CGImageRef img = CGImageCreate((size_t)pw, (size_t)ph, 8, 32, (size_t)pw * 4u, cs,
                                   kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                   dp, NULL, true, kCGRenderingIntentDefault);
    if (img) {
        CGContextDrawImage(ctx, CGRectMake(r.origin.x, r.origin.y, r.size.width, r.size.height), img);
        CGImageRelease(img);
    }
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
}

static NSFont *vs_font(CGFloat size, NSFontWeight weight) {
    static NSMutableDictionary<NSString *, NSFont *> *cache = nil;
    if (!cache) cache = [NSMutableDictionary dictionary];
    int wBucket = 400;
    if (weight >= NSFontWeightBold - 0.01)          wBucket = 700;
    else if (weight >= NSFontWeightSemibold - 0.01) wBucket = 600;
    else if (weight >= NSFontWeightMedium - 0.01)   wBucket = 500;

    NSString *key = [NSString stringWithFormat:@"s-%.1f-%d", (double)size, wBucket];
    NSFont *cached = cache[key];
    if (cached) return cached;

    // Use the public CGFloat-typed +systemFontOfSize:weight: API so 64-bit Apple SDK
    // binaries pass CGFloat cleanly (avoids legacy float-vs-CGFloat ABI mismatch on
    // +fontWithName:size: in EdenOS AppKit). Map Semibold -> Medium on EdenOS to avoid
    // NSFontManager's 50s-per-call convertFont:toHaveTrait: disk scan on amd64 TCG when
    // Inter-SemiBold lookup falls through to boldSystemFontOfSize:.
    NSFontWeight reqWeight = (wBucket == 600) ? NSFontWeightMedium : weight;
    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        f = [NSFont systemFontOfSize:size weight:reqWeight];
    }
    if (!f) {
        f = [NSFont systemFontOfSize:size];
    }
    if (f) cache[key] = f;
    return f;
}

static NSFont *vs_mono_font(CGFloat size) {
    static NSMutableDictionary<NSString *, NSFont *> *cache = nil;
    if (!cache) cache = [NSMutableDictionary dictionary];
    NSString *key = [NSString stringWithFormat:@"m-%.1f", (double)size];
    NSFont *cached = cache[key];
    if (cached) return cached;

    NSFont *f = nil;
    if ([NSFont respondsToSelector:@selector(monospacedSystemFontOfSize:weight:)]) {
        f = [NSFont monospacedSystemFontOfSize:size weight:NSFontWeightRegular];
    }
    if (!f) f = [NSFont userFixedPitchFontOfSize:size];
    if (!f) f = vs_font(size, NSFontWeightRegular);
    if (f) cache[key] = f;
    return f;
}

static NSImage *vs_symbol(NSString *name, NSColor *tintColor) {
    if (!name || ![NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }
    static NSMutableDictionary<NSString *, NSImage *> *cache = nil;
    if (!cache) cache = [NSMutableDictionary dictionary];

    NSString *key = name;
    if (tintColor) {
        float c[4];
        vs_color_rgba(tintColor, c);
        key = [NSString stringWithFormat:@"%@|%.2f,%.2f,%.2f,%.2f", name, c[0], c[1], c[2], c[3]];
    }
    NSImage *cached = cache[key];
    if (cached) return cached;

    NSImage *img = [NSImage imageWithSystemSymbolName:name accessibilityDescription:name];
    if (!img) return nil;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
    if (tintColor && [NSImageSymbolConfiguration respondsToSelector:@selector(configurationWithHierarchicalColor:)]
        && [img respondsToSelector:@selector(imageWithSymbolConfiguration:)]) {
        NSImageSymbolConfiguration *cfg = [NSImageSymbolConfiguration configurationWithHierarchicalColor:tintColor];
        NSImage *tinted = [img imageWithSymbolConfiguration:cfg];
        if (tinted) img = tinted;
    }
#pragma clang diagnostic pop
    cache[key] = img;
    return img;
}

static NSTextField *vs_label(NSRect frame, NSString *text, NSFont *font, NSColor *color) {
    NSTextField *lbl = [[NSTextField alloc] initWithFrame:frame];
    [lbl setStringValue:text ?: @""];
    [lbl setBezeled:NO];
    [lbl setBordered:NO];
    [lbl setDrawsBackground:NO];
    [lbl setEditable:NO];
    [lbl setSelectable:NO];
    [lbl setFont:font ?: vs_font(13.0, NSFontWeightRegular)];
    [lbl setTextColor:color ?: [NSColor labelColor]];
    return lbl;
}

#pragma mark - Reusable Semantic Views

@interface VSCardView : NSView
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *badge;
@end

@implementation VSCardView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    vs_draw_rounded_rect(b, 10.0, [NSColor controlBackgroundColor], [NSColor separatorColor], 1.0);

    CGFloat headerY = b.size.height - 34.0;
    if (self.title.length > 0) {
        [self.title drawAtPoint:NSMakePoint(14.0, headerY + 7.0) withAttributes:@{
            NSFontAttributeName: vs_font(15.0, NSFontWeightSemibold),
            NSForegroundColorAttributeName: [NSColor labelColor],
        }];
    }
    if (self.badge.length > 0) {
        NSDictionary *bAttrs = @{
            NSFontAttributeName: vs_font(10.5, NSFontWeightMedium),
            NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
        };
        NSSize sz = [self.badge sizeWithAttributes:bAttrs];
        NSRect pill = NSMakeRect(b.size.width - sz.width - 26.0, headerY + 7.0, sz.width + 12.0, 18.0);
        vs_draw_rounded_rect(pill, 9.0, [NSColor underPageBackgroundColor], [NSColor separatorColor], 0.75);
        [self.badge drawAtPoint:NSMakePoint(pill.origin.x + 6.0, pill.origin.y + 2.5) withAttributes:bAttrs];
    }

    // Hairline divider under card header
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(12.0, headerY, b.size.width - 24.0, 1.0), NSCompositingOperationSourceOver);
}
@end

@interface VSContentCanvasView : NSView
@property (nonatomic, copy) NSString *headerTitle;
@property (nonatomic, copy) NSString *headerSubtitle;
@property (nonatomic, assign) BOOL darkMode;
@end

@implementation VSContentCanvasView
- (BOOL)isOpaque { return YES; }

- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);

    NSRect b = self.bounds;
    CGFloat headerH = 60.0;
    CGFloat headerBottom = b.size.height - headerH;

    if (self.headerTitle.length > 0) {
        [self.headerTitle drawAtPoint:NSMakePoint(20.0, headerBottom + 28.0) withAttributes:@{
            NSFontAttributeName: vs_font(20.0, NSFontWeightSemibold),
            NSForegroundColorAttributeName: [NSColor labelColor],
        }];
    }
    if (self.headerSubtitle.length > 0) {
        [self.headerSubtitle drawAtPoint:NSMakePoint(20.0, headerBottom + 9.0) withAttributes:@{
            NSFontAttributeName: vs_font(11.5, NSFontWeightRegular),
            NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
        }];
    }

    // Live Appearance Status Pill (top right)
    NSString *modeText = self.darkMode ? @"Dark Mode" : @"Light Mode";
    NSString *modeSym = self.darkMode ? @"moon.fill" : @"star.fill";
    NSRect pill = NSMakeRect(b.size.width - 130.0, headerBottom + 18.0, 110.0, 26.0);
    vs_draw_rounded_rect(pill, 13.0, [NSColor controlBackgroundColor], [NSColor separatorColor], 1.0);

    NSImage *sym = vs_symbol(modeSym, [NSColor controlAccentColor]);
    if (sym) {
        [sym drawInRect:NSMakeRect(pill.origin.x + 10.0, pill.origin.y + 6.0, 14.0, 14.0)
               fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }
    [modeText drawAtPoint:NSMakePoint(pill.origin.x + 30.0, pill.origin.y + 5.5) withAttributes:@{
        NSFontAttributeName: vs_font(12.0, NSFontWeightMedium),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];

    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(0.0, headerBottom, b.size.width, 1.0), NSCompositingOperationSourceOver);
}
@end

@interface VSSidebarHeaderView : NSView
@end

@implementation VSSidebarHeaderView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    NSRect badge = NSMakeRect(14.0, floor((b.size.height - 28.0) * 0.5), 28.0, 28.0);
    vs_draw_rounded_rect(badge, 7.0, [NSColor controlAccentColor], [NSColor colorWithCalibratedWhite:1.0 alpha:0.25], 0.75);
    NSImage *icon = vs_symbol(@"paintbrush", [NSColor whiteColor]);
    if (icon) {
        [icon drawInRect:NSInsetRect(badge, 6.0, 6.0) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }

    [@"VisualShowcase" drawAtPoint:NSMakePoint(50.0, floor(b.size.height * 0.5) - 1.0) withAttributes:@{
        NSFontAttributeName: vs_font(13.5, NSFontWeightSemibold),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    [@"Phase 7.0 Gallery" drawAtPoint:NSMakePoint(50.0, floor(b.size.height * 0.5) - 16.0) withAttributes:@{
        NSFontAttributeName: vs_font(11.0, NSFontWeightRegular),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
}
@end

@interface VSSidebarRowView : NSView
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, assign) VSSectionIndex section;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation VSSidebarRowView
- (BOOL)isOpaque { return NO; }

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (self.target && self.action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    if (self.selected) {
        NSRect pill = NSInsetRect(b, 10.0, 2.0);
        vs_draw_rounded_rect(pill, 7.0, [NSColor controlAccentColor], nil, 0.0);
    }

    NSColor *symColor = self.selected ? [NSColor whiteColor] : [NSColor controlAccentColor];
    NSImage *icon = vs_symbol(self.symbolName, symColor);
    if (icon) {
        NSRect ir = NSMakeRect(20.0, floor((b.size.height - 15.0) * 0.5), 15.0, 15.0);
        [icon drawInRect:ir fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }

    NSColor *fg = self.selected ? [NSColor whiteColor] : [NSColor labelColor];
    NSFont *font = vs_font(13.0, self.selected ? NSFontWeightSemibold : NSFontWeightMedium);
    [self.title drawAtPoint:NSMakePoint(42.0, floor((b.size.height - 17.0) * 0.5) + 1.0) withAttributes:@{
        NSFontAttributeName: font,
        NSForegroundColorAttributeName: fg,
    }];
}
@end

@interface VSSidebarFooterDivider : NSView
@end

@implementation VSSidebarFooterDivider
- (BOOL)isOpaque { return NO; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(12.0, 0.0, self.bounds.size.width - 24.0, 1.0), NSCompositingOperationSourceOver);
}
@end

@interface VSVerticalDivider : NSView
@end

@implementation VSVerticalDivider
- (BOOL)isOpaque { return NO; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(self.bounds, NSCompositingOperationSourceOver);
}
@end

#pragma mark - Typography Specimen View (P7-T16)

@interface VSTypographySpecimenView : NSView
@property (nonatomic, assign) BOOL expanded;
@end

@implementation VSTypographySpecimenView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGFloat pad = 14.0;
    CGFloat w = b.size.width - pad * 2.0;
    CGFloat y = b.size.height - 30.0;

    // 1. 20pt Semibold Header
    [@"Display Header 20pt" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(20.0, NSFontWeightSemibold),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    y -= 26.0;

    // 2. 15pt Semibold Section
    [@"Section Heading 15pt Semibold" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(15.0, NSFontWeightSemibold),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    y -= 24.0;

    // 3. 13pt Weight Ramp (400 / 500 / 600 / 700)
    struct { NSString *text; NSFontWeight wt; } weights[4] = {
        { @"Regular 400",  NSFontWeightRegular },
        { @"Medium 500",   NSFontWeightMedium },
        { @"Semibold 600", NSFontWeightSemibold },
        { @"Bold 700",     NSFontWeightBold },
    };
    CGFloat colW = floor(w / 4.0);
    for (int i = 0; i < 4; i++) {
        [weights[i].text drawAtPoint:NSMakePoint(pad + i * colW, y) withAttributes:@{
            NSFontAttributeName: vs_font(12.5, weights[i].wt),
            NSForegroundColorAttributeName: [NSColor labelColor],
        }];
    }
    y -= 21.0;

    // 4. 11pt Secondary Caption
    [@"Caption 11pt — Secondary hierarchy, timestamps & metadata" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(11.0, NSFontWeightRegular),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
    y -= 34.0;

    // 5. Monospace Code Pill
    NSRect monoPill = NSMakeRect(pad, y, w, 26.0);
    vs_draw_rounded_rect(monoPill, 6.0, [NSColor underPageBackgroundColor], [NSColor separatorColor], 0.75);
#if defined(__x86_64__)
    NSString *monoLine = @"SF Mono / Menlo  0123456789  0x7F  x86_64";
#else
    NSString *monoLine = @"SF Mono / Menlo  0123456789  0x7F  arm64";
#endif
    [monoLine drawAtPoint:NSMakePoint(pad + 10.0, y + 6.0) withAttributes:@{
        NSFontAttributeName: vs_mono_font(11.5),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    y -= 27.0;

    // 6. Descender Check (generous baseline clearance for g j p q y)
    [@"Typography: g j p q y — 0 clipping" drawAtPoint:NSMakePoint(pad, y + 2.0) withAttributes:@{
        NSFontAttributeName: vs_font(13.0, NSFontWeightRegular),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    y -= 40.0;

    // 7. Shortcut Glyph Keycap Strip
    NSArray<NSString *> *glyphs = @[ @"⌘", @"⌥", @"⌃", @"⇧", @"⌫", @"⏎", @"⎋", @"✓" ];
    CGFloat capGap = 6.0;
    CGFloat capW = floor((w - capGap * ([glyphs count] - 1)) / [glyphs count]);
    CGFloat capH = 30.0;
    for (NSUInteger i = 0; i < [glyphs count]; i++) {
        NSRect kr = NSMakeRect(pad + i * (capW + capGap), y, capW, capH);
        vs_draw_rounded_rect(kr, 6.0, [NSColor underPageBackgroundColor], [NSColor separatorColor], 1.0);

        NSDictionary *ga = @{
            NSFontAttributeName: vs_font(14.0, NSFontWeightMedium),
            NSForegroundColorAttributeName: [NSColor labelColor],
        };
        NSSize gs = [glyphs[i] sizeWithAttributes:ga];
        CGFloat gx = kr.origin.x + floor((kr.size.width - gs.width) * 0.5);
        CGFloat gy = kr.origin.y + floor((kr.size.height - gs.height) * 0.5) + 1.0;
        [glyphs[i] drawAtPoint:NSMakePoint(gx, gy) withAttributes:ga];
    }

    if (self.expanded && y > 90.0) {
        y -= 34.0;
        [@"Paragraph Specimen (13pt Regular, comfortable line rhythm)" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
            NSFontAttributeName: vs_font(13.0, NSFontWeightSemibold),
            NSForegroundColorAttributeName: [NSColor labelColor],
        }];
        y -= 24.0;
        [@"The quick brown fox jumps over the lazy dog — 0123456789." drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
            NSFontAttributeName: vs_font(13.0, NSFontWeightRegular),
            NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
        }];
        y -= 22.0;
        [@"Pack my box with five dozen liquor jugs; sphinx of black quartz." drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
            NSFontAttributeName: vs_font(13.0, NSFontWeightRegular),
            NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
        }];
    }
}
@end

#pragma mark - Backdrop Materials Canvas (P7-VF1 / VF2)

@interface VSMaterialBackdropCanvas : NSView
@end

@implementation VSMaterialBackdropCanvas
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (!ctx || b.size.width < 2.0 || b.size.height < 2.0) return;

    // Render rich twilight horizon + soft mountain silhouettes + warm sunset glow
    // echoing the EdenOS desktop wallpaper so all 4 WithinWindow glass tiles look authentic.
    const int pw = 420;
    const int ph = 240;
    uint8_t *buf = (uint8_t *)calloc((size_t)pw * (size_t)ph * 4u, 1);
    if (!buf) return;

    float cx = pw * 0.5f, cy = ph * 0.5f;
    float rad = 10.0f;
    for (int y = 0; y < ph; y++) {
        float fy = (float)y / (float)(ph - 1); // 0 = top, 1 = bottom
        uint8_t *row = buf + (size_t)y * (size_t)pw * 4u;
        for (int x = 0; x < pw; x++) {
            float cov = vs_clampf(0.5f - vs_sdf_rrect((float)x + 0.5f, (float)y + 0.5f, cx, cy, cx, cy, rad), 0.0f, 1.0f);
            if (cov <= 0.001f) continue;

            float fx = (float)x / (float)(pw - 1);
            // Smooth atmospheric sky gradient: deep indigo -> cobalt -> warm peach/gold horizon
            float skyT = vs_clampf(fy * 1.15f + (fx - 0.5f) * 0.12f, 0.0f, 1.0f);
            float r, g, bl;
            if (skyT < 0.42f) {
                float u = skyT / 0.42f;
                r = 0.08f + u * (0.19f - 0.08f);
                g = 0.14f + u * (0.31f - 0.14f);
                bl = 0.34f + u * (0.54f - 0.34f);
            } else if (skyT < 0.72f) {
                float u = (skyT - 0.42f) / 0.30f;
                r = 0.19f + u * (0.86f - 0.19f);
                g = 0.31f + u * (0.48f - 0.31f);
                bl = 0.54f + u * (0.36f - 0.54f);
            } else {
                float u = (skyT - 0.72f) / 0.28f;
                r = 0.86f + u * (0.96f - 0.86f);
                g = 0.48f + u * (0.72f - 0.48f);
                bl = 0.36f + u * (0.42f - 0.36f);
            }

            // Warm sunset glow orb near center-right horizon
            float dx = (fx - 0.68f) * 1.55f;
            float dy = (fy - 0.58f) * 1.75f;
            float orb = expf(-(dx * dx + dy * dy) * 3.2f) * 0.48f;
            r = vs_clampf(r + orb * 1.0f, 0.0f, 1.0f);
            g = vs_clampf(g + orb * 0.72f, 0.0f, 1.0f);
            bl = vs_clampf(bl + orb * 0.30f, 0.0f, 1.0f);

            // Distant misty purple-slate ridge
            float ridge1 = 0.64f + 0.07f * sinf(fx * 5.2f + 0.6f) + 0.03f * cosf(fx * 11.0f);
            if (fy > ridge1) {
                float d = vs_clampf((fy - ridge1) * 18.0f, 0.0f, 1.0f);
                r = r * (1.0f - 0.65f * d) + 0.24f * (0.65f * d);
                g = g * (1.0f - 0.65f * d) + 0.20f * (0.65f * d);
                bl = bl * (1.0f - 0.65f * d) + 0.38f * (0.65f * d);
            }

            // Foreground twilight mountain silhouette
            float ridge2 = 0.76f + 0.06f * cosf(fx * 4.4f - 0.8f) + 0.025f * sinf(fx * 9.5f);
            if (fy > ridge2) {
                float d = vs_clampf((fy - ridge2) * 24.0f, 0.0f, 1.0f);
                r = r * (1.0f - 0.82f * d) + 0.11f * (0.82f * d);
                g = g * (1.0f - 0.82f * d) + 0.13f * (0.82f * d);
                bl = bl * (1.0f - 0.82f * d) + 0.24f * (0.82f * d);
            }

            row[x * 4 + 0] = (uint8_t)vs_clampf(r * cov * 255.0f + 0.5f, 0.0f, 255.0f);
            row[x * 4 + 1] = (uint8_t)vs_clampf(g * cov * 255.0f + 0.5f, 0.0f, 255.0f);
            row[x * 4 + 2] = (uint8_t)vs_clampf(bl * cov * 255.0f + 0.5f, 0.0f, 255.0f);
            row[x * 4 + 3] = (uint8_t)vs_clampf(cov * 255.0f + 0.5f, 0.0f, 255.0f);
        }
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, (size_t)pw * (size_t)ph * 4u, vs_free_pixels);
    CGImageRef img = CGImageCreate((size_t)pw, (size_t)ph, 8, 32, (size_t)pw * 4u, cs,
                                   kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                   dp, NULL, true, kCGRenderingIntentDefault);
    if (img) {
        CGContextDrawImage(ctx, CGRectMake(b.origin.x, b.origin.y, b.size.width, b.size.height), img);
        CGImageRelease(img);
    }
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
}
@end

@interface VSMaterialTileOverlay : NSView
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *subtitle;
@property (nonatomic, copy) NSString *symbolName;
@end

@implementation VSMaterialTileOverlay
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    BOOL dark = vs_is_dark_appearance(self);
    NSColor *rimColor = dark
        ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.20]
        : [NSColor colorWithCalibratedWhite:1.0 alpha:0.55];
    vs_draw_rounded_rect(b, 10.0, nil, rimColor, 1.0);

    NSImage *sym = vs_symbol(self.symbolName, [NSColor controlAccentColor]);
    if (sym) {
        [sym drawInRect:NSMakeRect(12.0, b.size.height - 28.0, 16.0, 16.0)
               fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }

    [self.title drawAtPoint:NSMakePoint(12.0, 26.0) withAttributes:@{
        NSFontAttributeName: vs_font(13.0, NSFontWeightSemibold),
        NSForegroundColorAttributeName: [NSColor labelColor],
    }];
    [self.subtitle drawAtPoint:NSMakePoint(12.0, 10.0) withAttributes:@{
        NSFontAttributeName: vs_font(10.5, NSFontWeightRegular),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
}
@end

#pragma mark - Symbols & Semantic Tokens View (P7-VF3)

@interface VSSymbolsAndTokensView : NSView
@property (nonatomic, assign) BOOL expanded;
@end

@implementation VSSymbolsAndTokensView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    BOOL dark = vs_is_dark_appearance(self);
    CGFloat pad = 14.0;
    CGFloat w = b.size.width - pad * 2.0;
    CGFloat y = b.size.height - 20.0;

    // 1. Monochrome Template Symbols (8 icons)
    [@"Monochrome Template Symbols (CoreGlyphs)" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(11.0, NSFontWeightMedium),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
    y -= 42.0;

    NSArray<NSString *> *monoSyms = @[
        @"globe", @"bluetooth", @"display", @"speaker.wave.2.fill",
        @"bell", @"magnifyingglass", @"gearshape", @"lock.fill"
    ];
    CGFloat gap1 = 7.0;
    CGFloat tileW = floor((w - gap1 * ([monoSyms count] - 1)) / [monoSyms count]);
    CGFloat tileH = 34.0;
    for (NSUInteger i = 0; i < [monoSyms count]; i++) {
        NSRect tr = NSMakeRect(pad + i * (tileW + gap1), y, tileW, tileH);
        vs_draw_rounded_rect(tr, 7.0, [NSColor underPageBackgroundColor], [NSColor separatorColor], 0.75);

        NSImage *img = vs_symbol(monoSyms[i], nil);
        if (img) {
            NSRect ir = NSMakeRect(tr.origin.x + floor((tileW - 17.0) * 0.5),
                                   tr.origin.y + floor((tileH - 17.0) * 0.5), 17.0, 17.0);
            [img drawInRect:ir fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        }
    }

    y -= 24.0;
    // 2. macOS Colored Squircle Badges (8 icons)
    [@"Colored Squircle Badges" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(11.0, NSFontWeightMedium),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
    y -= 42.0;

    NSArray<NSString *> *badgeSyms = @[
        @"folder.fill", @"paintbrush", @"shield.fill", @"heart.fill",
        @"star.fill", @"moon.fill", @"hammer", @"checkmark.circle.fill"
    ];
    NSArray<NSColor *> *badgeColors = @[
        [NSColor systemBlueColor], [NSColor systemPurpleColor], [NSColor systemGreenColor], [NSColor systemPinkColor],
        [NSColor systemOrangeColor], [NSColor systemIndigoColor], [NSColor systemTealColor], [NSColor controlAccentColor]
    ];
    CGFloat sqSize = 34.0;
    CGFloat sqGap = floor((w - sqSize * [badgeSyms count]) / ([badgeSyms count] - 1));
    if (sqGap < 4.0) sqGap = 4.0;
    for (NSUInteger i = 0; i < [badgeSyms count]; i++) {
        NSRect sr = NSMakeRect(pad + i * (sqSize + sqGap), y, sqSize, sqSize);
        vs_draw_rounded_rect(sr, 8.0, badgeColors[i], [NSColor colorWithCalibratedWhite:1.0 alpha:0.25], 0.75);

        NSImage *img = vs_symbol(badgeSyms[i], [NSColor whiteColor]);
        if (img) {
            NSRect ir = NSMakeRect(sr.origin.x + 8.0, sr.origin.y + 8.0, 18.0, 18.0);
            [img drawInRect:ir fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        }
    }

    y -= 24.0;
    // 3. Semantic NSColor Swatch Pills
    [@"Semantic NSColor Tokens" drawAtPoint:NSMakePoint(pad, y) withAttributes:@{
        NSFontAttributeName: vs_font(11.0, NSFontWeightMedium),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
    }];
    y -= 50.0;

    NSArray<NSString *> *tokNames = @[ @"Accent", @"Label", @"Secondary", @"ControlBg", @"Separator" ];
    NSArray<NSColor *> *tokColors = @[
        [NSColor controlAccentColor],
        [NSColor labelColor],
        [NSColor secondaryLabelColor],
        [NSColor controlBackgroundColor],
        [NSColor separatorColor],
    ];
    NSColor *swatchBorder = dark
        ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.22]
        : [NSColor colorWithCalibratedWhite:0.0 alpha:0.14];
    CGFloat tokGap = 6.0;
    CGFloat tokW = floor((w - tokGap * ([tokNames count] - 1)) / [tokNames count]);
    for (NSUInteger i = 0; i < [tokNames count]; i++) {
        NSRect pr = NSMakeRect(pad + i * (tokW + tokGap), y, tokW, 44.0);
        vs_draw_rounded_rect(pr, 7.0, [NSColor underPageBackgroundColor], [NSColor separatorColor], 0.75);

        NSRect sw = NSMakeRect(pr.origin.x + 6.0, pr.origin.y + 20.0, pr.size.width - 12.0, 18.0);
        vs_draw_rounded_rect(sw, 4.0, tokColors[i], swatchBorder, 0.75);

        NSDictionary *la = @{
            NSFontAttributeName: vs_font(10.0, NSFontWeightMedium),
            NSForegroundColorAttributeName: [NSColor secondaryLabelColor],
        };
        NSSize ls = [tokNames[i] sizeWithAttributes:la];
        [tokNames[i] drawAtPoint:NSMakePoint(pr.origin.x + floor((pr.size.width - ls.width) * 0.5), pr.origin.y + 4.0)
                  withAttributes:la];
    }
}
@end

#pragma mark - Compact Inset TableView DataSource (P7-VF4)

@interface VSControlsTableDataSource : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property (nonatomic, strong) NSArray<NSString *> *rows;
@end

@implementation VSControlsTableDataSource
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)[self.rows count];
}
- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    (void)tableView; (void)tableColumn;
    if (row < 0 || row >= (NSInteger)[self.rows count]) return @"";
    return self.rows[(NSUInteger)row];
}
@end

#pragma mark - VSAppController

@interface VSAppController ()
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) NSVisualEffectView *sidebarVEV;
@property (nonatomic, strong) VSContentCanvasView *contentCanvas;
@property (nonatomic, strong) NSView *sectionHost;
@property (nonatomic, strong) NSMutableArray<VSSidebarRowView *> *sidebarRows;
@property (nonatomic, strong) NSSegmentedControl *appearanceControl;
@property (nonatomic, strong) NSTextField *sliderValueLabel;
@property (nonatomic, strong) VSControlsTableDataSource *tableDS;
@property (nonatomic, assign) VSSectionIndex currentSection;
@property (nonatomic, assign) BOOL currentDarkMode;
@end

@implementation VSAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _dwellSeconds = 3.0;
        _sidebarRows = [NSMutableArray array];
        _tableDS = [[VSControlsTableDataSource alloc] init];
        _tableDS.rows = @[ @"Inset Selection Pill (Active)", @"Secondary Table Row" ];
    }
    return self;
}

- (BOOL)runGlyphAndSymbolSelfCheck {
    CTFontRef ctFont = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13.0, NULL);

    // 1. Check Latin descenders g j p q y
    unichar descChars[5] = { 'g', 'j', 'p', 'q', 'y' };
    CGGlyph descGlyphs[5] = { 0 };
    BOOL descOK = (ctFont != NULL) && CTFontGetGlyphsForCharacters(ctFont, descChars, descGlyphs, 5);
    int descResolved = 0;
    for (int i = 0; i < 5; i++) {
        if (descGlyphs[i] != 0) descResolved++;
    }

    // 2. Check shortcut glyphs (primary + CoreText fallback)
    const unichar shortChars[8] = { 0x2318, 0x2325, 0x2303, 0x21E7, 0x232B, 0x23CE, 0x238B, 0x2713 };
    const char *shortNames[8] = { "cmd", "opt", "ctrl", "shift", "del", "ret", "esc", "check" };
    int shortResolved = 0;
    int primaryResolved = 0;
    char detailBuf[512];
    size_t pos = 0;
    detailBuf[0] = '\0';

    for (int i = 0; i < 8; i++) {
        CGGlyph g = 0;
        BOOL inPrimary = (ctFont != NULL) && CTFontGetGlyphsForCharacters(ctFont, &shortChars[i], &g, 1) && (g != 0);
        if (inPrimary) {
            primaryResolved++;
            shortResolved++;
        } else if (ctFont != NULL) {
            CFStringRef s = CFStringCreateWithCharacters(kCFAllocatorDefault, &shortChars[i], 1);
            CTFontRef fb = CTFontCreateForString(ctFont, s, CFRangeMake(0, 1));
            CGGlyph fg = 0;
            if (fb) {
                if (CTFontGetGlyphsForCharacters(fb, &shortChars[i], &fg, 1) && fg != 0) {
                    g = fg;
                    shortResolved++;
                }
                CFRelease(fb);
            }
            if (s) CFRelease(s);
        }
        pos += (size_t)snprintf(detailBuf + pos, sizeof(detailBuf) - pos, "%s%s=%u",
                                (i > 0 ? " " : ""), shortNames[i], (unsigned)g);
    }

    if (ctFont) CFRelease(ctFont);

    // 3. Check CoreGlyphs system symbols
    NSArray<NSString *> *reqSyms = @[
        @"square.grid.2x2", @"doc.text", @"paintbrush", @"slider.horizontal.3", @"star.fill",
        @"globe", @"bluetooth", @"display", @"speaker.wave.2.fill", @"bell",
        @"magnifyingglass", @"gearshape", @"lock.fill", @"folder.fill",
        @"shield.fill", @"heart.fill", @"moon.fill", @"hammer", @"checkmark.circle.fill"
    ];
    int symsOK = 0;
    for (NSString *sn in reqSyms) {
        if (vs_symbol(sn, nil) != nil) symsOK++;
    }

    printf("VS_GLYPH_DETAIL=desc:%d/5 short:%d/8 primary:%d/8 syms:%d/%lu [%s]\n",
           descResolved, shortResolved, primaryResolved, symsOK, (unsigned long)[reqSyms count], detailBuf);
    BOOL pass = (descOK && descResolved == 5 && symsOK >= 12);
    printf("VS_GLYPH_CHECK=%s\n", pass ? "PASS" : "FAIL");
    fflush(stdout);
    return pass;
}

- (void)buildWindow {
    NSRect screenRect = [[NSScreen mainScreen] frame];
    if (screenRect.size.width < 800.0 || screenRect.size.height < 600.0) {
        screenRect = NSMakeRect(0.0, 0.0, 1280.0, 800.0);
    }
    CGFloat sw = screenRect.size.width;
    CGFloat sh = screenRect.size.height;

    CGFloat winW = fmin(1040.0, sw - 48.0);
    CGFloat winH = fmin(660.0, sh - 116.0);
    CGFloat winX = floor((sw - winW) * 0.5);
    CGFloat winY = fmax(76.0, floor((sh - winH) * 0.5) + 8.0);
    if (winY + winH + 34.0 > sh - 24.0) {
        winY = fmax(40.0, sh - 26.0 - 30.0 - winH);
    }

    NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                      NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(winX, winY, winW, winH)
                                              styleMask:mask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [self.window setTitle:@"EdenOS Design System — VisualShowcase"];
    [self.window setDelegate:self];

    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, winW, winH)];
    [self.window setContentView:root];

    // 1. Left Frosted Sidebar (NSVisualEffectMaterialSidebar, BehindWindow)
    CGFloat sideW = 212.0;
    self.sidebarVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0.0, 0.0, sideW, winH)];
    [self.sidebarVEV setMaterial:NSVisualEffectMaterialSidebar];
    [self.sidebarVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
    [self.sidebarVEV setState:NSVisualEffectStateActive];
    [root addSubview:self.sidebarVEV];

    VSSidebarHeaderView *sideHdr = [[VSSidebarHeaderView alloc] initWithFrame:NSMakeRect(0.0, winH - 54.0, sideW, 44.0)];
    [self.sidebarVEV addSubview:sideHdr];

    [self.sidebarVEV addSubview:vs_label(NSMakeRect(16.0, winH - 80.0, sideW - 32.0, 14.0),
                                         @"SECTIONS", vs_font(10.5, NSFontWeightSemibold), [NSColor secondaryLabelColor])];

    NSArray<NSArray<NSString *> *> *items = @[
        @[ @"Overview",   @"square.grid.2x2" ],
        @[ @"Typography", @"doc.text" ],
        @[ @"Materials",  @"paintbrush" ],
        @[ @"Controls",   @"slider.horizontal.3" ],
        @[ @"Symbols",    @"star.fill" ],
    ];
    CGFloat ry = winH - 118.0;
    for (NSUInteger i = 0; i < [items count]; i++) {
        VSSidebarRowView *row = [[VSSidebarRowView alloc] initWithFrame:NSMakeRect(0.0, ry, sideW, 32.0)];
        row.title = items[i][0];
        row.symbolName = items[i][1];
        row.section = (VSSectionIndex)i;
        row.selected = (i == (NSUInteger)self.initialSection);
        row.target = self;
        row.action = @selector(sidebarRowClicked:);
        [self.sidebarVEV addSubview:row];
        [self.sidebarRows addObject:row];
        ry -= 36.0;
    }

    // Bottom Appearance Toggle in Sidebar
    [self.sidebarVEV addSubview:[[VSSidebarFooterDivider alloc] initWithFrame:NSMakeRect(0.0, 92.0, sideW, 1.0)]];
    [self.sidebarVEV addSubview:vs_label(NSMakeRect(16.0, 68.0, sideW - 32.0, 14.0),
                                         @"APPEARANCE", vs_font(10.5, NSFontWeightSemibold), [NSColor secondaryLabelColor])];

    self.appearanceControl = [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(14.0, 36.0, sideW - 28.0, 26.0)];
    [self.appearanceControl setSegmentCount:2];
    [self.appearanceControl setLabel:@"Light" forSegment:0];
    [self.appearanceControl setLabel:@"Dark" forSegment:1];
    [self.appearanceControl setWidth:floor((sideW - 32.0) * 0.5) forSegment:0];
    [self.appearanceControl setWidth:floor((sideW - 32.0) * 0.5) forSegment:1];
    [self.appearanceControl setSelectedSegment:self.initialDarkMode ? 1 : 0];
    [self.appearanceControl setTarget:self];
    [self.appearanceControl setAction:@selector(appearanceSegmentChanged:)];
    [self.sidebarVEV addSubview:self.appearanceControl];

    [self.sidebarVEV addSubview:vs_label(NSMakeRect(16.0, 14.0, sideW - 32.0, 14.0),
                                         @"2x Retina • P7-VF1..VF4", vs_font(10.5, NSFontWeightRegular), [NSColor secondaryLabelColor])];

    [root addSubview:[[VSVerticalDivider alloc] initWithFrame:NSMakeRect(sideW, 0.0, 1.0, winH)]];

    // 2. Right Content Canvas
    CGFloat contentW = winW - sideW - 1.0;
    self.contentCanvas = [[VSContentCanvasView alloc] initWithFrame:NSMakeRect(sideW + 1.0, 0.0, contentW, winH)];
    [root addSubview:self.contentCanvas];

    self.sectionHost = [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, contentW, winH - 60.0)];
    [self.contentCanvas addSubview:self.sectionHost];

    [self selectSection:self.initialSection];
}

#pragma mark - Card Builders

- (VSCardView *)buildTypographyCardWithFrame:(NSRect)frame expanded:(BOOL)expanded {
    VSCardView *card = [[VSCardView alloc] initWithFrame:frame];
    card.title = @"Typography Hierarchy";
    card.badge = @"P7-T16";

    VSTypographySpecimenView *spec = [[VSTypographySpecimenView alloc]
        initWithFrame:NSMakeRect(0.0, 4.0, frame.size.width, frame.size.height - 38.0)];
    spec.expanded = expanded;
    [card addSubview:spec];
    return card;
}

- (VSCardView *)buildMaterialsCardWithFrame:(NSRect)frame expanded:(BOOL)expanded {
    VSCardView *card = [[VSCardView alloc] initWithFrame:frame];
    card.title = @"Backdrop Materials";
    card.badge = @"P7-VF1 / VF2";

    CGFloat pad = 14.0;
    NSRect canvasRect = NSMakeRect(pad, pad, frame.size.width - pad * 2.0, frame.size.height - 48.0);
    VSMaterialBackdropCanvas *canvas = [[VSMaterialBackdropCanvas alloc] initWithFrame:canvasRect];
    [card addSubview:canvas];

    struct { NSString *title; NSString *sub; NSString *sym; NSVisualEffectMaterial mat; } tiles[4] = {
        { @"Sidebar",     @"MaterialSidebar",    @"sidebar.left",       NSVisualEffectMaterialSidebar },
        { @"Popover",     @"MaterialPopover",    @"doc.on.doc",         NSVisualEffectMaterialPopover },
        { @"HUD Window",  @"MaterialHUDWindow",  @"display",            NSVisualEffectMaterialHUDWindow },
        { @"Header View", @"MaterialHeaderView", @"square.grid.2x2",    NSVisualEffectMaterialHeaderView },
    };

    CGFloat inset = expanded ? 18.0 : 10.0;
    CGFloat gap = expanded ? 16.0 : 10.0;
    CGFloat tw = floor((canvasRect.size.width - inset * 2.0 - gap) * 0.5);
    CGFloat th = floor((canvasRect.size.height - inset * 2.0 - gap) * 0.5);

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        CGFloat tx = inset + col * (tw + gap);
        CGFloat ty = (row == 0) ? (inset + th + gap) : inset;

        NSVisualEffectView *vev = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(tx, ty, tw, th)];
        [vev setMaterial:tiles[i].mat];
        [vev setBlendingMode:NSVisualEffectBlendingModeWithinWindow];
        [vev setState:NSVisualEffectStateActive];
        [vev setWantsLayer:YES];
        if ([vev layer]) {
            [[vev layer] setCornerRadius:10.0];
            [[vev layer] setMasksToBounds:YES];
        }

        VSMaterialTileOverlay *ov = [[VSMaterialTileOverlay alloc] initWithFrame:NSMakeRect(0.0, 0.0, tw, th)];
        ov.title = tiles[i].title;
        ov.subtitle = tiles[i].sub;
        ov.symbolName = tiles[i].sym;
        [vev addSubview:ov];

        [canvas addSubview:vev];
    }
    return card;
}

- (VSCardView *)buildControlsCardWithFrame:(NSRect)frame expanded:(BOOL)expanded {
    VSCardView *card = [[VSCardView alloc] initWithFrame:frame];
    card.title = @"Stock AppKit Controls";
    card.badge = @"P7-VF4";

    CGFloat pad = 14.0;
    CGFloat w = frame.size.width - pad * 2.0;
    CGFloat y = frame.size.height - 66.0;

    // Row 1: Primary Accent, Secondary, Borderless Symbol NSButton
    NSButton *primaryBtn = [[NSButton alloc] initWithFrame:NSMakeRect(pad, y, 102.0, 26.0)];
    [primaryBtn setTitle:@"Apply"];
    [primaryBtn setBezelStyle:NSBezelStyleRounded];
    [primaryBtn setButtonType:NSButtonTypeMomentaryPushIn];
    [primaryBtn setKeyEquivalent:@"\r"];
    [card addSubview:primaryBtn];

    NSButton *secBtn = [[NSButton alloc] initWithFrame:NSMakeRect(pad + 110.0, y, 84.0, 26.0)];
    [secBtn setTitle:@"Cancel"];
    [secBtn setBezelStyle:NSBezelStyleRounded];
    [secBtn setButtonType:NSButtonTypeMomentaryPushIn];
    [card addSubview:secBtn];

    NSButton *symBtn = [[NSButton alloc] initWithFrame:NSMakeRect(pad + 206.0, y, 96.0, 26.0)];
    [symBtn setTitle:@"Options"];
    [symBtn setBordered:NO];
    NSImage *gear = vs_symbol(@"gearshape", [NSColor controlAccentColor]);
    if (gear) {
        [symBtn setImage:gear];
        [symBtn setImagePosition:NSImageLeft];
    }
    [card addSubview:symBtn];
    y -= 32.0;

    // Row 2: NSSwitch ON + OFF
    NSSwitch *swOn = [[NSSwitch alloc] initWithFrame:NSMakeRect(pad, y, 38.0, 22.0)];
    [swOn setState:NSControlStateValueOn];
    [card addSubview:swOn];
    [card addSubview:vs_label(NSMakeRect(pad + 44.0, y + 2.0, 126.0, 18.0),
                              @"Vibrancy On", vs_font(12.5, NSFontWeightRegular), [NSColor labelColor])];

    CGFloat halfX = pad + floor(w * 0.5);
    NSSwitch *swOff = [[NSSwitch alloc] initWithFrame:NSMakeRect(halfX, y, 38.0, 22.0)];
    [swOff setState:NSControlStateValueOff];
    [card addSubview:swOff];
    [card addSubview:vs_label(NSMakeRect(halfX + 44.0, y + 2.0, w - halfX - 30.0, 18.0),
                              @"Reduce Motion", vs_font(12.5, NSFontWeightRegular), [NSColor labelColor])];
    y -= 30.0;

    // Row 3: NSSlider + Live Value Label
    [card addSubview:vs_label(NSMakeRect(pad, y + 3.0, 48.0, 18.0),
                              @"Opacity", vs_font(12.0, NSFontWeightRegular), [NSColor secondaryLabelColor])];
    NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(pad + 54.0, y, w - 104.0, 24.0)];
    [slider setMinValue:0.0];
    [slider setMaxValue:100.0];
    [slider setDoubleValue:68.0];
    [slider setTarget:self];
    [slider setAction:@selector(sliderChanged:)];
    [card addSubview:slider];

    self.sliderValueLabel = vs_label(NSMakeRect(pad + w - 44.0, y + 3.0, 44.0, 18.0),
                                     @"68%", vs_font(12.0, NSFontWeightSemibold), [NSColor labelColor]);
    [self.sliderValueLabel setAlignment:NSTextAlignmentRight];
    [card addSubview:self.sliderValueLabel];
    y -= 31.0;

    // Row 4: NSSegmentedControl
    NSSegmentedControl *seg = [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(pad, y, w, 25.0)];
    [seg setSegmentCount:3];
    [seg setLabel:@"Icons" forSegment:0];
    [seg setLabel:@"List" forSegment:1];
    [seg setLabel:@"Columns" forSegment:2];
    CGFloat segW = floor((w - 6.0) / 3.0);
    [seg setWidth:segW forSegment:0];
    [seg setWidth:segW forSegment:1];
    [seg setWidth:segW forSegment:2];
    [seg setSelectedSegment:1];
    [card addSubview:seg];
    y -= 33.0;

    // Row 5: NSTextField (focused ring) + NSSearchField pill
    CGFloat fieldW = floor((w - 10.0) * 0.5);
    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(pad, y, fieldW, 24.0)];
    [tf setBezeled:YES];
    [(NSTextFieldCell *)[tf cell] setBezelStyle:NSTextFieldSquareBezel];
    [tf setDrawsBackground:YES];
    [tf setStringValue:@"EdenOS Sequoia"];
    [[tf cell] setShowsFirstResponder:YES];
    [card addSubview:tf];

    NSSearchField *sf = [[NSSearchField alloc] initWithFrame:NSMakeRect(pad + fieldW + 10.0, y, fieldW, 24.0)];
    [[sf cell] setPlaceholderString:@"Search tokens..."];
    [card addSubview:sf];

    // Row 6: Inset rounded NSTableView (2 rows: active selection pill + unselected row)
    CGFloat tvH = expanded ? 64.0 : 54.0;
    y -= (tvH + 6.0);
    if (y >= 6.0) {
        NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(pad, y, w, tvH)];
        [scroll setHasVerticalScroller:NO];
        [scroll setDrawsBackground:NO];
        [[scroll contentView] setDrawsBackground:NO];
        [scroll setBorderType:NSNoBorder];

        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0.0, 0.0, w, tvH)];
        [tv setHeaderView:nil];
        [tv setRowHeight:24.0];
        [tv setIntercellSpacing:NSMakeSize(0.0, 2.0)];
        [tv setBackgroundColor:[NSColor clearColor]];
        if ([tv respondsToSelector:@selector(setStyle:)]) {
            [tv setStyle:NSTableViewStyleInset];
        }
        [tv setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleSourceList];

        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"item"];
        [col setWidth:w];
        [[col dataCell] setFont:vs_font(12.5, NSFontWeightMedium)];
        [tv addTableColumn:col];
        [tv setDataSource:self.tableDS];
        [tv setDelegate:self.tableDS];
        [scroll setDocumentView:tv];
        [card addSubview:scroll];
        [tv sizeLastColumnToFit];
        [tv reloadData];
        [tv selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
    }

    return card;
}

- (VSCardView *)buildSymbolsCardWithFrame:(NSRect)frame expanded:(BOOL)expanded {
    VSCardView *card = [[VSCardView alloc] initWithFrame:frame];
    card.title = @"Symbols & Semantic Tokens";
    card.badge = @"P7-VF3";

    VSSymbolsAndTokensView *sv = [[VSSymbolsAndTokensView alloc]
        initWithFrame:NSMakeRect(0.0, 4.0, frame.size.width, frame.size.height - 38.0)];
    sv.expanded = expanded;
    [card addSubview:sv];
    return card;
}

#pragma mark - Section Navigation

- (void)selectSection:(VSSectionIndex)section {
    self.currentSection = section;
    for (VSSidebarRowView *row in self.sidebarRows) {
        row.selected = (row.section == section);
        [row setNeedsDisplay:YES];
    }

    for (NSView *sub in [[self.sectionHost subviews] copy]) {
        [sub removeFromSuperview];
    }

    NSRect hb = self.sectionHost.bounds;
    CGFloat pad = 16.0;
    CGFloat gap = 14.0;

    switch (section) {
        case VSSectionOverview: {
            self.contentCanvas.headerTitle = @"Design System Overview";
            self.contentCanvas.headerSubtitle = @"SkyLight Materials • Semantic Tokens • Vector Symbols • Modern AppKit Controls • Typography";
            CGFloat leftW = floor((hb.size.width - pad * 2.0 - gap) * 0.502);
            CGFloat rightW = hb.size.width - pad * 2.0 - gap - leftW;
            CGFloat topH = floor((hb.size.height - pad * 2.0 - gap) * 0.505);
            CGFloat botH = hb.size.height - pad * 2.0 - gap - topH;

            [self.sectionHost addSubview:[self buildTypographyCardWithFrame:NSMakeRect(pad, pad + botH + gap, leftW, topH) expanded:NO]];
            [self.sectionHost addSubview:[self buildMaterialsCardWithFrame:NSMakeRect(pad + leftW + gap, pad + botH + gap, rightW, topH) expanded:NO]];
            [self.sectionHost addSubview:[self buildControlsCardWithFrame:NSMakeRect(pad, pad, leftW, botH) expanded:NO]];
            [self.sectionHost addSubview:[self buildSymbolsCardWithFrame:NSMakeRect(pad + leftW + gap, pad, rightW, botH) expanded:NO]];
            break;
        }
        case VSSectionTypography: {
            self.contentCanvas.headerTitle = @"Typography Hierarchy";
            self.contentCanvas.headerSubtitle = @"20pt Display • 15pt Section • 13pt 400/500/600/700 • 11pt Caption • Monospace • Shortcut Glyphs";
            [self.sectionHost addSubview:[self buildTypographyCardWithFrame:NSInsetRect(hb, pad, pad) expanded:YES]];
            break;
        }
        case VSSectionMaterials: {
            self.contentCanvas.headerTitle = @"Backdrop Materials";
            self.contentCanvas.headerSubtitle = @"Real SkyLight Gaussian blur, vibrancy tinting, specular rims & WithinWindow glass cards";
            [self.sectionHost addSubview:[self buildMaterialsCardWithFrame:NSInsetRect(hb, pad, pad) expanded:YES]];
            break;
        }
        case VSSectionControls: {
            self.contentCanvas.headerTitle = @"Stock AppKit Controls";
            self.contentCanvas.headerSubtitle = @"Modern macOS NSSwitch, NSButton, NSSlider, NSSegmentedControl, NSTextField & Inset NSTableView";
            [self.sectionHost addSubview:[self buildControlsCardWithFrame:NSInsetRect(hb, pad, pad) expanded:YES]];
            break;
        }
        case VSSectionSymbols: {
            self.contentCanvas.headerTitle = @"Vector Symbols & Semantic Tokens";
            self.contentCanvas.headerSubtitle = @"MIT CoreGlyphs.bundle vector icons + live Light/Dark NSColor semantic palette";
            [self.sectionHost addSubview:[self buildSymbolsCardWithFrame:NSInsetRect(hb, pad, pad) expanded:YES]];
            break;
        }
    }

    [self.contentCanvas setNeedsDisplay:YES];
    [self.sectionHost setNeedsDisplay:YES];
}

#pragma mark - Actions & Live Appearance Switching

- (void)sidebarRowClicked:(VSSidebarRowView *)sender {
    [self selectSection:sender.section];
}

- (void)appearanceSegmentChanged:(NSSegmentedControl *)sender {
    BOOL dark = ([sender selectedSegment] == 1);
    [self applyDarkMode:dark broadcast:YES];
}

- (void)sliderChanged:(NSSlider *)sender {
    int val = (int)llround([sender doubleValue]);
    [self.sliderValueLabel setStringValue:[NSString stringWithFormat:@"%d%%", val]];
}

- (void)applyDarkMode:(BOOL)dark broadcast:(BOOL)broadcast {
    self.currentDarkMode = dark;
    NSAppearance *app = [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    if (app) {
        [NSApp setAppearance:app];
        [self.window setAppearance:app];
    }
    self.contentCanvas.darkMode = dark;
    [self.appearanceControl setSelectedSegment:(dark ? 1 : 0)];

    if (broadcast) {
        SLSMainConnectionIDFn mainFn = (SLSMainConnectionIDFn)vs_resolve_skylight("SLSMainConnectionID");
        SLSSetAppearanceModeFn modeFn = (SLSSetAppearanceModeFn)vs_resolve_skylight("SLSSetAppearanceMode");
        if (mainFn && modeFn) {
            int cid = mainFn();
            if (cid != 0) modeFn(cid, dark ? 1 : 0);
        }
    }

    [self.sidebarVEV setNeedsDisplay:YES];
    [self.contentCanvas setNeedsDisplay:YES];
    [self.sectionHost setNeedsDisplay:YES];
    for (NSView *v in [self.sectionHost subviews]) {
        [v setNeedsDisplay:YES];
    }
    [self.window displayIfNeeded];
    printf("VS_APPEARANCE=%s\n", dark ? "dark" : "light");
    fflush(stdout);
}

#pragma mark - NSApplicationDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;

    BOOL glyphOK = [self runGlyphAndSymbolSelfCheck];

    if (self.headless) {
        printf("VS_APPEARANCE=%s\n", self.initialDarkMode ? "dark" : "light");
        printf("VS_SHOWCASE_READY\n");
        fflush(stdout);
        exit(glyphOK ? 0 : 1);
    }

    [self buildWindow];
    [self applyDarkMode:self.initialDarkMode broadcast:YES];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.window displayIfNeeded];

    printf("VS_SHOWCASE_READY\n");
    fflush(stdout);

    if (self.switchLive) {
        NSTimeInterval dwell = self.dwellSeconds > 0.2 ? self.dwellSeconds : 3.0;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(dwell * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            [self applyDarkMode:!self.currentDarkMode broadcast:YES];
            printf("VS_SWITCH_READY\n");
            fflush(stdout);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(dwell * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
                if (self.currentDarkMode) {
                    SLSMainConnectionIDFn mainFn = (SLSMainConnectionIDFn)vs_resolve_skylight("SLSMainConnectionID");
                    SLSSetAppearanceModeFn modeFn = (SLSSetAppearanceModeFn)vs_resolve_skylight("SLSSetAppearanceMode");
                    if (mainFn && modeFn) {
                        int cid = mainFn();
                        if (cid != 0) modeFn(cid, 0);
                    }
                }
                printf("VS_SHOWCASE_DONE\n");
                fflush(stdout);
                [NSApp terminate:nil];
            });
        });
    }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end
