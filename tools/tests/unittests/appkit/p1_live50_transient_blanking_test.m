// SPDX-License-Identifier: MPL-2.0
// p1_live50_transient_blanking_test.m
// Unit + AppKit backing-surface verification probe for P1-LIVE-50 (QA-105):
//   - _appkit_window_copy_staging_pixels bounds, stride & pixel integrity
//   - Offscreen staging surface isolation (live IOSurface untouched until flushWindow)
//   - Partial titlebar-only invalidation (_needsFullDisplay == NO) preserves body pixels
//   - Focus loss/regain (become/resign Key/Main) & setTitle: never wipe body pixels
//   - Cold-launch makeKeyAndOrderFront: paints & flushes without pointer input
//   - Per-instance NSThemeFrame hover state never triggers full-frame invalidation

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import <objc/runtime.h>
#import <stdint.h>
#import <stdio.h>
#import <string.h>

extern BOOL _appkit_window_copy_staging_pixels(const void *srcBytes, size_t srcWidth,
                                               size_t srcHeight, size_t srcBytesPerRow,
                                               void *dstBytes, size_t dstWidth, size_t dstHeight,
                                               size_t dstBytesPerRow);

@interface NSWindow (P1Live50Private)
- (BOOL)_isIOSurfaceAttached;
- (CGContextRef)cgContext;
@end

@interface NSView (P1Live50Private)
- (BOOL)_needsFullDisplay;
@end

@interface P1Live50BodyView : NSView {
    NSColor *_fillColor;
    int _drawCount;
    int _fullBodyDrawCount;
}
- (id)initWithFrame:(NSRect)frame color:(NSColor *)color;
- (int)drawCount;
- (int)fullBodyDrawCount;
- (void)resetDrawCount;
@end

@implementation P1Live50BodyView

- (id)initWithFrame:(NSRect)frame color:(NSColor *)color {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _fillColor = [color retain];
        _drawCount = 0;
        _fullBodyDrawCount = 0;
    }
    return self;
}

- (void)dealloc {
    [_fillColor release];
    [super dealloc];
}

- (BOOL)isOpaque {
    return YES;
}

- (int)drawCount {
    return _drawCount;
}

- (int)fullBodyDrawCount {
    return _fullBodyDrawCount;
}

- (void)resetDrawCount {
    _drawCount = 0;
    _fullBodyDrawCount = 0;
}

- (void)drawRect:(NSRect)dirtyRect {
    _drawCount++;
    if (dirtyRect.size.height >= NSHeight([self bounds]) * 0.5)
        _fullBodyDrawCount++;
    [_fillColor setFill];
    NSRectFill(dirtyRect);
}

@end

@interface P1Live50AppearanceView : NSView {
    int _changeCount;
    int _drawCount;
}
- (int)changeCount;
- (int)drawCount;
@end

@implementation P1Live50AppearanceView

- (BOOL)isOpaque {
    return YES;
}

- (int)changeCount {
    return _changeCount;
}

- (int)drawCount {
    return _drawCount;
}

- (void)viewDidChangeEffectiveAppearance {
    _changeCount++;
}

- (void)drawRect:(NSRect)dirtyRect {
    _drawCount++;
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);
}

@end

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, BOOL cond, const char *detail) {
    if (cond) {
        g_pass++;
        printf("PASS: %s\n", name);
    } else {
        g_fail++;
        printf("FAIL: %s (%s)\n", name, detail ? detail : "condition false");
    }
    fflush(stdout);
}

static void *get_window_ivar_ptr(NSWindow *win, const char *ivarName) {
    Ivar iv = class_getInstanceVariable([NSWindow class], ivarName);
    if (iv == NULL)
        return NULL;
    uint8_t *base = (uint8_t *)win + ivar_getOffset(iv);
    void *val = NULL;
    memcpy(&val, base, sizeof(val));
    return val;
}

static uint32_t sample_iosurface_center_pixel(NSWindow *win, BOOL *outValid) {
    if (outValid != NULL)
        *outValid = NO;
    IOSurfaceRef surf = (IOSurfaceRef)get_window_ivar_ptr(win, "_ioSurface");
    if (surf == NULL)
        return 0;
    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return 0;
    size_t w = IOSurfaceGetWidth(surf);
    size_t h = IOSurfaceGetHeight(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
    uint32_t px = 0;
    if (base != NULL && w > 4 && h > 4 && bpr >= w * 4) {
        size_t cx = w / 2;
        size_t cy = h / 2;
        memcpy(&px, base + cy * bpr + cx * 4, sizeof(px));
        if (outValid != NULL)
            *outValid = YES;
    }
    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    return px;
}

static BOOL pixel_matches_rgb(uint32_t bgra, uint8_t expR, uint8_t expG, uint8_t expB) {
    uint8_t b = (uint8_t)(bgra & 0xFF);
    uint8_t g = (uint8_t)((bgra >> 8) & 0xFF);
    uint8_t r = (uint8_t)((bgra >> 16) & 0xFF);
    uint8_t a = (uint8_t)((bgra >> 24) & 0xFF);
    int dr = abs((int)r - (int)expR);
    int dg = abs((int)g - (int)expG);
    int db = abs((int)b - (int)expB);
    return a >= 250 && dr <= 4 && dg <= 4 && db <= 4;
}

static void test_staging_copy_helper(void) {
    uint32_t src[4] = {0xFF112233u, 0xFF445566u, 0xFF778899u, 0xFFAABBCCu};
    uint32_t dst[4] = {0, 0, 0, 0};

    BOOL ok1 = _appkit_window_copy_staging_pixels(src, 2, 2, 8, dst, 2, 2, 8);
    check("copy_helper_exact_stride", ok1 && memcmp(src, dst, sizeof(src)) == 0,
          "exact 2x2 copy mismatch");

    uint32_t srcPad[6] = {0xFF010203u, 0xFF040506u, 0xDEADBEEFu,
                          0xFF070809u, 0xFF0A0B0Cu, 0xCAFEBABEu};
    uint32_t dstPad[8] = {0};
    BOOL ok2 = _appkit_window_copy_staging_pixels(srcPad, 2, 2, 12, dstPad, 3, 2, 16);
    check("copy_helper_mismatched_stride",
          ok2 && dstPad[0] == 0xFF010203u && dstPad[1] == 0xFF040506u && dstPad[2] == 0u &&
              dstPad[4] == 0xFF070809u && dstPad[5] == 0xFF0A0B0Cu && dstPad[6] == 0u,
          "padded stride copy mismatch");

    uint32_t dstClamp[4] = {0};
    BOOL ok3 = _appkit_window_copy_staging_pixels(src, 2, 2, 8, dstClamp, 1, 2, 4);
    check("copy_helper_clamped_width",
          ok3 && dstClamp[0] == 0xFF112233u && dstClamp[1] == 0xFF778899u && dstClamp[2] == 0u,
          "clamped width copy mismatch");

    check("copy_helper_rejects_null_and_zero",
          !_appkit_window_copy_staging_pixels(NULL, 2, 2, 8, dst, 2, 2, 8) &&
              !_appkit_window_copy_staging_pixels(src, 2, 2, 8, NULL, 2, 2, 8) &&
              !_appkit_window_copy_staging_pixels(src, 0, 2, 8, dst, 2, 2, 8) &&
              !_appkit_window_copy_staging_pixels(src, 2, 2, 4, dst, 2, 2, 8),
          "invalid arguments were not rejected");
}

static void refresh_system_appearance(void) {
    SEL refresh = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refresh]) {
        ((void (*)(id, SEL))[NSAppearance methodForSelector:refresh])([NSAppearance class],
                                                                      refresh);
    }
}

static void set_system_dark(BOOL dark) {
    CFPreferencesSetAppValue(CFSTR("AppleInterfaceStyle"), dark ? CFSTR("Dark") : NULL,
                             kCFPreferencesAnyApplication);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    refresh_system_appearance();
}

static void test_appearance_set_transitions(void) {
    CFPropertyListRef orig =
        CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
    set_system_dark(NO);
    [NSApp setAppearance:nil];

    NSWindow *win =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 200, 120)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [win setReleasedWhenClosed:NO];
    P1Live50AppearanceView *view =
        [[P1Live50AppearanceView alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)];
    [win setContentView:view];
    [win makeKeyAndOrderFront:nil];
    [win display];
    [win flushWindow];

    BOOL valid0 = NO;
    uint32_t prev = sample_iosurface_center_pixel(win, &valid0);
    BOOL ok = valid0 && prev != 0;
    uint32_t pixels[3] = {0, 0, 0};
    int notified[3] = {0, 0, 0};
    int changed[3] = {0, 0, 0};
    NSAppearance *targets[3] = {
        [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua],
        [NSAppearance appearanceNamed:NSAppearanceNameAqua],
        nil,
    };
    for (int i = 0; i < 3; i++) {
        if (i == 2)
            set_system_dark(YES); /* make nil resolve to Dark, unlike explicit light */
        int beforeChanges = [view changeCount];
        [NSApp setAppearance:targets[i]];
        [win displayIfNeeded];
        [win flushWindow];
        BOOL valid = NO;
        pixels[i] = sample_iosurface_center_pixel(win, &valid);
        notified[i] = [view changeCount] > beforeChanges;
        changed[i] = valid && pixels[i] != prev;
        ok = ok && notified[i] && changed[i];
        prev = pixels[i];
    }

    char msg[192];
    snprintf(msg, sizeof(msg),
             "notified=[%d,%d,%d] changed=[%d,%d,%d] px=[0x%08x,0x%08x,0x%08x] draws=%d",
             notified[0], notified[1], notified[2], changed[0], changed[1], changed[2], pixels[0],
             pixels[1], pixels[2], [view drawCount]);
    check("appearance_set_dark_light_nil_notifies_and_repaints", ok, msg);

    [win orderOut:nil];
    [win close];
    [win release];
    [view release];

    CFPreferencesSetAppValue(CFSTR("AppleInterfaceStyle"), orig, kCFPreferencesAnyApplication);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    if (orig != NULL)
        CFRelease(orig);
    refresh_system_appearance();
    [NSApp setAppearance:nil];
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    [NSApplication sharedApplication];

    // 1. Pure C staging-pixel copy helper tests
    test_staging_copy_helper();

    // 2. Double-buffered staging isolation: drawing while flush is disabled must NOT
    //    touch the live IOSurface until flushWindow runs.
    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask |
                       NSResizableWindowMask;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 240)
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setTitle:@"P1-LIVE-50 Primary"];
    NSColor *blueColor = [NSColor colorWithCalibratedRed:(34.0 / 255.0)
                                                   green:(102.0 / 255.0)
                                                    blue:(204.0 / 255.0)
                                                   alpha:1.0];
    P1Live50BodyView *body = [[P1Live50BodyView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)
                                                               color:blueColor];
    [win setContentView:body];

    (void)[win cgContext];
    check("iosurface_not_prematurely_attached", ![win _isIOSurfaceAttached],
          "IOSurface was attached before first present");

    BOOL validBefore = NO;
    uint32_t pxBefore = sample_iosurface_center_pixel(win, &validBefore);
    check("iosurface_zero_before_present", validBefore && pxBefore == 0u,
          "IOSurface was non-zero before first present");

    // 3. Cold-launch makeKeyAndOrderFront: without any pointer input must paint and flush.
    [win makeKeyAndOrderFront:nil];
    BOOL validCold = NO;
    uint32_t pxCold = sample_iosurface_center_pixel(win, &validCold);
    char msg[128];
    snprintf(msg, sizeof(msg), "valid=%d px=0x%08x drawCount=%d viewsNeedDisplay=%d", validCold,
             pxCold, [body drawCount], [win viewsNeedDisplay]);
    check("cold_launch_paints_and_flushes_without_pointer",
          [win isVisible] && ![win viewsNeedDisplay] && [body drawCount] >= 1 && validCold &&
              pixel_matches_rgb(pxCold, 34, 102, 204),
          msg);

    // 4. Partial titlebar-only invalidation must set _needsFullDisplay == NO and preserve
    //    the painted body pixels without forcing a full-frame body redraw.
    NSView *bgView = (NSView *)get_window_ivar_ptr(win, "_backgroundView");
    check("background_view_present", bgView != nil, "_backgroundView is nil");

    if (bgView != nil) {
        [body resetDrawCount];
        NSRect bgBounds = [bgView bounds];
        NSRect titleStrip = NSMakeRect(0, NSMaxY(bgBounds) - 28.0, bgBounds.size.width, 28.0);
        [bgView setNeedsDisplayInRect:titleStrip];
        check("partial_invalidation_not_full_display",
              [bgView needsDisplay] && ![bgView _needsFullDisplay],
              "setNeedsDisplayInRect: unexpectedly marked _needsFullDisplay");

        [win displayIfNeeded];
        BOOL validPartial = NO;
        uint32_t pxPartial = sample_iosurface_center_pixel(win, &validPartial);
        snprintf(msg, sizeof(msg), "px=0x%08x bodyDrawCount=%d", pxPartial, [body drawCount]);
        check("titlebar_redraw_preserves_body_pixels",
              validPartial && pixel_matches_rgb(pxPartial, 34, 102, 204) && [body drawCount] == 0,
              msg);

        // 5. Focus loss/regain transitions must invalidate only titlebar (not full frame)
        //    and never wipe body pixels.
        [body resetDrawCount];
        [win resignKeyWindow];
        BOOL fullAfterResignKey = [bgView _needsFullDisplay];
        [win displayIfNeeded];
        BOOL validResignKey = NO;
        uint32_t pxResignKey = sample_iosurface_center_pixel(win, &validResignKey);

        [win resignMainWindow];
        BOOL fullAfterResignMain = [bgView _needsFullDisplay];
        [win displayIfNeeded];
        BOOL validResignMain = NO;
        uint32_t pxResignMain = sample_iosurface_center_pixel(win, &validResignMain);

        [win becomeKeyWindow];
        BOOL fullAfterBecomeKey = [bgView _needsFullDisplay];
        [win displayIfNeeded];
        BOOL validBecomeKey = NO;
        uint32_t pxBecomeKey = sample_iosurface_center_pixel(win, &validBecomeKey);

        [win becomeMainWindow];
        BOOL fullAfterBecomeMain = [bgView _needsFullDisplay];
        [win displayIfNeeded];
        BOOL validBecomeMain = NO;
        uint32_t pxBecomeMain = sample_iosurface_center_pixel(win, &validBecomeMain);

        snprintf(msg, sizeof(msg), "full=(%d,%d,%d,%d) px=(0x%08x,0x%08x,0x%08x,0x%08x)",
                 fullAfterResignKey, fullAfterResignMain, fullAfterBecomeKey, fullAfterBecomeMain,
                 pxResignKey, pxResignMain, pxBecomeKey, pxBecomeMain);
        check("focus_transitions_preserve_body_pixels",
              !fullAfterResignKey && !fullAfterResignMain && !fullAfterBecomeKey &&
                  !fullAfterBecomeMain && validResignKey &&
                  pixel_matches_rgb(pxResignKey, 34, 102, 204) && validResignMain &&
                  pixel_matches_rgb(pxResignMain, 34, 102, 204) && validBecomeKey &&
                  pixel_matches_rgb(pxBecomeKey, 34, 102, 204) && validBecomeMain &&
                  pixel_matches_rgb(pxBecomeMain, 34, 102, 204),
              msg);

        // 5b. Staging isolation: drawing a white clear while flush is disabled must NOT
        //     blank the live IOSurface until flushWindow runs.
        [win disableFlushWindow];
        CGContextRef ctx = [win cgContext];
        CGContextSaveGState(ctx);
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, 0, 320, 240));
        CGContextRestoreGState(ctx);
        BOOL validMidDraw = NO;
        uint32_t pxMidDraw = sample_iosurface_center_pixel(win, &validMidDraw);
        snprintf(msg, sizeof(msg), "valid=%d px=0x%08x", validMidDraw, pxMidDraw);
        check("staging_isolates_live_iosurface_during_draw",
              validMidDraw && pixel_matches_rgb(pxMidDraw, 34, 102, 204), msg);
        [body setNeedsDisplay:YES];
        [win enableFlushWindow];
        [win displayIfNeeded];

        // 6. setTitle: / _updatePlatformWindowTitle must not wipe body pixels.
        [body resetDrawCount];
        [win setTitle:@"P1-LIVE-50 Renamed"];
        BOOL fullAfterTitle = [bgView _needsFullDisplay];
        [win displayIfNeeded];
        BOOL validTitle = NO;
        uint32_t pxTitle = sample_iosurface_center_pixel(win, &validTitle);
        snprintf(msg, sizeof(msg), "full=%d fullBodyDraw=%d px=0x%08x", fullAfterTitle,
                 [body fullBodyDrawCount], pxTitle);
        check("title_update_preserves_body_pixels",
              !fullAfterTitle && [body fullBodyDrawCount] == 0 && validTitle &&
                  pixel_matches_rgb(pxTitle, 34, 102, 204),
              msg);

        // 7. Second window + per-instance NSThemeFrame hover state isolation.
        NSWindow *win2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(460, 100, 280, 200)
                                                     styleMask:style
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        [win2 setTitle:@"P1-LIVE-50 Secondary"];
        NSColor *greenColor = [NSColor colorWithCalibratedRed:(34.0 / 255.0)
                                                        green:(170.0 / 255.0)
                                                         blue:(68.0 / 255.0)
                                                        alpha:1.0];
        P1Live50BodyView *body2 = [[P1Live50BodyView alloc] initWithFrame:NSMakeRect(0, 0, 280, 200)
                                                                    color:greenColor];
        [win2 setContentView:body2];
        [win2 makeKeyAndOrderFront:nil];

        BOOL valid2 = NO;
        uint32_t px2 = sample_iosurface_center_pixel(win2, &valid2);
        snprintf(msg, sizeof(msg), "valid=%d px=0x%08x", valid2, px2);
        check("second_window_cold_launch_nonblank", valid2 && pixel_matches_rgb(px2, 34, 170, 68),
              msg);

        NSView *bgView2 = (NSView *)get_window_ivar_ptr(win2, "_backgroundView");
        if (bgView2 != nil) {
            NSRect b1 = [bgView bounds];
            NSRect b2 = [bgView2 bounds];
            (void)[bgView hitTest:NSMakePoint(20.0, NSMaxY(b1) - 16.0)];
            (void)[bgView2 hitTest:NSMakePoint(20.0, NSMaxY(b2) - 16.0)];
            check("theme_frame_hover_never_marks_full_display",
                  ![bgView _needsFullDisplay] && ![bgView2 _needsFullDisplay],
                  "hitTest: hover marked _needsFullDisplay");
            [win displayIfNeeded];
            [win2 displayIfNeeded];
            BOOL valid1AfterHover = NO;
            BOOL valid2AfterHover = NO;
            uint32_t px1AfterHover = sample_iosurface_center_pixel(win, &valid1AfterHover);
            uint32_t px2AfterHover = sample_iosurface_center_pixel(win2, &valid2AfterHover);
            check("theme_frame_hover_preserves_both_windows",
                  valid1AfterHover && pixel_matches_rgb(px1AfterHover, 34, 102, 204) &&
                      valid2AfterHover && pixel_matches_rgb(px2AfterHover, 34, 170, 68),
                  "body pixel corrupted after hover hitTest");
        }

        [win2 orderOut:nil];
        [body2 release];
        [win2 release];
    }

    [win orderOut:nil];
    [body release];
    [win release];

    test_appearance_set_transitions();

    printf("PASSES=%d\n", g_pass);
    printf("FAILS=%d\n", g_fail);
    printf("P1-LIVE-50-TRANSIENT-BLANKING-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fail == 0 ? 0 : 1;
}
