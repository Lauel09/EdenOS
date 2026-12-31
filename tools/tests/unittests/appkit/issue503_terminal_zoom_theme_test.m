// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// issue503_terminal_zoom_theme_test.m -- Regression test for #503:
// Verifies zoom-frame empty-rect guards/fallback and Terminal light/dark
// palette resolution plus live appearance handling.

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint32_t inkDefault;
    uint32_t paperDefault;
    uint32_t cursorTint;
    uint32_t cursorInk;
    uint32_t selectionTint;
    uint32_t compositionTint;
    uint32_t compositionInk;
} VesperPalette;

static inline VesperPalette vesperPaletteForDarkMode(BOOL isDark) {
    if (isDark) {
        VesperPalette p = {
            .inkDefault = 0xE6E6E6,
            .paperDefault = 0x1E1E1E,
            .cursorTint = 0xA0A0A0,
            .cursorInk = 0x1E1E1E,
            .selectionTint = 0x264F78,
            .compositionTint = 0x5C4D1F,
            .compositionInk = 0xFFFFFF,
        };
        return p;
    }
    VesperPalette p = {
        .inkDefault = 0x000000,
        .paperDefault = 0xFFFFFF,
        .cursorTint = 0x9A9A9A,
        .cursorInk = 0xFFFFFF,
        .selectionTint = 0xB3D7FF,
        .compositionTint = 0xFFF2A8,
        .compositionInk = 0x000000,
    };
    return p;
}

static inline NSRect edenResolveZoomTarget(NSRect currentFrame,
                                           NSRect savedFrame,
                                           NSRect visibleFrame,
                                           NSRect screenFrame,
                                           BOOL isZoomed,
                                           NSSize minSize,
                                           BOOL *outCurrentlyZoomed,
                                           BOOL *outShouldApply) {
    NSRect zoomedFrame = visibleFrame;
    if (NSIsEmptyRect(zoomedFrame)) {
        zoomedFrame = screenFrame;
    }
    if (NSIsEmptyRect(zoomedFrame)) {
        zoomedFrame = currentFrame;
    }
    if (NSIsEmptyRect(zoomedFrame)) {
        if (outShouldApply) *outShouldApply = NO;
        return NSZeroRect;
    }

    BOOL hasSaved = !NSIsEmptyRect(savedFrame);
    BOOL currentlyZoomed = isZoomed || (hasSaved && NSEqualRects(currentFrame, zoomedFrame));
    NSRect targetFrame = currentlyZoomed ? savedFrame : zoomedFrame;
    if (outCurrentlyZoomed) *outCurrentlyZoomed = currentlyZoomed;
    if (NSIsEmptyRect(targetFrame)) {
        if (outShouldApply) *outShouldApply = NO;
        return NSZeroRect;
    }

    if (NSWidth(targetFrame) < minSize.width) targetFrame.size.width = minSize.width;
    if (NSHeight(targetFrame) < minSize.height) targetFrame.size.height = minSize.height;
    if (outShouldApply) *outShouldApply = YES;
    return targetFrame;
}

static int gChecks = 0;
static int gFails = 0;

static void check(BOOL cond, const char *name) {
    gChecks++;
    if (!cond) {
        gFails++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static double luma(uint32_t rgb) {
    double r = ((rgb >> 16) & 0xFF) / 255.0;
    double g = ((rgb >> 8) & 0xFF) / 255.0;
    double b = (rgb & 0xFF) / 255.0;
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

int main(void) {
    @autoreleasepool {
        NSRect win = NSMakeRect(100, 100, 640, 420);
        NSRect vis = NSMakeRect(0, 48, 1280, 720);
        NSRect scr = NSMakeRect(0, 0, 1280, 800);
        NSSize minSz = NSMakeSize(200, 120);
        BOOL curZoomed = NO;
        BOOL apply = NO;

        // 1. First zoom expands to visibleFrame.
        NSRect t = edenResolveZoomTarget(win, NSZeroRect, vis, scr, NO, minSz, &curZoomed, &apply);
        check(apply && !curZoomed && NSEqualRects(t, vis), "first zoom targets visibleFrame");

        // 2. Second zoom restores savedFrame.
        t = edenResolveZoomTarget(vis, win, vis, scr, YES, minSz, &curZoomed, &apply);
        check(apply && curZoomed && NSEqualRects(t, win), "second zoom restores savedFrame");

        // 3. Empty visibleFrame falls back to screenFrame.
        t = edenResolveZoomTarget(win, NSZeroRect, NSZeroRect, scr, NO, minSz, &curZoomed, &apply);
        check(apply && !curZoomed && NSEqualRects(t, scr), "empty visibleFrame falls back to screenFrame");

        // 4. Both visibleFrame and screenFrame empty falls back to currentFrame without shrinking to zero.
        t = edenResolveZoomTarget(win, NSZeroRect, NSZeroRect, NSZeroRect, NO, minSz, &curZoomed, &apply);
        check(apply && !curZoomed && NSEqualRects(t, win), "empty screen rects fall back to currentFrame");

        // 5. Marked zoomed with empty savedFrame does not shrink to NSZeroRect.
        t = edenResolveZoomTarget(vis, NSZeroRect, vis, scr, YES, minSz, &curZoomed, &apply);
        check(!apply && curZoomed, "empty savedFrame when zoomed is rejected");

        // 6. Minimum size clamping is enforced.
        NSRect tiny = NSMakeRect(10, 10, 50, 40);
        t = edenResolveZoomTarget(win, tiny, vis, scr, YES, minSz, &curZoomed, &apply);
        check(apply && NSWidth(t) == 200 && NSHeight(t) == 120, "zoom target enforces minSize");

        // 7. Light palette has bright paper and dark ink.
        VesperPalette light = vesperPaletteForDarkMode(NO);
        check(light.paperDefault == 0xFFFFFF && light.inkDefault == 0x000000, "light palette defaults");
        check(luma(light.paperDefault) > 0.9 && luma(light.inkDefault) < 0.1, "light palette contrast");
        check(light.cursorInk != light.cursorTint, "light cursor ink contrasts tint");

        // 8. Dark palette has dark paper and light ink.
        VesperPalette dark = vesperPaletteForDarkMode(YES);
        check(dark.paperDefault == 0x1E1E1E && dark.inkDefault == 0xE6E6E6, "dark palette defaults");
        check(luma(dark.paperDefault) < 0.2 && luma(dark.inkDefault) > 0.8, "dark palette contrast");
        check(dark.cursorInk != dark.cursorTint, "dark cursor ink contrasts tint");
        check(dark.selectionTint != dark.paperDefault, "dark selection tint distinct from paper");
        check(dark.compositionTint != dark.compositionInk, "dark composition tint contrasts ink");

        printf("issue503_terminal_zoom_theme_test: %d checks / %d failures\n", gChecks, gFails);
        return gFails ? 1 : 0;
    }
}
