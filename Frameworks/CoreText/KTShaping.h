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
   lookup-list order. Lookup types 1 (SinglePos), 2 (PairPos), 3 (CursivePos),
   4 (MarkBasePos), 5 (MarkLigPos), 6 (MarkMarkPos), 7 (ContextPos),
   8 (ChainContextPos) and 9 (Extension) are handled. GDEF glyph classes and
   the lookup flags are honoured (IgnoreMarks, IgnoreBaseGlyphs,
   IgnoreLigatures, MarkAttachmentType, UseMarkFilteringSet). adjustments has
   count entries. */
void KTGetGPOSAdjustments(CGFontRef font, const CGGlyph *glyphs, unsigned count, KTGPOSAdjustment *adjustments);

/* Same, with the 'kern' feature switched off when kernEnabled is 0 (the host
   disables it for a kCTKernAttributeName value of 0, while 'mark' and 'mkmk'
   still apply). */
void KTGetGPOSAdjustmentsWithKern(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                                  KTGPOSAdjustment *adjustments, int kernEnabled);

/* Same, for a right-to-left run: glyphs are in logical order, so a PairPos
   pair is (next logical glyph, current glyph) in visual order. */
void KTGetGPOSAdjustmentsEx(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                            KTGPOSAdjustment *adjustments, int kernEnabled, int rtl);

/* Kerning-only view of KTGetGPOSAdjustments (xAdvance), kept for old probes. */
void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments);

/* Whether GDEF classifies the glyph as a mark. */
int KTGlyphIsMark(CGFontRef font, CGGlyph glyph);

/* Applies the font's default GSUB features to a glyph run in place and
   returns the new glyph count (never more than count: a MultipleSubst
   growth that would exceed the caller's count-sized buffers is skipped). ligatureLevel follows kCTLigatureAttributeName: 0 disables the
   optional features, 1 (the default) enables 'liga'/'clig'/'calt', 2 also
   enables 'dlig'; 'rlig' and 'ccmp' always apply. clusters[i] is the source
   character index of glyph i and is kept for the surviving glyph of a
   ligature. Lookup types 1 (SingleSubst), 2 (MultipleSubst), 3
   (AlternateSubst), 4 (LigatureSubst), 5 (ContextSubst formats 1-3), 6
   (ChainContextSubst formats 1-3), 8 (ReverseChainContextSubst format 1)
   and 7 (Extension) are implemented. */
unsigned KTApplyGSUB(CGFontRef font, CGGlyph *glyphs, unsigned *clusters, unsigned count, int ligatureLevel);

/* Growable form of KTApplyGSUB: *glyphs and *clusters are malloc arrays of
   *capacity entries (both arrays share the capacity); GSUB growth may
   realloc them, and the updated pointers and capacity are stored back.
   The caller owns the arrays. Returns the new glyph count. */
unsigned KTApplyGSUBGrow(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                         unsigned *capacity, int ligatureLevel);

/* Arabic joining forms for the 'init'/'medi'/'fina'/'isol' features: forms[i]
   is the form of glyph i at entry (KTGSUBForm*), and only glyphs of the
   matching form receive those features' lookups. NULL means no masking.
   The array is indexed by entry position; a growth lookup applied before a
   form feature can misalign it (form features precede ligatures in the
   fonts measured). */
enum {
    KTGSUBFormAny = 0,
    KTGSUBFormInitial = 1,
    KTGSUBFormMedial = 2,
    KTGSUBFormFinal = 3,
    KTGSUBFormIsolated = 4
};
unsigned KTApplyGSUBGrowWithForms(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                                  unsigned *capacity, int ligatureLevel, const unsigned char *forms);

/* KTApplyGSUBGrowWithForms plus, when ligXOut/ligAttachedOut are non-NULL,
   caller-owned per-glyph ligature-mark placement offsets in font units
   (capacity entries at entry, indexed by post-GSUB position): a mark skipped
   between ligature components is placed at the ligature midpoint (host
   probes, gsub-lig-mark). ligAttachedOut marks those entries. */
unsigned KTApplyGSUBGrowWithFormsEx(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                                    unsigned *capacity, int ligatureLevel, const unsigned char *forms,
                                    double **ligXOut, unsigned char **ligAttachedOut);

#endif
