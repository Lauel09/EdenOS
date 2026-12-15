/* SPDX-License-Identifier: MPL-2.0 */
/* OpenType shaping helpers for CoreText, read straight from the font's layout
   tables (public OpenType format documented in the OpenType spec). */

#import "KTShaping.h"
#import <CoreFoundation/CFData.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    const uint8_t *bytes;
    CFIndex length;
} KTOTTable;

static unsigned KTOTU16(KTOTTable t, CFIndex off) {
    if (off < 0 || off + 2 > t.length) return 0;
    return ((unsigned)t.bytes[off] << 8) | t.bytes[off + 1];
}

static int KTOTI16(KTOTTable t, CFIndex off) {
    return (int)(int16_t)KTOTU16(t, off);
}

static uint32_t KTOTU32(KTOTTable t, CFIndex off) {
    if (off < 0 || off + 4 > t.length) return 0;
    return ((uint32_t)t.bytes[off] << 24) | ((uint32_t)t.bytes[off + 1] << 16) |
           ((uint32_t)t.bytes[off + 2] << 8) | t.bytes[off + 3];
}

/* Coverage index of a glyph, -1 when it is not covered (formats 1 and 2). */
static CFIndex KTOTCoverageIndex(KTOTTable t, CFIndex coverage, unsigned glyph) {
    unsigned format = KTOTU16(t, coverage);
    if (format == 1) {
        unsigned count = KTOTU16(t, coverage + 2), lo = 0, hi = count;
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            unsigned g = KTOTU16(t, coverage + 4 + (CFIndex)mid * 2);
            if (g < glyph) lo = mid + 1; else hi = mid;
        }
        if (lo < count && KTOTU16(t, coverage + 4 + (CFIndex)lo * 2) == glyph) return (CFIndex)lo;
        return -1;
    }
    if (format == 2) {
        unsigned count = KTOTU16(t, coverage + 2);
        for (unsigned i = 0; i < count; i++) {
            CFIndex range = coverage + 4 + (CFIndex)i * 6;
            unsigned start = KTOTU16(t, range), end = KTOTU16(t, range + 2);
            if (glyph < start) return -1;
            if (glyph <= end) return (CFIndex)KTOTU16(t, range + 4) + (CFIndex)(glyph - start);
        }
    }
    return -1;
}

/* Glyph class from a ClassDef table, 0 when unclassified. */
static unsigned KTOTClass(KTOTTable t, CFIndex classDef, unsigned glyph) {
    if (classDef == 0) return 0;
    unsigned format = KTOTU16(t, classDef);
    if (format == 1) {
        unsigned start = KTOTU16(t, classDef + 2), count = KTOTU16(t, classDef + 4);
        if (glyph >= start && glyph - start < count)
            return KTOTU16(t, classDef + 6 + (CFIndex)(glyph - start) * 2);
        return 0;
    }
    if (format == 2) {
        unsigned count = KTOTU16(t, classDef + 2), lo = 0, hi = count;
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            CFIndex range = classDef + 4 + (CFIndex)mid * 6;
            unsigned start = KTOTU16(t, range), end = KTOTU16(t, range + 2);
            if (glyph < start) hi = mid;
            else if (glyph > end) lo = mid + 1;
            else return KTOTU16(t, range + 4);
        }
    }
    return 0;
}

/* ---- GDEF ---- */

enum {
    KTGlyphClassBase = 1,
    KTGlyphClassLigature = 2,
    KTGlyphClassMark = 3,
    KTGlyphClassComponent = 4
};

enum {
    KTLookupRightToLeft = 0x0001,
    KTLookupIgnoreBaseGlyphs = 0x0002,
    KTLookupIgnoreLigatures = 0x0004,
    KTLookupIgnoreMarks = 0x0008,
    KTLookupUseMarkFilteringSet = 0x0010
};

typedef struct {
    CFDataRef data;
    KTOTTable table;
    CFIndex glyphClassDef;
    CFIndex markAttachClassDef;
    CFIndex markGlyphSetsDef;
} KTGDef;

static KTGDef KTGDefCreate(CGFontRef font) {
    KTGDef g = { NULL, { NULL, 0 }, 0, 0, 0 };
    g.data = CGFontCopyTableForTag(font, 'GDEF');
    if (g.data == NULL) return g;
    g.table.bytes = CFDataGetBytePtr(g.data);
    g.table.length = CFDataGetLength(g.data);
    if (KTOTU16(g.table, 0) >= 1) {
        g.glyphClassDef = KTOTU16(g.table, 4);
        g.markAttachClassDef = KTOTU16(g.table, 10);
        if (KTOTU16(g.table, 2) >= 2) g.markGlyphSetsDef = KTOTU16(g.table, 12);
    }
    return g;
}

static void KTGDefRelease(KTGDef *g) {
    if (g->data) CFRelease(g->data);
    g->data = NULL;
}

static unsigned KTGlyphClass(KTGDef g, unsigned glyph) {
    if (g.glyphClassDef == 0) return 0;
    return KTOTClass(g.table, g.glyphClassDef, glyph);
}

/* GDEF mark class of one glyph; the caller asks per character, so the GDEF
   table is read on each call. */
int KTGlyphIsMark(CGFontRef font, CGGlyph glyph) {
    if (font == NULL) return 0;
    KTGDef g = KTGDefCreate(font);
    int isMark = KTGlyphClass(g, glyph) == KTGlyphClassMark;
    KTGDefRelease(&g);
    return isMark;
}

static int KTMarkSetContains(KTGDef g, unsigned set, unsigned glyph) {
    if (g.markGlyphSetsDef == 0) return 0;
    CFIndex sets = g.markGlyphSetsDef;
    if (KTOTU16(g.table, sets) != 1 || set >= KTOTU16(g.table, sets + 2)) return 0;
    CFIndex coverage = sets + KTOTU32(g.table, sets + 4 + (CFIndex)set * 4);
    return KTOTCoverageIndex(g.table, coverage, glyph) >= 0 ? 1 : 0;
}

/* Whether a lookup with these flags skips the glyph while matching. */
static int KTGlyphIgnored(KTGDef g, unsigned flags, unsigned markSet, unsigned glyph) {
    unsigned cls = KTGlyphClass(g, glyph);
    if (cls == 0) return 0;
    if ((flags & KTLookupIgnoreBaseGlyphs) && cls == KTGlyphClassBase) return 1;
    if ((flags & KTLookupIgnoreLigatures) && cls == KTGlyphClassLigature) return 1;
    if (cls != KTGlyphClassMark) return 0;
    /* A mark filtering set selects the marks the lookup processes: marks in
       the set are kept, every other mark is skipped (OpenType LookupFlag). */
    if (flags & KTLookupUseMarkFilteringSet) return KTMarkSetContains(g, markSet, glyph) ? 0 : 1;
    if (flags & KTLookupIgnoreMarks) return 1;
    unsigned attachType = (flags >> 8) & 0xFF;
    if (attachType && KTOTClass(g.table, g.markAttachClassDef, glyph) != attachType) return 1;
    return 0;
}

/* ---- GPOS positioning ---- */

enum {
    KTValueXPlacement = 1u << 0,
    KTValueYPlacement = 1u << 1,
    KTValueXAdvance = 1u << 2,
    KTValueYAdvance = 1u << 3
};

typedef struct {
    int xPlacement, yPlacement;
    int xAdvance, yAdvance;
} KTValueRecord;

static CFIndex KTOTValueSize(unsigned format) {
    CFIndex size = 0;
    for (unsigned bit = 0; bit < 8; bit++)
        if (format & (1u << bit)) size += 2;
    return size;
}

/* Reads one ValueRecord, accumulating into v; device-table fields are
   skipped (their offsets are not applied at any size). */
static void KTOTReadValue(KTOTTable t, CFIndex record, unsigned format, KTValueRecord *v) {
    for (unsigned bit = 0; bit < 8; bit++) {
        unsigned field = 1u << bit;
        if ((format & field) == 0) continue;
        int value = KTOTI16(t, record);
        record += 2;
        if (field == KTValueXPlacement) v->xPlacement += value;
        else if (field == KTValueYPlacement) v->yPlacement += value;
        else if (field == KTValueXAdvance) v->xAdvance += value;
        else if (field == KTValueYAdvance) v->yAdvance += value;
    }
}

typedef struct {
    KTOTTable t;
    KTGDef gdef;
    CGFontRef font;
    int kernEnabled;
    CGGlyph *glyphs;
    unsigned count;
    int *xAdvance, *yAdvance;
    double *xOffset, *yOffset;
    unsigned char *attached;
} KTGPos;

static unsigned KTGPOSNext(KTGPos *p, unsigned from, unsigned flags, unsigned markSet) {

    while (from < p->count && KTGlyphIgnored(p->gdef, flags, markSet, p->glyphs[from])) from++;
    return from;
}

static int KTGPOSPrev(KTGPos *p, unsigned from, unsigned flags, unsigned markSet, unsigned *out) {
    if (from == 0) return 0;
    unsigned j = from - 1;
    while (KTGlyphIgnored(p->gdef, flags, markSet, p->glyphs[j])) {
        if (j == 0) return 0;
        j--;
    }
    *out = j;
    return 1;
}

/* Pen position of `to` minus the pen position of `from`. */
static int KTGPOSPen(KTGPos *p, unsigned from, unsigned to) {
    int sum = 0;
    for (unsigned i = from; i < to; i++) sum += p->xAdvance[i];
    return sum;
}

/* Anchor formats 1-3: x and y come first in every format. */
static int KTAnchor(KTOTTable t, CFIndex anchor, int *x, int *y) {
    if (anchor == 0) return 0;
    unsigned format = KTOTU16(t, anchor);
    if (format < 1 || format > 3) return 0;
    *x = KTOTI16(t, anchor + 2);
    *y = KTOTI16(t, anchor + 4);
    return 1;
}

/* Attaches the mark at pos to a target glyph: the mark's origin moves to the
   target's origin plus the anchor difference, and the mark's advance merges
   into the target's (host-measured: CTRunGetBaseAdvancesAndOrigins reports the
   base advance including the mark, the mark 0, and the mark's origin as a
   displacement from that base advance). */
static void KTAttachMark(KTGPos *p, unsigned pos, unsigned target, double baseX, double baseY, double markX, double markY) {
    p->xOffset[pos] = p->xOffset[target] + baseX - markX - KTGPOSPen(p, target, pos);
    p->yOffset[pos] = p->yOffset[target] + baseY - markY;
    p->xAdvance[target] += p->xAdvance[pos];
    p->xAdvance[pos] = 0;
    p->attached[pos] = 1;
}

/* Ink box of one glyph in font units. */
static int KTInkBox(CGFontRef font, unsigned glyph, double *x0, double *y0, double *x1, double *y1) {
    CGGlyph g = (CGGlyph)glyph;
    CGRect r;
    if (font == NULL || !CGFontGetGlyphBBoxes(font, &g, 1, &r)) return 0;
    if (r.size.width <= 0 && r.size.height <= 0) return 0;
    *x0 = r.origin.x; *y0 = r.origin.y;
    *x1 = r.origin.x + r.size.width; *y1 = r.origin.y + r.size.height;
    return 1;
}

/* The font has no anchor for this mark/base pair: the host still positions the
   mark, centering its ink on the base's ink and putting the top of a below-base
   mark at the base's ink bottom (host-measured: A+U+0327, Q+U+0327, A+U+0328).
   The above-base fallback is not host-measured yet, so it logs and is left at
   the pen. */
static int KTAttachMarkFallback(KTGPos *p, unsigned pos, unsigned target) {
    double bx0, by0, bx1, by1, mx0, my0, mx1, my1;
    if (!KTInkBox(p->font, p->glyphs[target], &bx0, &by0, &bx1, &by1) ||
        !KTInkBox(p->font, p->glyphs[pos], &mx0, &my0, &mx1, &my1))
        return 0;
    double dx = (bx0 + bx1) / 2 - (mx0 + mx1) / 2;
    if (my0 + my1 < by0 + by1) {
        double dy = by0 - my1;
        KTAttachMark(p, pos, target, (int)lround(dx), (int)lround(dy), 0, 0);
        /* Keep the half-unit part of the center difference. */
        p->xOffset[pos] += dx - lround(dx);
        return 1;
    }
    fprintf(stderr, "[EDEN-UNIMPL] above-base mark ink fallback glyph %u\n", p->glyphs[pos]);
    return 0;
}

/* MarkBasePos format 1. */
static int KTApplyMarkBase(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = p->t;
    CFIndex markCoverage = sub + KTOTU16(t, sub + 2);
    CFIndex baseCoverage = sub + KTOTU16(t, sub + 4);
    unsigned classCount = KTOTU16(t, sub + 6);
    CFIndex markArray = sub + KTOTU16(t, sub + 8);
    CFIndex baseArray = sub + KTOTU16(t, sub + 10);
    CFIndex markIndex = KTOTCoverageIndex(t, markCoverage, p->glyphs[pos]);
    if (markIndex < 0) return 0;
    unsigned basePos;
    if (!KTGPOSPrev(p, pos, flags, markSet, &basePos)) return 0;
    CFIndex baseIndex = KTOTCoverageIndex(t, baseCoverage, p->glyphs[basePos]);
    if (baseIndex < 0) return 0;
    unsigned markClass = KTOTU16(t, markArray + 2 + markIndex * 4);
    if (markClass >= classCount) return 0;
    int markX, markY, baseX, baseY;
    if (!KTAnchor(t, markArray + KTOTU16(t, markArray + 2 + markIndex * 4 + 2), &markX, &markY)) return 0;
    if (!KTAnchor(t, baseArray + KTOTU16(t, baseArray + 2 + (baseIndex * classCount + markClass) * 2), &baseX, &baseY))
        return KTAttachMarkFallback(p, pos, basePos);
    KTAttachMark(p, pos, basePos, baseX, baseY, markX, markY);
    return 1;
}

/* MarkLigPos format 1: like MarkBase, but the target is a ligature glyph and
   the anchor comes from one component record of its LigatureAttach. The mark
   that follows the ligature attaches to its last component. */
static int KTApplyMarkLig(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = p->t;
    CFIndex markCoverage = sub + KTOTU16(t, sub + 2);
    CFIndex ligCoverage = sub + KTOTU16(t, sub + 4);
    unsigned classCount = KTOTU16(t, sub + 6);
    CFIndex markArray = sub + KTOTU16(t, sub + 8);
    CFIndex ligArray = sub + KTOTU16(t, sub + 10);
    CFIndex markIndex = KTOTCoverageIndex(t, markCoverage, p->glyphs[pos]);
    if (markIndex < 0) return 0;
    unsigned ligPos;
    if (!KTGPOSPrev(p, pos, flags, markSet, &ligPos)) return 0;
    CFIndex ligIndex = KTOTCoverageIndex(t, ligCoverage, p->glyphs[ligPos]);
    if (ligIndex < 0) return 0;
    unsigned ligCount = KTOTU16(t, ligArray);
    if ((unsigned)ligIndex >= ligCount) return 0;
    CFIndex attach = ligArray + KTOTU16(t, ligArray + 2 + ligIndex * 2);
    unsigned compCount = KTOTU16(t, attach);
    if (compCount == 0) return 0;
    unsigned comp = compCount - 1;
    unsigned markClass = KTOTU16(t, markArray + 2 + markIndex * 4);
    if (markClass >= classCount) return 0;
    int markX, markY, baseX, baseY;
    unsigned markOffset = KTOTU16(t, markArray + 2 + markIndex * 4 + 2);
    if (markOffset == 0 || !KTAnchor(t, markArray + markOffset, &markX, &markY)) return 0;
    unsigned baseOffset = KTOTU16(t, attach + 2 + (comp * classCount + markClass) * 2);
    if (baseOffset == 0 || !KTAnchor(t, attach + baseOffset, &baseX, &baseY))
        return KTAttachMarkFallback(p, pos, ligPos);
    KTAttachMark(p, pos, ligPos, baseX, baseY, markX, markY);
    return 1;
}

/* MarkMarkPos format 1: the target is the previous mark covered by the
   Mark2 coverage (a mark not in it stops the search, as in MarkBase). */
static int KTApplyMarkMark(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = p->t;
    CFIndex mark1Coverage = sub + KTOTU16(t, sub + 2);
    CFIndex mark2Coverage = sub + KTOTU16(t, sub + 4);
    unsigned classCount = KTOTU16(t, sub + 6);
    CFIndex mark1Array = sub + KTOTU16(t, sub + 8);
    CFIndex mark2Array = sub + KTOTU16(t, sub + 10);
    CFIndex mark1Index = KTOTCoverageIndex(t, mark1Coverage, p->glyphs[pos]);
    if (mark1Index < 0) return 0;
    unsigned mark2Pos;
    if (!KTGPOSPrev(p, pos, flags, markSet, &mark2Pos)) return 0;
    CFIndex mark2Index = KTOTCoverageIndex(t, mark2Coverage, p->glyphs[mark2Pos]);
    if (mark2Index < 0) return 0;
    unsigned markClass = KTOTU16(t, mark1Array + 2 + mark1Index * 4);
    if (markClass >= classCount) return 0;
    int markX, markY, baseX, baseY;
    if (!KTAnchor(t, mark1Array + KTOTU16(t, mark1Array + 2 + mark1Index * 4 + 2), &markX, &markY)) return 0;
    if (!KTAnchor(t, mark2Array + KTOTU16(t, mark2Array + 2 + (mark2Index * classCount + markClass) * 2), &baseX, &baseY))
        return KTAttachMarkFallback(p, pos, mark2Pos);
    KTAttachMark(p, pos, mark2Pos, baseX, baseY, markX, markY);
    return 1;
}

/* PairPos format 1: coverage index selects the PairSet, binary searched by the
   second glyph. Applies only when the exact pair exists. */
static int KTApplyPairPos1(KTGPos *p, CFIndex sub, unsigned first, unsigned second) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned format1 = KTOTU16(t, sub + 4), format2 = KTOTU16(t, sub + 6);
    unsigned pairSetCount = KTOTU16(t, sub + 8);
    CFIndex index = KTOTCoverageIndex(t, coverage, p->glyphs[first]);
    if (index < 0 || index >= (CFIndex)pairSetCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 10 + index * 2);
    unsigned pairCount = KTOTU16(t, set);
    CFIndex recordSize = 2 + KTOTValueSize(format1) + KTOTValueSize(format2);
    if (recordSize <= 2) return 0;
    unsigned secondGlyph = p->glyphs[second];
    unsigned lo = 0, hi = pairCount;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        unsigned glyph = KTOTU16(t, set + 2 + (CFIndex)mid * recordSize);
        if (glyph < secondGlyph) lo = mid + 1; else hi = mid;
    }
    if (lo >= pairCount) return 0;
    CFIndex record = set + 2 + (CFIndex)lo * recordSize;
    if (KTOTU16(t, record) != secondGlyph) return 0;
    KTValueRecord v1 = { 0, 0, 0, 0 }, v2 = { 0, 0, 0, 0 };
    KTOTReadValue(t, record + 2, format1, &v1);
    KTOTReadValue(t, record + 2 + KTOTValueSize(format1), format2, &v2);
    p->xAdvance[first] += v1.xAdvance;
    p->xOffset[first] += v1.xPlacement;
    p->yOffset[first] += v1.yPlacement;
    p->xAdvance[second] += v2.xAdvance;
    p->xOffset[second] += v2.xPlacement;
    p->yOffset[second] += v2.yPlacement;
    return 1;
}

/* PairPos format 2: class matrix indexed by the class of each glyph; applies
   whenever the first glyph is covered, even for a zero adjustment. */
static int KTApplyPairPos2(KTGPos *p, CFIndex sub, unsigned first, unsigned second) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned format1 = KTOTU16(t, sub + 4), format2 = KTOTU16(t, sub + 6);
    CFIndex classDef1 = sub + KTOTU16(t, sub + 8);
    CFIndex classDef2 = sub + KTOTU16(t, sub + 10);
    unsigned class1Count = KTOTU16(t, sub + 12), class2Count = KTOTU16(t, sub + 14);
    if (KTOTCoverageIndex(t, coverage, p->glyphs[first]) < 0) return 0;
    unsigned class1 = KTOTClass(t, classDef1, p->glyphs[first]);
    unsigned class2 = KTOTClass(t, classDef2, p->glyphs[second]);
    if (class1 >= class1Count || class2 >= class2Count) return 0;
    CFIndex recordSize = KTOTValueSize(format1) + KTOTValueSize(format2);
    CFIndex record = sub + 16 + ((CFIndex)class1 * class2Count + class2) * recordSize;
    KTValueRecord v1 = { 0, 0, 0, 0 }, v2 = { 0, 0, 0, 0 };
    KTOTReadValue(t, record, format1, &v1);
    KTOTReadValue(t, record + KTOTValueSize(format1), format2, &v2);
    p->xAdvance[first] += v1.xAdvance;
    p->xOffset[first] += v1.xPlacement;
    p->yOffset[first] += v1.yPlacement;
    p->xAdvance[second] += v2.xAdvance;
    p->xOffset[second] += v2.xPlacement;
    p->yOffset[second] += v2.yPlacement;
    return 1;
}

/* SinglePos format 1 (one value for all covered glyphs) and 2 (per glyph). */
static int KTApplySinglePos(KTGPos *p, CFIndex sub, unsigned pos) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned format = KTOTU16(t, sub + 4);
    CFIndex index = KTOTCoverageIndex(t, coverage, p->glyphs[pos]);
    if (index < 0) return 0;
    CFIndex record = sub + 6;
    if (KTOTU16(t, sub) == 2) {
        unsigned valueCount = KTOTU16(t, sub + 6);
        if ((unsigned)index >= valueCount) return 0;
        record = sub + 8 + index * KTOTValueSize(format);
    }
    KTValueRecord v = { 0, 0, 0, 0 };
    KTOTReadValue(t, record, format, &v);
    p->xAdvance[pos] += v.xAdvance;
    p->xOffset[pos] += v.xPlacement;
    p->yOffset[pos] += v.yPlacement;
    return 1;
}

static void KTGPOSUnimplemented(unsigned type, unsigned format) {
    static unsigned warned = 0;
    if (warned) return;
    warned = 1;
    fprintf(stderr, "[EDEN-UNIMPL] GPOS lookup type %u format %u\n", type, format);
}

static int KTGPOSApplySubtable(KTGPos *p, CFIndex sub, unsigned type, unsigned pos,
                               unsigned flags, unsigned markSet) {
    switch (type) {
    case 1: return KTApplySinglePos(p, sub, pos);
    case 2: {
        unsigned j = KTGPOSNext(p, pos + 1, flags, markSet);
        if (j >= p->count) return 0;
        unsigned format = KTOTU16(p->t, sub);
        if (format == 1) return KTApplyPairPos1(p, sub, pos, j);
        if (format == 2) return KTApplyPairPos2(p, sub, pos, j);
        return 0;
    }
    case 3:
        KTGPOSUnimplemented(type, KTOTU16(p->t, sub));
        return 0;
    case 4: return KTApplyMarkBase(p, sub, pos, flags, markSet);
    case 5: return KTApplyMarkLig(p, sub, pos, flags, markSet);
    case 6: return KTApplyMarkMark(p, sub, pos, flags, markSet);
    case 7:
    case 8:
        KTGPOSUnimplemented(type, KTOTU16(p->t, sub));
        return 0;
    default:
        return 0;
    }
}

/* One lookup over the run, left to right: at each position the subtables are
   tried in order and the first that applies wins. */
static void KTGPOSApplyLookup(KTGPos *p, unsigned lookupIndex, unsigned lookupList, unsigned lookupCount) {
    if (lookupIndex >= lookupCount) return;
    KTOTTable t = p->t;
    CFIndex lookup = lookupList + KTOTU16(t, lookupList + 2 + (CFIndex)lookupIndex * 2);
    unsigned lookupType = KTOTU16(t, lookup);
    unsigned flags = KTOTU16(t, lookup + 2);
    unsigned subtableCount = KTOTU16(t, lookup + 4);
    unsigned markSet = (flags & KTLookupUseMarkFilteringSet)
        ? KTOTU16(t, lookup + 6 + subtableCount * 2) : 0;
    for (unsigned i = 0; i < p->count; i++) {
        if (KTGlyphIgnored(p->gdef, flags, markSet, p->glyphs[i])) continue;
        for (unsigned s = 0; s < subtableCount; s++) {
            CFIndex sub = lookup + KTOTU16(t, lookup + 6 + (CFIndex)s * 2);
            unsigned type = lookupType;
            if (type == 9) {
                type = KTOTU16(t, sub + 2);
                sub = sub + (CFIndex)KTOTU32(t, sub + 4);
            }
            if (KTGPOSApplySubtable(p, sub, type, i, flags, markSet)) break;
        }
    }
}

/* The positioning features the host applies by default: 'kern', 'mark' and
   'mkmk' (host probe: 'cpsp' is not applied, mark attachment precedes its
   'mkmk' fixup). Lookups run in lookup-list order, once each. 'kern' is off
   when the kCTKernAttributeName value is 0 (host probe). */
static int KTGPOSFeatureEnabled(uint32_t tag, int kernEnabled) {
    if (tag == ((uint32_t)'k' << 24 | (uint32_t)'e' << 16 | (uint32_t)'r' << 8 | 'n')) return kernEnabled;
    return tag == ((uint32_t)'m' << 24 | (uint32_t)'a' << 16 | (uint32_t)'r' << 8 | 'k') ||
           tag == ((uint32_t)'m' << 24 | (uint32_t)'k' << 16 | (uint32_t)'m' << 8 | 'k');
}

static void KTGPOSAdjust(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                        KTGPOSAdjustment *adjustments, int kernEnabled) {
    if (font == NULL || glyphs == NULL || adjustments == NULL || count == 0) return;
    for (unsigned i = 0; i < count; i++) {
        adjustments[i].xAdvance = 0;
        adjustments[i].xPlacement = 0;
        adjustments[i].yPlacement = 0;
        adjustments[i].attached = 0;
    }
    CFDataRef data = CGFontCopyTableForTag(font, 'GPOS');
    if (data == NULL) return;
    KTGPos p;
    memset(&p, 0, sizeof(p));
    p.t.bytes = CFDataGetBytePtr(data);
    p.t.length = CFDataGetLength(data);
    p.gdef = KTGDefCreate(font);
    p.font = font;
    p.kernEnabled = kernEnabled;
    p.glyphs = (CGGlyph *)glyphs;
    p.count = count;
    int *hmtx = calloc(count, sizeof(int));
    p.xAdvance = calloc(count, sizeof(int));
    p.yAdvance = calloc(count, sizeof(int));
    p.xOffset = calloc(count, sizeof(double));
    p.yOffset = calloc(count, sizeof(double));
    p.attached = calloc(count, 1);
    unsigned char *wanted = NULL;
    if (hmtx && p.xAdvance && p.yAdvance && p.xOffset && p.yOffset && p.attached) {
        CGFontGetGlyphAdvances(font, glyphs, count, hmtx);
        memcpy(p.xAdvance, hmtx, count * sizeof(int));
        CFIndex featureList = KTOTU16(p.t, 6), lookupList = KTOTU16(p.t, 8);
        unsigned featureCount = KTOTU16(p.t, featureList);
        unsigned lookupCount = KTOTU16(p.t, lookupList);
        wanted = calloc(lookupCount + 1, 1);
        if (wanted) {
            for (unsigned f = 0; f < featureCount; f++) {
                CFIndex record = featureList + 2 + (CFIndex)f * 6;
                uint32_t tag = ((uint32_t)KTOTU16(p.t, record) << 16) | KTOTU16(p.t, record + 2);
                if (!KTGPOSFeatureEnabled(tag, kernEnabled)) continue;
                CFIndex feature = featureList + KTOTU16(p.t, record + 4);
                unsigned lookupIndexCount = KTOTU16(p.t, feature + 2);
                for (unsigned l = 0; l < lookupIndexCount; l++) {
                    unsigned lookupIndex = KTOTU16(p.t, feature + 4 + (CFIndex)l * 2);
                    if (lookupIndex < lookupCount) wanted[lookupIndex] = 1;
                }
            }
            for (unsigned l = 0; l < lookupCount; l++)
                if (wanted[l]) KTGPOSApplyLookup(&p, l, lookupList, lookupCount);
            for (unsigned i = 0; i < count; i++) {
                adjustments[i].xAdvance = p.xAdvance[i] - hmtx[i];
                adjustments[i].xPlacement = p.xOffset[i];
                adjustments[i].yPlacement = p.yOffset[i];
                adjustments[i].attached = p.attached[i];
            }
        }
    }
    free(hmtx); free(p.xAdvance); free(p.yAdvance); free(p.xOffset); free(p.yOffset);
    free(p.attached); free(wanted);
    KTGDefRelease(&p.gdef);
    CFRelease(data);
}

void KTGetGPOSAdjustments(CGFontRef font, const CGGlyph *glyphs, unsigned count, KTGPOSAdjustment *adjustments) {
    KTGPOSAdjust(font, glyphs, count, adjustments, 1);
}

void KTGetGPOSAdjustmentsWithKern(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                                  KTGPOSAdjustment *adjustments, int kernEnabled) {
    KTGPOSAdjust(font, glyphs, count, adjustments, kernEnabled);
}

/* Kerning-only view kept for the F128/F137 probes. */
void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments) {
    if (font == NULL || glyphs == NULL || adjustments == NULL || count == 0) return;
    KTGPOSAdjustment *a = calloc(count, sizeof(KTGPOSAdjustment));
    if (a == NULL) return;
    KTGetGPOSAdjustments(font, glyphs, count, a);
    for (unsigned i = 0; i < count; i++) adjustments[i] += a[i].xAdvance;
    free(a);
}

/* ---- GSUB ---- */

typedef struct {
    KTOTTable gsub;
    KTGDef gdef;
    CGGlyph *glyphs;
    unsigned *clusters;
    unsigned count;
    unsigned lookupList;
    unsigned lookupCount;
} KTGSUB;

static unsigned KTGSUBNext(KTGSUB *s, unsigned from, unsigned flags, unsigned markSet) {
    unsigned j = from;
    while (j < s->count && KTGlyphIgnored(s->gdef, flags, markSet, s->glyphs[j])) j++;
    return j;
}

static int KTGSUBPrev(KTGSUB *s, unsigned from, unsigned flags, unsigned markSet, unsigned *out) {
    if (from == 0) return 0;
    unsigned j = from - 1;
    while (KTGlyphIgnored(s->gdef, flags, markSet, s->glyphs[j])) {
        if (j == 0) return 0;
        j--;
    }
    *out = j;
    return 1;
}

/* SingleSubst format 1 (delta) and 2 (substitute array). */
static int KTGSUBApplySingle(KTOTTable t, CFIndex sub, CGGlyph *glyph) {
    unsigned g = *glyph;
    unsigned format = KTOTU16(t, sub);
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, g);
    if (index < 0) return 0;
    if (format == 1) {
        *glyph = (CGGlyph)(((int)g + KTOTI16(t, sub + 4)) & 0xFFFF);
        return 1;
    }
    if (format == 2) {
        unsigned count = KTOTU16(t, sub + 4);
        if ((unsigned)index >= count) return 0;
        *glyph = (CGGlyph)KTOTU16(t, sub + 6 + index * 2);
        return 1;
    }
    return 0;
}

/* LigatureSubst format 1: the covered first glyph selects a set of ligature
   records; components after the first are matched skipping ignored glyphs.
   The matched glyphs collapse into the ligature glyph at the first position
   (intervening marks stay in the run). */
static int KTGSUBApplyLigature(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = s->gsub;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, s->glyphs[pos]);
    if (index < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 4);
    if ((unsigned)index >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
    unsigned ligatureCount = KTOTU16(t, set);
    for (unsigned l = 0; l < ligatureCount; l++) {
        CFIndex lig = set + KTOTU16(t, set + 2 + (CFIndex)l * 2);
        unsigned ligGlyph = KTOTU16(t, lig);
        unsigned compCount = KTOTU16(t, lig + 2);
        if (compCount == 0) continue;
        unsigned *positions = malloc(compCount * sizeof(unsigned));
        if (positions == NULL) return 0;
        positions[0] = pos;
        int ok = 1;
        unsigned next = pos;
        for (unsigned c = 1; c < compCount; c++) {
            next = KTGSUBNext(s, next + 1, flags, markSet);
            if (next >= s->count || s->glyphs[next] != KTOTU16(t, lig + 4 + (CFIndex)(c - 1) * 2)) {
                ok = 0;
                break;
            }
            positions[c] = next;
        }
        if (ok) {
            s->glyphs[pos] = (CGGlyph)ligGlyph;
            for (unsigned c = compCount - 1; c >= 1; c--) {
                unsigned at = positions[c];
                memmove(s->glyphs + at, s->glyphs + at + 1, (s->count - at - 1) * sizeof(CGGlyph));
                memmove(s->clusters + at, s->clusters + at + 1, (s->count - at - 1) * sizeof(unsigned));
                s->count--;
            }
            free(positions);
            return 1;
        }
        free(positions);
    }
    return 0;
}

static int KTGSUBApplyLookupAt(KTGSUB *s, unsigned lookupIndex, unsigned pos, unsigned depth);

/* ChainContextSubst format 3: backtrack, input and lookahead are lists of
   coverage tables; the substitution records apply nested lookups at an input
   position. Backtrack coverage 0 is the glyph nearest the input. */
static int KTGSUBApplyChain3(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    unsigned nbt = KTOTU16(t, sub + 2);
    unsigned nin = KTOTU16(t, sub + 4 + 2 * nbt);
    unsigned nla = KTOTU16(t, sub + 6 + 2 * nbt + 2 * nin);
    unsigned nrec = KTOTU16(t, sub + 8 + 2 * nbt + 2 * nin + 2 * nla);
    CFIndex backtrack = sub + 4;
    CFIndex input = sub + 6 + 2 * nbt;
    CFIndex lookahead = sub + 8 + 2 * nbt + 2 * nin;
    CFIndex records = sub + 10 + 2 * nbt + 2 * nin + 2 * nla;
    if (nin == 0) return 0;

    unsigned g = pos;
    for (unsigned k = 0; k < nbt; k++) {
        unsigned prev;
        if (!KTGSUBPrev(s, g, flags, markSet, &prev)) return 0;
        if (KTOTCoverageIndex(t, sub + KTOTU16(t, backtrack + (CFIndex)k * 2), s->glyphs[prev]) < 0) return 0;
        g = prev;
    }
    unsigned *positions = malloc(nin * sizeof(unsigned));
    if (positions == NULL) return 0;
    unsigned cur = pos;
    for (unsigned k = 0; k < nin; k++) {
        cur = (k == 0) ? KTGSUBNext(s, pos, flags, markSet) : KTGSUBNext(s, cur + 1, flags, markSet);
        if (cur >= s->count || KTOTCoverageIndex(t, sub + KTOTU16(t, input + (CFIndex)k * 2), s->glyphs[cur]) < 0) {
            free(positions);
            return 0;
        }
        positions[k] = cur;
    }
    unsigned next = cur + 1;
    for (unsigned k = 0; k < nla; k++) {
        next = KTGSUBNext(s, next, flags, markSet);
        if (next >= s->count || KTOTCoverageIndex(t, sub + KTOTU16(t, lookahead + (CFIndex)k * 2), s->glyphs[next]) < 0) {
            free(positions);
            return 0;
        }
        next++;
    }
    int applied = 0;
    for (unsigned r = 0; r < nrec; r++) {
        unsigned seq = KTOTU16(t, records + (CFIndex)r * 4);
        unsigned lookup = KTOTU16(t, records + (CFIndex)r * 4 + 2);
        if (seq >= nin) continue;
        unsigned before = s->count;
        if (KTGSUBApplyLookupAt(s, lookup, positions[seq], depth + 1)) applied = 1;
        if (s->count != before) break;
    }
    free(positions);
    return applied;
}

/* ContextSubst format 3: input is a list of coverage tables and substitution
   records apply nested lookups at an input position (no backtrack/lookahead). */
static int KTGSUBApplyContext3(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    unsigned nin = KTOTU16(t, sub + 2);
    unsigned nrec = KTOTU16(t, sub + 4 + 2 * nin);
    CFIndex input = sub + 4;
    CFIndex records = sub + 6 + 2 * nin;
    if (nin == 0) return 0;
    unsigned *positions = malloc(nin * sizeof(unsigned));
    if (positions == NULL) return 0;
    unsigned cur = pos;
    for (unsigned k = 0; k < nin; k++) {
        cur = (k == 0) ? KTGSUBNext(s, pos, flags, markSet) : KTGSUBNext(s, cur + 1, flags, markSet);
        if (cur >= s->count || KTOTCoverageIndex(t, sub + KTOTU16(t, input + (CFIndex)k * 2), s->glyphs[cur]) < 0) {
            free(positions);
            return 0;
        }
        positions[k] = cur;
    }
    int applied = 0;
    for (unsigned r = 0; r < nrec; r++) {
        unsigned seq = KTOTU16(t, records + (CFIndex)r * 4);
        unsigned lookup = KTOTU16(t, records + (CFIndex)r * 4 + 2);
        if (seq >= nin) continue;
        unsigned before = s->count;
        if (KTGSUBApplyLookupAt(s, lookup, positions[seq], depth + 1)) applied = 1;
        if (s->count != before) break;
    }
    free(positions);
    return applied;
}

/* ChainContextSubst format 2: coverage selects the first glyph and class
   definitions match the remaining input, the backtrack and the lookahead. */
static int KTGSUBApplyChain2(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex backtrackClassDef = sub + KTOTU16(t, sub + 4);
    CFIndex inputClassDef = sub + KTOTU16(t, sub + 6);
    CFIndex lookaheadClassDef = sub + KTOTU16(t, sub + 8);
    unsigned setCount = KTOTU16(t, sub + 10);
    if (KTOTCoverageIndex(t, coverage, s->glyphs[pos]) < 0) return 0;
    unsigned firstClass = KTOTClass(t, inputClassDef, s->glyphs[pos]);
    if (firstClass >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 12 + (CFIndex)firstClass * 2);
    unsigned ruleCount = KTOTU16(t, set);
    for (unsigned r = 0; r < ruleCount; r++) {
        CFIndex rule = set + KTOTU16(t, set + 2 + (CFIndex)r * 2);
        unsigned nbt = KTOTU16(t, rule);
        CFIndex bt = rule + 2;
        unsigned nin = KTOTU16(t, bt + (CFIndex)nbt * 2);
        CFIndex in = bt + (CFIndex)nbt * 2 + 2;
        if (nin == 0) continue;
        unsigned nla = KTOTU16(t, in + (CFIndex)(nin - 1) * 2);
        CFIndex la = in + (CFIndex)(nin - 1) * 2 + 2;
        unsigned nrec = KTOTU16(t, la + (CFIndex)nla * 2);
        CFIndex records = la + (CFIndex)nla * 2 + 2;
        int ok = 1;
        unsigned g = pos;
        for (unsigned k = 0; k < nbt && ok; k++) {
            unsigned prev;
            if (!KTGSUBPrev(s, g, flags, markSet, &prev)) { ok = 0; break; }
            if (KTOTClass(t, backtrackClassDef, s->glyphs[prev]) != KTOTU16(t, bt + (CFIndex)k * 2)) ok = 0;
            g = prev;
        }
        unsigned *positions = ok ? malloc(nin * sizeof(unsigned)) : NULL;
        if (ok && positions == NULL) return 0;
        if (ok) {
            unsigned cur = pos;
            positions[0] = pos;
            for (unsigned k = 1; k < nin; k++) {
                cur = KTGSUBNext(s, cur + 1, flags, markSet);
                if (cur >= s->count || KTOTClass(t, inputClassDef, s->glyphs[cur]) != KTOTU16(t, in + (CFIndex)(k - 1) * 2)) {
                    ok = 0;
                    break;
                }
                positions[k] = cur;
            }
            if (ok) {
                unsigned next = cur + 1;
                for (unsigned k = 0; k < nla; k++) {
                    next = KTGSUBNext(s, next, flags, markSet);
                    if (next >= s->count || KTOTClass(t, lookaheadClassDef, s->glyphs[next]) != KTOTU16(t, la + (CFIndex)k * 2)) {
                        ok = 0;
                        break;
                    }
                    next++;
                }
            }
            if (ok) {
                int applied = 0;
                for (unsigned q = 0; q < nrec; q++) {
                    unsigned seq = KTOTU16(t, records + (CFIndex)q * 4);
                    unsigned lookup = KTOTU16(t, records + (CFIndex)q * 4 + 2);
                    if (seq >= nin) continue;
                    unsigned before = s->count;
                    if (KTGSUBApplyLookupAt(s, lookup, positions[seq], depth + 1)) applied = 1;
                    if (s->count != before) break;
                }
                free(positions);
                if (applied) return 1;
                continue;
            }
        }
        free(positions);
    }
    return 0;
}

static int KTGSUBApplyLookupAt(KTGSUB *s, unsigned lookupIndex, unsigned pos, unsigned depth) {
    if (depth > 8 || pos >= s->count || lookupIndex >= s->lookupCount) return 0;
    KTOTTable t = s->gsub;
    CFIndex lookup = s->lookupList + KTOTU16(t, s->lookupList + 2 + (CFIndex)lookupIndex * 2);
    unsigned lookupType = KTOTU16(t, lookup);
    unsigned flags = KTOTU16(t, lookup + 2);
    unsigned subtableCount = KTOTU16(t, lookup + 4);
    unsigned markSet = (flags & KTLookupUseMarkFilteringSet)
        ? KTOTU16(t, lookup + 6 + subtableCount * 2) : 0;
    if (KTGlyphIgnored(s->gdef, flags, markSet, s->glyphs[pos])) return 0;
    for (unsigned st = 0; st < subtableCount; st++) {
        CFIndex sub = lookup + KTOTU16(t, lookup + 6 + (CFIndex)st * 2);
        unsigned type = lookupType;
        if (type == 7) {
            type = KTOTU16(t, sub + 2);
            sub = sub + (CFIndex)KTOTU32(t, sub + 4);
        }
        int applied = 0;
        if (type == 1) applied = KTGSUBApplySingle(t, sub, &s->glyphs[pos]);
        else if (type == 4) applied = KTGSUBApplyLigature(s, sub, pos, flags, markSet);
        else if (type == 5 && KTOTU16(t, sub) == 3) applied = KTGSUBApplyContext3(s, sub, pos, flags, markSet, depth);
        else if (type == 6 && KTOTU16(t, sub) == 3) applied = KTGSUBApplyChain3(s, sub, pos, flags, markSet, depth);
        else if (type == 6 && KTOTU16(t, sub) == 2) applied = KTGSUBApplyChain2(s, sub, pos, flags, markSet, depth);
        if (applied) return 1;
    }
    return 0;
}

static void KTGSUBApplyLookup(KTGSUB *s, unsigned lookupIndex) {
    unsigned i = 0;
    while (i < s->count) {
        KTGSUBApplyLookupAt(s, lookupIndex, i, 0);
        i++;
    }
}

/* 'rlig' and 'ccmp' are required text and always apply; the optional features
   follow kCTLigatureAttributeName. */
static int KTFeatureEnabled(uint32_t tag, int ligatureLevel) {
    if (tag == ((uint32_t)'r' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return 1;
    if (tag == ((uint32_t)'c' << 24 | (uint32_t)'c' << 16 | (uint32_t)'m' << 8 | 'p')) return 1;
    if (tag == ((uint32_t)'l' << 24 | (uint32_t)'i' << 16 | (uint32_t)'g' << 8 | 'a')) return ligatureLevel >= 1;
    if (tag == ((uint32_t)'c' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return ligatureLevel >= 1;
    if (tag == ((uint32_t)'c' << 24 | (uint32_t)'a' << 16 | (uint32_t)'l' << 8 | 't')) return ligatureLevel >= 1;
    if (tag == ((uint32_t)'d' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return ligatureLevel >= 2;
    return 0;
}

unsigned KTApplyGSUB(CGFontRef font, CGGlyph *glyphs, unsigned *clusters, unsigned count, int ligatureLevel) {
    if (font == NULL || glyphs == NULL || clusters == NULL || count == 0) return count;
    CFDataRef data = CGFontCopyTableForTag(font, 'GSUB');
    if (data == NULL) return count;
    KTGSUB s;
    s.gsub.bytes = CFDataGetBytePtr(data);
    s.gsub.length = CFDataGetLength(data);
    s.gdef = KTGDefCreate(font);
    s.glyphs = glyphs;
    s.clusters = clusters;
    s.count = count;
    CFIndex featureList = KTOTU16(s.gsub, 6);
    s.lookupList = KTOTU16(s.gsub, 8);
    s.lookupCount = KTOTU16(s.gsub, s.lookupList);
    unsigned char *wanted = calloc(s.lookupCount + 1, 1);
    if (wanted) {
        unsigned featureCount = KTOTU16(s.gsub, featureList);
        for (unsigned f = 0; f < featureCount; f++) {
            CFIndex record = featureList + 2 + (CFIndex)f * 6;
            uint32_t tag = ((uint32_t)KTOTU16(s.gsub, record) << 16) | KTOTU16(s.gsub, record + 2);
            if (!KTFeatureEnabled(tag, ligatureLevel)) continue;
            CFIndex feature = featureList + KTOTU16(s.gsub, record + 4);
            unsigned lookupIndexCount = KTOTU16(s.gsub, feature + 2);
            for (unsigned l = 0; l < lookupIndexCount; l++) {
                unsigned lookupIndex = KTOTU16(s.gsub, feature + 4 + (CFIndex)l * 2);
                if (lookupIndex < s.lookupCount) wanted[lookupIndex] = 1;
            }
        }
        for (unsigned l = 0; l < s.lookupCount; l++)
            if (wanted[l]) KTGSUBApplyLookup(&s, l);
        free(wanted);
    }
    unsigned result = s.count;
    KTGDefRelease(&s.gdef);
    CFRelease(data);
    return result;
}
