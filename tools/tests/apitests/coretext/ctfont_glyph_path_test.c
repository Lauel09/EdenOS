// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static bool approx_eq(CGFloat a, CGFloat b, CGFloat tol) {
    return fabs((double)(a - b)) <= (double)tol;
}

static void count_elements(void *info, const CGPathElement *el) {
    int *counts = (int *)info;
    if ((int)el->type >= 0 && (int)el->type < 5) {
        counts[(int)el->type]++;
    }
}

int main(void) {
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 24.0, NULL);
    check("font_created", font != NULL);
    if (!font) {
        printf("CHECKS=%d\nFAILS=%d\n", g_checks, g_fails);
        return 1;
    }

    UniChar chars[3] = {'A', 'O', ' '};
    CGGlyph glyphs[3] = {0, 0, 0};
    bool got = CTFontGetGlyphsForCharacters(font, chars, glyphs, 3);
    check("glyphs_resolved", got && glyphs[0] != 0 && glyphs[1] != 0 && glyphs[2] != 0);

    // 1. Visible straight-edge glyph 'A'
    CGPathRef pA = CTFontCreatePathForGlyph(font, glyphs[0], NULL);
    check("glyph_A_nonnull", pA != NULL);
    CGRect bA = CGRectNull;
    if (pA) {
        check("glyph_A_nonempty", !CGPathIsEmpty(pA));
        bA = CGPathGetPathBoundingBox(pA);
        CGRect ctB = CGRectZero;
        CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationDefault, &glyphs[0], &ctB, 1);
        check("glyph_A_positive_size", bA.size.width > 1.0 && bA.size.height > 1.0);
        check("glyph_A_bbox_matches_ct",
              approx_eq(bA.origin.x, ctB.origin.x, 0.5) &&
                  approx_eq(bA.origin.y, ctB.origin.y, 0.5) &&
                  approx_eq(bA.size.width, ctB.size.width, 0.5) &&
                  approx_eq(bA.size.height, ctB.size.height, 0.5));
        int counts[5] = {0, 0, 0, 0, 0};
        CGPathApply(pA, counts, count_elements);
        check("glyph_A_closed_contours", counts[kCGPathElementMoveToPoint] >= 1 &&
                                             counts[kCGPathElementCloseSubpath] ==
                                                 counts[kCGPathElementMoveToPoint]);
    }

    // 2. Curved glyph 'O'
    CGPathRef pO = CTFontCreatePathForGlyph(font, glyphs[1], NULL);
    check("glyph_O_nonnull", pO != NULL);
    if (pO) {
        int counts[5] = {0, 0, 0, 0, 0};
        CGPathApply(pO, counts, count_elements);
        check("glyph_O_has_curves",
              (counts[kCGPathElementAddQuadCurveToPoint] + counts[kCGPathElementAddCurveToPoint]) >
                  0);
        check("glyph_O_closed_contours", counts[kCGPathElementMoveToPoint] >= 2 &&
                                             counts[kCGPathElementCloseSubpath] ==
                                                 counts[kCGPathElementMoveToPoint]);
        CGPathRelease(pO);
    }

    // 3. Caller transform
    CGAffineTransform xform = CGAffineTransformMake(2.0, 0.0, 0.0, 3.0, 10.0, 20.0);
    CGPathRef pAX = CTFontCreatePathForGlyph(font, glyphs[0], &xform);
    check("glyph_A_xform_nonnull", pAX != NULL);
    if (pAX && pA) {
        CGRect bAX = CGPathGetPathBoundingBox(pAX);
        check("glyph_A_xform_bbox",
              approx_eq(bAX.origin.x, bA.origin.x * 2.0 + 10.0, 0.5) &&
                  approx_eq(bAX.origin.y, bA.origin.y * 3.0 + 20.0, 0.5) &&
                  approx_eq(bAX.size.width, bA.size.width * 2.0, 0.5) &&
                  approx_eq(bAX.size.height, bA.size.height * 3.0, 0.5));
        CGPathRelease(pAX);
    }

    // 4. Font linear matrix + caller translation
    CGAffineTransform fmat = CGAffineTransformMake(2.0, 0.0, 0.0, 1.5, 5.0, 7.0);
    CTFontRef fontM = CTFontCreateWithName(CFSTR("Helvetica"), 24.0, &fmat);
    CGPathRef pAM = fontM ? CTFontCreatePathForGlyph(fontM, glyphs[0], NULL) : NULL;
    CGAffineTransform xlat = CGAffineTransformMakeTranslation(10.0, 20.0);
    CGPathRef pAMX = fontM ? CTFontCreatePathForGlyph(fontM, glyphs[0], &xlat) : NULL;
    check("glyph_A_fmat_nonnull", pAM != NULL && pAMX != NULL);
    if (pAM && pAMX && pA) {
        CGRect bAM = CGPathGetPathBoundingBox(pAM);
        CGRect bAMX = CGPathGetPathBoundingBox(pAMX);
        check("glyph_A_fmat_linear_only",
              approx_eq(bAM.origin.x, bA.origin.x * 2.0, 0.5) &&
                  approx_eq(bAM.origin.y, bA.origin.y * 1.5, 0.5) &&
                  approx_eq(bAM.size.width, bA.size.width * 2.0, 0.5) &&
                  approx_eq(bAM.size.height, bA.size.height * 1.5, 0.5));
        check("glyph_A_fmat_plus_xlat",
              approx_eq(bAMX.origin.x, bAM.origin.x + 10.0, 0.5) &&
                  approx_eq(bAMX.origin.y, bAM.origin.y + 20.0, 0.5));
    }
    if (pAM) {
        CGPathRelease(pAM);
    }
    if (pAMX) {
        CGPathRelease(pAMX);
    }
    if (fontM) {
        CFRelease(fontM);
    }

    // 5. Empty / invalid glyphs return NULL
    CGPathRef pSp = CTFontCreatePathForGlyph(font, glyphs[2], NULL);
    check("glyph_space_null", pSp == NULL);
    if (pSp) {
        CGPathRelease(pSp);
    }

    CGPathRef pBad = CTFontCreatePathForGlyph(font, 0xFFFF, NULL);
    check("glyph_invalid_null", pBad == NULL);
    if (pBad) {
        CGPathRelease(pBad);
    }

    if (pA) {
        CGPathRelease(pA);
    }
    CFRelease(font);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
