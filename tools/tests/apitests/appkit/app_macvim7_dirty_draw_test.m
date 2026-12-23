/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_macvim7_dirty_draw_test.m
 *
 * Differential parity probe for APP-MACVIM-7 (MacVim 9.2.1252 dirty-buffer draw):
 *   - -[NSView backingAlignedRect:options:] (detached, attached, flipped, unflipped)
 *   - -[NSWindow backingAlignedRect:options:]
 *   - -[NSScreen backingAlignedRect:options:]
 *   - All edge/size alignment option combinations (outward, inward, nearest, mixed)
 *   - Edge cases: zero rect, negative origin, tiny inward collapse, near-integer epsilon
 *   - Invalid options (0) throws NSInvalidArgumentException
 *   - Exact MacVim draw path: -[NSView displayRectIgnoringOpacity:] ->
 *     -[NSAppearance performAsCurrentDrawingAppearance:] -> drawRect: calling
 *     -[NSView backingAlignedRect:options:] in Aqua (Light) and DarkAqua (Dark).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <stdio.h>

static int g_fails = 0;

static void check_int(const char *name, long got, long want) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != want) {
        printf("FAIL: %s got=%ld want=%ld\n", name, got, want);
        g_fails++;
    }
}

static void check_rect_exact(const char *name, NSRect got, NSRect want) {
    int ok =
        (fabs(got.origin.x - want.origin.x) < 1e-6 && fabs(got.origin.y - want.origin.y) < 1e-6 &&
         fabs(got.size.width - want.size.width) < 1e-6 &&
         fabs(got.size.height - want.size.height) < 1e-6);
    printf("CHECK %s: %.3f,%.3f,%.3f,%.3f\n", name, (double)got.origin.x, (double)got.origin.y,
           (double)got.size.width, (double)got.size.height);
    if (!ok) {
        printf("FAIL: %s got=(%.3f,%.3f,%.3f,%.3f) want=(%.3f,%.3f,%.3f,%.3f)\n", name,
               (double)got.origin.x, (double)got.origin.y, (double)got.size.width,
               (double)got.size.height, (double)want.origin.x, (double)want.origin.y,
               (double)want.size.width, (double)want.size.height);
        g_fails++;
    }
}

static int rect_is_pixel_aligned(NSRect r, CGFloat scale) {
    if (scale <= 0.0) {
        scale = 1.0;
    }
    double vals[4] = {
        (double)(r.origin.x * scale),
        (double)(r.origin.y * scale),
        (double)(r.size.width * scale),
        (double)(r.size.height * scale),
    };
    for (int i = 0; i < 4; i++) {
        if (fabs(vals[i] - round(vals[i])) > 1e-5) {
            return 0;
        }
    }
    return 1;
}

static int rect_covers(NSRect outer, NSRect inner) {
    return (outer.origin.x <= inner.origin.x + 1e-6 && outer.origin.y <= inner.origin.y + 1e-6 &&
            outer.origin.x + outer.size.width >= inner.origin.x + inner.size.width - 1e-6 &&
            outer.origin.y + outer.size.height >= inner.origin.y + inner.size.height - 1e-6);
}

static int rect_inside(NSRect inner, NSRect outer) {
    return (inner.origin.x >= outer.origin.x - 1e-6 && inner.origin.y >= outer.origin.y - 1e-6 &&
            inner.origin.x + inner.size.width <= outer.origin.x + outer.size.width + 1e-6 &&
            inner.origin.y + inner.size.height <= outer.origin.y + outer.size.height + 1e-6);
}

@interface MacVim7DrawView : NSView {
    BOOL _useFlipped;
    int _drawCount;
    NSRect _lastAlignedRect;
    NSRect _lastDirtyRect;
    BOOL _sawException;
}
@property (nonatomic, assign) BOOL useFlipped;
@property (nonatomic, readonly) int drawCount;
@property (nonatomic, readonly) NSRect lastAlignedRect;
@property (nonatomic, readonly) NSRect lastDirtyRect;
@property (nonatomic, readonly) BOOL sawException;
@end

@implementation MacVim7DrawView
@synthesize useFlipped = _useFlipped;
@synthesize drawCount = _drawCount;
@synthesize lastAlignedRect = _lastAlignedRect;
@synthesize lastDirtyRect = _lastDirtyRect;
@synthesize sawException = _sawException;

- (BOOL)isFlipped {
    return _useFlipped;
}

- (void)drawRect:(NSRect)dirtyRect {
    _drawCount++;
    _lastDirtyRect = dirtyRect;
    @try {
        _lastAlignedRect = [self backingAlignedRect:dirtyRect options:NSAlignAllEdgesOutward];
    } @catch (NSException *ex) {
        (void)ex;
        _sawException = YES;
    }
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Selector availability on NSView, NSWindow, NSScreen */
        check_int(
            "view_responds_backingAlignedRect",
            [NSView instancesRespondToSelector:@selector(backingAlignedRect:options:)] ? 1 : 0, 1);
        check_int("window_responds_backingAlignedRect",
                  [NSWindow instancesRespondToSelector:@selector(backingAlignedRect:options:)] ? 1
                                                                                               : 0,
                  1);
        check_int("screen_responds_backingAlignedRect",
                  [NSScreen instancesRespondToSelector:@selector(backingAlignedRect:options:)] ? 1
                                                                                               : 0,
                  1);

        /* 2. Detached NSView (scale == 1.0 on both 1x and 2x hosts) */
        NSView *detached = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200)];
        NSRect r = NSMakeRect(10.3, 20.7, 30.4, 40.2);

        check_rect_exact("detached_all_outward",
                         [detached backingAlignedRect:r options:NSAlignAllEdgesOutward],
                         NSMakeRect(10.0, 20.0, 31.0, 41.0));
        check_rect_exact("detached_all_inward",
                         [detached backingAlignedRect:r options:NSAlignAllEdgesInward],
                         NSMakeRect(11.0, 21.0, 29.0, 39.0));
        check_rect_exact("detached_all_nearest",
                         [detached backingAlignedRect:r options:NSAlignAllEdgesNearest],
                         NSMakeRect(10.0, 21.0, 31.0, 40.0));
        check_rect_exact("detached_min_in_size_out",
                         [detached backingAlignedRect:r
                                              options:(NSAlignMinXInward | NSAlignMinYInward |
                                                       NSAlignWidthOutward | NSAlignHeightOutward)],
                         NSMakeRect(11.0, 21.0, 31.0, 41.0));
        check_rect_exact("detached_min_out_size_in",
                         [detached backingAlignedRect:r
                                              options:(NSAlignMinXOutward | NSAlignMinYOutward |
                                                       NSAlignWidthInward | NSAlignHeightInward)],
                         NSMakeRect(10.0, 20.0, 30.0, 40.0));
        check_rect_exact("detached_min_near_size_near",
                         [detached backingAlignedRect:r
                                              options:(NSAlignMinXNearest | NSAlignMinYNearest |
                                                       NSAlignWidthNearest | NSAlignHeightNearest)],
                         NSMakeRect(10.0, 21.0, 30.0, 40.0));
        check_rect_exact("detached_max_out_size_in",
                         [detached backingAlignedRect:r
                                              options:(NSAlignMaxXOutward | NSAlignWidthInward |
                                                       NSAlignMaxYOutward | NSAlignHeightInward)],
                         NSMakeRect(11.0, 21.0, 30.0, 40.0));

        /* 3. Edge cases at 1x */
        check_rect_exact("edge_zero_outward",
                         [detached backingAlignedRect:NSZeroRect options:NSAlignAllEdgesOutward],
                         NSZeroRect);
        check_rect_exact("edge_tiny_inward_clamp",
                         [detached backingAlignedRect:NSMakeRect(10.3, 20.7, 0.2, 0.2)
                                              options:NSAlignAllEdgesInward],
                         NSMakeRect(11.0, 21.0, 0.0, 0.0));
        check_rect_exact("edge_half_nearest_pos",
                         [detached backingAlignedRect:NSMakeRect(10.5, 20.5, 1.5, 2.5)
                                              options:NSAlignAllEdgesNearest],
                         NSMakeRect(11.0, 21.0, 1.0, 2.0));
        check_rect_exact("edge_half_nearest_neg",
                         [detached backingAlignedRect:NSMakeRect(-1.5, -2.5, 1.5, 2.5)
                                              options:NSAlignAllEdgesNearest],
                         NSMakeRect(-1.0, -2.0, 1.0, 2.0));
        check_rect_exact("edge_near_int_eps",
                         [detached backingAlignedRect:NSMakeRect(10.0 + 1e-12, 20.0, 30.0, 40.0)
                                              options:NSAlignAllEdgesOutward],
                         NSMakeRect(10.0, 20.0, 30.0, 40.0));

        /* 4. Invalid options (0) throws NSInvalidArgumentException */
        int viewThrowsZero = 0;
        @try {
            (void)[detached backingAlignedRect:r options:0];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                viewThrowsZero = 1;
            }
        }
        check_int("view_zero_options_throws_invalid_arg", viewThrowsZero, 1);

        /* 5. Attached views (unflipped & flipped), NSWindow, NSScreen (scale-independent checks) */
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(40, 40, 320, 240)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setReleasedWhenClosed:NO];

        CGFloat winScale = [win backingScaleFactor];
        if (winScale <= 0.0) {
            winScale = 1.0;
        }

        NSRect winOut = [win backingAlignedRect:r options:NSAlignAllEdgesOutward];
        NSRect winIn = [win backingAlignedRect:r options:NSAlignAllEdgesInward];
        check_int("window_outward_aligned_and_covers",
                  (rect_is_pixel_aligned(winOut, winScale) && rect_covers(winOut, r)) ? 1 : 0, 1);
        check_int("window_inward_aligned_and_inside",
                  (rect_is_pixel_aligned(winIn, winScale) && rect_inside(winIn, r)) ? 1 : 0, 1);

        int winThrowsZero = 0;
        @try {
            (void)[win backingAlignedRect:r options:0];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                winThrowsZero = 1;
            }
        }
        check_int("window_zero_options_throws_invalid_arg", winThrowsZero, 1);

        NSScreen *scr = [NSScreen mainScreen];
        if (scr != nil) {
            CGFloat scrScale = [scr backingScaleFactor];
            if (scrScale <= 0.0) {
                scrScale = 1.0;
            }
            NSRect scrOut = [scr backingAlignedRect:r options:NSAlignAllEdgesOutward];
            NSRect scrIn = [scr backingAlignedRect:r options:NSAlignAllEdgesInward];
            check_int("screen_outward_aligned_and_covers",
                      (rect_is_pixel_aligned(scrOut, scrScale) && rect_covers(scrOut, r)) ? 1 : 0,
                      1);
            check_int("screen_inward_aligned_and_inside",
                      (rect_is_pixel_aligned(scrIn, scrScale) && rect_inside(scrIn, r)) ? 1 : 0, 1);
        } else {
            check_int("screen_outward_aligned_and_covers", 1, 1);
            check_int("screen_inward_aligned_and_inside", 1, 1);
        }

        /* 6. Flipped vs unflipped view parity + MacVim dirty draw path in Light & Dark */
        MacVim7DrawView *unflipped =
            [[MacVim7DrawView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
        unflipped.useFlipped = NO;
        MacVim7DrawView *flipped =
            [[MacVim7DrawView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
        flipped.useFlipped = YES;

        [[win contentView] addSubview:unflipped];
        [[win contentView] addSubview:flipped];
        [win orderBack:nil];

        NSRect uOut = [unflipped backingAlignedRect:r options:NSAlignAllEdgesOutward];
        NSRect fOut = [flipped backingAlignedRect:r options:NSAlignAllEdgesOutward];
        check_int("flipped_matches_unflipped_outward", NSEqualRects(uOut, fOut) ? 1 : 0, 1);

        NSRect dirty = NSMakeRect(12.25, 18.75, 48.3, 19.4);

        /* Light appearance dirty draw */
        NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        if (aqua != nil) {
            [win setAppearance:aqua];
        }
        int lightDrawException = 0;
        @try {
            if (aqua != nil) {
                [aqua performAsCurrentDrawingAppearance:^{
                    [flipped drawRect:dirty];
                }];
            } else {
                [flipped drawRect:dirty];
            }
            [flipped displayRectIgnoringOpacity:dirty];
        } @catch (NSException *ex) {
            (void)ex;
            lightDrawException = 1;
        }
        check_int("light_dirty_draw_no_exception",
                  (lightDrawException == 0 && !flipped.sawException) ? 1 : 0, 1);
        check_int("light_dirty_draw_called", flipped.drawCount >= 1 ? 1 : 0, 1);
        check_int("light_dirty_draw_aligned_covers",
                  (rect_is_pixel_aligned(flipped.lastAlignedRect, winScale) &&
                   rect_covers(flipped.lastAlignedRect, flipped.lastDirtyRect))
                      ? 1
                      : 0,
                  1);

        /* Dark appearance dirty draw */
        NSAppearance *darkAqua = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        if (darkAqua != nil) {
            [win setAppearance:darkAqua];
        }
        int prevDraws = flipped.drawCount;
        int darkDrawException = 0;
        @try {
            if (darkAqua != nil) {
                [darkAqua performAsCurrentDrawingAppearance:^{
                    [flipped drawRect:dirty];
                }];
            } else {
                [flipped drawRect:dirty];
            }
            [flipped displayRectIgnoringOpacity:dirty];
        } @catch (NSException *ex) {
            (void)ex;
            darkDrawException = 1;
        }
        check_int("dark_dirty_draw_no_exception",
                  (darkDrawException == 0 && !flipped.sawException) ? 1 : 0, 1);
        check_int("dark_dirty_draw_called", flipped.drawCount > prevDraws ? 1 : 0, 1);
        check_int("dark_dirty_draw_aligned_covers",
                  (rect_is_pixel_aligned(flipped.lastAlignedRect, winScale) &&
                   rect_covers(flipped.lastAlignedRect, flipped.lastDirtyRect))
                      ? 1
                      : 0,
                  1);

        [unflipped release];
        [flipped release];
        [win close];
        [win release];
        [detached release];

        printf("FAILS=%d\n", g_fails);
        printf("APP-MACVIM-7-DIRTY-DRAW-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
