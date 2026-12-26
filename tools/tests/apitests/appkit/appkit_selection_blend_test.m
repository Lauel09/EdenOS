/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Verify NSLayoutManager selection fill alpha-blends over the background in
 * both light and dark mode, leaving plain text readable inside and outside
 * the selection. */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <math.h>
#import <stdio.h>
#import <stdlib.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    if (!cond) {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static void renderSelectionSample(NSAppearanceName appearanceName, NSColor *bgColor,
                                  NSColor *textColor, NSColor *selColor, double *outSelLum,
                                  double *outUnselLum, int *outHasTextContrast) {
    NSAppearance *app = [NSAppearance appearanceNamed:appearanceName];
    NSAppearance *prev = [NSAppearance currentAppearance];
    if (app != nil)
        [NSAppearance setCurrentAppearance:app];

    const size_t W = 240, H = 60;
    unsigned char *buf = calloc(W * H * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                            (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithGraphicsPort:cg flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];

    /* Fill solid background */
    [bgColor setFill];
    NSRectFill(NSMakeRect(0, 0, W, H));

    /* Set up a plain-text NSTextView with half the text selected */
    NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
    [tv setDrawsBackground:NO];
    [tv setTextColor:textColor];
    [tv setFont:[NSFont fontWithName:@"Helvetica" size:16.0]];
    [tv setString:@"SelectedPlain Unselected"];
    if (selColor != nil) {
        [tv setSelectedTextAttributes:[NSDictionary
                                          dictionaryWithObject:selColor
                                                        forKey:NSBackgroundColorAttributeName]];
    }
    [tv setSelectedRange:NSMakeRange(0, 13)];

    NSLayoutManager *lm = [tv layoutManager];
    NSTextContainer *tc = [tv textContainer];
    [lm ensureLayoutForTextContainer:tc];
    NSRange glyphRange = [lm glyphRangeForTextContainer:tc];

    /* Draw in flipped coordinates so y=0 is at the top of the bitmap */
    NSGraphicsContext *flipped = [NSGraphicsContext graphicsContextWithGraphicsPort:cg flipped:YES];
    [NSGraphicsContext setCurrentContext:flipped];
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, 0, H);
    CGContextScaleCTM(cg, 1, -1);

    [lm drawBackgroundForGlyphRange:glyphRange atPoint:NSMakePoint(4, 10)];
    [lm drawGlyphsForGlyphRange:glyphRange atPoint:NSMakePoint(4, 10)];

    CGContextRestoreGState(cg);
    CGContextFlush(cg);
    [NSGraphicsContext restoreGraphicsState];
    [NSAppearance setCurrentAppearance:prev];

    /* Helper to compute luminance at top-down (x, y) from RGBA8 buffer */
    double (^lumAt)(size_t, size_t) = ^double(size_t x, size_t y) {
        const unsigned char *p = buf + (y * W + x) * 4;
        return (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
    };

    /* Measure selection background pixel (top margin of selection rect, x=10, y=11)
     * and unselected background pixel (x=220, y=11), plus contrast inside selection. */
    double selLum = lumAt(10, 11);
    double unselLum = lumAt(220, 11);

    /* Scan the glyph band inside the selection for peak contrast against selLum */
    double maxDiff = 0.0;
    for (size_t y = 12; y < 28; y++) {
        for (size_t x = 6; x < 95; x++) {
            double lum = lumAt(x, y);
            double diff = fabs(lum - selLum);
            if (diff > maxDiff)
                maxDiff = diff;
        }
    }

    CGContextRelease(cg);
    free(buf);

    *outSelLum = selLum;
    *outUnselLum = unselLum;
    *outHasTextContrast = (maxDiff > 0.35) ? 1 : 0;
}

int main(void) {
    @autoreleasepool {

        /* Translucent 30%-alpha accent blue (matches EdenOS selectedTextBackgroundColor) */
        NSColor *translucentBlue = [NSColor colorWithCalibratedRed:0.18
                                                             green:0.49
                                                              blue:0.96
                                                             alpha:0.30];

        /* 1. Light mode with translucent selection color:
     * With SourceOver over white (1.0), blended lum ~ 0.84.
     * With Copy (bug), premultiplied 30%-alpha blue yields lum ~ 0.14 (dark navy). */
        double lightSelLum = 0.0, lightUnselLum = 0.0;
        int lightContrast = 0;
        renderSelectionSample(NSAppearanceNameAqua, [NSColor whiteColor], [NSColor blackColor],
                              translucentBlue, &lightSelLum, &lightUnselLum, &lightContrast);
        printf("LIGHT translucent: selLum=%.3f unselLum=%.3f contrast=%d\n", lightSelLum,
               lightUnselLum, lightContrast);
        check(lightUnselLum > 0.95, "light_unselected_bg_white");
        check(lightSelLum > 0.65 && lightSelLum < 0.96, "light_selection_blended_over_white");
        check(lightContrast == 1, "light_selected_text_readable");

        /* 2. Dark mode with translucent selection color:
     * With SourceOver over dark gray (0.12), blended lum ~ 0.23, white text contrast > 0.5. */
        double darkSelLum = 0.0, darkUnselLum = 0.0;
        int darkContrast = 0;
        renderSelectionSample(NSAppearanceNameDarkAqua,
                              [NSColor colorWithCalibratedRed:0.12 green:0.12 blue:0.12 alpha:1.0],
                              [NSColor whiteColor], translucentBlue, &darkSelLum, &darkUnselLum,
                              &darkContrast);
        printf("DARK translucent: selLum=%.3f unselLum=%.3f contrast=%d\n", darkSelLum,
               darkUnselLum, darkContrast);
        check(darkUnselLum < 0.20, "dark_unselected_bg_dark");
        check(darkSelLum > 0.15 && darkSelLum < 0.60, "dark_selection_blended_over_dark");
        check(darkContrast == 1, "dark_selected_text_readable");

        /* 3. Default [NSColor selectedTextBackgroundColor] in light mode */
        double defSelLum = 0.0, defUnselLum = 0.0;
        int defContrast = 0;
        renderSelectionSample(NSAppearanceNameAqua, [NSColor whiteColor], [NSColor blackColor], nil,
                              &defSelLum, &defUnselLum, &defContrast);
        printf("LIGHT default selectedTextBackgroundColor: selLum=%.3f unselLum=%.3f contrast=%d\n",
               defSelLum, defUnselLum, defContrast);
        check(defSelLum > 0.55 && defSelLum < 0.98, "light_default_selection_blended");
        check(defContrast == 1, "light_default_selected_text_readable");

        printf("SUMMARY appkit_selection_blend_test fails=%d\n", g_fails);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-SELECTION-BLEND-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
