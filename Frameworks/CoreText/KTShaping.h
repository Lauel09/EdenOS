/* SPDX-License-Identifier: MPL-2.0 */
#ifndef KT_SHAPING_H
#define KT_SHAPING_H

#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGGeometry.h>

/* Adds the font's GPOS 'kern' feature pair adjustments (in font units) to
   adjustments[i] for every adjacent pair (glyphs[i], glyphs[i+1]). The caller
   scales to points and owns the adjustments array. Lookup type 9 (Extension)
   is unwrapped; PairPos formats 1 and 2 are handled. GDEF mark filtering is
   not implemented, so every adjacent pair is a candidate. */
void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments);

#endif
