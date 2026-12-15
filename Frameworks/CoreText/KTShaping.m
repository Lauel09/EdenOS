/* SPDX-License-Identifier: MPL-2.0 */
/* OpenType shaping helpers for CoreText, read straight from the font's layout
   tables (public OpenType format documented in the OpenType spec). */

#import "KTShaping.h"
#import <CoreFoundation/CFData.h>
#include <stdint.h>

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

enum {
    KTValueXPlacement = 1u << 0,
    KTValueYPlacement = 1u << 1,
    KTValueXAdvance = 1u << 2,
    KTValueYAdvance = 1u << 3
};

static CFIndex KTOTValueSize(unsigned format) {
    CFIndex size = 0;
    for (unsigned bit = 0; bit < 8; bit++)
        if (format & (1u << bit)) size += 2;
    return size;
}

/* One field of a ValueRecord; later fields are skipped by their format bits. */
static int KTOTValue(KTOTTable t, CFIndex record, unsigned format, unsigned field) {
    for (unsigned i = 0; i < 8; i++) {
        unsigned bit = 1u << i;
        if ((format & bit) == 0) continue;
        if (bit == field) return KTOTI16(t, record);
        record += 2;
    }
    return 0;
}

/* PairPos format 1: coverage index selects the PairSet, binary searched by the
   second glyph. Applies only when the exact pair exists. */
static int KTApplyPairPos1(KTOTTable t, CFIndex sub, unsigned first, unsigned second,
                            int *advance1, int *advance2) {
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned format1 = KTOTU16(t, sub + 4), format2 = KTOTU16(t, sub + 6);
    unsigned pairSetCount = KTOTU16(t, sub + 8);
    CFIndex index = KTOTCoverageIndex(t, coverage, first);
    if (index < 0 || index >= (CFIndex)pairSetCount) return 0;
    CFIndex set = sub + KTOTU16(t, sub + 10 + index * 2);
    unsigned pairCount = KTOTU16(t, set);
    CFIndex recordSize = 2 + KTOTValueSize(format1) + KTOTValueSize(format2);
    if (recordSize <= 2) return 0;
    unsigned lo = 0, hi = pairCount;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        unsigned glyph = KTOTU16(t, set + 2 + (CFIndex)mid * recordSize);
        if (glyph < second) lo = mid + 1; else hi = mid;
    }
    if (lo >= pairCount) return 0;
    CFIndex record = set + 2 + (CFIndex)lo * recordSize;
    if (KTOTU16(t, record) != second) return 0;
    *advance1 += KTOTValue(t, record + 2, format1, KTValueXAdvance);
    *advance2 += KTOTValue(t, record + 2 + KTOTValueSize(format1), format2, KTValueXAdvance);
    return 1;
}

/* PairPos format 2: class matrix indexed by the class of each glyph; applies
   whenever the first glyph is covered, even for a zero adjustment. */
static int KTApplyPairPos2(KTOTTable t, CFIndex sub, unsigned first, unsigned second,
                            int *advance1, int *advance2) {
    CFIndex coverage = sub + KTOTU16(t, sub + 2);
    unsigned format1 = KTOTU16(t, sub + 4), format2 = KTOTU16(t, sub + 6);
    CFIndex classDef1 = sub + KTOTU16(t, sub + 8);
    CFIndex classDef2 = sub + KTOTU16(t, sub + 10);
    unsigned class1Count = KTOTU16(t, sub + 12), class2Count = KTOTU16(t, sub + 14);
    if (KTOTCoverageIndex(t, coverage, first) < 0) return 0;
    unsigned class1 = KTOTClass(t, classDef1, first), class2 = KTOTClass(t, classDef2, second);
    if (class1 >= class1Count || class2 >= class2Count) return 0;
    CFIndex recordSize = KTOTValueSize(format1) + KTOTValueSize(format2);
    CFIndex record = sub + 16 + ((CFIndex)class1 * class2Count + class2) * recordSize;
    *advance1 += KTOTValue(t, record, format1, KTValueXAdvance);
    *advance2 += KTOTValue(t, record + KTOTValueSize(format1), format2, KTValueXAdvance);
    return 1;
}

/* One lookup over the run: at each position the subtables are tried in order
   and the first that applies wins. Every adjacent pair is a candidate, so a
   glyph can take the second value of one pair and the first of the next
   (host-measured on Inter: V is kerned by both A-V and V-A). */
static void KTApplyKernLookup(KTOTTable t, CFIndex lookup, const CGGlyph *glyphs,
                              int *advances, unsigned count) {
    unsigned lookupType = KTOTU16(t, lookup);
    unsigned subtableCount = KTOTU16(t, lookup + 4);
    for (unsigned i = 0; i + 1 < count; i++) {
        for (unsigned s = 0; s < subtableCount; s++) {
            CFIndex sub = lookup + KTOTU16(t, lookup + 6 + (CFIndex)s * 2);
            unsigned type = lookupType;
            if (type == 9) {
                type = KTOTU16(t, sub + 2);
                sub = sub + (CFIndex)KTOTU32(t, sub + 4);
            }
            if (type != 2) continue;
            unsigned format = KTOTU16(t, sub);
            int applied = 0;
            if (format == 1) applied = KTApplyPairPos1(t, sub, glyphs[i], glyphs[i + 1], &advances[i], &advances[i + 1]);
            else if (format == 2) applied = KTApplyPairPos2(t, sub, glyphs[i], glyphs[i + 1], &advances[i], &advances[i + 1]);
            if (applied) break;
        }
    }
}

void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments) {
    if (font == NULL || glyphs == NULL || adjustments == NULL || count < 2) return;
    CFDataRef data = CGFontCopyTableForTag(font, 'GPOS');
    if (data == NULL) return;
    KTOTTable t = { CFDataGetBytePtr(data), CFDataGetLength(data) };
    CFIndex featureList = KTOTU16(t, 6), lookupList = KTOTU16(t, 8);
    unsigned featureCount = KTOTU16(t, featureList), lookupCount = KTOTU16(t, lookupList);

    for (unsigned f = 0; f < featureCount; f++) {
        CFIndex record = featureList + 2 + (CFIndex)f * 6;
        uint32_t tag = ((uint32_t)KTOTU16(t, record) << 16) | KTOTU16(t, record + 2);
        if (tag != ((uint32_t)'k' << 24 | (uint32_t)'e' << 16 | (uint32_t)'r' << 8 | 'n')) continue;
        CFIndex feature = featureList + KTOTU16(t, record + 4);
        unsigned lookupIndexCount = KTOTU16(t, feature + 2);
        for (unsigned l = 0; l < lookupIndexCount; l++) {
            unsigned lookupIndex = KTOTU16(t, feature + 4 + (CFIndex)l * 2);
            if (lookupIndex >= lookupCount) continue;
            CFIndex lookup = lookupList + KTOTU16(t, lookupList + 2 + (CFIndex)lookupIndex * 2);
            KTApplyKernLookup(t, lookup, glyphs, adjustments, count);
        }
    }
    CFRelease(data);
}
