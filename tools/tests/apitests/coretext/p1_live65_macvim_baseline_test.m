/* SPDX-License-Identifier: MPL-2.0
 * P1-LIVE-65: CoreText toll-free bridged NSFont metrics & flipped-CTM baseline test.
 * Verifies CTFontGetDescent / CTFontGetAscent / CTFontGetLeading on both CTFontRef
 * and toll-free bridged NSFont*, CTLineGetTypographicBounds, and offscreen
 * CGBitmapContext ink placement (both standard Y-up and flipped Y-down CTM,
 * matching MacVim's MMCoreTextView).
 */
#import <AppKit/AppKit.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond, const char *detail) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
    }
}

/* Scan an RGBA8 bitmap (row 0 = top of image) for dark pixels (luma < 200)
 * inside x in [x0, x1) and return [minRow, maxRow] in top-down pixel coords. */
static int find_ink_y_span(const uint8_t *rgba, int w, int h, int x0, int x1, int *minRowOut,
                           int *maxRowOut) {
    int minR = h, maxR = -1;
    if (x0 < 0)
        x0 = 0;
    if (x1 > w)
        x1 = w;
    for (int y = 0; y < h; y++) {
        const uint8_t *row = rgba + (size_t)y * (size_t)w * 4;
        for (int x = x0; x < x1; x++) {
            uint8_t r = row[x * 4 + 0];
            uint8_t g = row[x * 4 + 1];
            uint8_t b = row[x * 4 + 2];
            uint8_t a = row[x * 4 + 3];
            if (a > 32 && ((int)r + (int)g + (int)b) < 600) {
                if (y < minR)
                    minR = y;
                if (y > maxR)
                    maxR = y;
                break;
            }
        }
    }
    *minRowOut = minR;
    *maxRowOut = maxR;
    return maxR >= minR;
}

static CGContextRef create_white_rgba_context(int w, int h, uint8_t **bufOut) {
    size_t bytes = (size_t)w * (size_t)h * 4;
    uint8_t *buf = (uint8_t *)calloc(1, bytes);
    if (!buf)
        return NULL;
    memset(buf, 0xFF, bytes);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)w * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 1.0);
    *bufOut = buf;
    return ctx;
}

static void test_font_metrics(void) {
    NSFont *nsFont = [NSFont userFixedPitchFontOfSize:12.0];
    if (!nsFont)
        nsFont = [NSFont fontWithName:@"Courier" size:12.0];
    check("nsfont_created", nsFont != nil, "userFixedPitchFontOfSize returned nil");
    if (!nsFont)
        return;

    NSString *psName = [nsFont fontName];
    CTFontRef ctFont = CTFontCreateWithName((__bridge CFStringRef)psName, 12.0, NULL);
    check("ctfont_created", ctFont != NULL, "CTFontCreateWithName returned NULL");
    if (!ctFont)
        return;

    CTFontRef bridged = (__bridge CTFontRef)nsFont;

    CGFloat ctAsc = CTFontGetAscent(ctFont);
    CGFloat ctDesc = CTFontGetDescent(ctFont);
    CGFloat ctLead = CTFontGetLeading(ctFont);
    CGFloat ctXh = CTFontGetXHeight(ctFont);

    CGFloat nsCtAsc = CTFontGetAscent(bridged);
    CGFloat nsCtDesc = CTFontGetDescent(bridged);
    CGFloat nsCtLead = CTFontGetLeading(bridged);
    CGFloat nsCtXh = CTFontGetXHeight(bridged);
    CGFloat nsDescender = [nsFont descender];

    char msg[256];
    snprintf(msg, sizeof(msg), "ctDesc=%.4f", (double)ctDesc);
    check("ctfont_descent_positive", ctDesc > 0.5 && ctDesc < 12.0, msg);

    snprintf(msg, sizeof(msg), "nsCtDesc=%.4f ctDesc=%.4f", (double)nsCtDesc, (double)ctDesc);
    check("nsfont_ct_descent_positive", nsCtDesc > 0.5 && nsCtDesc < 12.0, msg);

    snprintf(msg, sizeof(msg), "nsCtDesc=%.4f ctDesc=%.4f", (double)nsCtDesc, (double)ctDesc);
    check("nsfont_ct_descent_matches_ctfont", fabs((double)(nsCtDesc - ctDesc)) < 0.05, msg);

    snprintf(msg, sizeof(msg), "nsDescender=%.4f nsCtDesc=%.4f", (double)nsDescender,
             (double)nsCtDesc);
    check("nsfont_descender_negative_opposite",
          nsDescender < -0.5 && fabs((double)(-nsDescender - nsCtDesc)) < 0.05, msg);

    snprintf(msg, sizeof(msg), "nsCtAsc=%.4f ctAsc=%.4f", (double)nsCtAsc, (double)ctAsc);
    check("nsfont_ct_ascent_matches_ctfont", ctAsc > 4.0 && fabs((double)(nsCtAsc - ctAsc)) < 0.05,
          msg);

    snprintf(msg, sizeof(msg), "nsCtLead=%.4f ctLead=%.4f", (double)nsCtLead, (double)ctLead);
    check("nsfont_ct_leading_matches_ctfont",
          nsCtLead >= 0.0 && fabs((double)(nsCtLead - ctLead)) < 0.05, msg);

    snprintf(msg, sizeof(msg), "nsCtXh=%.4f ctXh=%.4f", (double)nsCtXh, (double)ctXh);
    check("nsfont_ct_xheight_matches_ctfont", ctXh > 2.0 && fabs((double)(nsCtXh - ctXh)) < 0.05,
          msg);

    /* Also test CTFontCreateWithFontDescriptor parity with NSFont */
    CTFontDescriptorRef desc =
        CTFontDescriptorCreateWithNameAndSize((__bridge CFStringRef)psName, 12.0);
    CTFontRef descFont = desc ? CTFontCreateWithFontDescriptor(desc, 12.0, NULL) : NULL;
    if (desc)
        CFRelease(desc);
    CGFloat descFontDesc = descFont ? CTFontGetDescent(descFont) : -999.0;
    snprintf(msg, sizeof(msg), "descFontDesc=%.4f ctDesc=%.4f", (double)descFontDesc,
             (double)ctDesc);
    check("ctfont_descriptor_descent_matches",
          descFont != NULL && fabs((double)(descFontDesc - ctDesc)) < 0.05, msg);
    if (descFont)
        CFRelease(descFont);

    /* CTLineGetTypographicBounds with NSFont vs CTFont in kCTFontAttributeName */
    NSDictionary *nsAttrs = @{(__bridge id)kCTFontAttributeName : nsFont};
    NSDictionary *ctAttrs = @{(__bridge id)kCTFontAttributeName : (__bridge id)ctFont};
    NSAttributedString *nsAS = [[NSAttributedString alloc] initWithString:@"Hello"
                                                               attributes:nsAttrs];
    NSAttributedString *ctAS = [[NSAttributedString alloc] initWithString:@"Hello"
                                                               attributes:ctAttrs];
    CTLineRef nsLine = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)nsAS);
    CTLineRef ctLine = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)ctAS);

    CGFloat nsLA = 0, nsLD = 0, nsLL = 0;
    CGFloat ctLA = 0, ctLD = 0, ctLL = 0;
    double nsLW = CTLineGetTypographicBounds(nsLine, &nsLA, &nsLD, &nsLL);
    double ctLW = CTLineGetTypographicBounds(ctLine, &ctLA, &ctLD, &ctLL);

    snprintf(msg, sizeof(msg), "nsLD=%.4f ctLD=%.4f", (double)nsLD, (double)ctLD);
    check("ctline_nsfont_descent_positive_and_matches",
          nsLD > 0.5 && fabs((double)(nsLD - ctLD)) < 0.05, msg);

    snprintf(msg, sizeof(msg), "nsLA=%.4f ctLA=%.4f nsLW=%.2f ctLW=%.2f", (double)nsLA,
             (double)ctLA, nsLW, ctLW);
    check("ctline_nsfont_ascent_width_match",
          nsLA > 4.0 && fabs((double)(nsLA - ctLA)) < 0.05 && nsLW > 10.0 &&
              fabs(nsLW - ctLW) < 0.5,
          msg);

    /* Multi-run attributed string with two different NSFont sizes */
    NSFont *bigNSFont = [NSFont userFixedPitchFontOfSize:20.0];
    if (!bigNSFont)
        bigNSFont = [NSFont fontWithName:psName size:20.0];
    NSMutableAttributedString *multiAS = [[NSMutableAttributedString alloc] initWithString:@"abCD"];
    [multiAS addAttribute:(__bridge NSString *)kCTFontAttributeName
                    value:nsFont
                    range:NSMakeRange(0, 2)];
    [multiAS addAttribute:(__bridge NSString *)kCTFontAttributeName
                    value:bigNSFont
                    range:NSMakeRange(2, 2)];
    CTLineRef multiLine = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)multiAS);
    CGFloat multiA = 0, multiD = 0, multiL = 0;
    (void)CTLineGetTypographicBounds(multiLine, &multiA, &multiD, &multiL);
    CFArrayRef runs = CTLineGetGlyphRuns(multiLine);
    CFIndex runCount = runs ? CFArrayGetCount(runs) : 0;
    snprintf(msg, sizeof(msg), "runCount=%ld multiA=%.2f nsLA=%.2f", (long)runCount, (double)multiA,
             (double)nsLA);
    check("ctline_multirun_nsfont_recognized", runCount >= 2 && multiA > nsLA + 2.0, msg);

    CFRelease(multiLine);
    CFRelease(nsLine);
    CFRelease(ctLine);
    CFRelease(ctFont);
}

static void test_bitmap_baselines(void) {
    NSFont *nsFont = [NSFont userFixedPitchFontOfSize:12.0];
    if (!nsFont)
        nsFont = [NSFont fontWithName:@"Courier" size:12.0];
    if (!nsFont)
        return;
    CTFontRef bridged = (__bridge CTFontRef)nsFont;
    CGFloat asc = CTFontGetAscent(bridged);
    CGFloat desc = CTFontGetDescent(bridged);
    CGFloat lead = CTFontGetLeading(bridged);
    int cellH = (int)ceil((double)(asc + desc + lead));
    if (cellH < 12)
        cellH = 15;

    const int W = 160;
    const int H = 60;
    const int rowTop = 16;
    const int rowBottom = rowTop + cellH;
    char msg[256];

    NSDictionary *attrs = @{
        (__bridge id)kCTFontAttributeName : nsFont,
        (__bridge id)
        kCTForegroundColorAttributeName : (__bridge id)CGColorGetConstantColor(kCGColorBlack),
    };
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:@"HHH" attributes:attrs];
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)as);

    /* 1. Standard Y-up CGBitmapContext with CTLineDraw */
    {
        uint8_t *buf = NULL;
        CGContextRef ctx = create_white_rgba_context(W, H, &buf);
        check("ctx_yup_created", ctx != NULL, "CGBitmapContextCreate failed");
        if (ctx) {
            /* In Y-up coords, cell [rowTop..rowBottom] in top-down pixels maps to
             * y_up in [H - rowBottom .. H - rowTop]. Baseline is at cell bottom + descent. */
            CGFloat baselineYup = (CGFloat)(H - rowBottom) + desc;
            CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
            CGContextSetTextPosition(ctx, 10.0, baselineYup);
            CTLineDraw(line, ctx);

            int minR = 0, maxR = 0;
            int hasInk = find_ink_y_span(buf, W, H, 5, 100, &minR, &maxR);
            /* Uppercase 'H' ink bottom sits on the baseline: top-down row ~= rowBottom - desc. */
            double expectedBaselineRow = (double)rowBottom - (double)desc;
            snprintf(msg, sizeof(msg), "hasInk=%d ink=[%d..%d] cell=[%d..%d] expBase=%.1f", hasInk,
                     minR, maxR, rowTop, rowBottom, expectedBaselineRow);
            check("yup_ctline_ink_inside_cell",
                  hasInk && minR >= rowTop - 1 && maxR <= rowBottom &&
                      fabs((double)maxR - expectedBaselineRow) <= 2.5,
                  msg);
            CGContextRelease(ctx);
            free(buf);
        }
    }

    /* 2. Flipped Y-down CTM (matching MMCoreTextView) with CTLineDraw */
    {
        uint8_t *buf = NULL;
        CGContextRef ctx = create_white_rgba_context(W, H, &buf);
        check("ctx_ydown_ctline_created", ctx != NULL, "CGBitmapContextCreate failed");
        if (ctx) {
            CGContextTranslateCTM(ctx, 0.0, (CGFloat)H);
            CGContextScaleCTM(ctx, 1.0, -1.0);
            CGContextSetTextMatrix(ctx, CGAffineTransformMake(1.0, 0.0, 0.0, -1.0, 0.0, 0.0));
            CGFloat baselineYdown = (CGFloat)rowBottom - desc;
            CGContextSetTextPosition(ctx, 10.0, baselineYdown);
            CTLineDraw(line, ctx);

            int minR = 0, maxR = 0;
            int hasInk = find_ink_y_span(buf, W, H, 5, 100, &minR, &maxR);
            double expectedBaselineRow = (double)rowBottom - (double)desc;
            snprintf(msg, sizeof(msg),
                     "hasInk=%d ink=[%d..%d] cell=[%d..%d] expBase=%.1f desc=%.2f", hasInk, minR,
                     maxR, rowTop, rowBottom, expectedBaselineRow, (double)desc);
            check("ydown_ctline_ink_inside_cell",
                  hasInk && minR >= rowTop - 1 && maxR <= rowBottom &&
                      fabs((double)maxR - expectedBaselineRow) <= 2.5,
                  msg);
            CGContextRelease(ctx);
            free(buf);
        }
    }

    /* 3. Flipped Y-down CTM (matching MMCoreTextView) with CTFontDrawGlyphs */
    {
        uint8_t *buf = NULL;
        CGContextRef ctx = create_white_rgba_context(W, H, &buf);
        check("ctx_ydown_drawglyphs_created", ctx != NULL, "CGBitmapContextCreate failed");
        if (ctx) {
            CGContextTranslateCTM(ctx, 0.0, (CGFloat)H);
            CGContextScaleCTM(ctx, 1.0, -1.0);
            CGContextSetTextMatrix(ctx, CGAffineTransformMake(1.0, 0.0, 0.0, -1.0, 0.0, 0.0));
            CGFloat baselineYdown = (CGFloat)rowBottom - desc;
            CGContextSetTextPosition(ctx, 10.0, baselineYdown);

            UniChar chars[3] = {'H', 'H', 'H'};
            CGGlyph glyphs[3] = {0, 0, 0};
            CGSize advs[3] = {CGSizeZero, CGSizeZero, CGSizeZero};
            CTFontGetGlyphsForCharacters(bridged, chars, glyphs, 3);
            CTFontGetAdvancesForGlyphs(bridged, kCTFontOrientationHorizontal, glyphs, advs, 3);
            CGPoint positions[3];
            CGFloat x = 0.0;
            for (int i = 0; i < 3; i++) {
                positions[i] = CGPointMake(x, 0.0);
                x += advs[i].width;
            }
            CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 1.0);
            CTFontDrawGlyphs(bridged, glyphs, positions, 3, ctx);

            int minR = 0, maxR = 0;
            int hasInk = find_ink_y_span(buf, W, H, 5, 100, &minR, &maxR);
            double expectedBaselineRow = (double)rowBottom - (double)desc;
            snprintf(msg, sizeof(msg),
                     "hasInk=%d ink=[%d..%d] cell=[%d..%d] expBase=%.1f desc=%.2f", hasInk, minR,
                     maxR, rowTop, rowBottom, expectedBaselineRow, (double)desc);
            check("ydown_drawglyphs_ink_inside_cell",
                  hasInk && minR >= rowTop - 1 && maxR <= rowBottom &&
                      fabs((double)maxR - expectedBaselineRow) <= 2.5,
                  msg);
            CGContextRelease(ctx);
            free(buf);
        }
    }

    CFRelease(line);
}

int main(void) {
    @autoreleasepool {
        test_font_metrics();
        test_bitmap_baselines();
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("P1-LIVE-65-CORETEXT-BASELINE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
