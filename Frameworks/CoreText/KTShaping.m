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

/* 0xFFFF (empty GSUB Multiple sentinel, host probe) has advance 0; mapping
   it to .notdef for the CGFont call avoids Onyx2D's unknown-glyph NSLog. */
static void KTGetAdvancesNoSentinel(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *out) {
    CGGlyph *clean = malloc(sizeof(CGGlyph) * (count ? count : 1));
    if (!clean) return;
    for (unsigned i = 0; i < count; i++) clean[i] = glyphs[i] == 0xFFFF ? 0 : glyphs[i];
    CGFontGetGlyphAdvances(font, clean, count, out);
    free(clean);
    for (unsigned i = 0; i < count; i++) if (glyphs[i] == 0xFFFF) out[i] = 0;
}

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
    unsigned *cursiveParent;
    int rtl;
    unsigned lookupList;
    unsigned lookupCount;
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
    p->xAdvance[pos] = 0;
    p->attached[pos] = 1;
}

/* A missing anchor (array entry offset 0) places the mark by ink boxes,
   classified by the mark codepoint's canonical combining class (host probe:
   synthetic fonts, every anchor-missing combination). Classes: 202
   below-no-gap, 214/216 above-no-gap, 220/233/240 below-gap, 228/230/232/234
   above-gap, 1 centre-to-centre; other marks stay at the pen. Gap is
   xHeight/5, or capHeight/8 when the base ink top reaches the cap height
   (above-gap only). An inkless base uses half the base advance (214/216: the
   full advance) minus the mark ink centre/width, on the baseline. */
enum {
    KTMarkCentre = 1, KTMark202 = 202, KTMarkAbove0 = 1000,
    KTMarkAboveGap = 2000, KTMarkBelowGap = 3000,
};
static const struct { unsigned lo, hi; unsigned cls; } KTMarkClasses[] = {
    { 0x300, 0x315, 2000 },
    { 0x316, 0x319, 3000 },
    { 0x31a, 0x31a, 2000 },
    { 0x31b, 0x31b, 1000 },
    { 0x31c, 0x320, 3000 },
    { 0x321, 0x322, 202 },
    { 0x323, 0x326, 3000 },
    { 0x327, 0x328, 202 },
    { 0x329, 0x333, 3000 },
    { 0x334, 0x338, 1 },
    { 0x339, 0x33c, 3000 },
    { 0x33d, 0x344, 2000 },
    { 0x345, 0x345, 3000 },
    { 0x346, 0x346, 2000 },
    { 0x347, 0x349, 3000 },
    { 0x34a, 0x34c, 2000 },
    { 0x34d, 0x34e, 3000 },
    { 0x350, 0x352, 2000 },
    { 0x353, 0x356, 3000 },
    { 0x357, 0x358, 2000 },
    { 0x359, 0x35a, 3000 },
    { 0x35b, 0x35b, 2000 },
    { 0x35c, 0x35c, 3000 },
    { 0x35d, 0x35e, 2000 },
    { 0x35f, 0x35f, 3000 },
    { 0x360, 0x361, 2000 },
    { 0x362, 0x362, 3000 },
    { 0x363, 0x36f, 2000 },
    { 0x483, 0x487, 2000 },
    { 0x591, 0x591, 3000 },
    { 0x592, 0x595, 2000 },
    { 0x596, 0x596, 3000 },
    { 0x597, 0x599, 2000 },
    { 0x59b, 0x59b, 3000 },
    { 0x59c, 0x5a1, 2000 },
    { 0x5a2, 0x5a7, 3000 },
    { 0x5a8, 0x5a9, 2000 },
    { 0x5aa, 0x5aa, 3000 },
    { 0x5ab, 0x5ac, 2000 },
    { 0x5ae, 0x5af, 2000 },
    { 0x5c4, 0x5c4, 2000 },
    { 0x5c5, 0x5c5, 3000 },
    { 0x610, 0x617, 2000 },
    { 0x653, 0x654, 2000 },
    { 0x655, 0x656, 3000 },
    { 0x657, 0x65b, 2000 },
    { 0x65c, 0x65c, 3000 },
    { 0x65d, 0x65e, 2000 },
    { 0x65f, 0x65f, 3000 },
    { 0x6d6, 0x6dc, 2000 },
    { 0x6df, 0x6e2, 2000 },
    { 0x6e3, 0x6e3, 3000 },
    { 0x6e4, 0x6e4, 2000 },
    { 0x6e7, 0x6e8, 2000 },
    { 0x6ea, 0x6ea, 3000 },
    { 0x6eb, 0x6ec, 2000 },
    { 0x6ed, 0x6ed, 3000 },
    { 0x730, 0x730, 2000 },
    { 0x731, 0x731, 3000 },
    { 0x732, 0x733, 2000 },
    { 0x734, 0x734, 3000 },
    { 0x735, 0x736, 2000 },
    { 0x737, 0x739, 3000 },
    { 0x73a, 0x73a, 2000 },
    { 0x73b, 0x73c, 3000 },
    { 0x73d, 0x73d, 2000 },
    { 0x73e, 0x73e, 3000 },
    { 0x73f, 0x741, 2000 },
    { 0x742, 0x742, 3000 },
    { 0x743, 0x743, 2000 },
    { 0x744, 0x744, 3000 },
    { 0x745, 0x745, 2000 },
    { 0x746, 0x746, 3000 },
    { 0x747, 0x747, 2000 },
    { 0x748, 0x748, 3000 },
    { 0x749, 0x74a, 2000 },
    { 0x7eb, 0x7f1, 2000 },
    { 0x7f2, 0x7f2, 3000 },
    { 0x7f3, 0x7f3, 2000 },
    { 0x7fd, 0x7fd, 3000 },
    { 0x816, 0x819, 2000 },
    { 0x81b, 0x823, 2000 },
    { 0x825, 0x827, 2000 },
    { 0x829, 0x82d, 2000 },
    { 0x859, 0x85b, 3000 },
    { 0x8d3, 0x8d3, 3000 },
    { 0x8d4, 0x8e1, 2000 },
    { 0x8e3, 0x8e3, 3000 },
    { 0x8e4, 0x8e5, 2000 },
    { 0x8e6, 0x8e6, 3000 },
    { 0x8e7, 0x8e8, 2000 },
    { 0x8e9, 0x8e9, 3000 },
    { 0x8ea, 0x8ec, 2000 },
    { 0x8ed, 0x8ef, 3000 },
    { 0x8f3, 0x8f5, 2000 },
    { 0x8f6, 0x8f6, 3000 },
    { 0x8f7, 0x8f8, 2000 },
    { 0x8f9, 0x8fa, 3000 },
    { 0x8fb, 0x8ff, 2000 },
    { 0x951, 0x951, 2000 },
    { 0x952, 0x952, 3000 },
    { 0x953, 0x954, 2000 },
    { 0x9fe, 0x9fe, 2000 },
    { 0xf18, 0xf19, 3000 },
    { 0xf35, 0xf35, 3000 },
    { 0xf37, 0xf37, 3000 },
    { 0xf39, 0xf39, 1000 },
    { 0xf82, 0xf83, 2000 },
    { 0xf86, 0xf87, 2000 },
    { 0xfc6, 0xfc6, 3000 },
    { 0x108d, 0x108d, 3000 },
    { 0x135d, 0x135f, 2000 },
    { 0x17dd, 0x17dd, 2000 },
    { 0x18a9, 0x18a9, 2000 },
    { 0x193a, 0x193a, 2000 },
    { 0x193b, 0x193b, 3000 },
    { 0x1a17, 0x1a17, 2000 },
    { 0x1a18, 0x1a18, 3000 },
    { 0x1a75, 0x1a7c, 2000 },
    { 0x1a7f, 0x1a7f, 3000 },
    { 0x1ab0, 0x1ab4, 2000 },
    { 0x1ab5, 0x1aba, 3000 },
    { 0x1abb, 0x1abc, 2000 },
    { 0x1abd, 0x1abd, 3000 },
    { 0x1abf, 0x1ac0, 3000 },
    { 0x1b6b, 0x1b6b, 2000 },
    { 0x1b6c, 0x1b6c, 3000 },
    { 0x1b6d, 0x1b73, 2000 },
    { 0x1cd0, 0x1cd2, 2000 },
    { 0x1cd4, 0x1cd4, 1 },
    { 0x1cd5, 0x1cd9, 3000 },
    { 0x1cda, 0x1cdb, 2000 },
    { 0x1cdc, 0x1cdf, 3000 },
    { 0x1ce0, 0x1ce0, 2000 },
    { 0x1ce2, 0x1ce8, 1 },
    { 0x1ced, 0x1ced, 3000 },
    { 0x1cf4, 0x1cf4, 2000 },
    { 0x1cf8, 0x1cf9, 2000 },
    { 0x1dc0, 0x1dc1, 2000 },
    { 0x1dc2, 0x1dc2, 3000 },
    { 0x1dc3, 0x1dc9, 2000 },
    { 0x1dca, 0x1dca, 3000 },
    { 0x1dcb, 0x1dcd, 2000 },
    { 0x1dce, 0x1dce, 1000 },
    { 0x1dcf, 0x1dcf, 3000 },
    { 0x1dd0, 0x1dd0, 202 },
    { 0x1dd1, 0x1df8, 2000 },
    { 0x1df9, 0x1df9, 3000 },
    { 0x1dfb, 0x1dfb, 2000 },
    { 0x1dfc, 0x1dfd, 3000 },
    { 0x1dfe, 0x1dfe, 2000 },
    { 0x1dff, 0x1dff, 3000 },
    { 0x20d0, 0x20d1, 2000 },
    { 0x20d2, 0x20d3, 1 },
    { 0x20d4, 0x20d7, 2000 },
    { 0x20d8, 0x20da, 1 },
    { 0x20db, 0x20dc, 2000 },
    { 0x20e1, 0x20e1, 2000 },
    { 0x20e5, 0x20e6, 1 },
    { 0x20e7, 0x20e7, 2000 },
    { 0x20e8, 0x20e8, 3000 },
    { 0x20e9, 0x20e9, 2000 },
    { 0x20ea, 0x20eb, 1 },
    { 0x20ec, 0x20ef, 3000 },
    { 0x20f0, 0x20f0, 2000 },
    { 0x2cef, 0x2cf1, 2000 },
    { 0x2de0, 0x2dff, 2000 },
    { 0x302b, 0x302c, 2000 },
    { 0xa66f, 0xa66f, 2000 },
    { 0xa674, 0xa67d, 2000 },
    { 0xa69e, 0xa69f, 2000 },
    { 0xa6f0, 0xa6f1, 2000 },
    { 0xa8e0, 0xa8f1, 2000 },
    { 0xa92b, 0xa92d, 3000 },
    { 0xaab0, 0xaab0, 2000 },
    { 0xaab2, 0xaab3, 2000 },
    { 0xaab4, 0xaab4, 3000 },
    { 0xaab7, 0xaab8, 2000 },
    { 0xaabe, 0xaabf, 2000 },
    { 0xaac1, 0xaac1, 2000 },
    { 0xfe20, 0xfe26, 2000 },
    { 0xfe27, 0xfe2d, 3000 },
    { 0xfe2e, 0xfe2f, 2000 },
    { 0x101fd, 0x101fd, 3000 },
    { 0x102e0, 0x102e0, 3000 },
    { 0x10376, 0x1037a, 2000 },
    { 0x10a0d, 0x10a0d, 3000 },
    { 0x10a0f, 0x10a0f, 2000 },
    { 0x10a38, 0x10a38, 2000 },
    { 0x10a39, 0x10a39, 1 },
    { 0x10a3a, 0x10a3a, 3000 },
    { 0x10ae5, 0x10ae5, 2000 },
    { 0x10ae6, 0x10ae6, 3000 },
    { 0x10d24, 0x10d27, 2000 },
    { 0x10eab, 0x10eac, 2000 },
    { 0x10f46, 0x10f47, 3000 },
    { 0x10f48, 0x10f4a, 2000 },
    { 0x10f4b, 0x10f4b, 3000 },
    { 0x10f4c, 0x10f4c, 2000 },
    { 0x10f4d, 0x10f50, 3000 },
    { 0x11100, 0x11102, 2000 },
    { 0x11366, 0x1136c, 2000 },
    { 0x11370, 0x11374, 2000 },
    { 0x1145e, 0x1145e, 2000 },
    { 0x16af0, 0x16af4, 1 },
    { 0x16b30, 0x16b36, 2000 },
    { 0x1bc9e, 0x1bc9e, 1 },
    { 0x1d165, 0x1d166, 1000 },
    { 0x1d167, 0x1d169, 1 },
    { 0x1d16e, 0x1d172, 1000 },
    { 0x1d17b, 0x1d182, 3000 },
    { 0x1d185, 0x1d189, 2000 },
    { 0x1d18a, 0x1d18b, 3000 },
    { 0x1d1aa, 0x1d1ad, 2000 },
    { 0x1d242, 0x1d244, 2000 },
    { 0x1e000, 0x1e006, 2000 },
    { 0x1e008, 0x1e018, 2000 },
    { 0x1e01b, 0x1e021, 2000 },
    { 0x1e023, 0x1e024, 2000 },
    { 0x1e026, 0x1e02a, 2000 },
    { 0x1e130, 0x1e136, 2000 },
    { 0x1e2ec, 0x1e2ef, 2000 },
    { 0x1e8d0, 0x1e8d6, 3000 },
    { 0x1e944, 0x1e949, 2000 },
};

static unsigned KTMarkClass(unsigned cp) {
    unsigned lo = 0, hi = sizeof(KTMarkClasses) / sizeof(KTMarkClasses[0]);
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (cp < KTMarkClasses[mid].lo) hi = mid;
        else if (cp > KTMarkClasses[mid].hi) lo = mid + 1;
        else return KTMarkClasses[mid].cls;
    }
    return 0;
}

/* Cap height and x-height in font units: OS/2 sxHeight/sCapHeight for
   version 2+, else the host synthesis from the hhea ascent (2/3, 8/9). */
static void KTFontCapXHeight(CGFontRef font, double *cap, double *xh) {
    int asc = CGFontGetAscent(font);
    *xh = (2 * asc) / 3;
    *cap = (8 * asc) / 9;
    CFDataRef data = CGFontCopyTableForTag(font, 'OS/2');
    if (data != NULL) {
        KTOTTable t;
        t.bytes = CFDataGetBytePtr(data);
        t.length = CFDataGetLength(data);
        if (t.length >= 90 && KTOTU16(t, 0) >= 2) {
            *xh = (short)KTOTU16(t, 86);
            *cap = (short)KTOTU16(t, 88);
        }
        CFRelease(data);
    }
}

/* Reverse cmap: the first Unicode codepoint mapped to a glyph (format 12
   preferred, then format 4). */
static unsigned KTCharForGlyph(CGFontRef font, unsigned glyph) {
    CFDataRef data = CGFontCopyTableForTag(font, 'cmap');
    if (data == NULL) return 0;
    KTOTTable t;
    t.bytes = CFDataGetBytePtr(data);
    t.length = CFDataGetLength(data);
    unsigned result = 0;
    CFIndex sub4 = -1, sub12 = -1;
    unsigned n = KTOTU16(t, 2);
    for (unsigned i = 0; i < n; i++) {
        CFIndex off = KTOTU32(t, 4 + (CFIndex)i * 8 + 4);
        unsigned fmt = KTOTU16(t, off);
        if (fmt == 12 && sub12 < 0) sub12 = off;
        else if (fmt == 4 && sub4 < 0) sub4 = off;
    }
    CFIndex off = sub12 >= 0 ? sub12 : sub4;
    if (off >= 0) {
        unsigned fmt = KTOTU16(t, off);
        if (fmt == 12) {
            unsigned groups = KTOTU32(t, off + 12);
            for (unsigned i = 0; i < groups && result == 0; i++) {
                CFIndex g = off + 16 + (CFIndex)i * 12;
                unsigned start = KTOTU32(t, g), end = KTOTU32(t, g + 4), sg = KTOTU32(t, g + 8);
                if (glyph >= sg && glyph <= sg + (end - start)) result = start + (glyph - sg);
            }
        } else if (fmt == 4) {
            unsigned segCount = KTOTU16(t, off + 6) / 2;
            CFIndex endCodes = off + 14, startCodes = endCodes + segCount * 2 + 2;
            CFIndex deltas = startCodes + segCount * 2, rangeOffs = deltas + segCount * 2;
            for (unsigned i = 0; i < segCount && result == 0; i++) {
                unsigned start = KTOTU16(t, startCodes + (CFIndex)i * 2);
                unsigned end = KTOTU16(t, endCodes + (CFIndex)i * 2);
                int delta = (short)KTOTU16(t, deltas + (CFIndex)i * 2);
                unsigned ro = KTOTU16(t, rangeOffs + (CFIndex)i * 2);
                if (ro == 0) {
                    unsigned cp = (glyph - (unsigned)delta) & 0xFFFF;
                    if (cp >= start && cp <= end) result = cp;
                } else {
                    CFIndex roPos = rangeOffs + (CFIndex)i * 2;
                    for (unsigned cp = start; cp <= end && result == 0; cp++) {
                        unsigned gid = KTOTU16(t, roPos + ro + (CFIndex)(cp - start) * 2);
                        if (gid && ((gid + (unsigned)delta) & 0xFFFF) == glyph) result = cp;
                    }
                }
            }
        }
    }
    CFRelease(data);
    return result;
}

/* Ink box from the glyf header (loca via head.indexToLocFormat): the guest
   CGFontGetGlyphBBoxes misreports short-loca glyphs (r6 guest: mark glyph
   (0,550,200,750) read as (0,0,750,200)), while table copies are exact.
   Non-glyf fonts (CFF) keep the CG path. */
static void KTInkBox(CGFontRef font, unsigned glyph, double *x0, double *y0, double *x1, double *y1, int *hasInk) {
    *x0 = *y0 = *x1 = *y1 = 0;
    *hasInk = 0;
    CFDataRef glyfData = CGFontCopyTableForTag(font, 'glyf');
    CFDataRef locaData = CGFontCopyTableForTag(font, 'loca');
    CFDataRef headData = CGFontCopyTableForTag(font, 'head');
    if (glyfData != NULL && locaData != NULL && headData != NULL &&
        CFDataGetLength(glyfData) > 0 && CFDataGetLength(locaData) > 0 && CFDataGetLength(headData) > 0) {
        KTOTTable glyf = { CFDataGetBytePtr(glyfData), CFDataGetLength(glyfData) };
        KTOTTable loca = { CFDataGetBytePtr(locaData), CFDataGetLength(locaData) };
        KTOTTable head = { CFDataGetBytePtr(headData), CFDataGetLength(headData) };
        uint32_t off, next;
        if (KTOTI16(head, 50) == 0) {
            off = KTOTU16(loca, (CFIndex)glyph * 2) * 2;
            next = KTOTU16(loca, (CFIndex)glyph * 2 + 2) * 2;
        } else {
            off = KTOTU32(loca, (CFIndex)glyph * 4);
            next = KTOTU32(loca, (CFIndex)glyph * 4 + 4);
        }
        if (next > off && (CFIndex)off + 10 <= glyf.length) {
            *x0 = KTOTI16(glyf, off + 2);
            *y0 = KTOTI16(glyf, off + 4);
            *x1 = KTOTI16(glyf, off + 6);
            *y1 = KTOTI16(glyf, off + 8);
            *hasInk = (*x1 > *x0) || (*y1 > *y0);
        }
    } else {
        CGRect r = CGRectZero;
        CGGlyph g = (CGGlyph)glyph;
        CGFontGetGlyphBBoxes(font, &g, 1, &r);
        *hasInk = r.size.width > 0 || r.size.height > 0;
        *x0 = r.origin.x; *y0 = r.origin.y;
        *x1 = r.origin.x + r.size.width; *y1 = r.origin.y + r.size.height;
    }
    if (glyfData != NULL) CFRelease(glyfData);
    if (locaData != NULL) CFRelease(locaData);
    if (headData != NULL) CFRelease(headData);
}

static int KTAttachMarkFallback(KTGPos *p, unsigned pos, unsigned target) {
    unsigned cp = KTCharForGlyph(p->font, p->glyphs[pos]);
    unsigned cls = cp != 0 ? KTMarkClass(cp) : 0;
    if (cls == 0) return 0;
    double bx0, by0, bx1, by1, mx0, my0, mx1, my1;
    int baseInk = 0, markInk = 0;
    KTInkBox(p->font, p->glyphs[target], &bx0, &by0, &bx1, &by1, &baseInk);
    KTInkBox(p->font, p->glyphs[pos], &mx0, &my0, &mx1, &my1, &markInk);
    (void)markInk;
    int adv = 0;
    /* The host's ink-box fallback centres on the base's current advance, not
       the raw hmtx one (Inter cedilla: dx halves the kerned advance). A mark
       target keeps its zero in-run advance, so fall back to hmtx there. */
    if (p->xAdvance && p->xAdvance[target] != 0) adv = p->xAdvance[target];
    else {
        CGGlyph tg = (CGGlyph)p->glyphs[target];
        if (tg != 0xFFFF) CGFontGetGlyphAdvances(p->font, &tg, 1, &adv);
    }
    double dx = adv / 2.0 - (mx0 + mx1) / 2;
    double dy;
    if (!baseInk) {
        if (cls == KTMarkAbove0) dx = adv - (mx1 - mx0);
        dy = 0;
    } else if (cls == KTMarkCentre) {
        KTAttachMark(p, pos, target, (bx1 - bx0) / 2, (by0 + by1) / 2,
                     (mx1 - mx0) / 2, (my0 + my1) / 2);
        return 1;
    } else if (cls == KTMark202) {
        dy = by0 - my1;
    } else if (cls == KTMarkAbove0) {
        dx = (bx1 - bx0) - (mx1 - mx0);
        dy = by1 - my0;
    } else if (cls == KTMarkAboveGap) {
        double cap, xh;
        KTFontCapXHeight(p->font, &cap, &xh);
        dy = by1 - my0 + (by1 >= cap ? cap / 8 : xh / 5);
    } else {
        double cap, xh;
        KTFontCapXHeight(p->font, &cap, &xh);
        dy = by0 - my1 - xh / 5;
    }
    KTAttachMark(p, pos, target, dx, dy, 0, 0);
    return 1;
}

/* Searches backwards for a covered base/ligature glyph, skipping marks and
   glyphs ignored by the lookup flags (host probe: markbase-stack2). Stops at
   the first non-mark glyph not in the coverage. */
static int KTGPOSFindBase(KTGPos *p, unsigned pos, unsigned flags, unsigned markSet,
                          CFIndex coverage, unsigned *out) {
    for (unsigned j = pos; j-- > 0;) {
        CGGlyph g = p->glyphs[j];
        if (KTGlyphIgnored(p->gdef, flags, markSet, g)) continue;
        if (KTGlyphClass(p->gdef, g) == KTGlyphClassMark) continue;
        if (KTOTCoverageIndex(p->t, coverage, g) < 0) return 0;
        *out = j;
        return 1;
    }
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
    if (!KTGPOSFindBase(p, pos, flags, markSet, baseCoverage, &basePos)) return 0;
    CFIndex baseIndex = KTOTCoverageIndex(t, baseCoverage, p->glyphs[basePos]);
    if (baseIndex < 0) return 0;
    unsigned markClass = KTOTU16(t, markArray + 2 + markIndex * 4);
    if (markClass >= classCount) return 0;
    int markX, markY, baseX, baseY;
    unsigned markOffset = KTOTU16(t, markArray + 2 + markIndex * 4 + 2);
    if (markOffset == 0 || !KTAnchor(t, markArray + markOffset, &markX, &markY))
        return KTAttachMarkFallback(p, pos, basePos);
    unsigned baseOffset = KTOTU16(t, baseArray + 2 + (baseIndex * classCount + markClass) * 2);
    if (baseOffset == 0 || !KTAnchor(t, baseArray + baseOffset, &baseX, &baseY))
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
    if (!KTGPOSFindBase(p, pos, flags, markSet, ligCoverage, &ligPos)) return 0;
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
    if (markOffset == 0 || !KTAnchor(t, markArray + markOffset, &markX, &markY))
        return KTAttachMarkFallback(p, pos, ligPos);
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
    /* Host probe (markmark-stack): a mark2 glyph already attached to a base
       by an earlier lookup does not receive a MarkMark attachment. */
    if (p->attached && p->attached[mark2Pos]) return 0;
    CFIndex mark2Index = KTOTCoverageIndex(t, mark2Coverage, p->glyphs[mark2Pos]);
    if (mark2Index < 0) return 0;
    unsigned markClass = KTOTU16(t, mark1Array + 2 + mark1Index * 4);
    if (markClass >= classCount) return 0;
    int markX, markY, baseX, baseY;
    unsigned markOffset = KTOTU16(t, mark1Array + 2 + mark1Index * 4 + 2);
    if (markOffset == 0 || !KTAnchor(t, mark1Array + markOffset, &markX, &markY))
        return KTAttachMarkFallback(p, pos, mark2Pos);
    unsigned baseOffset = KTOTU16(t, mark2Array + 2 + (mark2Index * classCount + markClass) * 2);
    if (baseOffset == 0 || !KTAnchor(t, mark2Array + baseOffset, &baseX, &baseY))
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

/* ---- GPOS 3 cursive attachment ---- */

/* CursivePos format 1: the exit anchor of the left glyph connects to the
   entry anchor of the right one. The left glyph's advance becomes the anchor
   distance. In a left-to-right lookup the right glyph moves onto the left
   one; in a right-to-left lookup the left glyph moves onto the right one
   (host probe: F149 synthetic font, kern feature). */
static int KTApplyCursive(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned count = KTOTU16(t, sub + 4);
    CFIndex index = KTOTCoverageIndex(t, coverage, p->glyphs[pos]);
    if (index < 0 || (unsigned)index >= count) return 0;
    int rtl = (flags & KTLookupRightToLeft) != 0;
    unsigned other;
    if (rtl) {
        if (!KTGPOSPrev(p, pos, flags, markSet, &other)) return 0;
    } else {
        other = KTGPOSNext(p, pos + 1, flags, markSet);
        if (other >= p->count) return 0;
    }
    CFIndex otherIndex = KTOTCoverageIndex(t, coverage, p->glyphs[other]);
    if (otherIndex < 0 || (unsigned)otherIndex >= count) return 0;
    unsigned left = pos < other ? pos : other;
    unsigned right = pos < other ? other : pos;
    CFIndex leftIndex = (pos == left) ? index : otherIndex;
    CFIndex rightIndex = (pos == left) ? otherIndex : index;
    unsigned exitOffset = KTOTU16(t, sub + 6 + leftIndex * 4 + 2);
    unsigned entryOffset = KTOTU16(t, sub + 6 + rightIndex * 4);
    if (exitOffset == 0 || entryOffset == 0) return 0;
    int exitX, exitY, entryX, entryY;
    if (!KTAnchor(t, sub + exitOffset, &exitX, &exitY)) return 0;
    if (!KTAnchor(t, sub + entryOffset, &entryX, &entryY)) return 0;
    p->xAdvance[left] = exitX - entryX;
    if (rtl) p->xAdvance[left] += (int)(p->xOffset[left] - p->xOffset[right]);
    unsigned moved = rtl ? left : right;
    unsigned anchor = rtl ? right : left;
    double newY = rtl ? p->yOffset[right] + entryY - exitY
                      : p->yOffset[left] + exitY - entryY;
    double delta = newY - p->yOffset[moved];
    p->yOffset[moved] = newY;
    if (p->cursiveParent) {
        p->cursiveParent[moved] = anchor;
        /* RTL chains attach left-to-right in lookup order, so a glyph
           already attached to `moved` must move with it (host probe:
           cursive-rtl3). */
        for (unsigned f = 0; f < p->count; f++) {
            if (f == moved) continue;
            unsigned cur = f;
            for (unsigned step = 0; step < p->count; step++) {
                unsigned par = p->cursiveParent[cur];
                if (par == moved) { p->yOffset[f] += delta; break; }
                if (par == cur || par >= p->count) break;
                cur = par;
            }
        }
    }
    return 1;
}

/* ---- GPOS 7/8 contextual positioning ---- */

static int KTGPOSApplyLookupAt(KTGPos *p, unsigned lookupIndex, unsigned pos, unsigned depth);

/* Applies the nested lookup records of a matched rule at the input positions. */
static int KTGPOSApplyRecords(KTGPos *p, KTOTTable t, CFIndex records, unsigned recordCount,
                              const unsigned *positions, unsigned inputCount, unsigned depth) {
    int applied = 0;
    for (unsigned r = 0; r < recordCount; r++) {
        unsigned seq = KTOTU16(t, records + (CFIndex)r * 4);
        unsigned lookup = KTOTU16(t, records + (CFIndex)r * 4 + 2);
        if (seq >= inputCount) continue;
        if (KTGPOSApplyLookupAt(p, lookup, positions[seq], depth + 1)) applied = 1;
    }
    return applied;
}

/* ContextPos format 1: glyph-id based rules. */
static int KTApplyContext1(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, p->glyphs[pos]);
    if (index < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 4);
    if ((unsigned)index >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
    unsigned ruleCount = KTOTU16(t, set);
    for (unsigned r = 0; r < ruleCount; r++) {
        CFIndex rule = set + KTOTU16(t, set + 2 + (CFIndex)r * 2);
        unsigned glyphCount = KTOTU16(t, rule);
        unsigned recordCount = KTOTU16(t, rule + 2);
        if (glyphCount == 0) continue;
        unsigned *positions = malloc(glyphCount * sizeof(unsigned));
        if (positions == NULL) return 0;
        positions[0] = pos;
        int ok = 1;
        unsigned cur = pos;
        for (unsigned k = 1; k < glyphCount; k++) {
            cur = KTGPOSNext(p, cur + 1, flags, markSet);
            if (cur >= p->count || p->glyphs[cur] != KTOTU16(t, rule + 4 + (CFIndex)(k - 1) * 2)) {
                ok = 0;
                break;
            }
            positions[k] = cur;
        }
        int applied = ok ? KTGPOSApplyRecords(p, t, rule + 4 + (CFIndex)(glyphCount - 1) * 2, recordCount,
                                              positions, glyphCount, depth) : 0;
        free(positions);
        if (applied) return 1;
    }
    return 0;
}

/* ContextPos format 2: class based rules. */
static int KTApplyContext2(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex classDef = sub + KTOTU16(t, sub + 4);
    if (KTOTCoverageIndex(t, coverage, p->glyphs[pos]) < 0) return 0;
    unsigned classSetCount = KTOTU16(t, sub + 6);
    unsigned firstClass = KTOTClass(t, classDef, p->glyphs[pos]);
    if (firstClass >= classSetCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 8 + firstClass * 2);
    if (set == sub) return 0;
    unsigned ruleCount = KTOTU16(t, set);
    for (unsigned r = 0; r < ruleCount; r++) {
        CFIndex rule = set + KTOTU16(t, set + 2 + (CFIndex)r * 2);
        unsigned glyphCount = KTOTU16(t, rule);
        unsigned recordCount = KTOTU16(t, rule + 2);
        if (glyphCount == 0) continue;
        unsigned *positions = malloc(glyphCount * sizeof(unsigned));
        if (positions == NULL) return 0;
        positions[0] = pos;
        int ok = 1;
        unsigned cur = pos;
        for (unsigned k = 1; k < glyphCount; k++) {
            cur = KTGPOSNext(p, cur + 1, flags, markSet);
            if (cur >= p->count || KTOTClass(t, classDef, p->glyphs[cur]) != KTOTU16(t, rule + 4 + (CFIndex)(k - 1) * 2)) {
                ok = 0;
                break;
            }
            positions[k] = cur;
        }
        int applied = ok ? KTGPOSApplyRecords(p, t, rule + 4 + (CFIndex)(glyphCount - 1) * 2, recordCount,
                                              positions, glyphCount, depth) : 0;
        free(positions);
        if (applied) return 1;
    }
    return 0;
}

/* ContextPos format 3: input is a list of coverage tables. */
static int KTApplyContext3(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
    unsigned nin = KTOTU16(t, sub + 2);
    unsigned nrec = KTOTU16(t, sub + 4);
    CFIndex input = sub + 6;
    CFIndex records = sub + 6 + 2 * nin;
    if (nin == 0) return 0;
    unsigned *positions = malloc(nin * sizeof(unsigned));
    if (positions == NULL) return 0;
    unsigned cur = pos;
    for (unsigned k = 0; k < nin; k++) {
        cur = (k == 0) ? KTGPOSNext(p, pos, flags, markSet) : KTGPOSNext(p, cur + 1, flags, markSet);
        if (cur >= p->count || KTOTCoverageIndex(t, sub + KTOTU16(t, input + (CFIndex)k * 2), p->glyphs[cur]) < 0) {
            free(positions);
            return 0;
        }
        positions[k] = cur;
    }
    int applied = KTGPOSApplyRecords(p, t, records, nrec, positions, nin, depth);
    free(positions);
    return applied;
}

/* ChainContextPos format 1: glyph-id based backtrack/input/lookahead rules. */
static int KTApplyChain1(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, p->glyphs[pos]);
    if (index < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 4);
    if ((unsigned)index >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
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
            if (!KTGPOSPrev(p, g, flags, markSet, &prev)) { ok = 0; break; }
            if (p->glyphs[prev] != KTOTU16(t, bt + (CFIndex)k * 2)) ok = 0;
            g = prev;
        }
        unsigned *positions = ok ? malloc(nin * sizeof(unsigned)) : NULL;
        if (ok && positions == NULL) return 0;
        if (ok) {
            unsigned cur = pos;
            positions[0] = pos;
            for (unsigned k = 1; k < nin; k++) {
                cur = KTGPOSNext(p, cur + 1, flags, markSet);
                if (cur >= p->count || p->glyphs[cur] != KTOTU16(t, in + (CFIndex)(k - 1) * 2)) {
                    ok = 0;
                    break;
                }
                positions[k] = cur;
            }
            if (ok) {
                unsigned next = cur + 1;
                for (unsigned k = 0; k < nla; k++) {
                    next = KTGPOSNext(p, next, flags, markSet);
                    if (next >= p->count || p->glyphs[next] != KTOTU16(t, la + (CFIndex)k * 2)) {
                        ok = 0;
                        break;
                    }
                    next++;
                }
            }
            if (ok) {
                int applied = KTGPOSApplyRecords(p, t, records, nrec, positions, nin, depth);
                free(positions);
                if (applied) return 1;
                continue;
            }
        }
        free(positions);
    }
    return 0;
}

/* ChainContextPos format 2: class based backtrack/input/lookahead rules. */
static int KTApplyChain2(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex backtrackClassDef = sub + KTOTU16(t, sub + 4);
    CFIndex inputClassDef = sub + KTOTU16(t, sub + 6);
    CFIndex lookaheadClassDef = sub + KTOTU16(t, sub + 8);
    if (KTOTCoverageIndex(t, coverage, p->glyphs[pos]) < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 10);
    unsigned firstClass = KTOTClass(t, inputClassDef, p->glyphs[pos]);
    if (firstClass >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 12 + firstClass * 2);
    if (set == sub) return 0;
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
            if (!KTGPOSPrev(p, g, flags, markSet, &prev)) { ok = 0; break; }
            if (KTOTClass(t, backtrackClassDef, p->glyphs[prev]) != KTOTU16(t, bt + (CFIndex)k * 2)) ok = 0;
            g = prev;
        }
        unsigned *positions = ok ? malloc(nin * sizeof(unsigned)) : NULL;
        if (ok && positions == NULL) return 0;
        if (ok) {
            unsigned cur = pos;
            positions[0] = pos;
            for (unsigned k = 1; k < nin; k++) {
                cur = KTGPOSNext(p, cur + 1, flags, markSet);
                if (cur >= p->count || KTOTClass(t, inputClassDef, p->glyphs[cur]) != KTOTU16(t, in + (CFIndex)(k - 1) * 2)) {
                    ok = 0;
                    break;
                }
                positions[k] = cur;
            }
            if (ok) {
                unsigned next = cur + 1;
                for (unsigned k = 0; k < nla; k++) {
                    next = KTGPOSNext(p, next, flags, markSet);
                    if (next >= p->count || KTOTClass(t, lookaheadClassDef, p->glyphs[next]) != KTOTU16(t, la + (CFIndex)k * 2)) {
                        ok = 0;
                        break;
                    }
                    next++;
                }
            }
            if (ok) {
                int applied = KTGPOSApplyRecords(p, t, records, nrec, positions, nin, depth);
                free(positions);
                if (applied) return 1;
                continue;
            }
        }
        free(positions);
    }
    return 0;
}

/* ChainContextPos format 3: lists of coverage tables. */
static int KTApplyChain3(KTGPos *p, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = p->t;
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
        if (!KTGPOSPrev(p, g, flags, markSet, &prev)) return 0;
        if (KTOTCoverageIndex(t, sub + KTOTU16(t, backtrack + (CFIndex)k * 2), p->glyphs[prev]) < 0) return 0;
        g = prev;
    }
    unsigned *positions = malloc(nin * sizeof(unsigned));
    if (positions == NULL) return 0;
    unsigned cur = pos;
    for (unsigned k = 0; k < nin; k++) {
        cur = (k == 0) ? KTGPOSNext(p, pos, flags, markSet) : KTGPOSNext(p, cur + 1, flags, markSet);
        if (cur >= p->count || KTOTCoverageIndex(t, sub + KTOTU16(t, input + (CFIndex)k * 2), p->glyphs[cur]) < 0) {
            free(positions);
            return 0;
        }
        positions[k] = cur;
    }
    unsigned next = cur + 1;
    for (unsigned k = 0; k < nla; k++) {
        next = KTGPOSNext(p, next, flags, markSet);
        if (next >= p->count || KTOTCoverageIndex(t, sub + KTOTU16(t, lookahead + (CFIndex)k * 2), p->glyphs[next]) < 0) {
            free(positions);
            return 0;
        }
        next++;
    }
    int applied = KTGPOSApplyRecords(p, t, records, nrec, positions, nin, depth);
    free(positions);
    return applied;
}

static int KTGPOSApplySubtable(KTGPos *p, CFIndex sub, unsigned type, unsigned pos,
                               unsigned flags, unsigned markSet, unsigned depth) {
    switch (type) {
    case 1: return KTApplySinglePos(p, sub, pos);
    case 2: {
        unsigned j = KTGPOSNext(p, pos + 1, flags, markSet);
        if (j >= p->count) return 0;
        unsigned format = KTOTU16(p->t, sub);
        /* RTL run in logical order: the visual pair is (next logical, pos). */
        if (p->rtl) {
            if (format == 1) return KTApplyPairPos1(p, sub, j, pos);
            if (format == 2) return KTApplyPairPos2(p, sub, j, pos);
        } else {
            if (format == 1) return KTApplyPairPos1(p, sub, pos, j);
            if (format == 2) return KTApplyPairPos2(p, sub, pos, j);
        }
        return 0;
    }
    case 3: return KTApplyCursive(p, sub, pos, flags, markSet);
    case 4: return KTApplyMarkBase(p, sub, pos, flags, markSet);
    case 5: return KTApplyMarkLig(p, sub, pos, flags, markSet);
    case 6: return KTApplyMarkMark(p, sub, pos, flags, markSet);
    case 7: {
        unsigned format = KTOTU16(p->t, sub);
        if (format == 1) return KTApplyContext1(p, sub, pos, flags, markSet, depth);
        if (format == 2) return KTApplyContext2(p, sub, pos, flags, markSet, depth);
        if (format == 3) return KTApplyContext3(p, sub, pos, flags, markSet, depth);
        return 0;
    }
    case 8: {
        unsigned format = KTOTU16(p->t, sub);
        if (format == 1) return KTApplyChain1(p, sub, pos, flags, markSet, depth);
        if (format == 2) return KTApplyChain2(p, sub, pos, flags, markSet, depth);
        if (format == 3) return KTApplyChain3(p, sub, pos, flags, markSet, depth);
        return 0;
    }
    default:
        return 0;
    }
}

/* One lookup applied at one position; extension subtables (type 9) unwrap. */
static int KTGPOSApplyLookupAt(KTGPos *p, unsigned lookupIndex, unsigned pos, unsigned depth) {
    if (depth > 8 || pos >= p->count || lookupIndex >= p->lookupCount) return 0;
    KTOTTable t = p->t;
    CFIndex lookup = p->lookupList + KTOTU16(t, p->lookupList + 2 + (CFIndex)lookupIndex * 2);
    unsigned lookupType = KTOTU16(t, lookup);
    unsigned flags = KTOTU16(t, lookup + 2);
    unsigned subtableCount = KTOTU16(t, lookup + 4);
    unsigned markSet = (flags & KTLookupUseMarkFilteringSet)
        ? KTOTU16(t, lookup + 6 + subtableCount * 2) : 0;
    if (KTGlyphIgnored(p->gdef, flags, markSet, p->glyphs[pos])) return 0;
    for (unsigned s = 0; s < subtableCount; s++) {
        CFIndex sub = lookup + KTOTU16(t, lookup + 6 + (CFIndex)s * 2);
        unsigned type = lookupType;
        if (type == 9) {
            type = KTOTU16(t, sub + 2);
            sub = sub + (CFIndex)KTOTU32(t, sub + 4);
        }
        if (KTGPOSApplySubtable(p, sub, type, pos, flags, markSet, depth)) return 1;
    }
    return 0;
}

/* One lookup over the run, left to right: at each position the subtables are
   tried in order and the first that applies wins. */
static void KTGPOSApplyLookup(KTGPos *p, unsigned lookupIndex) {
    for (unsigned i = 0; i < p->count; i++)
        KTGPOSApplyLookupAt(p, lookupIndex, i, 0);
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
                        KTGPOSAdjustment *adjustments, int kernEnabled, int rtl) {
    if (font == NULL || glyphs == NULL || adjustments == NULL || count == 0) return;
    for (unsigned i = 0; i < count; i++) {
        adjustments[i].xAdvance = 0;
        adjustments[i].xPlacement = 0;
        adjustments[i].yPlacement = 0;
        adjustments[i].attached = 0;
    }
    /* GDEF mark glyphs carry no advance in the host's shaping, with or
       without a GPOS table (host probe: synthetic mark glyph, hmtx 600,
       reported advance 0). */
    KTGDef gdef0 = KTGDefCreate(font);
    CFDataRef data = CGFontCopyTableForTag(font, 'GPOS');
    if (data == NULL) {
        int *hmtx0 = calloc(count, sizeof(int));
        if (hmtx0) {
            KTGetAdvancesNoSentinel(font, glyphs, count, hmtx0);
            for (unsigned i = 0; i < count; i++)
                if (KTGlyphClass(gdef0, glyphs[i]) == KTGlyphClassMark) adjustments[i].xAdvance = -hmtx0[i];
            free(hmtx0);
        }
        KTGDefRelease(&gdef0);
        return;
    }
    KTGPos p;
    memset(&p, 0, sizeof(p));
    p.t.bytes = CFDataGetBytePtr(data);
    p.t.length = CFDataGetLength(data);
    p.gdef = gdef0;
    p.font = font;
    p.kernEnabled = kernEnabled;
    p.rtl = rtl;
    p.glyphs = (CGGlyph *)glyphs;
    p.count = count;
    int *hmtx = calloc(count, sizeof(int));
    p.xAdvance = calloc(count, sizeof(int));
    p.yAdvance = calloc(count, sizeof(int));
    p.xOffset = calloc(count, sizeof(double));
    p.yOffset = calloc(count, sizeof(double));
    p.attached = calloc(count, 1);
    p.cursiveParent = malloc(count * sizeof(unsigned));
    if (p.cursiveParent) for (unsigned i = 0; i < count; i++) p.cursiveParent[i] = i;
    unsigned char *wanted = NULL;
    if (hmtx && p.xAdvance && p.yAdvance && p.xOffset && p.yOffset && p.attached) {
        KTGetAdvancesNoSentinel(font, glyphs, count, hmtx);
        memcpy(p.xAdvance, hmtx, count * sizeof(int));
        for (unsigned i = 0; i < count; i++)
            if (KTGlyphClass(p.gdef, glyphs[i]) == KTGlyphClassMark) p.xAdvance[i] = 0;
        CFIndex featureList = KTOTU16(p.t, 6), lookupList = KTOTU16(p.t, 8);
        unsigned featureCount = KTOTU16(p.t, featureList);
        unsigned lookupCount = KTOTU16(p.t, lookupList);
        p.lookupList = (unsigned)lookupList;
        p.lookupCount = lookupCount;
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
                if (wanted[l]) KTGPOSApplyLookup(&p, l);
            for (unsigned i = 0; i < count; i++) {
                adjustments[i].xAdvance = p.xAdvance[i] - hmtx[i];
                adjustments[i].xPlacement = p.xOffset[i];
                adjustments[i].yPlacement = p.yOffset[i];
                adjustments[i].attached = p.attached[i];
            }
        }
    }
    free(hmtx); free(p.xAdvance); free(p.yAdvance); free(p.xOffset); free(p.yOffset);
    free(p.attached); free(p.cursiveParent); free(wanted);
    KTGDefRelease(&p.gdef);
    CFRelease(data);
}

void KTGetGPOSAdjustments(CGFontRef font, const CGGlyph *glyphs, unsigned count, KTGPOSAdjustment *adjustments) {
    KTGPOSAdjust(font, glyphs, count, adjustments, 1, 0);
}

void KTGetGPOSAdjustmentsWithKern(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                                  KTGPOSAdjustment *adjustments, int kernEnabled) {
    KTGPOSAdjust(font, glyphs, count, adjustments, kernEnabled, 0);
}

void KTGetGPOSAdjustmentsEx(CGFontRef font, const CGGlyph *glyphs, unsigned count,
                            KTGPOSAdjustment *adjustments, int kernEnabled, int rtl) {
    KTGPOSAdjust(font, glyphs, count, adjustments, kernEnabled, rtl);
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
    CGFontRef font;
    CGGlyph *glyphs;
    unsigned *clusters;
    double *ligX;
    unsigned char *ligAttached;
    unsigned count;
    unsigned capacity;
    int allowGrow;
    int oom;
    const unsigned char *forms;
    unsigned char formMask;
    unsigned lookupList;
    unsigned lookupCount;
} KTGSUB;

/* Grows the glyph/cluster arrays to hold needed entries (both arrays share
   the capacity). Without allowGrow a growth need fails without mutating. */
static int KTGSUBEnsure(KTGSUB *s, unsigned needed) {
    if (needed <= s->capacity) return 1;
    if (!s->allowGrow) return 0;
    unsigned newCapacity = s->capacity ? s->capacity : 1;
    while (newCapacity < needed) {
        if (newCapacity > (1u << 28)) { s->oom = 1; return 0; }
        newCapacity *= 2;
    }
    CGGlyph *glyphs = realloc(s->glyphs, newCapacity * sizeof(CGGlyph));
    if (glyphs == NULL) { s->oom = 1; return 0; }
    unsigned *clusters = realloc(s->clusters, newCapacity * sizeof(unsigned));
    if (clusters == NULL) { s->glyphs = glyphs; s->oom = 1; return 0; }
    double *ligX = realloc(s->ligX, newCapacity * sizeof(double));
    unsigned char *ligAttached = realloc(s->ligAttached, newCapacity * sizeof(unsigned char));
    if (ligX == NULL || ligAttached == NULL) {
        s->glyphs = glyphs; s->clusters = clusters;
        if (ligX) s->ligX = ligX;
        if (ligAttached) s->ligAttached = ligAttached;
        s->oom = 1; return 0;
    }
    memset(ligX + s->capacity, 0, (newCapacity - s->capacity) * sizeof(double));
    memset(ligAttached + s->capacity, 0, newCapacity - s->capacity);
    s->glyphs = glyphs;
    s->clusters = clusters;
    s->ligX = ligX;
    s->ligAttached = ligAttached;
    s->capacity = newCapacity;
    return 1;
}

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

/* MultipleSubst format 1: one glyph expands to a sequence; every inserted
   glyph keeps the source cluster (host probe). An empty sequence replaces
   the glyph with 0xFFFF (host probe: advance 0, count unchanged). */
static int KTGSUBApplyMultiple(KTGSUB *s, CFIndex sub, unsigned pos) {
    KTOTTable t = s->gsub;
    if (KTOTU16(t, sub) != 1) return 0;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, s->glyphs[pos]);
    if (index < 0) return 0;
    unsigned count = KTOTU16(t, sub + 4);
    if ((unsigned)index >= count) return 0;
    CFIndex seq = sub + KTOTU16(t, sub + 6 + index * 2);
    unsigned seqCount = KTOTU16(t, seq);
    if (seqCount == 0) {
        s->glyphs[pos] = 0xFFFF;
        return 1;
    }
    if (!KTGSUBEnsure(s, s->count + seqCount - 1)) return 0;
    unsigned cluster = s->clusters[pos];
    memmove(s->glyphs + pos + seqCount, s->glyphs + pos + 1,
            (s->count - pos - 1) * sizeof(CGGlyph));
    memmove(s->clusters + pos + seqCount, s->clusters + pos + 1,
            (s->count - pos - 1) * sizeof(unsigned));
    if (s->ligX && s->ligAttached) {
        memmove(s->ligX + pos + seqCount, s->ligX + pos + 1,
                (s->count - pos - 1) * sizeof(double));
        memmove(s->ligAttached + pos + seqCount, s->ligAttached + pos + 1,
                s->count - pos - 1);
        memset(s->ligX + pos, 0, seqCount * sizeof(double));
        memset(s->ligAttached + pos, 0, seqCount);
    }
    for (unsigned k = 0; k < seqCount; k++) {
        s->glyphs[pos + k] = (CGGlyph)KTOTU16(t, seq + 2 + (CFIndex)k * 2);
        s->clusters[pos + k] = cluster;
    }
    s->count += seqCount - 1;
    return 1;
}

/* AlternateSubst format 1: the first alternate in the set is substituted
   (host probe); an empty set leaves the glyph alone. */
static int KTGSUBApplyAlternate(KTOTTable t, CFIndex sub, CGGlyph *glyph) {
    if (KTOTU16(t, sub) != 1) return 0;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, *glyph);
    if (index < 0) return 0;
    unsigned count = KTOTU16(t, sub + 4);
    if ((unsigned)index >= count) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
    if (KTOTU16(t, set) == 0) return 0;
    *glyph = (CGGlyph)KTOTU16(t, set + 2);
    return 1;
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
            /* Marks skipped between components attach to the ligature at its
               midpoint: host probes (gsub-lig-mark; lig3-mark, unequal
               component advances, ligature advance 1200, mark advance 300)
               place every skipped mark at ligOrigin + ligAdvance/2,
               independent of boundary, component and mark advances. */
            double ligAdv = 0;
            if (s->font) {
                int ligA = 0;
                CGGlyph lg = (CGGlyph)ligGlyph;
                KTGetAdvancesNoSentinel(s->font, &lg, 1, &ligA);
                ligAdv = ligA;
            }
            s->glyphs[pos] = (CGGlyph)ligGlyph;
            for (unsigned c = compCount - 1; c >= 1; c--) {
                unsigned at = positions[c];
                memmove(s->glyphs + at, s->glyphs + at + 1, (s->count - at - 1) * sizeof(CGGlyph));
                memmove(s->clusters + at, s->clusters + at + 1, (s->count - at - 1) * sizeof(unsigned));
                if (s->ligX && s->ligAttached) {
                    memmove(s->ligX + at, s->ligX + at + 1, (s->count - at - 1) * sizeof(double));
                    memmove(s->ligAttached + at, s->ligAttached + at + 1, s->count - at - 1);
                }
                s->count--;
            }
            if (s->ligX && s->ligAttached) {
                double target = ligAdv / 2;
                for (unsigned c = 1; c < compCount; c++) {
                    for (unsigned q = positions[c - 1] + 1; q < positions[c]; q++) {
                        if (KTGlyphClass(s->gdef, s->glyphs[q - (c - 1)]) != KTGlyphClassMark) continue;
                        unsigned fin = q - (c - 1);
                        double penRel = ligAdv;
                        for (unsigned j = pos + 1; j < fin; j++) {
                            if (KTGlyphClass(s->gdef, s->glyphs[j]) == KTGlyphClassMark) continue;
                            int a = 0;
                            CGGlyph g = s->glyphs[j];
                            KTGetAdvancesNoSentinel(s->font, &g, 1, &a);
                            penRel += a;
                        }
                        s->ligX[fin] = target - penRel;
                        s->ligAttached[fin] = 1;
                    }
                }
            }
            free(positions);
            return 1;
        }
        free(positions);
    }
    return 0;
}

static int KTGSUBApplyLookupAt(KTGSUB *s, unsigned lookupIndex, unsigned pos, unsigned depth);
static int KTGSUBApplyRecords(KTGSUB *s, CFIndex records, unsigned recordCount,
                              const unsigned *positions, unsigned inputCount, unsigned depth);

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
    unsigned nrec = KTOTU16(t, sub + 4);
    CFIndex input = sub + 6;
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
                int applied = KTGSUBApplyRecords(s, records, nrec, positions, nin, depth);
                free(positions);
                if (applied) return 1;
                continue;
            }
        }
        free(positions);
    }
    return 0;
}

/* Applies the nested lookup records of a matched rule; a record that grows
   or shrinks the run invalidates the remaining input positions, so the
   loop stops there (host probe, nested MultipleSubst: the inserted glyphs
   are not re-matched by the same rule). */
static int KTGSUBApplyRecords(KTGSUB *s, CFIndex records, unsigned recordCount,
                              const unsigned *positions, unsigned inputCount, unsigned depth) {
    KTOTTable t = s->gsub;
    int applied = 0;
    for (unsigned r = 0; r < recordCount; r++) {
        unsigned seq = KTOTU16(t, records + (CFIndex)r * 4);
        unsigned lookup = KTOTU16(t, records + (CFIndex)r * 4 + 2);
        if (seq >= inputCount) continue;
        unsigned before = s->count;
        if (KTGSUBApplyLookupAt(s, lookup, positions[seq], depth + 1)) applied = 1;
        if (s->count != before || s->oom) break;
    }
    return applied;
}

/* ContextSubst format 1: glyph-id based rules. */
static int KTGSUBApplyContext1(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, s->glyphs[pos]);
    if (index < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 4);
    if ((unsigned)index >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
    unsigned ruleCount = KTOTU16(t, set);
    for (unsigned r = 0; r < ruleCount; r++) {
        CFIndex rule = set + KTOTU16(t, set + 2 + (CFIndex)r * 2);
        unsigned glyphCount = KTOTU16(t, rule);
        unsigned recordCount = KTOTU16(t, rule + 2);
        if (glyphCount == 0) continue;
        unsigned *positions = malloc(glyphCount * sizeof(unsigned));
        if (positions == NULL) return 0;
        positions[0] = pos;
        int ok = 1;
        unsigned cur = pos;
        for (unsigned k = 1; k < glyphCount; k++) {
            cur = KTGSUBNext(s, cur + 1, flags, markSet);
            if (cur >= s->count || s->glyphs[cur] != KTOTU16(t, rule + 4 + (CFIndex)(k - 1) * 2)) {
                ok = 0;
                break;
            }
            positions[k] = cur;
        }
        int applied = ok ? KTGSUBApplyRecords(s, rule + 4 + (CFIndex)(glyphCount - 1) * 2, recordCount,
                                              positions, glyphCount, depth) : 0;
        free(positions);
        if (applied) return 1;
    }
    return 0;
}

/* ContextSubst format 2: class based rules. */
static int KTGSUBApplyContext2(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex classDef = sub + KTOTU16(t, sub + 4);
    if (KTOTCoverageIndex(t, coverage, s->glyphs[pos]) < 0) return 0;
    unsigned classSetCount = KTOTU16(t, sub + 6);
    unsigned firstClass = KTOTClass(t, classDef, s->glyphs[pos]);
    if (firstClass >= classSetCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 8 + firstClass * 2);
    if (set == sub) return 0;
    unsigned ruleCount = KTOTU16(t, set);
    for (unsigned r = 0; r < ruleCount; r++) {
        CFIndex rule = set + KTOTU16(t, set + 2 + (CFIndex)r * 2);
        unsigned glyphCount = KTOTU16(t, rule);
        unsigned recordCount = KTOTU16(t, rule + 2);
        if (glyphCount == 0) continue;
        unsigned *positions = malloc(glyphCount * sizeof(unsigned));
        if (positions == NULL) return 0;
        positions[0] = pos;
        int ok = 1;
        unsigned cur = pos;
        for (unsigned k = 1; k < glyphCount; k++) {
            cur = KTGSUBNext(s, cur + 1, flags, markSet);
            if (cur >= s->count || KTOTClass(t, classDef, s->glyphs[cur]) != KTOTU16(t, rule + 4 + (CFIndex)(k - 1) * 2)) {
                ok = 0;
                break;
            }
            positions[k] = cur;
        }
        int applied = ok ? KTGSUBApplyRecords(s, rule + 4 + (CFIndex)(glyphCount - 1) * 2, recordCount,
                                              positions, glyphCount, depth) : 0;
        free(positions);
        if (applied) return 1;
    }
    return 0;
}

/* ChainContextSubst format 1: glyph-id based backtrack/input/lookahead. */
static int KTGSUBApplyChain1(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet, unsigned depth) {
    KTOTTable t = s->gsub;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, s->glyphs[pos]);
    if (index < 0) return 0;
    unsigned setCount = KTOTU16(t, sub + 4);
    if ((unsigned)index >= setCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 6 + index * 2);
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
            if (s->glyphs[prev] != KTOTU16(t, bt + (CFIndex)k * 2)) ok = 0;
            g = prev;
        }
        unsigned *positions = ok ? malloc(nin * sizeof(unsigned)) : NULL;
        if (ok && positions == NULL) return 0;
        if (ok) {
            unsigned cur = pos;
            positions[0] = pos;
            for (unsigned k = 1; k < nin; k++) {
                cur = KTGSUBNext(s, cur + 1, flags, markSet);
                if (cur >= s->count || s->glyphs[cur] != KTOTU16(t, in + (CFIndex)(k - 1) * 2)) {
                    ok = 0;
                    break;
                }
                positions[k] = cur;
            }
            if (ok) {
                unsigned next = cur + 1;
                for (unsigned k = 0; k < nla; k++) {
                    next = KTGSUBNext(s, next, flags, markSet);
                    if (next >= s->count || s->glyphs[next] != KTOTU16(t, la + (CFIndex)k * 2)) {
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

/* ReverseChainContextSubst format 1: the glyph at pos is replaced by the
   substitute for its coverage index when the backtrack (coverage 0 is the
   glyph nearest the input) and lookahead coverages match. */
static int KTGSUBApplyReverseChain1(KTGSUB *s, CFIndex sub, unsigned pos, unsigned flags, unsigned markSet) {
    KTOTTable t = s->gsub;
    if (KTOTU16(t, sub) != 1) return 0;
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    CFIndex index = KTOTCoverageIndex(t, coverage, s->glyphs[pos]);
    if (index < 0) return 0;
    unsigned nbt = KTOTU16(t, sub + 4);
    CFIndex backtrack = sub + 6;
    CFIndex lookaheadCountAt = backtrack + (CFIndex)nbt * 2;
    unsigned nla = KTOTU16(t, lookaheadCountAt);
    CFIndex lookahead = lookaheadCountAt + 2;
    CFIndex substCountAt = lookahead + (CFIndex)nla * 2;
    unsigned substCount = KTOTU16(t, substCountAt);
    if ((unsigned)index >= substCount) return 0;
    unsigned g = pos;
    for (unsigned k = 0; k < nbt; k++) {
        unsigned prev;
        if (!KTGSUBPrev(s, g, flags, markSet, &prev)) return 0;
        if (KTOTCoverageIndex(t, sub + KTOTU16(t, backtrack + (CFIndex)k * 2), s->glyphs[prev]) < 0) return 0;
        g = prev;
    }
    unsigned next = KTGSUBNext(s, pos + 1, flags, markSet);
    for (unsigned k = 0; k < nla; k++) {
        if (next >= s->count || KTOTCoverageIndex(t, sub + KTOTU16(t, lookahead + (CFIndex)k * 2), s->glyphs[next]) < 0) return 0;
        next = KTGSUBNext(s, next + 1, flags, markSet);
    }
    s->glyphs[pos] = (CGGlyph)KTOTU16(t, substCountAt + 2 + index * 2);
    return 1;
}

static int KTGSUBApplyLookupAt(KTGSUB *s, unsigned lookupIndex, unsigned pos, unsigned depth) {
    if (depth > 8 || pos >= s->count || lookupIndex >= s->lookupCount) return 0;
    if (s->formMask && s->forms && s->forms[pos] != s->formMask) return 0;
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
        else if (type == 2) applied = KTGSUBApplyMultiple(s, sub, pos);
        else if (type == 3) applied = KTGSUBApplyAlternate(t, sub, &s->glyphs[pos]);
        else if (type == 4) applied = KTGSUBApplyLigature(s, sub, pos, flags, markSet);
        else if (type == 5 && KTOTU16(t, sub) == 1) applied = KTGSUBApplyContext1(s, sub, pos, flags, markSet, depth);
        else if (type == 5 && KTOTU16(t, sub) == 2) applied = KTGSUBApplyContext2(s, sub, pos, flags, markSet, depth);
        else if (type == 5 && KTOTU16(t, sub) == 3) applied = KTGSUBApplyContext3(s, sub, pos, flags, markSet, depth);
        else if (type == 6 && KTOTU16(t, sub) == 1) applied = KTGSUBApplyChain1(s, sub, pos, flags, markSet, depth);
        else if (type == 6 && KTOTU16(t, sub) == 3) applied = KTGSUBApplyChain3(s, sub, pos, flags, markSet, depth);
        else if (type == 6 && KTOTU16(t, sub) == 2) applied = KTGSUBApplyChain2(s, sub, pos, flags, markSet, depth);
        else if (type == 8) applied = KTGSUBApplyReverseChain1(s, sub, pos, flags, markSet);
        if (applied) return 1;
    }
    return 0;
}

/* The (extension-unwrapped) type of a lookup, from its first subtable. */
static unsigned KTGSUBLookupType(KTGSUB *s, unsigned lookupIndex) {
    KTOTTable t = s->gsub;
    if (lookupIndex >= s->lookupCount) return 0;
    CFIndex lookup = s->lookupList + KTOTU16(t, s->lookupList + 2 + (CFIndex)lookupIndex * 2);
    unsigned type = KTOTU16(t, lookup);
    if (type == 7 && KTOTU16(t, lookup + 4) > 0) {
        CFIndex sub = lookup + KTOTU16(t, lookup + 6);
        type = KTOTU16(t, sub + 2);
    }
    return type;
}

/* One lookup over the run. ReverseChainContextSubst walks right to left
   (host probe: a substitution is visible to the lookahead of glyphs to its
   left). Other lookups walk left to right and skip glyphs a MultipleSubst
   inserted at the current position (host probe: A->[D,A] terminates with
   exactly the inserted pair). */
static void KTGSUBApplyLookup(KTGSUB *s, unsigned lookupIndex) {
    if (KTGSUBLookupType(s, lookupIndex) == 8) {
        for (unsigned i = s->count; i > 0 && !s->oom; i--)
            KTGSUBApplyLookupAt(s, lookupIndex, i - 1, 0);
        return;
    }
    unsigned i = 0;
    while (i < s->count && !s->oom) {
        unsigned before = s->count;
        KTGSUBApplyLookupAt(s, lookupIndex, i, 0);
        if (s->count > before) i += s->count - before;
        i++;
    }
}

static int KTFeatureEnabled(uint32_t tag, int ligatureLevel, int inNonDFLTScript) {
    uint32_t t = tag;
    if (t == ((uint32_t)'r' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return 1;
    if (t == ((uint32_t)'c' << 24 | (uint32_t)'c' << 16 | (uint32_t)'m' << 8 | 'p')) return 1;
    if (t == ((uint32_t)'l' << 24 | (uint32_t)'o' << 16 | (uint32_t)'c' << 8 | 'l')) return 1;
    if (t == ((uint32_t)'i' << 24 | (uint32_t)'n' << 16 | (uint32_t)'i' << 8 | 't') ||
        t == ((uint32_t)'m' << 24 | (uint32_t)'e' << 16 | (uint32_t)'d' << 8 | 'i') ||
        t == ((uint32_t)'f' << 24 | (uint32_t)'i' << 16 | (uint32_t)'n' << 8 | 'a') ||
        t == ((uint32_t)'i' << 24 | (uint32_t)'s' << 16 | (uint32_t)'o' << 8 | 'l') ||
        t == ((uint32_t)'a' << 24 | (uint32_t)'b' << 16 | (uint32_t)'v' << 8 | 's') ||
        t == ((uint32_t)'b' << 24 | (uint32_t)'l' << 16 | (uint32_t)'w' << 8 | 's')) return inNonDFLTScript;
    if (t == ((uint32_t)'l' << 24 | (uint32_t)'i' << 16 | (uint32_t)'g' << 8 | 'a')) return ligatureLevel >= 1;
    if (t == ((uint32_t)'c' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return ligatureLevel >= 1;
    if (t == ((uint32_t)'c' << 24 | (uint32_t)'a' << 16 | (uint32_t)'l' << 8 | 't')) return ligatureLevel >= 1;
    if (t == ((uint32_t)'d' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return ligatureLevel >= 2;
    return 0;
}

static int KTLangSysHasFeature(KTOTTable t, CFIndex langSys, unsigned featureIndex) {
    if (langSys == 0) return 0;
    unsigned n = KTOTU16(t, langSys + 4);
    for (unsigned i = 0; i < n; i++)
        if (KTOTU16(t, langSys + 6 + (CFIndex)i * 2) == featureIndex) return 1;
    return 0;
}

static int KTFeatureInNonDFLTScript(KTOTTable t, unsigned featureIndex) {
    CFIndex scriptList = KTOTU16(t, 4);
    if (scriptList == 0) return 0;
    unsigned count = KTOTU16(t, scriptList);
    for (unsigned i = 0; i < count; i++) {
        CFIndex record = scriptList + 2 + (CFIndex)i * 6;
        if (KTOTU32(t, record) == ((uint32_t)'D' << 24 | (uint32_t)'F' << 16 | (uint32_t)'L' << 8 | 'T')) continue;
        CFIndex script = scriptList + KTOTU16(t, record + 4);
        if (script == 0) continue;
        unsigned defOff = KTOTU16(t, script);
        if (defOff && KTLangSysHasFeature(t, script + defOff, featureIndex)) return 1;
        unsigned langCount = KTOTU16(t, script + 2);
        for (unsigned j = 0; j < langCount; j++) {
            CFIndex lsOff = KTOTU16(t, script + 4 + (CFIndex)j * 6 + 4);
            if (lsOff && KTLangSysHasFeature(t, script + lsOff, featureIndex)) return 1;
        }
    }
    return 0;
}

static unsigned KTGSUBFeatureForm(uint32_t tag) {
    if (tag == ((uint32_t)'i' << 24 | (uint32_t)'n' << 16 | (uint32_t)'i' << 8 | 't')) return KTGSUBFormInitial;
    if (tag == ((uint32_t)'m' << 24 | (uint32_t)'e' << 16 | (uint32_t)'d' << 8 | 'i')) return KTGSUBFormMedial;
    if (tag == ((uint32_t)'f' << 24 | (uint32_t)'i' << 16 | (uint32_t)'n' << 8 | 'a')) return KTGSUBFormFinal;
    if (tag == ((uint32_t)'i' << 24 | (uint32_t)'s' << 16 | (uint32_t)'o' << 8 | 'l')) return KTGSUBFormIsolated;
    return KTGSUBFormAny;
}

static unsigned KTApplyGSUBInternal(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                                   unsigned *capacity, int allowGrow, int ligatureLevel, const unsigned char *forms,
                                   double **ligXOut, unsigned char **ligAttachedOut) {
    if (ligXOut) *ligXOut = NULL;
    if (ligAttachedOut) *ligAttachedOut = NULL;
    if (font == NULL || glyphs == NULL || clusters == NULL || *glyphs == NULL || *clusters == NULL || count == 0) return count;
    CFDataRef data = CGFontCopyTableForTag(font, 'GSUB');
    if (data == NULL) return count;
    KTGSUB s;
    memset(&s, 0, sizeof(s));
    s.gsub.bytes = CFDataGetBytePtr(data);
    s.gsub.length = CFDataGetLength(data);
    s.gdef = KTGDefCreate(font);
    s.font = font;
    s.glyphs = *glyphs;
    s.clusters = *clusters;
    s.count = count;
    s.capacity = capacity ? *capacity : count;
    if (s.capacity < count) s.capacity = count;
    s.ligX = calloc(s.capacity, sizeof(double));
    s.ligAttached = calloc(s.capacity, 1);
    s.allowGrow = allowGrow;
    s.forms = forms;
    CFIndex featureList = KTOTU16(s.gsub, 6);
    s.lookupList = KTOTU16(s.gsub, 8);
    s.lookupCount = KTOTU16(s.gsub, s.lookupList);
    unsigned char *wanted = calloc(s.lookupCount + 1, 1);
    unsigned char *lookupForm = forms ? calloc(s.lookupCount + 1, 1) : NULL;
    if (wanted) {
        unsigned featureCount = KTOTU16(s.gsub, featureList);
        for (unsigned f = 0; f < featureCount; f++) {
            CFIndex record = featureList + 2 + (CFIndex)f * 6;
            uint32_t tag = ((uint32_t)KTOTU16(s.gsub, record) << 16) | KTOTU16(s.gsub, record + 2);
            if (!KTFeatureEnabled(tag, ligatureLevel, KTFeatureInNonDFLTScript(s.gsub, f))) continue;
            unsigned form = KTGSUBFeatureForm(tag);
            CFIndex feature = featureList + KTOTU16(s.gsub, record + 4);
            unsigned lookupIndexCount = KTOTU16(s.gsub, feature + 2);
            for (unsigned l = 0; l < lookupIndexCount; l++) {
                unsigned lookupIndex = KTOTU16(s.gsub, feature + 4 + (CFIndex)l * 2);
                if (lookupIndex < s.lookupCount) {
                    wanted[lookupIndex] = 1;
                    if (lookupForm && form != KTGSUBFormAny) lookupForm[lookupIndex] = (unsigned char)form;
                }
            }
        }
        for (unsigned l = 0; l < s.lookupCount; l++)
            if (wanted[l]) {
                s.formMask = lookupForm ? lookupForm[l] : KTGSUBFormAny;
                KTGSUBApplyLookup(&s, l);
            }
        s.formMask = KTGSUBFormAny;
        free(wanted);
        free(lookupForm);
    }
    unsigned result = s.count;
    *glyphs = s.glyphs;
    *clusters = s.clusters;
    if (capacity) *capacity = s.capacity;
    if (ligXOut && ligAttachedOut) {
        *ligXOut = s.ligX;
        *ligAttachedOut = s.ligAttached;
    } else {
        free(s.ligX);
        free(s.ligAttached);
    }
    if (s.oom) fprintf(stderr, "[EDEN-UNIMPL] GSUB glyph buffer growth allocation failed\n");
    KTGDefRelease(&s.gdef);
    CFRelease(data);
    return result;
}

unsigned KTApplyGSUB(CGFontRef font, CGGlyph *glyphs, unsigned *clusters, unsigned count, int ligatureLevel) {
    unsigned capacity = count;
    return KTApplyGSUBInternal(font, &glyphs, &clusters, count, &capacity, 0, ligatureLevel, NULL, NULL, NULL);
}

unsigned KTApplyGSUBGrow(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                        unsigned *capacity, int ligatureLevel) {
    return KTApplyGSUBInternal(font, glyphs, clusters, count, capacity, 1, ligatureLevel, NULL, NULL, NULL);
}

unsigned KTApplyGSUBGrowWithForms(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                                  unsigned *capacity, int ligatureLevel, const unsigned char *forms) {
    return KTApplyGSUBGrowWithFormsEx(font, glyphs, clusters, count, capacity, ligatureLevel, forms, NULL, NULL);
}

unsigned KTApplyGSUBGrowWithFormsEx(CGFontRef font, CGGlyph **glyphs, unsigned **clusters, unsigned count,
                                    unsigned *capacity, int ligatureLevel, const unsigned char *forms,
                                    double **ligXOut, unsigned char **ligAttachedOut) {
    return KTApplyGSUBInternal(font, glyphs, clusters, count, capacity, 1, ligatureLevel, forms, ligXOut, ligAttachedOut);
}
