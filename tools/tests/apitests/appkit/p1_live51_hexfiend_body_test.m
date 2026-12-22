// SPDX-License-Identifier: MPL-2.0
// p1_live51_hexfiend_body_test.m
// Host-first macOS differential parity probe for P1-LIVE-51:
//   1. NSLayoutManager responds to defaultLineHeightForFont: and
//      defaultBaselineOffsetForFont: with 64-bit CGFloat return ABI (not 32-bit float).
//   2. nil font returns 0.0 for both methods without throwing.
//   3. Fixed-pitch & proportional NSFont instances return sane positive line height
//      and baseline offset (matching Hex Fiend's _HFLineHeightForFont path).
//   4. Toll-free bridged NSFont -> CTFontRef glyph & advance lookup for hex digits
//      ("0123456789ABCDEF") returns non-zero glyphs and positive advances.

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, BOOL cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        NSLayoutManager *lm = [[NSLayoutManager alloc] init];
        check("lm_alloc", lm != nil);

        BOOL respLH = [lm respondsToSelector:@selector(defaultLineHeightForFont:)];
        BOOL respBO = [lm respondsToSelector:@selector(defaultBaselineOffsetForFont:)];
        check("lm_responds_defaultLineHeightForFont", respLH);
        check("lm_responds_defaultBaselineOffsetForFont", respBO);

        NSMethodSignature *sigLH =
            [lm methodSignatureForSelector:@selector(defaultLineHeightForFont:)];
        NSMethodSignature *sigBO =
            [lm methodSignatureForSelector:@selector(defaultBaselineOffsetForFont:)];
        check("lm_lineHeight_returns_cgfloat_size",
              sigLH != nil && [sigLH methodReturnLength] == sizeof(CGFloat));
        check("lm_baselineOffset_returns_cgfloat_size",
              sigBO != nil && [sigBO methodReturnLength] == sizeof(CGFloat));

        BOOL nilThrew = NO;
        CGFloat nilLH = -1.0;
        CGFloat nilBO = -1.0;
        NSFont *nilFont = nil;
        @try {
            nilLH = [lm defaultLineHeightForFont:nilFont];
            nilBO = [lm defaultBaselineOffsetForFont:nilFont];
        } @catch (NSException *ex) {
            (void)ex;
            nilThrew = YES;
        }
        check("lm_nil_font_no_exception", !nilThrew);
        check("lm_nil_font_lineHeight_near_zero", isfinite(nilLH) && nilLH >= 0.0 && nilLH < 1.0);
        check("lm_nil_font_baselineOffset_zero", fabs(nilBO) < 1e-6);

        NSFont *mono = [NSFont userFixedPitchFontOfSize:10.0];
        if (mono == nil) {
            mono = [NSFont fontWithName:@"Monaco" size:10.0];
        }
        if (mono == nil) {
            mono = [NSFont fontWithName:@"Menlo" size:10.0];
        }
        check("mono_font_nonnull", mono != nil);

        NSFont *prop = [NSFont systemFontOfSize:12.0];
        check("prop_font_nonnull", prop != nil);

        BOOL metricsThrew = NO;
        CGFloat monoLH = 0.0, monoBO = 0.0;
        CGFloat propLH = 0.0, propBO = 0.0;
        @try {
            monoLH = [lm defaultLineHeightForFont:mono];
            monoBO = [lm defaultBaselineOffsetForFont:mono];
            propLH = [lm defaultLineHeightForFont:prop];
            propBO = [lm defaultBaselineOffsetForFont:prop];
        } @catch (NSException *ex) {
            (void)ex;
            metricsThrew = YES;
        }
        check("lm_font_metrics_no_exception", !metricsThrew);
        check("mono_lineHeight_sane", isfinite(monoLH) && monoLH >= 8.0 && monoLH <= 24.0);
        check("mono_baselineOffset_sane", isfinite(monoBO) && monoBO > 0.0 && monoBO <= monoLH);
        check("prop_lineHeight_sane", isfinite(propLH) && propLH >= 10.0 && propLH <= 30.0);
        check("prop_baselineOffset_sane", isfinite(propBO) && propBO > 0.0 && propBO <= propLH);

        // Hex Fiend HFHexGlyphTable path: CTFontGetGlyphsForCharacters + CTFontGetAdvancesForGlyphs
        static const UniChar kHexChars[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                              '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
        CGGlyph glyphs[16] = {0};
        CGSize advances[16] = {{0, 0}};
        Boolean gotGlyphs = CTFontGetGlyphsForCharacters((CTFontRef)mono, kHexChars, glyphs, 16);
        BOOL allNonZero = YES;
        for (int i = 0; i < 16; i++) {
            if (glyphs[i] == 0) {
                allNonZero = NO;
                break;
            }
        }
        check("ctfont_hex_glyphs_mapped", gotGlyphs && allNonZero);

        double totalAdv = CTFontGetAdvancesForGlyphs((CTFontRef)mono, kCTFontOrientationHorizontal,
                                                     glyphs, advances, 16);
        BOOL allAdvPos = (isfinite(totalAdv) && totalAdv > 0.0);
        for (int i = 0; i < 16; i++) {
            if (!isfinite(advances[i].width) || advances[i].width <= 0.0 ||
                advances[i].width > 30.0) {
                allAdvPos = NO;
                break;
            }
        }
        check("ctfont_hex_advances_positive", allAdvPos);

        [lm release];
        printf("FAILS=%d\n", g_fails);
        printf("P1-LIVE-51-HEXFIEND-BODY-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
