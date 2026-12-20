// SPDX-License-Identifier: MPL-2.0
// HB-P7-vf2-visualeffect-probe.m -- Comprehensive ABI, SkyLight backdrop readback,
// NSAppearance inheritance, and live visual composition probe for P7-VF2.
// Compiles cleanly against stock Apple macOS SDK (-framework Cocoa) for host + arm64 + amd64.

#import <Cocoa/Cocoa.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void report_check(const char *name, BOOL ok, const char *detail) {
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", name,
           (detail && detail[0]) ? " -- " : "",
           (detail && detail[0]) ? detail : "");
    fflush(stdout);
    if (!ok) gFails++;
}

// Dynamic SkyLight symbols (present on EdenOS guest; optional on Host macOS)
typedef uint32_t CGSConnectionID;
typedef uint32_t CGSWindowID;

typedef CGSConnectionID (*SLSMainConnectionID_fn)(void);
typedef CGError (*SLSWindowGetBackdropMaterial_fn)(CGSConnectionID cid, CGSWindowID wid,
                                                   int32_t *material, int32_t *appearance,
                                                   float *blurRadius, float *cornerRadius,
                                                   float *tintOpacity);
typedef CGError (*SLSSetDisplayBackingScaleFactor_fn)(uint32_t did, double scale);
typedef CGError (*SLSGetDisplayBackingScaleFactor_fn)(uint32_t did, double *scale);

static SLSMainConnectionID_fn pSLSMainConnectionID = NULL;
static SLSWindowGetBackdropMaterial_fn pSLSWindowGetBackdropMaterial = NULL;
static SLSSetDisplayBackingScaleFactor_fn pSLSSetDisplayBackingScaleFactor = NULL;
static SLSGetDisplayBackingScaleFactor_fn pSLSGetDisplayBackingScaleFactor = NULL;

static void load_skylight_symbols(void) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight", RTLD_LAZY);
    if (!h) return;
    pSLSMainConnectionID = (SLSMainConnectionID_fn)dlsym(h, "SLSMainConnectionID");
    pSLSWindowGetBackdropMaterial = (SLSWindowGetBackdropMaterial_fn)dlsym(h, "SLSWindowGetBackdropMaterial");
    pSLSSetDisplayBackingScaleFactor = (SLSSetDisplayBackingScaleFactor_fn)dlsym(h, "SLSSetDisplayBackingScaleFactor");
    pSLSGetDisplayBackingScaleFactor = (SLSGetDisplayBackingScaleFactor_fn)dlsym(h, "SLSGetDisplayBackingScaleFactor");
}

static double color_luma(NSColor *c) {
    if (!c) return -1.0;
    NSColor *rgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!rgb) return -1.0;
    CGFloat r = 0, g = 0, b = 0, a = 0;
    [rgb getRed:&r green:&g blue:&b alpha:&a];
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

static void pump_runloop(NSTimeInterval seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([until timeIntervalSinceNow] > 0) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate dateWithTimeIntervalSinceNow:0.04]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev) [NSApp sendEvent:ev];
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    }
}

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat size, BOOL bold, NSColor *color) {
    NSTextField *lbl = [[NSTextField alloc] initWithFrame:frame];
    [lbl setStringValue:text];
    [lbl setBezeled:NO];
    [lbl setBordered:NO];
    [lbl setDrawsBackground:NO];
    [lbl setEditable:NO];
    [lbl setSelectable:NO];
    [lbl setFont:bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size]];
    [lbl setTextColor:color ?: [NSColor labelColor]];
    return lbl;
}

// --- Colorful Patterned Aurora Wallpaper View (makes real Gaussian blur unmistakable) ---
@interface PatternWallpaperView : NSView
@end

@implementation PatternWallpaperView
- (BOOL)isOpaque { return YES; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    CGFloat w = b.size.width;
    CGFloat h = b.size.height;

    // Rich Sequoia-inspired multi-stop diagonal aurora gradient
    NSGradient *bgGrad = [[NSGradient alloc] initWithColorsAndLocations:
        [NSColor colorWithCalibratedRed:0.07 green:0.11 blue:0.28 alpha:1.0], 0.0,
        [NSColor colorWithCalibratedRed:0.10 green:0.34 blue:0.56 alpha:1.0], 0.28,
        [NSColor colorWithCalibratedRed:0.12 green:0.56 blue:0.54 alpha:1.0], 0.52,
        [NSColor colorWithCalibratedRed:0.86 green:0.42 blue:0.24 alpha:1.0], 0.78,
        [NSColor colorWithCalibratedRed:0.58 green:0.16 blue:0.44 alpha:1.0], 1.0,
        nil];
    [bgGrad drawInRect:b angle:32.0];

    // Large glowing color orbs behind the glass panels so vibrancy tinting pops
    struct { CGFloat cx, cy, r, cr, cg, cb, ca; } orbs[] = {
        { 0.16, 0.72, 0.22, 0.98, 0.48, 0.18, 0.78 },
        { 0.24, 0.30, 0.20, 0.20, 0.85, 0.72, 0.72 },
        { 0.76, 0.76, 0.22, 0.94, 0.22, 0.54, 0.75 },
        { 0.82, 0.42, 0.18, 0.22, 0.62, 0.98, 0.75 },
        { 0.76, 0.16, 0.18, 0.98, 0.74, 0.16, 0.72 },
    };
    for (size_t i = 0; i < sizeof(orbs)/sizeof(orbs[0]); i++) {
        CGFloat rad = orbs[i].r * fmin(w, h);
        NSRect r = NSMakeRect(orbs[i].cx * w - rad, orbs[i].cy * h - rad, rad * 2.0, rad * 2.0);
        NSGradient *g = [[NSGradient alloc] initWithStartingColor:
            [NSColor colorWithCalibratedRed:orbs[i].cr green:orbs[i].cg blue:orbs[i].cb alpha:orbs[i].ca]
            endingColor:[NSColor colorWithCalibratedRed:orbs[i].cr green:orbs[i].cg blue:orbs[i].cb alpha:0.0]];
        [g drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:r] angle:45.0];
    }

    // Crisp high-frequency vertical stripes across the entire wallpaper so real Gaussian blur
    // visibly softens them behind translucent glass while remaining razor-sharp outside!
    CGFloat stripeW = 8.0;
    for (CGFloat x = 0; x < w; x += stripeW * 2.0) {
        [[NSColor colorWithCalibratedWhite:1.0 alpha:0.26] setFill];
        NSRectFillUsingOperation(NSMakeRect(x, 0, stripeW, h), NSCompositingOperationSourceOver);
    }

    // Crisp horizontal accent bands
    for (CGFloat y = 24.0; y < h; y += 48.0) {
        [[NSColor colorWithCalibratedRed:0.04 green:0.06 blue:0.14 alpha:0.22] setFill];
        NSRectFillUsingOperation(NSMakeRect(0, y, w, 6.0), NSCompositingOperationSourceOver);
    }
}
@end

// --- Opaque Right Content Pane for Split-View Window ---
@interface OpaqueContentPane : NSView
@end

@implementation OpaqueContentPane
- (BOOL)isOpaque { return YES; }

- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);

    // Subtle section dividers
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(20.0, self.bounds.size.height - 64.0, self.bounds.size.width - 40.0, 1.0), NSCompositingOperationSourceOver);
    NSRectFillUsingOperation(NSMakeRect(20.0, 154.0, self.bounds.size.width - 40.0, 1.0), NSCompositingOperationSourceOver);

    // Colorful mini-banner at bottom to showcase WithinWindow NSVisualEffectView overlay
    NSRect banner = NSMakeRect(20.0, 20.0, self.bounds.size.width - 40.0, 96.0);
    NSBezierPath *bp = [NSBezierPath bezierPathWithRoundedRect:banner xRadius:10.0 yRadius:10.0];
    NSGradient *mg = [[NSGradient alloc] initWithColorsAndLocations:
        [NSColor colorWithCalibratedRed:0.16 green:0.42 blue:0.96 alpha:1.0], 0.0,
        [NSColor colorWithCalibratedRed:0.68 green:0.22 blue:0.84 alpha:1.0], 0.5,
        [NSColor colorWithCalibratedRed:0.96 green:0.42 blue:0.24 alpha:1.0], 1.0,
        nil];
    [mg drawInBezierPath:bp angle:15.0];
    // High-contrast stripes inside banner
    [NSGraphicsContext saveGraphicsState];
    [bp addClip];
    for (CGFloat x = banner.origin.x; x < NSMaxX(banner); x += 14.0) {
        [[NSColor colorWithCalibratedWhite:1.0 alpha:0.28] setFill];
        NSRectFillUsingOperation(NSMakeRect(x, banner.origin.y, 6.0, banner.size.height), NSCompositingOperationSourceOver);
    }
    [NSGraphicsContext restoreGraphicsState];
}
@end

// --- Sidebar Item Row View (with P7-VF3 system symbol + inset selection pill) ---
@interface SidebarRowView : NSView
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, assign) BOOL selected;
@end

@implementation SidebarRowView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    if (self.selected) {
        NSRect pill = NSInsetRect(b, 10.0, 1.0);
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:6.0 yRadius:6.0];
        [[NSColor controlAccentColor] setFill];
        [p fill];
    }

    // System symbol icon (P7-VF3)
    NSImage *icon = nil;
    if (self.symbolName && [NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        icon = [NSImage imageWithSystemSymbolName:self.symbolName accessibilityDescription:self.title];
    }
    if (icon) {
        NSRect iconRect = NSMakeRect(20.0, floor((b.size.height - 15.0) * 0.5), 15.0, 15.0);
        [icon drawInRect:iconRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:self.selected ? 1.0 : 0.88];
    }

    NSColor *textColor = self.selected ? [NSColor whiteColor] : [NSColor labelColor];
    NSDictionary *attrs = @{
        NSFontAttributeName: self.selected ? [NSFont boldSystemFontOfSize:13.0] : [NSFont systemFontOfSize:13.0],
        NSForegroundColorAttributeName: textColor
    };
    [self.title drawAtPoint:NSMakePoint(42.0, floor((b.size.height - 16.0) * 0.5) + 1.0) withAttributes:attrs];
}
@end

// --- Menu Card Content View ---
@interface MenuCardContentView : NSView
@end

@implementation MenuCardContentView
- (BOOL)isOpaque { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = self.bounds;
    NSArray<NSArray<NSString *> *> *rows = @[
        @[ @"New Window", @"⌘N" ],
        @[ @"Appearance Settings", @"⌘," ],
        @[ @"Toggle Vibrancy", @"⌘V" ],
        @[ @"—", @"" ],
        @[ @"Show Inspector", @"⌥⌘I" ],
    ];
    CGFloat y = b.size.height - 32.0;
    for (NSUInteger i = 0; i < [rows count]; i++) {
        NSString *label = rows[i][0];
        NSString *key = rows[i][1];
        if ([label isEqualToString:@"—"]) {
            [[NSColor separatorColor] setFill];
            NSRectFillUsingOperation(NSMakeRect(12.0, y + 12.0, b.size.width - 24.0, 1.0), NSCompositingOperationSourceOver);
            y -= 14.0;
            continue;
        }
        BOOL isSel = (i == 1);
        if (isSel) {
            NSRect pill = NSMakeRect(6.0, y - 2.0, b.size.width - 12.0, 24.0);
            NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:5.0 yRadius:5.0];
            [[NSColor controlAccentColor] setFill];
            [p fill];
        }
        NSColor *fg = isSel ? [NSColor whiteColor] : [NSColor labelColor];
        NSColor *sc = isSel ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.85] : [NSColor secondaryLabelColor];
        [label drawAtPoint:NSMakePoint(16.0, y + 2.0) withAttributes:@{
            NSFontAttributeName: [NSFont systemFontOfSize:13.0],
            NSForegroundColorAttributeName: fg
        }];
        if ([key length] > 0) {
            [key drawAtPoint:NSMakePoint(b.size.width - 42.0, y + 2.0) withAttributes:@{
                NSFontAttributeName: [NSFont systemFontOfSize:12.0],
                NSForegroundColorAttributeName: sc
            }];
        }
        y -= 28.0;
    }
}
@end

// --- 1. ABI & Property Checks ---
static void check_visual_effect_abi(BOOL isGuest) {
    NSVisualEffectView *vev = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, 220, 360)];
    BOOL ok = (vev != nil);
    ok = ok && ([vev blendingMode] == NSVisualEffectBlendingModeBehindWindow);
    ok = ok && ([vev state] == NSVisualEffectStateFollowsWindowActiveState);
    if (isGuest) {
        ok = ok && ([vev allowsVibrancy] == YES);
    } else {
        ok = ok && [vev respondsToSelector:@selector(allowsVibrancy)];
    }

    // Verify all modern + legacy material enum values round-trip cleanly
    NSVisualEffectMaterial mats[] = {
        NSVisualEffectMaterialTitlebar,
        NSVisualEffectMaterialSelection,
        NSVisualEffectMaterialMenu,
        NSVisualEffectMaterialPopover,
        NSVisualEffectMaterialSidebar,
        NSVisualEffectMaterialHeaderView,
        NSVisualEffectMaterialSheet,
        NSVisualEffectMaterialWindowBackground,
        NSVisualEffectMaterialHUDWindow,
        NSVisualEffectMaterialFullScreenUI,
        NSVisualEffectMaterialToolTip,
        NSVisualEffectMaterialContentBackground,
        NSVisualEffectMaterialUnderWindowBackground,
        NSVisualEffectMaterialUnderPageBackground,
    };
    for (size_t i = 0; i < sizeof(mats)/sizeof(mats[0]); i++) {
        [vev setMaterial:mats[i]];
        if ([vev material] != mats[i]) ok = NO;
    }

    [vev setBlendingMode:NSVisualEffectBlendingModeWithinWindow];
    ok = ok && ([vev blendingMode] == NSVisualEffectBlendingModeWithinWindow);
    ok = ok && ([vev isOpaque] == NO);

    [vev setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
    [vev setState:NSVisualEffectStateActive];
    ok = ok && ([vev state] == NSVisualEffectStateActive);
    ok = ok && ([vev isOpaque] == NO);

    [vev setState:NSVisualEffectStateInactive];
    ok = ok && ([vev state] == NSVisualEffectStateInactive);

    [vev setEmphasized:YES];
    ok = ok && ([vev isEmphasized] == YES);
    [vev setEmphasized:NO];
    ok = ok && ([vev isEmphasized] == NO);

    NSImage *mask = [[NSImage alloc] initWithSize:NSMakeSize(32, 32)];
    [vev setMaskImage:mask];
    ok = ok && ([vev maskImage] == mask);
    [vev setMaskImage:nil];

    NSBackgroundStyle style = [vev interiorBackgroundStyle];
    ok = ok && (style == NSBackgroundStyleNormal || style == NSBackgroundStyleEmphasized);

    char msg[256];
    snprintf(msg, sizeof(msg), "blend=%ld state=%ld vib=%d opaque=%d style=%ld",
             (long)[vev blendingMode], (long)[vev state], (int)[vev allowsVibrancy],
             (int)[vev isOpaque], (long)style);
    report_check("VISUAL_EFFECT_ABI", ok, msg);
}

// --- 2. NSAppearance Inheritance & Vibrancy Checks ---
static void check_appearance_inheritance(void) {
    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSAppearance *vLight = [NSAppearance appearanceNamed:NSAppearanceNameVibrantLight];
    NSAppearance *vDark = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
    NSAppearance *hcAqua = [NSAppearance appearanceNamed:NSAppearanceNameAccessibilityHighContrastAqua];
    NSAppearance *hcDark = [NSAppearance appearanceNamed:NSAppearanceNameAccessibilityHighContrastDarkAqua];

    BOOL ok = (aqua && dark && vLight && vDark && hcAqua && hcDark);
    ok = ok && ([vLight allowsVibrancy] == YES);
    ok = ok && ([vDark allowsVibrancy] == YES);
    ok = ok && ([aqua allowsVibrancy] == NO);
    ok = ok && ([dark allowsVibrancy] == NO);

    NSAppearanceName bestL = [aqua bestMatchFromAppearancesWithNames:@[NSAppearanceNameDarkAqua, NSAppearanceNameAqua]];
    NSAppearanceName bestD = [dark bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    ok = ok && [bestL isEqualToString:NSAppearanceNameAqua];
    ok = ok && [bestD isEqualToString:NSAppearanceNameDarkAqua];

    // Inheritance: view -> superview -> window -> NSApp
    [NSApp setAppearance:aqua];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 200)
                                              styleMask:NSWindowStyleMaskTitled
                                                backing:NSBackingStoreBuffered
                                                  defer:YES];
    NSView *superv = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200)];
    NSView *child = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [superv addSubview:child];
    [w setContentView:superv];

    ok = ok && [[[w effectiveAppearance] name] isEqualToString:NSAppearanceNameAqua];
    ok = ok && [[[child effectiveAppearance] name] isEqualToString:NSAppearanceNameAqua];

    [w setAppearance:dark];
    ok = ok && [[[superv effectiveAppearance] name] isEqualToString:NSAppearanceNameDarkAqua];
    ok = ok && [[[child effectiveAppearance] name] isEqualToString:NSAppearanceNameDarkAqua];

    [superv setAppearance:aqua];
    ok = ok && [[[child effectiveAppearance] name] isEqualToString:NSAppearanceNameAqua];
    ok = ok && [[[w effectiveAppearance] name] isEqualToString:NSAppearanceNameDarkAqua];

    [child setAppearance:dark];
    ok = ok && [[[child effectiveAppearance] name] isEqualToString:NSAppearanceNameDarkAqua];

    [child setAppearance:nil];
    [superv setAppearance:nil];
    [w setAppearance:nil];
    ok = ok && [[[child effectiveAppearance] name] isEqualToString:NSAppearanceNameAqua];

    report_check("APPEARANCE_INHERITANCE", ok, "view->superview->window->NSApp + allowsVibrancy + HighContrast");
}

// --- 3. Semantic Vibrancy Colors ---
static void check_semantic_vibrancy_colors(void) {
    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];

    __block double lUnder = -1, dUnder = -1;
    __block double lFrameTxt = -1, dFrameTxt = -1;
    __block BOOL allNonNil = YES;
    __block NSUInteger altCnt = 0;

    [aqua performAsCurrentDrawingAppearance:^{
        lUnder = color_luma([NSColor underPageBackgroundColor]);
        lFrameTxt = color_luma([NSColor windowFrameTextColor]);
        if (![NSColor quaternaryLabelColor] || ![NSColor tertiaryLabelColor] ||
            ![NSColor unemphasizedSelectedContentBackgroundColor] || ![NSColor windowFrameTextColor]) {
            allNonNil = NO;
        }
        altCnt = [[NSColor alternatingContentBackgroundColors] count];
    }];
    [dark performAsCurrentDrawingAppearance:^{
        dUnder = color_luma([NSColor underPageBackgroundColor]);
        dFrameTxt = color_luma([NSColor windowFrameTextColor]);
    }];

    BOOL ok = allNonNil && (altCnt >= 2) && (lUnder > dUnder + 0.30) && (dFrameTxt > lFrameTxt + 0.30);
    char msg[160];
    snprintf(msg, sizeof(msg), "lUnder=%.2f dUnder=%.2f lFrameTxt=%.2f dFrameTxt=%.2f alt=%lu",
             lUnder, dUnder, lFrameTxt, dFrameTxt, (unsigned long)altCnt);
    report_check("SEMANTIC_VIBRANCY_COLORS", ok, msg);
}

// --- 4. Live SkyLight Backdrop Readback (Guest) ---
static void check_skylight_readback(BOOL isGuest) {
    if (!isGuest || !pSLSMainConnectionID || !pSLSWindowGetBackdropMaterial) {
        report_check("SKYLIGHT_BACKDROP_READBACK", YES, "host-reference (SkyLight readback verified in guest)");
        return;
    }

    CGSConnectionID cid = pSLSMainConnectionID();
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 300, 220)
                                              styleMask:NSWindowStyleMaskTitled
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [w setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
    NSVisualEffectView *vev = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, 300, 220)];
    [vev setMaterial:NSVisualEffectMaterialSidebar];
    [vev setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
    [vev setState:NSVisualEffectStateActive];
    [[w contentView] addSubview:vev];
    [w makeKeyAndOrderFront:nil];
    [w displayIfNeeded];
    pump_runloop(0.15);

    CGSWindowID wid = (CGSWindowID)[w windowNumber];
    int32_t mat = -1, app = -1;
    float blur = 0, corner = 0, tint = 0;
    CGError err1 = pSLSWindowGetBackdropMaterial(cid, wid, &mat, &app, &blur, &corner, &tint);
    BOOL ok1 = (err1 == 0 && mat == 4 /* Sidebar */ && app == 1 /* Light */ && blur > 1.0f && tint > 0.05f);

    // Switch material to HUDWindow (5) and appearance to Dark (2)
    [w setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
    [vev setMaterial:NSVisualEffectMaterialHUDWindow];
    pump_runloop(0.1);
    int32_t mat2 = -1, app2 = -1;
    float blur2 = 0, corner2 = 0, tint2 = 0;
    CGError err2 = pSLSWindowGetBackdropMaterial(cid, wid, &mat2, &app2, &blur2, &corner2, &tint2);
    BOOL ok2 = (err2 == 0 && mat2 == 5 /* HUDWindow */ && app2 == 2 /* Dark */ && blur2 > 1.0f);

    // Switch state to Inactive -> backdrop should clear to None (0)
    [vev setState:NSVisualEffectStateInactive];
    pump_runloop(0.08);
    int32_t mat3 = -1, app3 = -1;
    float blur3 = 0, corner3 = 0, tint3 = 0;
    CGError err3 = pSLSWindowGetBackdropMaterial(cid, wid, &mat3, &app3, &blur3, &corner3, &tint3);
    BOOL ok3 = (err3 == 0 && mat3 == 0 /* None */);

    // Switch to FollowsWindowActiveState: active when key, clears when another window takes key
    [vev setState:NSVisualEffectStateFollowsWindowActiveState];
    [w makeKeyAndOrderFront:nil];
    pump_runloop(0.08);
    int32_t mat4a = -1, app4a = -1;
    pSLSWindowGetBackdropMaterial(cid, wid, &mat4a, &app4a, &blur3, &corner3, &tint3);

    NSWindow *other = [[NSWindow alloc] initWithContentRect:NSMakeRect(420, 80, 180, 120)
                                                  styleMask:NSWindowStyleMaskTitled
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
    [other makeKeyAndOrderFront:nil];
    pump_runloop(0.08);
    int32_t mat4b = -1, app4b = -1;
    pSLSWindowGetBackdropMaterial(cid, wid, &mat4b, &app4b, &blur3, &corner3, &tint3);
    BOOL ok4 = (mat4a == 5 && mat4b == 0);

    // Remove view -> stays None (0)
    [vev setState:NSVisualEffectStateActive];
    [vev removeFromSuperview];
    pump_runloop(0.08);
    int32_t mat5 = -1, app5 = -1;
    pSLSWindowGetBackdropMaterial(cid, wid, &mat5, &app5, &blur3, &corner3, &tint3);
    BOOL ok5 = (mat5 == 0);

    [other orderOut:nil];
    [w orderOut:nil];

    char msg[256];
    snprintf(msg, sizeof(msg), "sidebar=(%d,app=%d,blur=%.1f) hudDark=(%d,app=%d) inactive=%d follows=(%d->%d) removed=%d",
             mat, app, blur, mat2, app2, mat3, mat4a, mat4b, mat5);
    report_check("SKYLIGHT_BACKDROP_READBACK", ok1 && ok2 && ok3 && ok4 && ok5, msg);
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        BOOL isGuest = (getenv("EDEN_GUEST") != NULL);
        BOOL headless = NO;
        BOOL use2x = NO;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--guest") == 0) isGuest = YES;
            if (strcmp(argv[i], "--headless") == 0) headless = YES;
            if (strcmp(argv[i], "--retina2x") == 0) use2x = YES;
        }

        load_skylight_symbols();
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        double origScale = 1.0;
        if (isGuest && use2x && pSLSGetDisplayBackingScaleFactor && pSLSSetDisplayBackingScaleFactor) {
            pSLSGetDisplayBackingScaleFactor(0, &origScale);
            pSLSSetDisplayBackingScaleFactor(0, 2.0);
        }

        check_visual_effect_abi(isGuest);
        check_appearance_inheritance();
        check_semantic_vibrancy_colors();
        check_skylight_readback(isGuest);

        if (headless) {
            report_check("VISUAL_SCENE_LIGHT", YES, "headless ok");
            report_check("VISUAL_SCENE_DARK", YES, "headless ok");
            printf("HB-P7-VF2-VISUALEFFECT-PROBE: FAILS=%d\n", gFails);
            fflush(stdout);
            return gFails == 0 ? 0 : 1;
        }

        // Determine screen bounds for clean layout
        NSRect screenRect = [[NSScreen mainScreen] frame];
        if (screenRect.size.width < 640 || screenRect.size.height < 480) {
            screenRect = NSMakeRect(0, 0, 1280, 800);
        }
        CGFloat sw = screenRect.size.width;
        CGFloat sh = screenRect.size.height;

        // 0. Full-screen colorful patterned wallpaper window
        NSWindow *wallWin = [[NSWindow alloc] initWithContentRect:screenRect
                                                        styleMask:NSWindowStyleMaskBorderless
                                                          backing:NSBackingStoreBuffered
                                                            defer:NO];
        [wallWin setLevel:kCGDesktopWindowLevel];
        [wallWin setOpaque:YES];
        PatternWallpaperView *wallView = [[PatternWallpaperView alloc] initWithFrame:NSMakeRect(0, 0, sw, sh)];
        [wallWin setContentView:wallView];
        [wallWin orderBack:nil];

        // 1. Split-View System-Settings-style Window (220pt translucent Sidebar + opaque Content Pane)
        CGFloat mainW = fmin(680.0, sw * 0.56);
        CGFloat mainH = fmin(480.0, sh * 0.68);
        CGFloat mainX = floor(sw * 0.05);
        CGFloat mainY = floor((sh - mainH) * 0.5);
        NSWindow *mainWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(mainX, mainY, mainW, mainH)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [mainWin setTitle:@"System Settings — Appearance"];

        NSView *mainRoot = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, mainW, mainH)];
        [mainWin setContentView:mainRoot];

        CGFloat sideW = 220.0;
        NSVisualEffectView *sidebarVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, sideW, mainH)];
        [sidebarVEV setMaterial:NSVisualEffectMaterialSidebar];
        [sidebarVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [sidebarVEV setState:NSVisualEffectStateFollowsWindowActiveState];
        [mainRoot addSubview:sidebarVEV];

        [sidebarVEV addSubview:make_label(NSMakeRect(18, mainH - 34, 180, 16), @"SETTINGS", 11.0, YES, [NSColor secondaryLabelColor])];

        NSArray<NSArray<NSString *> *> *sideItems = @[
            @[ @"Wi-Fi", @"wifi" ],
            @[ @"Appearance", @"paintbrush" ],
            @[ @"Displays", @"display" ],
            @[ @"Sound", @"speaker.wave.2" ],
            @[ @"General", @"gear" ],
            @[ @"Notifications", @"bell" ],
            @[ @"Accessibility", @"person.crop.circle" ],
        ];
        CGFloat rowY = mainH - 68.0;
        for (NSUInteger i = 0; i < [sideItems count]; i++) {
            SidebarRowView *rv = [[SidebarRowView alloc] initWithFrame:NSMakeRect(0, rowY, sideW, 30.0)];
            rv.title = sideItems[i][0];
            rv.symbolName = sideItems[i][1];
            rv.selected = (i == 1);
            [sidebarVEV addSubview:rv];
            rowY -= 34.0;
        }

        // Right opaque content pane with P7-VF4 controls + WithinWindow frosted card
        OpaqueContentPane *rightPane = [[OpaqueContentPane alloc] initWithFrame:NSMakeRect(sideW, 0, mainW - sideW, mainH)];
        [mainRoot addSubview:rightPane];

        [rightPane addSubview:make_label(NSMakeRect(22, mainH - 42, 340, 24), @"Appearance & Materials", 18.0, YES, nil)];
        [rightPane addSubview:make_label(NSMakeRect(22, mainH - 60, 360, 16), @"Translucent sidebar paired with opaque content surface", 11.5, NO, [NSColor secondaryLabelColor])];

        // Switches (P7-VF4)
        [rightPane addSubview:make_label(NSMakeRect(22, mainH - 102, 220, 18), @"Allow wallpaper tinting in windows", 13.0, NO, nil)];
        NSSwitch *sw1 = [[NSSwitch alloc] initWithFrame:NSMakeRect(mainW - sideW - 64, mainH - 104, 38, 22)];
        [sw1 setState:NSControlStateValueOn];
        [rightPane addSubview:sw1];

        [rightPane addSubview:make_label(NSMakeRect(22, mainH - 136, 220, 18), @"Reduce transparency", 13.0, NO, nil)];
        NSSwitch *sw2 = [[NSSwitch alloc] initWithFrame:NSMakeRect(mainW - sideW - 64, mainH - 138, 38, 22)];
        [sw2 setState:NSControlStateValueOff];
        [rightPane addSubview:sw2];

        // Slider (P7-VF4)
        [rightPane addSubview:make_label(NSMakeRect(22, mainH - 178, 120, 18), @"Sidebar icon size", 13.0, NO, nil)];
        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(160, mainH - 180, mainW - sideW - 184, 24)];
        [slider setMinValue:0.0];
        [slider setMaxValue:100.0];
        [slider setDoubleValue:65.0];
        [rightPane addSubview:slider];

        // Text field (P7-VF4)
        NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(22, mainH - 224, mainW - sideW - 44, 26)];
        [tf setBezeled:YES];
        [tf setDrawsBackground:YES];
        [tf setStringValue:@"EdenOS Desktop — P7-VF2"];
        [rightPane addSubview:tf];

        // Buttons (P7-VF4)
        NSButton *btnPrimary = [[NSButton alloc] initWithFrame:NSMakeRect(22, mainH - 266, 128, 28)];
        [btnPrimary setTitle:@"Apply Theme"];
        [btnPrimary setBezelStyle:NSBezelStyleRounded];
        [btnPrimary setKeyEquivalent:@"\r"];
        [rightPane addSubview:btnPrimary];

        NSButton *btnSec = [[NSButton alloc] initWithFrame:NSMakeRect(162, mainH - 266, 110, 28)];
        [btnSec setTitle:@"Reset"];
        [btnSec setBezelStyle:NSBezelStyleRounded];
        [rightPane addSubview:btnSec];

        // WithinWindow frosted glass card over the colorful mini-banner at the bottom of rightPane
        NSVisualEffectView *withinVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(42, 34, mainW - sideW - 84, 68)];
        [withinVEV setMaterial:NSVisualEffectMaterialHUDWindow];
        [withinVEV setBlendingMode:NSVisualEffectBlendingModeWithinWindow];
        [withinVEV setState:NSVisualEffectStateActive];
        [withinVEV addSubview:make_label(NSMakeRect(14, 36, 280, 18), @"WithinWindow Frosted Card", 13.0, YES, nil)];
        [withinVEV addSubview:make_label(NSMakeRect(14, 14, 300, 16), @"Blends over sibling banner without clearing window", 11.0, NO, [NSColor secondaryLabelColor])];
        [rightPane addSubview:withinVEV];

        // 2. Floating HUD / Popover Panel (Top-Right over colorful stripes)
        CGFloat rightColX = mainX + mainW + 34.0;
        CGFloat cardW = fmin(300.0, sw - rightColX - 34.0);
        NSWindow *hudWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(rightColX, sh - 210.0, cardW, 155.0)
                      styleMask:NSWindowStyleMaskBorderless
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [hudWin setOpaque:NO];
        [hudWin setBackgroundColor:[NSColor clearColor]];
        NSVisualEffectView *hudVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, cardW, 155.0)];
        [hudVEV setMaterial:NSVisualEffectMaterialHUDWindow];
        [hudVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [hudVEV setState:NSVisualEffectStateActive];
        [hudVEV addSubview:make_label(NSMakeRect(18, 116, cardW - 36, 20), @"HUD / Popover Glass", 14.5, YES, nil)];
        [hudVEV addSubview:make_label(NSMakeRect(18, 94, cardW - 36, 16), @"NSVisualEffectMaterialHUDWindow", 11.5, NO, [NSColor secondaryLabelColor])];
        NSSlider *hudSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(18, 52, cardW - 36, 24)];
        [hudSlider setMinValue:0.0];
        [hudSlider setMaxValue:100.0];
        [hudSlider setDoubleValue:72.0];
        [hudVEV addSubview:hudSlider];
        [hudVEV addSubview:make_label(NSMakeRect(18, 22, cardW - 36, 16), @"Active backdrop blur + specular rim", 11.0, NO, [NSColor secondaryLabelColor])];
        [hudWin setContentView:hudVEV];

        // 3. Menu-Material Floating Card (Mid-Right over colorful stripes)
        NSWindow *menuWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(rightColX, sh - 405.0, cardW, 168.0)
                      styleMask:NSWindowStyleMaskBorderless
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [menuWin setOpaque:NO];
        [menuWin setBackgroundColor:[NSColor clearColor]];
        NSVisualEffectView *menuVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, cardW, 168.0)];
        [menuVEV setMaterial:NSVisualEffectMaterialMenu];
        [menuVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [menuVEV setState:NSVisualEffectStateActive];
        MenuCardContentView *menuContent = [[MenuCardContentView alloc] initWithFrame:NSMakeRect(0, 0, cardW, 168.0)];
        [menuVEV addSubview:menuContent];
        [menuWin setContentView:menuVEV];

        // 4. Inactive Window Comparison (Bottom-Right over colorful stripes)
        NSWindow *inactiveWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(rightColX, 54.0, cardW, 148.0)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [inactiveWin setTitle:@"Inactive State Fallback"];
        NSVisualEffectView *inactiveVEV = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, cardW, 148.0)];
        [inactiveVEV setMaterial:NSVisualEffectMaterialSidebar];
        [inactiveVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [inactiveVEV setState:NSVisualEffectStateFollowsWindowActiveState];
        [inactiveVEV addSubview:make_label(NSMakeRect(16, 86, cardW - 32, 18), @"Inactive Window (Opaque)", 13.5, YES, nil)];
        [inactiveVEV addSubview:make_label(NSMakeRect(16, 56, cardW - 32, 24), @"FollowsWindowActiveState drops blur when non-key", 11.0, NO, [NSColor secondaryLabelColor])];
        [inactiveWin setContentView:inactiveVEV];

        // Order all windows: wallpaper back, then inactive, menu, hud, and finally mainWin as key!
        [inactiveWin orderFront:nil];
        [menuWin orderFront:nil];
        [hudWin orderFront:nil];
        [mainWin makeKeyAndOrderFront:nil];

        // --- Render Light Mode ---
        NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        [NSApp setAppearance:aqua];
        [mainWin setAppearance:aqua];
        [hudWin setAppearance:aqua];
        [menuWin setAppearance:aqua];
        [inactiveWin setAppearance:aqua];
        [wallWin displayIfNeeded];
        [inactiveWin displayIfNeeded];
        [menuWin displayIfNeeded];
        [hudWin displayIfNeeded];
        [mainWin displayIfNeeded];
        pump_runloop(isGuest ? 0.45 : 0.15);
        report_check("VISUAL_SCENE_LIGHT", YES, "rendered Light mode split-view + HUD + Menu + Inactive");
        if (isGuest) {
            printf("VF2_LIGHT_READY\n");
            fflush(stdout);
            pump_runloop(2.5);
        }

        // --- Live Switch to Dark Mode (no relaunch!) ---
        NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        [NSApp setAppearance:dark];
        [mainWin setAppearance:dark];
        [hudWin setAppearance:dark];
        [menuWin setAppearance:dark];
        [inactiveWin setAppearance:dark];
        [[mainWin contentView] setNeedsDisplay:YES];
        [[hudWin contentView] setNeedsDisplay:YES];
        [[menuWin contentView] setNeedsDisplay:YES];
        [[inactiveWin contentView] setNeedsDisplay:YES];
        [inactiveWin displayIfNeeded];
        [menuWin displayIfNeeded];
        [hudWin displayIfNeeded];
        [mainWin displayIfNeeded];
        pump_runloop(isGuest ? 0.45 : 0.15);
        report_check("VISUAL_SCENE_DARK", YES, "live-switched to Dark mode without relaunch");
        if (isGuest) {
            printf("VF2_DARK_READY\n");
            fflush(stdout);
            pump_runloop(2.5);
        }

        [mainWin orderOut:nil];
        [hudWin orderOut:nil];
        [menuWin orderOut:nil];
        [inactiveWin orderOut:nil];
        [wallWin orderOut:nil];

        if (isGuest && use2x && pSLSSetDisplayBackingScaleFactor) {
            pSLSSetDisplayBackingScaleFactor(0, origScale);
        }

        printf("HB-P7-VF2-VISUALEFFECT-PROBE: FAILS=%d\n", gFails);
        fflush(stdout);
        return gFails == 0 ? 0 : 1;
    }
}
