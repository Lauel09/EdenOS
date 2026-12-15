/* SPDX-License-Identifier: MPL-2.0 */
#ifndef KT_SHAPING_H
#define KT_SHAPING_H

#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGGeometry.h>

/* GPOS result for one glyph, in font units: xAdvance is added to the glyph's
   horizontal advance (negative for a mark whose advance merged into its
   base), xPlacement/yPlacement move the glyph's drawing origin (fractional
   for a mark placed by the ink-box fallback), attached is set when the glyph
   was positioned as a mark against its base. */
typedef struct {
    int xAdvance;
    double xPlacement;
    double yPlacement;
    int attached;
} KTGPOSAdjustment;

/* Applies the font's default positioning features ('kern', 'mark', 'mkmk') in
   lookup-list order. Lookup types 1 (SinglePos), 2 (PairPos), 4 (MarkBasePos),
   6 (MarkMarkPos) and 9 (Extension) are handled; 3, 5, 7 and 8 log once to
   stderr and are skipped. GDEF glyph classes and the lookup flags are
   honoured (IgnoreMarks, IgnoreBaseGlyphs, IgnoreLigatures, MarkAttachmentType,
   UseMarkFilteringSet). adjustments has count entries. */
void KTGetGPOSAdjustments(CGFontRef font, const CGGlyph *glyphs, unsigned count, KTGPOSAdjustment *adjustments);

/* Same, with the 'kern' feature switched off when kernEnabled is 0 (the host
   disables it for a kCTKernAttributeName value of 0, while 'mark' and 'mkmk'
   still apply). */
void KTGetGPOSAdjustmentsWithKern(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                                  KTGPOSAdjustment *adjustments, int kernEnabled);

/* Kerning-only view of KTGetGPOSAdjustments (xAdvance), kept for old probes. */
void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments);

/* Whether GDEF classifies the glyph as a mark. */
int KTGlyphIsMark(CGFontRef font, CGGlyph glyph);

/* Applies the font's default GSUB features to a glyph run in place and
   returns the new glyph count (never more than count). ligatureLevel follows
   kCTLigatureAttributeName: 0 disables the optional features, 1 (the default)
   enables 'liga'/'clig'/'calt', 2 also enables 'dlig'; 'rlig' and 'ccmp'
   always apply. clusters[i] is the source character index of glyph i and is
   kept for the surviving glyph of a ligature. Lookup types 1, 4, 5 (format 3),
   6 (formats 2 and 3) and 7 (Extension) are implemented. */
unsigned KTApplyGSUB(CGFontRef font, CGGlyph *glyphs, unsigned *clusters, unsigned count, int ligatureLevel);

#endif
