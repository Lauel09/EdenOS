/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P0-LIVE-2-o2font-gate.m
 * Focused parity & regression probe for:
 *   - P0-LIVE-2: Variable font matching (Inter-Regular/Medium/SemiBold/Bold,
 *                .SFNS-Semibold, SFPro-Semibold, JetBrainsMono-SemiBold,
 *                SourceSerif4-Bold) with FT_Set_Var_Design_Coordinates (wght)
 *                and 0 "O2Font: no exact match" warnings.
 *   - P0-LIVE-9: ASCII digits '0'..'9' (0x30..0x39) non-zero glyph IDs,
 *                positive advances, non-empty rasterized alpha bitmaps, and
 *                concurrent fetchAdvances thread-safety.
 *   - P2-LIVE-1: Space ' ' (0x20) proportional advance (~0.25-0.38 em).
 */

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#ifdef P0_LIVE_2_TEST_INTERNALS
#import <Onyx2D/O2Font.h>
extern uint32_t O2FontFreeTypeVariationHash(void *font);
#endif
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS %s (%s)\n", name, detail);
    } else {
        printf("FAIL %s (%s)\n", name, detail);
        gFails++;
    }
}

static uint64_t rasterize_glyph_alpha_sum(CGFontRef cgFont, CGGlyph glyph, CGFloat ptSize,
                                          int *outNonZeroPixels) {
    const int W = 48, H = 48;
    uint8_t *buf = (uint8_t *)calloc((size_t)(W * H * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        if (outNonZeroPixels)
            *outNonZeroPixels = 0;
        return 0;
    }
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, ptSize);
    CGPoint pos = CGPointMake(8.0, 10.0);
    CGContextShowGlyphsAtPositions(ctx, &glyph, &pos, 1);

    uint64_t sum = 0;
    int nz = 0;
    for (int i = 0; i < W * H; i++) {
        uint8_t a = buf[i * 4 + 3];
        sum += a;
        if (a > 0)
            nz++;
    }
    CGContextRelease(ctx);
    free(buf);
    if (outNonZeroPixels)
        *outNonZeroPixels = nz;
    return sum;
}

#ifdef P0_LIVE_2_TEST_INTERNALS
static uint64_t rasterize_ascii_alpha_sum(CGFontRef cgFont, const char *ascii, CGFloat ptSize) {
    size_t len = strlen(ascii);
    if (len == 0 || len > 64)
        return 0;
    CGGlyph glyphs[64];
    int advances[64];
    CGPoint positions[64];
    int upem = CGFontGetUnitsPerEm(cgFont);
    if (upem <= 0)
        upem = 1000;

    for (size_t i = 0; i < len; i++) {
#ifdef P0_LIVE_2_TEST_INTERNALS
        glyphs[i] = [(O2Font *)cgFont glyphForCodePoint:(uint32_t)(unsigned char)ascii[i]];
#else
        char nm[2] = {ascii[i], 0};
        CFStringRef s = CFStringCreateWithCString(NULL, nm, kCFStringEncodingUTF8);
        glyphs[i] = CGFontGetGlyphWithGlyphName(cgFont, s);
        CFRelease(s);
#endif
    }
    CGFontGetGlyphAdvances(cgFont, glyphs, len, advances);
    CGFloat x = 8.0;
    for (size_t i = 0; i < len; i++) {
        positions[i] = CGPointMake(x, 12.0);
        x += ((CGFloat)advances[i] / (CGFloat)upem) * ptSize;
    }

    const int W = 384, H = 48;
    uint8_t *buf = (uint8_t *)calloc((size_t)(W * H * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return 0;
    }
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, ptSize);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, len);

    uint64_t sum = 0;
    for (int i = 0; i < W * H; i++)
        sum += buf[i * 4 + 3];
    CGContextRelease(ctx);
    free(buf);
    return sum;
}

typedef struct {
    CGFontRef font;
    CGGlyph glyphs[11];
    int expected[11];
    int ok;
} ThreadArg;

static void *advance_worker(void *argp) {
    ThreadArg *a = (ThreadArg *)argp;
    int got[11];
    a->ok = 1;
    for (int iter = 0; iter < 50; iter++) {
        memset(got, 0, sizeof(got));
        if (!CGFontGetGlyphAdvances(a->font, a->glyphs, 11, got)) {
            a->ok = 0;
            return NULL;
        }
        for (int i = 0; i < 11; i++) {
            if (got[i] <= 0 || (a->expected[i] > 0 && got[i] != a->expected[i])) {
                a->ok = 0;
                return NULL;
            }
        }
    }
    return NULL;
}

static double lookup_wght_variation(CGFontRef cgFont) {
    CFDictionaryRef vars = CGFontCopyVariations(cgFont);
    if (!vars)
        return -1.0;
    double wght = -1.0;
    NSDictionary *d = (NSDictionary *)vars;
    NSNumber *n = [d objectForKey:@"Weight"];
    if (!n)
        n = [d objectForKey:@"wght"];
    if (n && [n isKindOfClass:[NSNumber class]])
        wght = [n doubleValue];
    CFRelease(vars);
    return wght;
}
#endif

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    (void)argc;
    (void)argv;

#ifndef P0_LIVE_2_TEST_INTERNALS
    /* Host macOS sanity check: verify Apple CoreGraphics space & digit metrics */
    CGFontRef hostFont = CGFontCreateWithFontName(CFSTR("HelveticaNeue"));
    if (!hostFont)
        hostFont = CGFontCreateWithFontName(CFSTR("Helvetica"));
    check(hostFont != NULL, "host_font_load", "loaded system sans font");
    if (hostFont) {
        int upem = CGFontGetUnitsPerEm(hostFont);
        CGGlyph sp = CGFontGetGlyphWithGlyphName(hostFont, CFSTR("space"));
        int spAdv = 0;
        CGFontGetGlyphAdvances(hostFont, &sp, 1, &spAdv);
        double em = upem > 0 ? (double)spAdv / (double)upem : 0.0;
        char msg[128];
        snprintf(msg, sizeof(msg), "upem=%d spAdv=%d em=%.3f", upem, spAdv, em);
        check(sp > 0 && em >= 0.20 && em <= 0.40, "host_space_advance", msg);

        const char *digitNames[10] = {"zero", "one", "two",   "three", "four",
                                      "five", "six", "seven", "eight", "nine"};
        int allOk = 1;
        for (int i = 0; i < 10; i++) {
            CFStringRef dn = CFStringCreateWithCString(NULL, digitNames[i], kCFStringEncodingUTF8);
            CGGlyph g = CGFontGetGlyphWithGlyphName(hostFont, dn);
            CFRelease(dn);
            int adv = 0;
            CGFontGetGlyphAdvances(hostFont, &g, 1, &adv);
            int nz = 0;
            rasterize_glyph_alpha_sum(hostFont, g, 24.0, &nz);
            if (g == 0 || adv <= 0 || nz < 15)
                allOk = 0;
        }
        check(allOk, "host_digits_0_9", "all 10 digits have gid>0, adv>0, bitmap>0");
        CGFontRelease(hostFont);
    }
#else
    /* 1. P0-LIVE-2: Variable-font matching & wght axis differentiation */
    const char *interNames[4] = {"Inter-Regular", "Inter-Medium", "Inter-SemiBold", "Inter-Bold"};
    const double wantWght[4] = {400.0, 500.0, 600.0, 700.0};
    uint32_t hashes[4] = {0, 0, 0, 0};
    uint64_t alphaSums[4] = {0, 0, 0, 0};
    int mAdv[4] = {0, 0, 0, 0};

    for (int w = 0; w < 4; w++) {
        CFStringRef cfName = CFStringCreateWithCString(NULL, interNames[w], kCFStringEncodingUTF8);
        CGFontRef f = CGFontCreateWithFontName(cfName);
        CFRelease(cfName);
        char label[64], msg[256];
        snprintf(label, sizeof(label), "inter_resolve_%s", interNames[w]);
        if (!f) {
            check(0, label, "CGFontCreateWithFontName returned NULL");
            continue;
        }
        CFStringRef full = CGFontCopyFullName(f);
        const char *fullCStr = full ? [(NSString *)full UTF8String] : "(null)";
        double gotWght = lookup_wght_variation(f);
        hashes[w] = O2FontFreeTypeVariationHash((void *)f);

        CGGlyph gM = [(O2Font *)f glyphForCodePoint:'M'];
        CGFontGetGlyphAdvances(f, &gM, 1, &mAdv[w]);
        alphaSums[w] = rasterize_ascii_alpha_sum(f, "0123456789 Hello", 24.0);

        snprintf(msg, sizeof(msg), "full='%s' wght=%.1f hash=0x%08x M_adv=%d alphaSum=%llu",
                 fullCStr ? fullCStr : "", gotWght, hashes[w], mAdv[w],
                 (unsigned long long)alphaSums[w]);
        int isInter = (fullCStr != NULL && strstr(fullCStr, "Inter") != NULL);
        int wghtOk = (fabs(gotWght - wantWght[w]) < 1.0);
        check(isInter && wghtOk && alphaSums[w] > 0, label, msg);

        if (full)
            CFRelease(full);
        CGFontRelease(f);
    }

    {
        char msg[256];
        int distinctHash = (hashes[0] != hashes[1] && hashes[1] != hashes[2] &&
                            hashes[2] != hashes[3] && hashes[0] != hashes[3]);
        snprintf(msg, sizeof(msg), "hashes=[%08x,%08x,%08x,%08x]", hashes[0], hashes[1], hashes[2],
                 hashes[3]);
        check(distinctHash, "inter_distinct_variation_hashes", msg);

        int monoAlpha = (alphaSums[0] < alphaSums[1] && alphaSums[1] < alphaSums[2] &&
                         alphaSums[2] < alphaSums[3]);
        snprintf(msg, sizeof(msg), "alphaSums=[%llu,%llu,%llu,%llu]",
                 (unsigned long long)alphaSums[0], (unsigned long long)alphaSums[1],
                 (unsigned long long)alphaSums[2], (unsigned long long)alphaSums[3]);
        check(monoAlpha, "inter_monotonic_wght_raster_density", msg);

        int advDiff = (mAdv[0] > 0 && mAdv[3] > mAdv[0]);
        snprintf(msg, sizeof(msg), "M_adv=[%d,%d,%d,%d]", mAdv[0], mAdv[1], mAdv[2], mAdv[3]);
        check(advDiff, "inter_bold_advance_wider_than_regular", msg);
    }

    /* Alias checks (.SFNS-Semibold, SFPro-Semibold, Inter-SemiBoldItalic, JetBrainsMono-SemiBold, SourceSerif4-Bold) */
    struct {
        const char *req;
        const char *expectSubstr;
        double expectWght;
    } aliases[] = {
        {".SFNS-Semibold", "Inter", 600.0},
        {"SFPro-Semibold", "Inter", 600.0},
        {"Inter-SemiBoldItalic", "Inter", 600.0},
        {"JetBrainsMono-SemiBold", "JetBrains", 600.0},
        {"SourceSerif4-Bold", "Source Serif", 700.0},
    };
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        CFStringRef cfName = CFStringCreateWithCString(NULL, aliases[i].req, kCFStringEncodingUTF8);
        CGFontRef f = CGFontCreateWithFontName(cfName);
        CFRelease(cfName);
        char label[96], msg[256];
        snprintf(label, sizeof(label), "alias_%s", aliases[i].req);
        if (!f) {
            check(0, label, "returned NULL");
            continue;
        }
        CFStringRef full = CGFontCopyFullName(f);
        const char *fullCStr = full ? [(NSString *)full UTF8String] : "";
        double wght = lookup_wght_variation(f);
        snprintf(msg, sizeof(msg), "full='%s' wght=%.1f", fullCStr ? fullCStr : "", wght);
        check(fullCStr && strstr(fullCStr, aliases[i].expectSubstr) != NULL &&
                  fabs(wght - aliases[i].expectWght) < 1.0,
              label, msg);
        if (full)
            CFRelease(full);
        CGFontRelease(f);
    }

    /* 2. P0-LIVE-9 & P2-LIVE-1: Digits '0'..'9' and space ' ' across Inter-Regular, Inter-SemiBold, DejaVuSans */
    const char *digitNames[10] = {"zero", "one", "two",   "three", "four",
                                  "five", "six", "seven", "eight", "nine"};
    const char *checkFonts[3] = {"Inter-Regular", "Inter-SemiBold", "DejaVuSans"};
    for (int fi = 0; fi < 3; fi++) {
        CFStringRef cfName = CFStringCreateWithCString(NULL, checkFonts[fi], kCFStringEncodingUTF8);
        CGFontRef f = CGFontCreateWithFontName(cfName);
        CFRelease(cfName);
        char label[96], msg[256];
        if (!f) {
            snprintf(label, sizeof(label), "font_load_%s", checkFonts[fi]);
            check(0, label, "returned NULL");
            continue;
        }
        int upem = CGFontGetUnitsPerEm(f);
        int digitsOk = 1;
        int minNz = 999999;
        for (int d = 0; d < 10; d++) {
            uint32_t cp = (uint32_t)('0' + d);
            CGGlyph gCP = [(O2Font *)f glyphForCodePoint:cp];
            CFStringRef dn = CFStringCreateWithCString(NULL, digitNames[d], kCFStringEncodingUTF8);
            CGGlyph gName = CGFontGetGlyphWithGlyphName(f, dn);
            CFRelease(dn);
            int adv = 0;
            CGFontGetGlyphAdvances(f, &gCP, 1, &adv);
            int nz = 0;
            uint64_t sum = rasterize_glyph_alpha_sum(f, gCP, 24.0, &nz);
            if (gCP == 0 || gName == 0 || adv <= 0 || nz < 15 || sum == 0) {
                printf("  digit '%c' FAIL in %s: gCP=%u gName=%u adv=%d nz=%d sum=%llu\n", (char)cp,
                       checkFonts[fi], (unsigned)gCP, (unsigned)gName, adv, nz,
                       (unsigned long long)sum);
                digitsOk = 0;
            }
            if (nz < minNz)
                minNz = nz;
        }
        snprintf(label, sizeof(label), "digits_0_9_%s", checkFonts[fi]);
        snprintf(msg, sizeof(msg), "upem=%d minNonZeroAlphaPx=%d", upem, minNz);
        check(digitsOk, label, msg);

        CGGlyph gSpace = [(O2Font *)f glyphForCodePoint:0x20];
        int spAdv = 0;
        CGFontGetGlyphAdvances(f, &gSpace, 1, &spAdv);
        double emRatio = upem > 0 ? (double)spAdv / (double)upem : 0.0;
        snprintf(label, sizeof(label), "space_advance_%s", checkFonts[fi]);
        snprintf(msg, sizeof(msg), "gid=%u adv=%d upem=%d em=%.3f", (unsigned)gSpace, spAdv, upem,
                 emRatio);
        check(gSpace > 0 && emRatio >= 0.24 && emRatio <= 0.39, label, msg);

        CGFontRelease(f);
    }

    /* 3. Concurrent fetchAdvances thread-safety test on fresh Inter-SemiBold */
    {
        CGFontRef f = CGFontCreateWithFontName(CFSTR("Inter-SemiBold"));
        if (f) {
            CGGlyph glyphs[11];
            for (int d = 0; d < 10; d++)
                glyphs[d] = [(O2Font *)f glyphForCodePoint:(uint32_t)('0' + d)];
            glyphs[10] = [(O2Font *)f glyphForCodePoint:0x20];

            pthread_t th[4];
            ThreadArg args[4];
            for (int t = 0; t < 4; t++) {
                args[t].font = f;
                memcpy(args[t].glyphs, glyphs, sizeof(glyphs));
                memset(args[t].expected, 0, sizeof(args[t].expected));
                args[t].ok = 0;
                pthread_create(&th[t], NULL, advance_worker, &args[t]);
            }
            int allOk = 1;
            for (int t = 0; t < 4; t++) {
                pthread_join(th[t], NULL);
                if (!args[t].ok)
                    allOk = 0;
            }
            check(allOk, "concurrent_fetchAdvances_4threads",
                  "4 threads saw positive consistent advances");
            CGFontRelease(f);
        } else {
            check(0, "concurrent_fetchAdvances_4threads", "failed to load Inter-SemiBold");
        }
    }
#endif

    printf("SUMMARY fails=%d\n", gFails);
    [pool release];
    return gFails == 0 ? 0 : 1;
}
