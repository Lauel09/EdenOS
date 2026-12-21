/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p8_font4_appkit_typography.m -- Strictly macOS-clean AppKit typography probe
 * for P8-FONT-4 + P0-LIVE-2 + P0-LIVE-9 (QA-04) + P2-LIVE-1:
 *   - NSFont 13pt system & UI font defaults parity with macOS host
 *   - NSTextField rendering of "0123456789 Kernel 24.1.0 • 16 GB" and every
 *     individual ASCII digit '0'..'9' at both 1x and 2x backing scale
 *   - 2x HiDPI pixel scale & ink ratio verification (guards against 1x micro-glyphs)
 *   - Normal inter-word spacing in both NSString metrics and rendered NSTextField
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void emit_check(const char *key, int ok, const char *info) {
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
    if (info && info[0] != '\0')
        printf("INFO %s: %s\n", key, info);
    if (!ok)
        gFails++;
}

typedef struct {
    int nonZeroPixels;
    uint64_t alphaSum;
    int minX;
    int maxX;
    int minY;
    int maxY;
    int maxInternalGapCols;
} RenderStats;

static RenderStats render_textfield(NSString *text, CGFloat ptW, CGFloat ptH, CGFloat scale,
                                    NSFont *font) {
    RenderStats st;
    memset(&st, 0, sizeof(st));
    st.minX = 1000000;
    st.maxX = -1;
    st.minY = 1000000;
    st.maxY = -1;

    int pixW = (int)lrint(ptW * scale);
    int pixH = (int)lrint(ptH * scale);
    if (pixW <= 0 || pixH <= 0)
        return st;

    uint8_t *buf = (uint8_t *)calloc((size_t)(pixW * pixH * 4), 1);
    if (!buf)
        return st;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cgCtx =
        CGBitmapContextCreate(buf, (size_t)pixW, (size_t)pixH, 8, (size_t)(pixW * 4), cs,
                              (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!cgCtx) {
        free(buf);
        return st;
    }

    CGContextSaveGState(cgCtx);
    /* Flipped coordinate system matching NSTextField (-isFlipped == YES) at backing scale */
    CGContextTranslateCTM(cgCtx, 0.0, (CGFloat)pixH);
    CGContextScaleCTM(cgCtx, scale, -scale);

    NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithCGContext:cgCtx flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gc];

    NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(0.0, 0.0, ptW, ptH)];
    [tf setBezeled:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setFont:font];
    [tf setTextColor:[NSColor whiteColor]];
    [tf setStringValue:text];
    [tf drawRect:[tf bounds]];
    [tf release];

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(cgCtx);
    CGContextRelease(cgCtx);

    uint8_t *colHasInk = (uint8_t *)calloc((size_t)pixW, 1);
    for (int y = 0; y < pixH; y++) {
        for (int x = 0; x < pixW; x++) {
            uint8_t a = buf[(y * pixW + x) * 4 + 3];
            st.alphaSum += a;
            if (a > 8) {
                st.nonZeroPixels++;
                if (x < st.minX)
                    st.minX = x;
                if (x > st.maxX)
                    st.maxX = x;
                if (y < st.minY)
                    st.minY = y;
                if (y > st.maxY)
                    st.maxY = y;
                if (colHasInk)
                    colHasInk[x] = 1;
            }
        }
    }

    if (colHasInk && st.maxX > st.minX) {
        int curGap = 0;
        int maxGap = 0;
        for (int x = st.minX; x <= st.maxX; x++) {
            if (!colHasInk[x]) {
                curGap++;
                if (curGap > maxGap)
                    maxGap = curGap;
            } else {
                curGap = 0;
            }
        }
        st.maxInternalGapCols = maxGap;
    }

    free(colHasInk);
    free(buf);
    return st;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. NSFont 13pt system & UI font default sizes (diff-oracle parity with macOS) */
    printf("CHECK systemFontSize: %.1f\n", (double)[NSFont systemFontSize]);
    printf("CHECK smallSystemFontSize: %.1f\n", (double)[NSFont smallSystemFontSize]);
    printf("CHECK labelFontSize: %.1f\n", (double)[NSFont labelFontSize]);

    NSFont *sys0 = [NSFont systemFontOfSize:0.0];
    NSFont *bold0 = [NSFont boldSystemFontOfSize:0.0];
    NSFont *msg0 = [NSFont messageFontOfSize:0.0];
    NSFont *ctrl0 = [NSFont controlContentFontOfSize:0.0];
    NSFont *lbl0 = [NSFont labelFontOfSize:0.0];
    NSFont *menu0 = [NSFont menuFontOfSize:0.0];
    NSFont *mbar0 = [NSFont menuBarFontOfSize:0.0];
    NSFont *tip0 = [NSFont toolTipsFontOfSize:0.0];
    NSFont *usr0 = [NSFont userFontOfSize:0.0];
    NSFont *fix0 = [NSFont userFixedPitchFontOfSize:0.0];

    printf("CHECK systemFont_0: %.1f\n", (double)[sys0 pointSize]);
    printf("CHECK boldSystemFont_0: %.1f\n", (double)[bold0 pointSize]);
    printf("CHECK messageFont_0: %.1f\n", (double)[msg0 pointSize]);
    printf("CHECK controlContentFont_0: %.1f\n", (double)[ctrl0 pointSize]);
    printf("CHECK labelFont_0: %.1f\n", (double)[lbl0 pointSize]);
    printf("CHECK menuFont_0: %.1f\n", (double)[menu0 pointSize]);
    printf("CHECK menuBarFont_0: %.1f\n", (double)[mbar0 pointSize]);
    printf("CHECK toolTipsFont_0: %.1f\n", (double)[tip0 pointSize]);
    printf("CHECK userFont_0: %.1f\n", (double)[usr0 pointSize]);
    printf("CHECK userFixedPitchFont_0: %.1f\n", (double)[fix0 pointSize]);

    NSFont *sys13 = [NSFont systemFontOfSize:13.0];
    NSFont *bold13 = [NSFont boldSystemFontOfSize:13.0];
    double asc = (double)[sys13 ascender];
    double desc = (double)[sys13 descender];
    double xh = (double)[sys13 xHeight];
    double ch = (double)[sys13 capHeight];

    char info[256];
    snprintf(info, sizeof(info), "asc=%.2f desc=%.2f xH=%.2f capH=%.2f", asc, desc, xh, ch);
    int metricsSane =
        (sys13 != nil && bold13 != nil && asc > 8.0 && asc < 18.0 && desc < -1.0 && desc > -8.0 &&
         xh > 4.0 && xh < 12.0 && ch > 6.0 && ch < 14.0 && asc > ch && ch > xh);
    emit_check("sys13_metrics_bounds", metricsSane, info);

    /* 2. NSTextField rendering of every ASCII digit '0'..'9' at 1x and 2x */
    int allDigits1x = 1;
    int allDigits2x = 1;
    int allDigitsHiDPI = 1;
    for (int d = 0; d < 10; d++) {
        char chStr[2] = {(char)('0' + d), '\0'};
        NSString *nsDigit = [NSString stringWithUTF8String:chStr];
        RenderStats s1 = render_textfield(nsDigit, 24.0, 24.0, 1.0, sys13);
        RenderStats s2 = render_textfield(nsDigit, 24.0, 24.0, 2.0, sys13);
        double ratio =
            (s1.nonZeroPixels > 0) ? ((double)s2.nonZeroPixels / (double)s1.nonZeroPixels) : 0.0;
        int ok1 = (s1.nonZeroPixels >= 8 && s1.alphaSum > 500);
        int ok2 = (s2.nonZeroPixels >= 30 && s2.alphaSum > 2000);
        int okRatio = (ratio >= 2.2);
        if (!ok1)
            allDigits1x = 0;
        if (!ok2)
            allDigits2x = 0;
        if (!okRatio)
            allDigitsHiDPI = 0;
        char key[48];
        snprintf(key, sizeof(key), "digit_%d_1x_2x", d);
        snprintf(info, sizeof(info), "1x_px=%d 2x_px=%d ratio=%.2f", s1.nonZeroPixels,
                 s2.nonZeroPixels, ratio);
        emit_check(key, ok1 && ok2 && okRatio, info);
    }
    emit_check("digits_0_9_all_1x", allDigits1x, "every digit 0..9 renders ink at 1x");
    emit_check("digits_0_9_all_2x", allDigits2x, "every digit 0..9 renders ink at 2x");
    emit_check("digits_0_9_hidpi_ratio", allDigitsHiDPI, "every digit 2x/1x pixel ratio >= 2.2");

    /* 3. Full NSTextField string "0123456789 Kernel 24.1.0 • 16 GB" at 1x and 2x */
    NSString *fullStr = @"0123456789 Kernel 24.1.0 \xE2\x80\xA2 16 GB";
    RenderStats f1 = render_textfield(fullStr, 360.0, 28.0, 1.0, sys13);
    RenderStats f2 = render_textfield(fullStr, 360.0, 28.0, 2.0, sys13);
    int w1 = (f1.maxX >= f1.minX) ? (f1.maxX - f1.minX + 1) : 0;
    int h1 = (f1.maxY >= f1.minY) ? (f1.maxY - f1.minY + 1) : 0;
    int w2 = (f2.maxX >= f2.minX) ? (f2.maxX - f2.minX + 1) : 0;
    int h2 = (f2.maxY >= f2.minY) ? (f2.maxY - f2.minY + 1) : 0;
    double pxRatio =
        (f1.nonZeroPixels > 0) ? ((double)f2.nonZeroPixels / (double)f1.nonZeroPixels) : 0.0;
    double wRatio = (w1 > 0) ? ((double)w2 / (double)w1) : 0.0;
    double hRatio = (h1 > 0) ? ((double)h2 / (double)h1) : 0.0;

    snprintf(info, sizeof(info), "px=%d bbox=%dx%d", f1.nonZeroPixels, w1, h1);
    emit_check("textfield_full_1x", f1.nonZeroPixels >= 200 && w1 >= 140 && h1 >= 8, info);

    snprintf(info, sizeof(info), "px=%d bbox=%dx%d", f2.nonZeroPixels, w2, h2);
    emit_check("textfield_full_2x", f2.nonZeroPixels >= 800 && w2 >= 280 && h2 >= 16, info);

    snprintf(info, sizeof(info), "pxRatio=%.2f wRatio=%.2f hRatio=%.2f", pxRatio, wRatio, hRatio);
    emit_check("textfield_hidpi_scale",
               pxRatio >= 2.2 && wRatio >= 1.85 && wRatio <= 2.15 && hRatio >= 1.80 &&
                   hRatio <= 2.25,
               info);

    /* 4. Normal inter-word spacing (no 2x gap) */
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:sys13 forKey:NSFontAttributeName];
    CGFloat wPair = [@"Kernel 24" sizeWithAttributes:attrs].width;
    CGFloat wJoined = [@"Kernel24" sizeWithAttributes:attrs].width;
    double spaceW = (double)(wPair - wJoined);
    double spaceEm = spaceW / 13.0;
    snprintf(info, sizeof(info), "wPair=%.2f wJoined=%.2f spaceW=%.2f em=%.3f", (double)wPair,
             (double)wJoined, spaceW, spaceEm);
    emit_check("word_spacing_metrics", spaceEm >= 0.16 && spaceEm <= 0.42, info);

    RenderStats sp1 = render_textfield(@"Kernel 24", 160.0, 28.0, 1.0, sys13);
    snprintf(info, sizeof(info), "maxGapCols=%d px=%d", sp1.maxInternalGapCols, sp1.nonZeroPixels);
    emit_check("word_spacing_rendered",
               sp1.nonZeroPixels >= 80 && sp1.maxInternalGapCols >= 1 &&
                   sp1.maxInternalGapCols <= 9,
               info);

    printf("PROBE_DONE FAILS=%d\n", gFails);
    [pool release];
    return gFails == 0 ? 0 : 1;
}
