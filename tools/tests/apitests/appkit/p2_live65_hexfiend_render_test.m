/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live65_hexfiend_render_test.m
 * Differential parity probe for P2-LIVE-65 (Hex Fiend 2.18.1 render defects):
 *   (a) Window title must never overlap the zoom button on narrow windows
 *   (b) NSPopUpButton / NSPopUpButtonCell non-empty title/selectedItem,
 *       setObjectValue:, itemAtIndex:0 setTitle: live sync, pullsDown /
 *       usesItemFromMenu parity, and positive titleRectForBounds: width
 *   (c) Vertical centering of text inside small pop-up/button bounds
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <stdint.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>

static int g_fails = 0;

static void check_int(const char *name, int val, int expected) {
    printf("CHECK %s %d\n", name, val);
    if (val != expected) {
        printf("FAIL: %s actual=%d expected=%d\n", name, val, expected);
        g_fails++;
    }
}

static void check_str(const char *name, NSString *actual, const char *expected) {
    const char *act = actual ? [actual UTF8String] : "(null)";
    int ok = (actual != nil && strcmp(act, expected) == 0);
    printf("CHECK %s %s\n", name, act);
    if (!ok) {
        printf("FAIL: %s actual='%s' expected='%s'\n", name, act, expected);
        g_fails++;
    }
}

@interface P2Live65FlippedHostView : NSView
@end

@implementation P2Live65FlippedHostView
- (BOOL)isFlipped {
    return YES;
}
@end

typedef struct {
    int darkPixels;
    int minY;
    int maxY;
    int minX;
    int maxX;
} InkStats;

/* Render an NSCell into a WxH 1x RGBA buffer (flipped, white background) and measure
 * interior ink pixels excluding the outer bezel border. */
static InkStats render_cell_and_measure_ink(NSCell *cell, int w, int h, int x0, int x1, int y0,
                                            int y1, BOOL drawBezel) {
    InkStats st = {0, h, -1, w, -1};
    uint8_t *buf = (uint8_t *)calloc((size_t)(w * h * 4), 1);
    if (!buf) {
        return st;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg =
        CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!cg) {
        free(buf);
        return st;
    }

    /* Fill solid white background */
    CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(cg, CGRectMake(0, 0, w, h));

    /* Flip context to match NSTableView (y=0 at top, y=h at bottom) */
    CGContextTranslateCTM(cg, 0.0, (CGFloat)h);
    CGContextScaleCTM(cg, 1.0, -1.0);

    NSGraphicsContext *prevGC = [NSGraphicsContext currentContext];
    NSGraphicsContext *nsgc = [NSGraphicsContext graphicsContextWithCGContext:cg flipped:YES];
    [NSGraphicsContext setCurrentContext:nsgc];

    P2Live65FlippedHostView *host =
        [[[P2Live65FlippedHostView alloc] initWithFrame:NSMakeRect(0, 0, w, h)] autorelease];
    NSRect frame = NSMakeRect(0, 0, w, h);
    if (drawBezel) {
        [cell drawWithFrame:frame inView:host];
    } else {
        [cell drawInteriorWithFrame:frame inView:host];
    }

    [nsgc flushGraphics];
    [NSGraphicsContext setCurrentContext:prevGC];
    CGContextRelease(cg);

    /* Buffer row 0 is visual top (y=0 in flipped coords) */
    if (x0 < 0)
        x0 = 0;
    if (x1 > w)
        x1 = w;
    if (y0 < 0)
        y0 = 0;
    if (y1 > h)
        y1 = h;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const uint8_t *px = buf + ((y * w + x) * 4);
            int lum = (px[0] * 30 + px[1] * 59 + px[2] * 11) / 100;
            if (lum < 180) {
                st.darkPixels++;
                if (y < st.minY)
                    st.minY = y;
                if (y > st.maxY)
                    st.maxY = y;
                if (x < st.minX)
                    st.minX = x;
                if (x > st.maxX)
                    st.maxX = x;
            }
        }
    }

    free(buf);
    return st;
}

static uint8_t *render_theme_frame(NSWindow *win, int *outW, int *outH) {
    NSView *theme = [[win contentView] superview];
    if (!theme) {
        return NULL;
    }
    NSRect bounds = [theme bounds];
    int w = (int)ceil(bounds.size.width);
    int h = (int)ceil(bounds.size.height);
    if (w <= 0 || h <= 0) {
        return NULL;
    }
    uint8_t *buf = (uint8_t *)calloc((size_t)(w * h * 4), 1);
    if (!buf) {
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg =
        CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!cg) {
        free(buf);
        return NULL;
    }
    CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(cg, CGRectMake(0, 0, w, h));

    NSGraphicsContext *prevGC = [NSGraphicsContext currentContext];
    NSGraphicsContext *nsgc = [NSGraphicsContext graphicsContextWithCGContext:cg flipped:NO];
    [NSGraphicsContext setCurrentContext:nsgc];
    [theme displayRectIgnoringOpacity:bounds inContext:nsgc];
    [nsgc flushGraphics];
    [NSGraphicsContext setCurrentContext:prevGC];
    CGContextRelease(cg);

    *outW = w;
    *outH = h;
    return buf;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    /* ------------------------------------------------------------------
     * (a) Narrow window title must NOT overlap the zoom button
     * ------------------------------------------------------------------ */
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(100, 100, 320, 120)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [win setReleasedWhenClosed:NO];
    [win setTitle:@""];
    int tw = 0, th = 0;
    uint8_t *emptyBuf = render_theme_frame(win, &tw, &th);
    [win setTitle:@"app-score-hexfiend.bin - Hex Fiend"];
    int tw2 = 0, th2 = 0;
    uint8_t *titledBuf = render_theme_frame(win, &tw2, &th2);

    int titleRenderedRightOfControls = 0;
    int titleOverlappedControls = 0;
    if (emptyBuf && titledBuf && tw == tw2 && th == th2 && tw >= 300 && th >= 40) {
        int titlebarH = (th < 36) ? th : 36;
        /* Check top titlebar rows (buffer row 0 is visual top in CGBitmapContext) */
        int leftDiff = 0;
        int rightDiff = 0;
        for (int y = 0; y < titlebarH; y++) {
            for (int x = 0; x < tw; x++) {
                const uint8_t *a = emptyBuf + ((y * tw + x) * 4);
                const uint8_t *b = titledBuf + ((y * tw + x) * 4);
                int dr = abs((int)a[0] - (int)b[0]);
                int dg = abs((int)a[1] - (int)b[1]);
                int db = abs((int)a[2] - (int)b[2]);
                if (dr + dg + db > 24) {
                    if (x < 76) {
                        leftDiff++;
                    } else if (x >= 78 && x < tw - 6) {
                        rightDiff++;
                    }
                }
            }
        }
        titleOverlappedControls = (leftDiff > 0) ? 1 : 0;
        titleRenderedRightOfControls = (rightDiff >= 10) ? 1 : 0;
    }
    free(emptyBuf);
    free(titledBuf);
    [win close];
    [win release];

    check_int("title_no_zoom_overlap", titleOverlappedControls == 0 ? 1 : 0, 1);
    check_int("title_visible_right_of_controls", titleRenderedRightOfControls, 1);

    /* ------------------------------------------------------------------
     * (b) NSPopUpButtonCell: inspector_type (pullsDown=NO, arrowAtBottom)
     * ------------------------------------------------------------------ */
    NSPopUpButtonCell *pop = [[[NSPopUpButtonCell alloc] initTextCell:@""
                                                            pullsDown:NO] autorelease];
    [pop removeAllItems];
    [pop addItemsWithTitles:@[ @"Signed Int", @"Unsigned Int", @"Floats", @"UTF-8" ]];
    [pop setControlSize:NSControlSizeSmall];
    [pop setFont:[NSFont systemFontOfSize:11.0]];
    [pop setArrowPosition:NSPopUpArrowAtBottom];
    [pop setBordered:YES];
    [pop setBezelStyle:NSBezelStyleRounded];

    check_int("pop_uses_item_default", [pop usesItemFromMenu] ? 1 : 0, 1);
    check_int("pop_initial_sel", (int)[pop indexOfSelectedItem], 0);
    check_str("pop_initial_title", [pop title], "Signed Int");
    check_int("pop_initial_objval", [[pop objectValue] intValue], 0);

    [pop setObjectValue:@(2)];
    check_int("pop_setobj_sel", (int)[pop indexOfSelectedItem], 2);
    check_str("pop_setobj_title", [pop title], "Floats");
    check_int("pop_setobj_objval", [[pop objectValue] intValue], 2);

    [[pop itemAtIndex:2] setTitle:@"Floats Edited"];
    check_str("pop_live_item_title", [pop title], "Floats Edited");
    check_str("pop_live_item_attr", [[pop attributedTitle] string], "Floats Edited");

    [pop setObjectValue:@(0)];
    check_str("pop_reset_title", [pop title], "Signed Int");

    NSRect popBounds = NSMakeRect(0, 0, 90, 18);
    NSRect popTitleRect = [pop titleRectForBounds:popBounds];
    check_int("pop_title_rect_w_positive", popTitleRect.size.width > 20.0 ? 1 : 0, 1);
    check_int("pop_title_rect_h_positive", popTitleRect.size.height > 8.0 ? 1 : 0, 1);
    check_int("pop_title_rect_in_bounds",
              (NSMinX(popTitleRect) >= 0.0 && NSMaxX(popTitleRect) <= 90.0) ? 1 : 0, 1);

    /* Render inspector_type cell interior (no bezel) to verify non-blank text ink */
    InkStats popInk = render_cell_and_measure_ink(pop, 90, 18, 2, 74, 0, 18, NO);
    check_int("pop_draws_title_ink", popInk.darkPixels >= 15 ? 1 : 0, 1);

    /* ------------------------------------------------------------------
     * (b2) NSPopUpButtonCell: inspector_subtype (pullsDown=YES, no arrow)
     * ------------------------------------------------------------------ */
    NSPopUpButtonCell *pull = [[[NSPopUpButtonCell alloc] initTextCell:@""
                                                             pullsDown:YES] autorelease];
    [pull setUsesItemFromMenu:YES];
    [pull setArrowPosition:NSPopUpNoArrow];
    [pull setControlSize:NSControlSizeSmall];
    [pull setFont:[NSFont systemFontOfSize:11.0]];
    [pull setBordered:YES];
    [pull setBezelStyle:NSBezelStyleRounded];
    [pull addItemsWithTitles:@[ @"little", @"big" ]];

    /* Simulate DataInspectorRepresenter tableView:willDisplayCell: */
    [[pull itemAtIndex:0] setTitle:@"le, dec"];
    check_str("pull_live_item0_title", [pull title], "le, dec");
    check_str("pull_live_item0_attr", [[pull attributedTitle] string], "le, dec");

    /* Calling setObjectValue:nil (as NSTableView does for nil datasource value) must not erase it */
    [pull setObjectValue:nil];
    check_str("pull_after_nil_objval", [pull title], "le, dec");

    /* Render inspector_subtype cell interior and verify non-blank + vertical centering */
    InkStats pullInk = render_cell_and_measure_ink(pull, 55, 18, 2, 53, 0, 18, NO);
    check_int("pull_draws_title_ink", pullInk.darkPixels >= 15 ? 1 : 0, 1);
    int pullNotTouchingBottom = (pullInk.maxY >= 0 && pullInk.maxY <= 16) ? 1 : 0;
    int pullNotTouchingTop = (pullInk.minY >= 1 && pullInk.minY < 18) ? 1 : 0;
    double pullMidY = (pullInk.maxY >= pullInk.minY) ? ((pullInk.minY + pullInk.maxY) * 0.5) : -1.0;
    int pullVertCentered = (pullMidY >= 5.5 && pullMidY <= 12.5) ? 1 : 0;
    check_int("pull_ink_not_touching_bottom", pullNotTouchingBottom, 1);
    check_int("pull_ink_not_touching_top", pullNotTouchingTop, 1);
    check_int("pull_ink_vertically_centered", pullVertCentered, 1);

    /* ------------------------------------------------------------------
     * (b3) NSPopUpButton preferredEdge & usesItemFromMenu=NO parity
     * ------------------------------------------------------------------ */
    NSPopUpButton *btn = [[[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 100, 22)
                                                     pullsDown:YES] autorelease];
    [btn setPreferredEdge:NSMaxXEdge];
    check_int("btn_preferred_edge", (int)[btn preferredEdge], (int)NSMaxXEdge);

    NSPopUpButtonCell *pullNo = [[[NSPopUpButtonCell alloc] initTextCell:@"Fixed"
                                                               pullsDown:YES] autorelease];
    [pullNo setUsesItemFromMenu:NO];
    check_int("pull_uses_item_no", [pullNo usesItemFromMenu] ? 1 : 0, 0);

    printf("FAILS=%d\n", g_fails);
    printf("P2-LIVE-65-PROBE-DONE\n");
    fflush(stdout);

    [pool release];
    return g_fails == 0 ? 0 : 1;
}
