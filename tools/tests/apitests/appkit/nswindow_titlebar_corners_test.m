// SPDX-License-Identifier: MPL-2.0
// nswindow_titlebar_corners_test.m
// Found by ticket P2-LIVE-84 (and APP-SUBLIME-TEXT-12).
// Stock-SDK AppKit probe for APPKIT-TITLEBAR-CORNERS:
//   Exercises three titled, non-borderless window geometries:
//     - --mode normal       : plain titled NSWindow (400x300) at NSNormalWindowLevel
//     - --mode status-panel : titled NSPanel (400x300) at NSStatusWindowLevel (>= 20)
//     - --mode full-display : titled NSWindow whose frame equals [screen frame]
//   Verifies window creation, styleMask, level, frame, and (when --check-backing
//   is passed) renders the window's theme frame into a zero-initialized bitmap
//   to verify that normal windows have transparent outer corners while full-display
//   windows and level>=20 panels have opaque, titlebar-colored square corners
//   (never black).

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface CornersProbeWindow : NSWindow
@property (nonatomic, assign) BOOL allowFullDisplayFrame;
@end

@implementation CornersProbeWindow
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    if (self.allowFullDisplayFrame || screen == nil || NSIsEmptyRect([screen frame])) {
        return frameRect;
    }
    return [super constrainFrameRect:frameRect toScreen:screen];
}
@end

@interface CornersProbePanel : NSPanel
@end

@implementation CornersProbePanel
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    if (screen == nil || NSIsEmptyRect([screen frame])) {
        return frameRect;
    }
    return [super constrainFrameRect:frameRect toScreen:screen];
}
@end

static volatile sig_atomic_t g_stop = 0;

static void handle_stop_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    if (detail != NULL && detail[0] != '\0') {
        printf("CHECK %s %s (%s)\n", name, ok ? "PASS" : "FAIL", detail);
    } else {
        printf("CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    }
    fflush(stdout);
}

static void read_bgra_pixel(const uint8_t *buf, NSInteger pw, NSInteger x, NSInteger y, int *r,
                            int *g, int *b, int *a) {
    const uint8_t *p = buf + ((size_t)y * (size_t)pw + (size_t)x) * 4u;
    int bv = (int)p[0];
    int gv = (int)p[1];
    int rv = (int)p[2];
    int av = (int)p[3];
    if (av > 0 && av < 255) {
        rv = (rv * 255) / av;
        gv = (gv * 255) / av;
        bv = (bv * 255) / av;
        if (rv > 255)
            rv = 255;
        if (gv > 255)
            gv = 255;
        if (bv > 255)
            bv = 255;
    }
    *r = rv;
    *g = gv;
    *b = bv;
    *a = av;
}

// Non-zero opaque sentinel (BGRA = 0xFF, 0x10, 0xFF, 0xFF -> vivid magenta) used
// to pre-fill offscreen backing bitmaps so a missing O2ContextClearRect leaves
// opaque sentinel pixels in the outer corners and a broken draw leaves sentinel
// pixels in the titlebar interior.
static void prefill_bgra_sentinel(uint8_t *buf, NSInteger pw, NSInteger ph) {
    size_t count = (size_t)pw * (size_t)ph;
    for (size_t i = 0; i < count; i++) {
        buf[i * 4u + 0u] = 0xFFu; // B
        buf[i * 4u + 1u] = 0x10u; // G
        buf[i * 4u + 2u] = 0xFFu; // R
        buf[i * 4u + 3u] = 0xFFu; // A
    }
}

static int pixel_is_sentinel_replaced(int r, int g, int b) {
    return (abs(r - 255) + abs(g - 16) + abs(b - 255)) > 30;
}

static int evaluate_backing_pixels(const uint8_t *buf, NSInteger pw, const char *mode,
                                   int expect_rounded, const char *check_name) {
    // Row 0 of a CGBitmapContext buffer is the visual top edge (y = ph - 1 in AppKit coords).
    int tlR = 0, tlG = 0, tlB = 0, tlA = 0;
    int trR = 0, trG = 0, trB = 0, trA = 0;
    int midR = 0, midG = 0, midB = 0, midA = 0;
    read_bgra_pixel(buf, pw, 1, 1, &tlR, &tlG, &tlB, &tlA);
    read_bgra_pixel(buf, pw, pw - 2, 1, &trR, &trG, &trB, &trA);
    read_bgra_pixel(buf, pw, pw / 2, 4, &midR, &midG, &midB, &midA);

    printf("CORNER_PIXELS mode=%s tl=%d,%d,%d,%d tr=%d,%d,%d,%d mid=%d,%d,%d,%d\n", mode, tlR, tlG,
           tlB, tlA, trR, trG, trB, trA, midR, midG, midB, midA);
    fflush(stdout);

    int midDrawn = (midA >= 240) && pixel_is_sentinel_replaced(midR, midG, midB);
    char detail[224];
    if (expect_rounded) {
        int ok = (tlA <= 16) && (trA <= 16) && midDrawn;
        snprintf(detail, sizeof(detail), "tl_a=%d tr_a=%d mid=%d,%d,%d,%d mid_drawn=%d", tlA, trA,
                 midR, midG, midB, midA, midDrawn);
        emit_check(check_name, ok, detail);
        return ok;
    } else {
        int tlMax = (tlR > tlG ? (tlR > tlB ? tlR : tlB) : (tlG > tlB ? tlG : tlB));
        int trMax = (trR > trG ? (trR > trB ? trR : trB) : (trG > trB ? trG : trB));
        int tlDiff = (abs(tlR - midR) + abs(tlG - midG) + abs(tlB - midB)) / 3;
        int trDiff = (abs(trR - midR) + abs(trG - midG) + abs(trB - midB)) / 3;
        int tlDrawn = (tlA >= 240) && pixel_is_sentinel_replaced(tlR, tlG, tlB);
        int trDrawn = (trA >= 240) && pixel_is_sentinel_replaced(trR, trG, trB);
        int ok = tlDrawn && trDrawn && midDrawn && (tlMax > 20) && (trMax > 20) && (tlDiff <= 28) &&
                 (trDiff <= 28);
        snprintf(detail, sizeof(detail),
                 "tl=%d,%d,%d,%d tr=%d,%d,%d,%d mid=%d,%d,%d,%d diff=%d/%d drawn=%d/%d/%d", tlR,
                 tlG, tlB, tlA, trR, trG, trB, trA, midR, midG, midB, midA, tlDiff, trDiff, tlDrawn,
                 trDrawn, midDrawn);
        emit_check(check_name, ok, detail);
        return ok;
    }
}

typedef struct {
    uint8_t *buf;
    NSInteger pw;
    NSInteger ph;
    CGContextRef cgCtx;
    NSGraphicsContext *gc;
} BackingProbeCanvas;

static int backing_canvas_init(BackingProbeCanvas *c, NSWindow *win, const char *err_check) {
    memset(c, 0, sizeof(*c));
    NSView *themeView = [[win contentView] superview];
    if (themeView == nil) {
        emit_check(err_check, 0, "themeView==nil");
        return 0;
    }

    NSRect bounds = [themeView bounds];
    NSInteger pw = (NSInteger)llround(bounds.size.width);
    NSInteger ph = (NSInteger)llround(bounds.size.height);
    if (pw < 32 || ph < 32) {
        emit_check(err_check, 0, "bounds_too_small");
        return 0;
    }

    uint8_t *buf = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
    if (buf == NULL) {
        emit_check(err_check, 0, "bitmap_alloc_failed");
        return 0;
    }
    prefill_bgra_sentinel(buf, pw, ph);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cgCtx = CGBitmapContextCreate(buf, (size_t)pw, (size_t)ph, 8, (size_t)pw * 4u, cs,
                                               (uint32_t)kCGBitmapByteOrder32Little |
                                                   (uint32_t)kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(cs);
    if (cgCtx == NULL) {
        free(buf);
        emit_check(err_check, 0, "cg_context_failed");
        return 0;
    }

    NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithGraphicsPort:cgCtx flipped:NO];
    if (gc == nil) {
        CGContextRelease(cgCtx);
        free(buf);
        emit_check(err_check, 0, "graphicsContext_nil");
        return 0;
    }

    c->buf = buf;
    c->pw = pw;
    c->ph = ph;
    c->cgCtx = cgCtx;
    c->gc = gc;
    return 1;
}

static void backing_canvas_render(BackingProbeCanvas *c, NSWindow *win) {
    NSView *themeView = [[win contentView] superview];
    if (themeView == nil || c->gc == nil) {
        return;
    }
    NSRect bounds = [themeView bounds];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:c->gc];
    [themeView displayRectIgnoringOpacity:bounds inContext:c->gc];
    [c->gc flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
}

static void backing_canvas_destroy(BackingProbeCanvas *c) {
    if (c->cgCtx != NULL) {
        CGContextRelease(c->cgCtx);
        c->cgCtx = NULL;
    }
    free(c->buf);
    c->buf = NULL;
    c->gc = nil;
}

static void inspect_theme_frame_backing(NSWindow *win, const char *mode, int expect_rounded) {
    BackingProbeCanvas canvas;
    if (!backing_canvas_init(&canvas, win, "backing_corners")) {
        return;
    }
    backing_canvas_render(&canvas, win);
    evaluate_backing_pixels(canvas.buf, canvas.pw, mode, expect_rounded,
                            expect_rounded ? "backing_corners_transparent"
                                           : "backing_corners_square_nonblack");
    backing_canvas_destroy(&canvas);
}

int main(int argc, const char *argv[]) {
    double hold_s = 0.25;
    const char *mode = "normal";
    int check_backing = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            hold_s = strtod(argv[++i], NULL);
            if (hold_s < 0.0) {
                hold_s = 0.0;
            }
            if (hold_s > 60.0) {
                hold_s = 60.0;
            }
        } else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            mode = argv[++i];
        } else if (strcmp(argv[i], "--check-backing") == 0) {
            check_backing = 1;
        }
    }

    int is_status_panel = (strcmp(mode, "status-panel") == 0);
    int is_full_display = (strcmp(mode, "full-display") == 0);
    int is_square_to_rounded = (strcmp(mode, "square-to-rounded") == 0);
    if (!is_status_panel && !is_full_display && !is_square_to_rounded &&
        strcmp(mode, "normal") != 0) {
        fprintf(
            stderr,
            "Unknown --mode: %s (expected normal|status-panel|full-display|square-to-rounded)\n",
            mode);
        return 2;
    }

    signal(SIGTERM, handle_stop_signal);
    signal(SIGINT, handle_stop_signal);

    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];

        NSScreen *mainScr = [NSScreen mainScreen];
        NSRect scrFrame = (mainScr != nil) ? [mainScr frame] : NSMakeRect(0.0, 0.0, 1280.0, 800.0);

        NSRect reqFrame = is_full_display ? scrFrame : NSMakeRect(200.0, 260.0, 400.0, 300.0);
        const NSWindowStyleMask reqMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                          NSWindowStyleMaskMiniaturizable |
                                          NSWindowStyleMaskResizable;

        NSRect contentRect = [NSWindow contentRectForFrameRect:reqFrame styleMask:reqMask];
        NSWindow *win = nil;
        if (is_status_panel) {
            CornersProbePanel *panel =
                [[CornersProbePanel alloc] initWithContentRect:contentRect
                                                     styleMask:reqMask
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
            [panel setLevel:NSStatusWindowLevel];
            win = panel;
        } else {
            CornersProbeWindow *w =
                [[CornersProbeWindow alloc] initWithContentRect:contentRect
                                                      styleMask:reqMask
                                                        backing:NSBackingStoreBuffered
                                                          defer:NO];
            w.allowFullDisplayFrame = is_full_display ? YES : NO;
            if (is_square_to_rounded) {
                [w setLevel:NSStatusWindowLevel];
            }
            win = w;
        }

        if (win != nil) {
            NSString *titleStr = [NSString stringWithFormat:@"APPKIT-TITLEBAR-CORNERS (%s)", mode];
            [win setTitle:titleStr];
            [win setReleasedWhenClosed:NO];
            [win setBackgroundColor:[NSColor colorWithSRGBRed:0.94 green:0.94 blue:0.94 alpha:1.0]];
            [win setFrame:reqFrame display:YES];
            [win makeKeyAndOrderFront:nil];
            [app activateIgnoringOtherApps:YES];
            [win display];
        }

        // Pump runloop briefly so initial layout and backing store commit.
        NSDate *settleEnd = [NSDate dateWithTimeIntervalSinceNow:0.25];
        while (!g_stop && [settleEnd timeIntervalSinceNow] > 0.0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }

        int created_ok = (win != nil);
        emit_check("window_created", created_ok, created_ok ? "NSWindow!=nil" : "NSWindow==nil");

        NSWindowStyleMask gotMask = created_ok ? [win styleMask] : 0;
        int titled_ok = created_ok && ((gotMask & NSWindowStyleMaskTitled) != 0) &&
                        ((gotMask & NSWindowStyleMaskBorderless) == 0);
        char mask_detail[64];
        snprintf(mask_detail, sizeof(mask_detail), "styleMask=0x%lx", (unsigned long)gotMask);
        emit_check("window_titled_not_borderless", titled_ok, mask_detail);

        if (is_status_panel) {
            NSInteger gotLevel = created_ok ? [win level] : 0;
            char lvl_detail[64];
            snprintf(lvl_detail, sizeof(lvl_detail), "level=%ld want=%ld", (long)gotLevel,
                     (long)NSStatusWindowLevel);
            emit_check("window_level_status", created_ok && gotLevel == NSStatusWindowLevel,
                       lvl_detail);
        }

        if (is_square_to_rounded) {
            NSInteger initLevel = created_ok ? [win level] : 0;
            char init_detail[64];
            snprintf(init_detail, sizeof(init_detail), "level=%ld want=%ld", (long)initLevel,
                     (long)NSStatusWindowLevel);
            emit_check("transition_initial_level_status",
                       created_ok && initLevel == NSStatusWindowLevel, init_detail);

            BackingProbeCanvas transCanvas;
            int transCanvasReady = 0;
            if (created_ok && check_backing) {
                transCanvasReady =
                    backing_canvas_init(&transCanvas, win, "transition_before_square_nonblack");
                if (transCanvasReady) {
                    backing_canvas_render(&transCanvas, win);
                    evaluate_backing_pixels(transCanvas.buf, transCanvas.pw,
                                            "square-to-rounded-before", 0,
                                            "transition_before_square_nonblack");
                }
            }

            if (created_ok) {
                // Transition the SAME window (reusing its backing store) from square
                // NSStatusWindowLevel to rounded NSNormalWindowLevel.
                [win setLevel:NSNormalWindowLevel];
                [win display];
                NSDate *transEnd = [NSDate dateWithTimeIntervalSinceNow:0.25];
                while (!g_stop && [transEnd timeIntervalSinceNow] > 0.0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
                }
            }

            NSInteger finalLevel = created_ok ? [win level] : -1;
            char final_detail[64];
            snprintf(final_detail, sizeof(final_detail), "level=%ld want=%ld", (long)finalLevel,
                     (long)NSNormalWindowLevel);
            emit_check("transition_final_level_normal",
                       created_ok && finalLevel == NSNormalWindowLevel, final_detail);

            if (created_ok && check_backing) {
                if (transCanvasReady) {
                    // Render into the SAME buffer that already holds opaque square corners
                    // from the NSStatusWindowLevel draw (no clear/realloc in between).
                    backing_canvas_render(&transCanvas, win);
                    evaluate_backing_pixels(transCanvas.buf, transCanvas.pw,
                                            "square-to-rounded-after", 1,
                                            "transition_after_rounded_transparent");
                    backing_canvas_destroy(&transCanvas);
                } else {
                    emit_check("transition_after_rounded_transparent", 0, "canvas_init_failed");
                }
            }
        }

        NSRect gotFrame = created_ok ? [win frame] : NSZeroRect;
        int frame_ok = created_ok && (fabs(gotFrame.size.width - reqFrame.size.width) <= 2.0) &&
                       (fabs(gotFrame.size.height - reqFrame.size.height) <= 2.0) &&
                       (fabs(gotFrame.origin.x - reqFrame.origin.x) <= 2.0) &&
                       (fabs(gotFrame.origin.y - reqFrame.origin.y) <= 2.0);
        char frame_detail[128];
        snprintf(frame_detail, sizeof(frame_detail),
                 "got=%.0f,%.0f,%.0fx%.0f req=%.0f,%.0f,%.0fx%.0f", gotFrame.origin.x,
                 gotFrame.origin.y, gotFrame.size.width, gotFrame.size.height, reqFrame.origin.x,
                 reqFrame.origin.y, reqFrame.size.width, reqFrame.size.height);
        emit_check("frame_matches_request", frame_ok, frame_detail);

        if (created_ok && check_backing && !is_square_to_rounded) {
            inspect_theme_frame_backing(win, mode, (!is_status_panel && !is_full_display));
        }

        NSScreen *scr = [win screen];
        if (scr == nil) {
            scr = [NSScreen mainScreen];
        }
        NSRect finalScrFrame = (scr != nil) ? [scr frame] : scrFrame;
        double backingScale = created_ok ? (double)[win backingScaleFactor] : 1.0;
        printf("PROBE_FRAME mode=%s x=%.0f y=%.0f w=%.0f h=%.0f screen_w=%.0f screen_h=%.0f "
               "scale=%.1f level=%ld\n",
               mode, gotFrame.origin.x, gotFrame.origin.y, gotFrame.size.width,
               gotFrame.size.height, finalScrFrame.size.width, finalScrFrame.size.height,
               backingScale, (long)(created_ok ? [win level] : 0));
        printf("PROBE_READY\n");
        fflush(stdout);

        if (hold_s > 0.25) {
            NSDate *holdEnd = [NSDate dateWithTimeIntervalSinceNow:(hold_s - 0.25)];
            while (!g_stop && [holdEnd timeIntervalSinceNow] > 0.0) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.10]];
            }
        }

        if (win != nil) {
            [win orderOut:nil];
            [win close];
        }
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-TITLEBAR-CORNERS-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
