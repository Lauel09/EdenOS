/* SPDX-License-Identifier: MPL-2.0 */
/* OpenType shaping helpers for CoreText, read straight from the font's layout
   tables (public OpenType format documented in the OpenType spec). */

#import "KTShaping.h"
#import <CoreFoundation/CFData.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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

/* ---- GPOS pair kerning ---- */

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
   and the first that applies wins. Glyphs the lookup ignores (marks for the
   kern lookups) are skipped, so the pair is the next visible glyph; a glyph
   can take the second value of one pair and the first of the next
   (host-measured on Inter: V is kerned by both A-V and V-A). */
static void KTApplyKernLookup(KTOTTable t, CFIndex lookup, const CGGlyph *glyphs,
                              int *advances, unsigned count, KTGDef gdef) {
    unsigned lookupType = KTOTU16(t, lookup);
    unsigned flags = KTOTU16(t, lookup + 2);
    unsigned subtableCount = KTOTU16(t, lookup + 4);
    unsigned markSet = (flags & KTLookupUseMarkFilteringSet)
        ? KTOTU16(t, lookup + 6 + subtableCount * 2) : 0;
    for (unsigned i = 0; i < count; i++) {
        if (KTGlyphIgnored(gdef, flags, markSet, glyphs[i])) continue;
        unsigned j = i + 1;
        while (j < count && KTGlyphIgnored(gdef, flags, markSet, glyphs[j])) j++;
        if (j >= count) continue;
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
            if (format == 1) applied = KTApplyPairPos1(t, sub, glyphs[i], glyphs[j], &advances[i], &advances[j]);
            else if (format == 2) applied = KTApplyPairPos2(t, sub, glyphs[i], glyphs[j], &advances[i], &advances[j]);
            if (applied) break;
        }
    }
}

void KTGetGPOSKerning(CGFontRef font, const CGGlyph *glyphs, unsigned count, int *adjustments) {
    if (font == NULL || glyphs == NULL || adjustments == NULL || count < 2) return;
    CFDataRef data = CGFontCopyTableForTag(font, 'GPOS');
    if (data == NULL) return;
    KTGDef gdef = KTGDefCreate(font);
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
            KTApplyKernLookup(t, lookup, glyphs, adjustments, count, gdef);
        }
    }
    KTGDefRelease(&gdef);
    CFRelease(data);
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
        else if (type == 6 && KTOTU16(t, sub) == 3) applied = KTGSUBApplyChain3(s, sub, pos, flags, markSet, depth);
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

/* The optional features follow kCTLigatureAttributeName; 'rlig' is required
   text and always applies. Other features ('ccmp', 'calt' beyond the ligature
   set, 'mark' positioning) are not implemented. */
static int KTFeatureEnabled(uint32_t tag, int ligatureLevel) {
    if (tag == ((uint32_t)'r' << 24 | (uint32_t)'l' << 16 | (uint32_t)'i' << 8 | 'g')) return 1;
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
