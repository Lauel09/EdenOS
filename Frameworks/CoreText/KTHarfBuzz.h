/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_KT_HARFBUZZ_H
#define EDEN_KT_HARFBUZZ_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "KTFont.h"
#include <unicode/uscript.h>

typedef struct {
    CGGlyph *glyphs;
    unsigned *clusters;
    CGSize *advances;
    CGPoint *offsets;
    unsigned char *attached;
    unsigned count;
} KTHBShapedRun;

/* Shape a UTF-16 subrange [runStart, runStart + runLen) within fullUTF16[0..fullLen)
   using HarfBuzz 14.4. Outputs are returned in LOGICAL order (monotonically increasing
   clusters) so callers that reverse RTL runs for visual display never double-reverse.
   Caller must free each non-NULL pointer in *out (or call KTHarfBuzzFreeShapedRun). */
BOOL KTHarfBuzzShapeRun(KTFont *font, const unichar *fullUTF16, NSUInteger fullLen,
                        NSUInteger runStart, NSUInteger runLen, BOOL isRTL, UScriptCode icuScript,
                        int ligatureLevel, BOOL kernEnabled, double extraTrackingPts,
                        KTHBShapedRun *out);

void KTHarfBuzzFreeShapedRun(KTHBShapedRun *run);

/* Returns 1 if glyph has OpenType GDEF mark class, 0 otherwise. */
int KTHarfBuzzGlyphIsMark(CGFontRef cgFont, CGGlyph glyph);

/* Returns YES if the font contains a COLR v1 paint table or COLR v0 layers
   and the specific glyph has color paint/layers. */
BOOL KTHarfBuzzFontHasColor(KTFont *font);
BOOL KTHarfBuzzGlyphHasColorPaint(KTFont *font, CGGlyph glyph);

/* Renders a COLRv1 (or COLRv0 fallback) glyph at position in ctx using
   HarfBuzz hb_font_paint_glyph -> CGContext/Onyx2D primitives.
   Returns YES if painted, NO if the glyph is not a color glyph. */
BOOL KTHarfBuzzPaintGlyph(KTFont *font, CGGlyph glyph, CGPoint position, CGContextRef ctx,
                          CGColorRef foregroundColor);

#endif /* EDEN_KT_HARFBUZZ_H */
