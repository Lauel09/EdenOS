/* SPDX-License-Identifier: MPL-2.0 */
#ifndef KT_SHAPING_H
#define KT_SHAPING_H

#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGGeometry.h>

/* Adds the font's GPOS 'kern' feature pair adjustments (in font units) to
   adjustments[i] for every adjacent pair (glyphs[i], glyphs[i+1]). The caller
   scales to points and owns the adjustments array. Lookup type 9 (Extension)
   is unwrapped; PairPos formats 1 and 2 are handled. GDEF glyph classes and
   the lookup flags are honoured (IgnoreMarks, IgnoreBaseGlyphs,
   IgnoreLigatures, MarkAttachmentType, UseMarkFilteringSet), so marks are
   skipped when a lookup ignores them. */
void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments);

/* Applies the font's default GSUB features to a glyph run in place and
   returns the new glyph count (never more than count). ligatureLevel follows
   kCTLigatureAttributeName: 0 disables the optional features, 1 (the default)
   enables 'liga'/'clig'/'calt', 2 also enables 'dlig'; 'rlig' always applies.
   clusters[i] is the source character index of glyph i and is kept for the
   surviving glyph of a ligature. Lookup types 1, 4, 6 (format 3) and 7
   (Extension) are implemented. */
unsigned KTApplyGSUB(CGFontRef font, CGGlyph *glyphs, unsigned *clusters, unsigned count, int ligatureLevel);

#endif
