/* CTLine: single-style line laid out from an attributed string.
   Apple model (SDK CTLine.h): CTLineCreateWithAttributedString typesets the
   string using kCTFontAttributeName / kCTForegroundColorAttributeName;
   CTLineGetTypographicBounds returns the advance width and fills
   ascent/descent/leading; CTLineDraw draws the glyphs at the current text
   position (origin of user space after the caller's CTM).  This original
   implementation measures with the font's real glyph advances and draws via
   CGContextShowTextAtPoint (the ravyn text path), matching that model for
   the single-run case.  Unimplemented shaping features log once instead of
   silently succeeding. */
#import <CoreText/CTLine.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTFrame.h>
#import <CoreText/CTFramesetter.h>
#import <CoreText/CTTypesetter.h>
#import <CoreText/CTStringAttributes.h>
#import <CoreText/CTTextTab.h>
#import <CoreText/CTInternal.h>
#import "KTFont.h"
#import "KTShaping.h"
#import <Onyx2D/O2Font.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

static CFAttributedStringRef _EdenAttrString(NSString *str, CTFontRef font, CGColorRef color);
static CGFloat _EdenMeasureString(NSString *str, CTFontRef font, CGColorRef color);

@interface _EdenCTRun : NSObject {
@public
    CFRange _range;
    CTFontRef _font;
    CGColorRef _color;
    NSUInteger _glyphCount;
    CGGlyph *_glyphs;
    CGSize *_advances;
    CGSize *_publicAdvances;
    CGPoint *_positions;
    CFIndex *_indices;
    unsigned char *_attached;
    CTRunStatus _status;
    int _level;
    CFAttributedStringRef _attributed;
    CFDictionaryRef _attributes;
    CGFloat _originX;
    CGFloat _width, _ascent, _descent, _leading;
}
@end

@implementation _EdenCTRun
-(void)dealloc {
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    if (_attributed) CFRelease(_attributed);
    if (_attributes) CFRelease(_attributes);
    free(_glyphs); free(_advances); free(_publicAdvances); free(_positions); free(_indices);
    free(_attached);
    [super dealloc];
}
@end

@interface _EdenCTLine : NSObject {
@public
    NSString *_string;
    CFAttributedStringRef _attributed;
    CTFontRef _font;
    CGColorRef _color;
    _EdenCTRun *_run;
    CFArrayRef _runs;
    CGFloat _width, _ascent, _descent, _leading;
    CGFloat _boundsAscent, _boundsDescent;
    CGFloat _trailingWhitespace;
    CFIndex _offset;
    CFIndex _rangeLength;
    /* Original string of a line made from a range (typesetter/framesetter):
       Arabic joining forms must see the neighbours outside the range. */
    CFStringRef _context;
    CFIndex _contextOffset;
    CFIndex _breakAt;
    CFIndex _breakAt2;
    BOOL _justified;
    CGFloat _justTarget;
}
@end

@interface _EdenCTLine (Measure)
-(void)measure;
@end

@implementation _EdenCTLine
-(void)dealloc {
    [_string release];
    if (_attributed) CFRelease(_attributed);
    if (_context) CFRelease(_context);
    if (_font) [(id)_font release];
    if (_color) CGColorRelease(_color);
    [_run release];
    if (_runs) CFRelease(_runs);
    [super dealloc];
}
@end

/* Default line tab interval when there is no paragraph style (Apple's
   documented kCTParagraphStyleSpecifierDefaultTabInterval default). */
#define EDEN_DEFAULT_TAB_INTERVAL 28.0

/* Advances of the line's characters in logical order, with tab stops
   resolved against the running position (host-measured: a tab advances to
   the next multiple of the tab interval). Each character uses its own font
   attribute, so mixed-font lines get the right advances. */
static CTFontRef _EdenFontAt(_EdenCTLine *line, CFIndex index) {
    if (line->_attributed) {
        CFTypeRef f = CFAttributedStringGetAttribute(line->_attributed, index, kCTFontAttributeName, NULL);
        if (_EdenCTFontIsFont(f)) return (CTFontRef)f;
    }
    return line->_font;
}

static void _EdenLevelsForString(NSString *string, int *levels, NSUInteger n);

/* Arabic joining types (Unicode Joining_Type; ranges dumped from host ICU
   u_getIntPropertyValue(UCHAR_JOINING_TYPE) over the Arabic blocks):
   1=C (join causing), 2=D (dual joining), 3=L (left joining), 4=R (right
   joining), 5=T (transparent); everything else is U (non-joining). */
typedef struct { uint16_t lo, hi; unsigned char type; } _EdenJoiningRange;
static const _EdenJoiningRange _EdenArabicJoiningTypes[] = {
{0x0610,0x061A,5},{0x061C,0x061C,5},{0x0620,0x0620,2},{0x0622,0x0625,4},
{0x0626,0x0626,2},{0x0627,0x0627,4},{0x0628,0x0628,2},{0x0629,0x0629,4},
{0x062A,0x062E,2},{0x062F,0x0632,4},{0x0633,0x063F,2},{0x0640,0x0640,1},
{0x0641,0x0647,2},{0x0648,0x0648,4},{0x0649,0x064A,2},{0x064B,0x065F,5},
{0x066E,0x066F,2},{0x0670,0x0670,5},{0x0671,0x0673,4},{0x0675,0x0677,4},
{0x0678,0x0687,2},{0x0688,0x0699,4},{0x069A,0x06BF,2},{0x06C0,0x06C0,4},
{0x06C1,0x06C2,2},{0x06C3,0x06CB,4},{0x06CC,0x06CC,2},{0x06CD,0x06CD,4},
{0x06CE,0x06CE,2},{0x06CF,0x06CF,4},{0x06D0,0x06D1,2},{0x06D2,0x06D3,4},
{0x06D5,0x06D5,4},{0x06D6,0x06DC,5},{0x06DF,0x06E4,5},{0x06E7,0x06E8,5},
{0x06EA,0x06ED,5},{0x06EE,0x06EF,4},{0x06FA,0x06FC,2},{0x06FF,0x06FF,2},
{0x0750,0x0758,2},{0x0759,0x075B,4},{0x075C,0x076A,2},{0x076B,0x076C,4},
{0x076D,0x0770,2},{0x0771,0x0771,4},{0x0772,0x0772,2},{0x0773,0x0774,4},
{0x0775,0x0777,2},{0x0778,0x0779,4},{0x077A,0x077F,2},{0x0870,0x0882,4},
{0x0883,0x0885,1},{0x0886,0x0886,2},{0x0889,0x088D,2},{0x088E,0x088E,4},
{0x088F,0x088F,2},{0x0897,0x089F,5},{0x08A0,0x08A9,2},{0x08AA,0x08AC,4},
{0x08AE,0x08AE,4},{0x08AF,0x08B0,2},{0x08B1,0x08B2,4},{0x08B3,0x08B8,2},
{0x08B9,0x08B9,4},{0x08BA,0x08C8,2},{0x08CA,0x08E1,5},{0x08E3,0x08FF,5},
{0x200D,0x200D,1},{0xFEFF,0xFEFF,5},
};

static unsigned _EdenJoiningType(unichar c) {
    unsigned lo = 0, hi = (unsigned)(sizeof(_EdenArabicJoiningTypes) / sizeof(_EdenArabicJoiningTypes[0]));
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (c < _EdenArabicJoiningTypes[mid].lo) hi = mid;
        else if (c > _EdenArabicJoiningTypes[mid].hi) lo = mid + 1;
        else return _EdenArabicJoiningTypes[mid].type;
    }
    return 0;
}

/* Joining type at an index of the whole string, 0 outside it. */
static unsigned _EdenJoiningTypeAt(NSString *string, NSInteger index) {
    if (index < 0 || (NSUInteger)index >= [string length]) return 0;
    return _EdenJoiningType([string characterAtIndex:(NSUInteger)index]);
}

/* Per-position Arabic forms (KTGSUBForm*) for a same-font segment, in
   logical order; transparent marks inherit their neighbours' connections
   and get form Any. Joining looks past the segment into the rest of the
   string, so a line made from a range keeps its neighbours' forms. Caller
   frees. */
static unsigned char *_EdenArabicForms(NSString *string, NSUInteger start, NSUInteger count) {
    if (string == NULL || start + count > [string length]) return NULL;
    unichar *chars = malloc(count * sizeof(unichar));
    unsigned *types = malloc(count * sizeof(unsigned));
    unsigned char *forms = malloc(count);
    if (chars == NULL || types == NULL || forms == NULL) { free(chars); free(types); free(forms); return NULL; }
    [string getCharacters:chars range:NSMakeRange(start, count)];
    for (NSUInteger i = 0; i < count; i++) types[i] = _EdenJoiningType(chars[i]);
    for (NSUInteger i = 0; i < count; i++) {
        unsigned ct = types[i];
        if (ct == 5) { forms[i] = KTGSUBFormAny; continue; }
        NSInteger p = (NSInteger)i - 1;
        while (p >= 0 && types[p] == 5) p--;
        NSInteger q = (NSInteger)i + 1;
        while (q < (NSInteger)count && types[q] == 5) q++;
        unsigned pt = 0, nt = 0;
        if (p >= 0) pt = types[p];
        else {
            NSInteger r = (NSInteger)start - 1;
            while (_EdenJoiningTypeAt(string, r) == 5) r--;
            pt = _EdenJoiningTypeAt(string, r);
        }
        if (q < (NSInteger)count) nt = types[q];
        else {
            NSInteger r = (NSInteger)(start + count);
            while (_EdenJoiningTypeAt(string, r) == 5) r++;
            nt = _EdenJoiningTypeAt(string, r);
        }
        BOOL joinsPrev = ((ct == 2 || ct == 4) && (pt == 2 || pt == 3 || pt == 1)) ||
                         (ct == 1 && (pt == 2 || pt == 3));
        BOOL joinsNext = ((ct == 2 || ct == 3) && (nt == 2 || nt == 4 || nt == 1)) ||
                         (ct == 1 && (nt == 2 || nt == 4));
        forms[i] = joinsPrev && joinsNext ? KTGSUBFormMedial
                 : joinsPrev ? KTGSUBFormFinal
                 : joinsNext ? KTGSUBFormInitial : KTGSUBFormIsolated;
    }
    free(chars); free(types);
    return forms;
}

/* kCTKernAttributeName of one character: NO when the key is absent (default
   kerning), YES with 0 for no kerning, or YES with a tracking value in points
   (host-measured: the font's GPOS kerning still applies, plus the value on
   every glyph advance). */
static BOOL _EdenKernValue(_EdenCTLine *line, NSUInteger index, double *value) {
    *value = 0;
    if (line->_attributed == NULL) return NO;
    CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)index, kCTKernAttributeName, NULL);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) return NO;
    return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, value) ? YES : NO;
}

/* kCTLigatureAttributeName of one character: absent is the default level 1
   (optional ligatures on), 0 turns them off and 2 also enables 'dlig'. */
static int _EdenLigatureLevel(_EdenCTLine *line, NSUInteger index) {
    if (line->_attributed == NULL) return 1;
    CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)index, kCTLigatureAttributeName, NULL);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) return 1;
    int value = 1;
    if (!CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &value)) return 1;
    return value;
}

/* kCTBaselineOffsetAttributeName of one character: a vertical shift of the
   glyphs, positive raising the line: the ascent grows and the descent shrinks
   by it (host-measured: bl+ 3.5 gives asc=19.9688 desc=0.6006, bl- -2.0 gives
   asc=14.4688 desc=6.1006, glyph origins y=+3.5 / -2.0). */
static CGFloat _EdenBaselineOffsetOf(CFAttributedStringRef attributed, NSUInteger index) {
    if (attributed == NULL) return 0;
    /* A truncated run exposes original-line string indices that can exceed
       its own line's string (host CFAttributedStringGetAttribute traps there). */
    if (index >= (NSUInteger)CFAttributedStringGetLength(attributed)) return 0;
    CFTypeRef v = CFAttributedStringGetAttribute(attributed, (CFIndex)index, kCTBaselineOffsetAttributeName, NULL);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    CGFloat value = 0;
    CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &value);
    return value;
}

static CGFloat _EdenBaselineOffset(_EdenCTLine *line, NSUInteger index) {
    return _EdenBaselineOffsetOf(line->_attributed, index);
}

/* Shapes one same-font run: GSUB substitutions (a ligature shrinks the count,
   a MultipleSubst grows it), then GPOS positioning ('kern', 'mark', 'mkmk')
   and the kCTKernAttributeName tracking, skipped for a kern attribute of 0
   (GPOS 'kern' is off as well, so the mark offsets are placed against the
   unkerned pen). The caller owns count-entry temp buffers *glyphs/*clusters
   (capacity *capacity, shared) and count-entry *adv/*offs/*attached; GSUB
   growth may realloc any of them and the new pointers are stored back.
   Returns the new count. */
static unsigned _EdenShapeRun(_EdenCTLine *line, NSUInteger start, NSUInteger count,
                              CGGlyph **glyphs, unsigned **clusters, unsigned *capacity,
                              CGSize **adv, CGPoint **offs, unsigned char **attached) {
    CTFontRef font = _EdenFontAt(line, (CFIndex)start);
    if (font == NULL) font = line->_font;
    if (font == NULL) return (unsigned)count;
    unsigned upem = CTFontGetUnitsPerEm(font);
    double size = (double)CTFontGetSize(font);
    unsigned char *forms = _EdenArabicForms((NSString *)(line->_context ? line->_context : (CFStringRef)line->_string),
                                           line->_context ? line->_contextOffset + start : start, count);
    double *ligX = NULL;
    unsigned char *ligAttached = NULL;
    unsigned n = KTApplyGSUBGrowWithFormsEx([(KTFont *)font cgFont], glyphs, clusters, (unsigned)count,
                                          capacity, _EdenLigatureLevel(line, start), forms, &ligX, &ligAttached);
    free(forms);
    unsigned advN = n, offsN = n, attachedN = n;
    if (n > count) {
        CGSize *newAdv = *adv ? realloc(*adv, n * sizeof(CGSize)) : NULL;
        CGPoint *newOffs = offs && *offs ? realloc(*offs, n * sizeof(CGPoint)) : NULL;
        unsigned char *newAttached = attached && *attached ? realloc(*attached, n) : NULL;
        if (newAdv) { *adv = newAdv; memset(*adv + count, 0, (n - count) * sizeof(CGSize)); }
        else { advN = (unsigned)count; fprintf(stderr, "[EDEN-UNIMPL] CTLine GSUB growth allocation failed\n"); }
        if (newOffs) { *offs = newOffs; memset(*offs + count, 0, (n - count) * sizeof(CGPoint)); }
        else offsN = (unsigned)count;
        if (newAttached) { *attached = newAttached; memset(*attached + count, 0, n - count); }
        else attachedN = (unsigned)count;
    }
    if (*adv) [(KTFont *)font getAdvancements:*adv forGlyphs:*glyphs count:advN];
    KTGPOSAdjustment *adjustments = n > 0 ? calloc(n, sizeof(KTGPOSAdjustment)) : NULL;
    if (adjustments) {
        int kernEnabled = 1;
        int rtl = 0;
        NSUInteger slen = line->_string ? [line->_string length] : 0;
        if (slen > 0 && start < slen) {
            int *levels = malloc(slen * sizeof(int));
            if (levels) { _EdenLevelsForString(line->_string, levels, slen); rtl = (levels[start] & 1) != 0; free(levels); }
        }
        KTGetGPOSAdjustmentsEx([(KTFont *)font cgFont], *glyphs, n, adjustments, kernEnabled, rtl);
        for (unsigned i = 0; i < n; i++) {
            double value;
            BOOL explicitKern = _EdenKernValue(line, (*clusters)[i], &value);
            /* Host matrix: a kern attribute of 0 on the FOLLOWING character
               turns the pair kerning off; 0 on the character itself keeps the
               pair before it (k0=0,k1=absent still kerns). */
            if (i + 1 < n) {
                double nextKern;
                if (_EdenKernValue(line, (*clusters)[i + 1], &nextKern) && nextKern == 0)
                    adjustments[i].xAdvance = 0;
            }
            /* Same association as KTFont -getAdvancements ((units * size) /
               upem), so a mark advance of -hmtx cancels to +0 rather than
               -epsilon (host: base=0.0000 for an attached mark). */
            double delta = upem > 0 ? (double)adjustments[i].xAdvance * size / (double)upem : 0;
            if (explicitKern && value != 0) delta += value;
            if (*adv && i < advN) { (*adv)[i].width += (CGFloat)delta; (*adv)[i].height = 0; }
            if (offs && *offs && i < offsN) {
                (*offs)[i].x += (CGFloat)(upem > 0 ? (double)adjustments[i].xPlacement * size / (double)upem : 0);
                (*offs)[i].y += (CGFloat)(upem > 0 ? (double)adjustments[i].yPlacement * size / (double)upem : 0);
            }
            if (attached && *attached && i < attachedN) (*attached)[i] = (unsigned char)(adjustments[i].xPlacement != 0 || adjustments[i].yPlacement != 0);
            /* A mark skipped between ligature components is placed by GSUB at
               its component boundary, unless GPOS positioning placed it. */
            if (ligAttached && ligX && i < n && ligAttached[i] && !adjustments[i].attached) {
                if (offs && *offs && i < offsN)
                    (*offs)[i].x += (CGFloat)(upem > 0 ? ligX[i] * size / (double)upem : 0);
                if (attached && *attached && i < attachedN) (*attached)[i] = 1;
            }
        }
        free(adjustments);
    }
    free(ligX);
    free(ligAttached);
    return n;
}

static void _EdenAdvancesForLine(_EdenCTLine *line, unichar **charsOut, CGGlyph **glyphsOut, CGSize **advOut,
                                 CGPoint **offsOut, unsigned **clustersOut, NSUInteger *nOut, CGSize **charAdvOut,
                                 unsigned char **attachedOut, CGSize **charNomOut) {
    NSUInteger n = [line->_string length];
    *charsOut = NULL; *glyphsOut = NULL; *advOut = NULL; *offsOut = NULL; *clustersOut = NULL; *charAdvOut = NULL; *nOut = 0;
    *attachedOut = NULL; *charNomOut = NULL;
    if (n == 0 || line->_font == NULL) return;
    unichar *chars = malloc(n * sizeof(unichar));
    CGGlyph *charGlyphs = malloc(n * sizeof(CGGlyph));
    CGSize *charWidths = calloc(n, sizeof(CGSize));
    CGGlyph *glyphs = malloc(n * sizeof(CGGlyph));
    CGSize *glyphAdv = calloc(n, sizeof(CGSize));
    CGPoint *glyphOffs = calloc(n, sizeof(CGPoint));
    unsigned *clusters = malloc(n * sizeof(unsigned));
    CGSize *charAdv = calloc(n, sizeof(CGSize));
    CGSize *shapedAdv = calloc(n, sizeof(CGSize));
    unsigned char *attached = calloc(n, 1);
    unsigned char *isLowSurrogate = calloc(n, 1);
    if (chars && charGlyphs && charWidths && glyphs && glyphAdv && glyphOffs && clusters && charAdv && shapedAdv && attached && isLowSurrogate) {
        [line->_string getCharacters:chars range:NSMakeRange(0, n)];
        for (NSUInteger i = 0; i < n; i++) {
            CTFontRef font = _EdenFontAt(line, (CFIndex)i);
            if (font == NULL) font = line->_font;
            unichar c = chars[i];
            if (c >= 0xFE00 && c <= 0xFE0F) {
                charGlyphs[i] = 0;
                charWidths[i] = CGSizeZero;
                isLowSurrogate[i] = 1;
                continue;
            }
            if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n &&
                chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) {
                CGGlyph pairGlyphs[2] = {0, 0};
                [(KTFont *)font getGlyphs:pairGlyphs forCharacters:&chars[i] length:2];
                charGlyphs[i] = pairGlyphs[0];
                [(KTFont *)font getAdvancements:&charWidths[i] forGlyphs:&charGlyphs[i] count:1];
                charGlyphs[i + 1] = 0;
                charWidths[i + 1] = CGSizeZero;
                isLowSurrogate[i + 1] = 1;
                i++;
                continue;
            }
            [(KTFont *)font getGlyphs:&charGlyphs[i] forCharacters:&c length:1];
            [(KTFont *)font getAdvancements:&charWidths[i] forGlyphs:&charGlyphs[i] count:1];
            /* Host layout gives a mandatory break the space glyph with a
               zero advance (probe: newline/cr/ls/ps run glyph is the space
               glyph, advance 0); the advance is zeroed below. */
            if (_EdenIsLineBreakChar(c)) {
                unichar sp = ' ';
                [(KTFont *)font getGlyphs:&charGlyphs[i] forCharacters:&sp length:1];
            }
        }
        NSUInteger m = 0, start = 0, glyphCapacity = n;
        while (start < n) {
            CTFontRef font = _EdenFontAt(line, (CFIndex)start);
            if (font == NULL) font = line->_font;
            /* A run delegate is shaped on its own: Apple does not apply pair
               positioning across it (host probe: 'b' before a delegate keeps
               its unkerned advance even when the delegate char has the same
               font). */
            CFTypeRef startDel = line->_attributed ? CFAttributedStringGetAttribute(line->_attributed, (CFIndex)start, kCTRunDelegateAttributeName, NULL) : NULL;
            if (!_EdenCTRunDelegateIsDelegate(startDel)) startDel = NULL;
            NSUInteger end = start + 1;
            while (end < n && _EdenFontAt(line, (CFIndex)end) == font) {
                if ((line->_breakAt > 0 && end == (NSUInteger)line->_breakAt) ||
                    (line->_breakAt2 > 0 && end == (NSUInteger)line->_breakAt2)) break;
                CFTypeRef d = line->_attributed ? CFAttributedStringGetAttribute(line->_attributed, (CFIndex)end, kCTRunDelegateAttributeName, NULL) : NULL;
                if (!_EdenCTRunDelegateIsDelegate(d)) d = NULL;
                if (d != startDel) break;
                end++;
            }
            NSUInteger count = end - start;
            /* Shape on temp buffers: GSUB growth (MultipleSubst) may expand
               this run past count, which the shared line arrays cannot hold
               in place. */
            CGGlyph *runGlyphs = malloc(count * sizeof(CGGlyph));
            unsigned *runClusters = malloc(count * sizeof(unsigned));
            CGSize *runAdv = calloc(count, sizeof(CGSize));
            CGPoint *runOffs = calloc(count, sizeof(CGPoint));
            unsigned char *runAttached = calloc(count, 1);
            unsigned runCapacity = (unsigned)count;
            unsigned runCount = 0;
            if (runGlyphs && runClusters && runAdv && runOffs && runAttached) {
                NSUInteger actualCount = 0;
                for (NSUInteger k = 0; k < count; k++) {
                    if (isLowSurrogate[start + k]) continue;
                    runGlyphs[actualCount] = charGlyphs[start + k];
                    runClusters[actualCount] = (unsigned)(start + k);
                    actualCount++;
                }
                if (actualCount > 0) {
                    runCount = _EdenShapeRun(line, start, actualCount, &runGlyphs, &runClusters, &runCapacity,
                                             &runAdv, &runOffs, &runAttached);
                }
                if (m + runCount > glyphCapacity) {
                    NSUInteger newCapacity = glyphCapacity ? glyphCapacity * 2 : 16;
                    while (newCapacity < m + runCount) newCapacity *= 2;
                    CGGlyph *newGlyphs = realloc(glyphs, newCapacity * sizeof(CGGlyph));
                    CGSize *newAdv = realloc(glyphAdv, newCapacity * sizeof(CGSize));
                    CGPoint *newOffs = realloc(glyphOffs, newCapacity * sizeof(CGPoint));
                    unsigned *newClusters = realloc(clusters, newCapacity * sizeof(unsigned));
                    unsigned char *newAttached = realloc(attached, newCapacity);
                    if (newGlyphs && newAdv && newOffs && newClusters && newAttached) {
                        glyphs = newGlyphs; glyphAdv = newAdv; glyphOffs = newOffs;
                        clusters = newClusters; attached = newAttached;
                        glyphCapacity = newCapacity;
                    } else {
                        if (newGlyphs) glyphs = newGlyphs;
                        if (newAdv) glyphAdv = newAdv;
                        if (newOffs) glyphOffs = newOffs;
                        if (newClusters) clusters = newClusters;
                        if (newAttached) attached = newAttached;
                        runCount = glyphCapacity > m ? (unsigned)(glyphCapacity - m) : 0;
                        fprintf(stderr, "[EDEN-UNIMPL] CTLine GSUB growth allocation failed\n");
                    }
                }
                if (m + runCount <= glyphCapacity) {
                    memcpy(glyphs + m, runGlyphs, runCount * sizeof(CGGlyph));
                    memcpy(clusters + m, runClusters, runCount * sizeof(unsigned));
                    memcpy(glyphAdv + m, runAdv, runCount * sizeof(CGSize));
                    memcpy(glyphOffs + m, runOffs, runCount * sizeof(CGPoint));
                    memcpy(attached + m, runAttached, runCount);
                    m += runCount;
                }
            }
            free(runGlyphs); free(runClusters); free(runAdv); free(runOffs); free(runAttached);
            start = end;
        }
        for (NSUInteger g = 0; g < m; g++) charAdv[clusters[g]].width += glyphAdv[g].width;
        memcpy(shapedAdv, charAdv, n * sizeof(CGSize));
        CGSize *adv = charAdv;
        /* Tabs resolve against the paragraph style's tab stops (a left stop
           puts the next segment at the stop, a right stop ends it there, a
           center stop centers it; host probe), falling back to the default
           interval. Implicit stops continue after the last explicit stop at
           the style's interval, left-aligned (host probe: stops {right 100,
           left 160} put the third tab at 188 = 160 + 28, and a style with
           tab stops but no interval leaves that tab at width 0). */
        CGFloat pos = 0;
        for (NSUInteger i = 0; i < n; i++) {
            if (chars[i] == '\t') {
                CFArrayRef tabStops = NULL;
                CGFloat interval = EDEN_DEFAULT_TAB_INTERVAL;
                if (line->_attributed) {
                    CFTypeRef ps = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)i, kCTParagraphStyleAttributeName, NULL);
                    if (ps != NULL) {
                        interval = 0;
                        if (!CTParagraphStyleGetValueForSpecifier((CTParagraphStyleRef)ps, kCTParagraphStyleSpecifierTabStops, sizeof(tabStops), &tabStops)) tabStops = NULL;
                        CTParagraphStyleGetValueForSpecifier((CTParagraphStyleRef)ps, kCTParagraphStyleSpecifierDefaultTabInterval, sizeof(interval), &interval);
                    }
                }
                CGFloat stop = -1, lastStop = 0;
                CTTextAlignment align = kCTTextAlignmentLeft;
                CFIndex tabCount = tabStops ? CFArrayGetCount(tabStops) : 0;
                for (CFIndex t = 0; t < tabCount; t++) {
                    CTTextTabRef tab = (CTTextTabRef)CFArrayGetValueAtIndex(tabStops, t);
                    CGFloat loc = CTTextTabGetLocation(tab);
                    if (loc > lastStop) lastStop = loc;
                    if (stop < 0 && loc > pos) { stop = loc; align = CTTextTabGetAlignment(tab); }
                }
                if (stop < 0) {
                    if (interval > 0)
                        stop = lastStop + (floor((pos - lastStop) / interval) + 1) * interval;
                    else
                        stop = lastStop;
                }
                CGFloat segW = 0;
                for (NSUInteger j = i + 1; j < n && chars[j] != '\t' && chars[j] != '\n'; j++) segW += adv[j].width;
                CGFloat width = stop - pos;
                if (align == kCTTextAlignmentRight) width -= segW;
                else if (align == kCTTextAlignmentCenter) width -= segW / 2;
                if (width < 0) width = 0;
                adv[i].width = width;
            } else if (_EdenIsLineBreakChar(chars[i])) {
                /* Host: mandatory breaks take no space in the line. */
                adv[i].width = 0;
            }
            pos += adv[i].width;
        }
        /* Justification (host probe, tools/tests/F90-probe): trailing spaces
           are trimmed (advance 0); with a tab present only the segment after
           the last tab is justified (needs >= 2 glyphs). Spaces first absorb
           extra width up to a pool of 0.5em per space glyph (shrink pool
           -11/256em per space), weighted SS=2/SL=1 within space runs. The
           rest spreads over gaps (LL=2, SS=2, SL=1, LS=0) with letter-letter
           gaps capped at +37/128em and floored at -11/128em, excess going to
           the space gaps. Space-space gaps above 1em (below -11/128em when
           shrinking) transfer up to cap/sumRunWeights to their run's last
           space. The last glyph keeps its advance. */
        if (line->_justified && n > 0) {
            NSInteger lastTab = -1;
            for (NSUInteger i = 0; i < n; i++) if (chars[i] == '\t') lastTab = (NSInteger)i;
            NSUInteger segStart = lastTab >= 0 ? (NSUInteger)lastTab + 1 : 0;
            BOOL doJustify = YES;
            if (lastTab >= 0 && n - segStart < 2) doJustify = NO;
            if (doJustify) {
                NSInteger trimEnd = (NSInteger)n - 1;
                while (trimEnd >= (NSInteger)segStart && chars[trimEnd] == ' ') trimEnd--;
                if (trimEnd < (NSInteger)segStart || trimEnd == (NSInteger)segStart) {
                    doJustify = NO;
                } else {
                    CGFloat prefix = 0, segNat = 0;
                    for (NSUInteger i = 0; i < segStart; i++) prefix += adv[i].width;
                    for (NSUInteger i = segStart; i <= (NSUInteger)trimEnd; i++) segNat += adv[i].width;
                    CGFloat E = (line->_justTarget - prefix) - segNat;
                    NSUInteger m = (NSUInteger)trimEnd - segStart + 1;
                    CGFloat *exp = calloc(m, sizeof(CGFloat));
                    CGFloat *sizes = calloc(m, sizeof(CGFloat));
                    if (exp && sizes) {
                        for (NSUInteger k = 0; k < m; k++) {
                            CTFontRef f = _EdenFontAt(line, (CFIndex)(segStart + k));
                            sizes[k] = f ? CTFontGetSize(f) : 12;
                        }
                        if (E != 0) {
                            double poolUp = 0, poolDn = 0;
                            for (NSUInteger k = 0; k < m; k++) if (chars[segStart + k] == ' ') {
                                poolUp += 0.5 * sizes[k];
                                poolDn -= (11.0 / 256.0) * sizes[k];
                            }
                            CGFloat a1 = E > 0 ? (E < poolUp ? E : (CGFloat)poolUp)
                                         : (E > poolDn ? E : (CGFloat)poolDn);
                            CGFloat a2 = E - a1;
                            double wSpace = 0, wAll = 0;
                            NSUInteger nLL = 0;
                            for (NSUInteger k = 0; k + 1 < m; k++) {
                                BOOL curSpace = chars[segStart + k] == ' ';
                                BOOL nxtSpace = chars[segStart + k + 1] == ' ';
                                double w;
                                if (curSpace) { w = nxtSpace ? 2.0 : 1.0; wSpace += w; }
                                else if (nxtSpace) w = 0.0;
                                else { w = 2.0; nLL++; }
                                wAll += w;
                            }
                            if (a1 != 0 && wSpace > 0) {
                                for (NSUInteger k = 0; k + 1 < m; k++) {
                                    if (chars[segStart + k] != ' ') continue;
                                    double w = chars[segStart + k + 1] == ' ' ? 2.0 : 1.0;
                                    exp[k] += (CGFloat)(a1 * w / wSpace);
                                }
                            }
                            if (a2 != 0) {
                                if (wSpace == 0) {
                                    if (nLL > 0) {
                                        CGFloat share = a2 / (CGFloat)nLL;
                                        for (NSUInteger k = 0; k + 1 < m; k++) {
                                            BOOL curSpace = chars[segStart + k] == ' ';
                                            BOOL nxtSpace = chars[segStart + k + 1] == ' ';
                                            if (!curSpace && !nxtSpace) exp[k] += share;
                                        }
                                    } else {
                                        for (NSUInteger k = 0; k + 1 < m; k++) exp[k] += a2 / (CGFloat)(m - 1);
                                    }
                                } else if (wAll > 0) {
                                    CGFloat excess = 0;
                                    for (NSUInteger k = 0; k + 1 < m; k++) {
                                        BOOL curSpace = chars[segStart + k] == ' ';
                                        BOOL nxtSpace = chars[segStart + k + 1] == ' ';
                                        double w = curSpace ? (nxtSpace ? 2.0 : 1.0) : (nxtSpace ? 0.0 : 2.0);
                                        CGFloat share = (CGFloat)(a2 * w / wAll);
                                        if (!curSpace && !nxtSpace) {
                                            CGFloat cap = (CGFloat)(37.0 / 128.0) * sizes[k];
                                            CGFloat flr = (CGFloat)(-11.0 / 128.0) * sizes[k];
                                            if (share > cap) { excess += share - cap; share = cap; }
                                            else if (share < flr) { excess += share - flr; share = flr; }
                                        }
                                        exp[k] += share;
                                    }
                                    if (excess != 0) {
                                        for (NSUInteger k = 0; k + 1 < m; k++) {
                                            if (chars[segStart + k] != ' ') continue;
                                            double w = chars[segStart + k + 1] == ' ' ? 2.0 : 1.0;
                                            exp[k] += (CGFloat)(excess * w / wSpace);
                                        }
                                    }
                                }
                            }
                            /* SS transfer within space runs of length >= 2. */
                            for (NSUInteger k = 0; k + 1 < m; ) {
                                if (chars[segStart + k] != ' ') { k++; continue; }
                                NSUInteger runStart = k;
                                while (k < m && chars[segStart + k] == ' ') k++;
                                NSUInteger runEnd = k - 1;
                                NSUInteger L = runEnd - runStart + 1;
                                if (L < 2 || runEnd + 1 >= m) continue;
                                double sumW = 2.0 * (double)L - 1.0;
                                NSUInteger slGap = runEnd;
                                for (NSUInteger g = runStart; g < runEnd; g++) {
                                    CGFloat capLL = (CGFloat)(37.0 / 128.0) * sizes[g];
                                    CGFloat flrLL = (CGFloat)(-11.0 / 128.0) * sizes[g];
                                    if (exp[g] > sizes[g]) {
                                        CGFloat mv = exp[g] - sizes[g];
                                        CGFloat mx = (CGFloat)(capLL / sumW);
                                        if (mv > mx) mv = mx;
                                        exp[g] -= mv; exp[slGap] += mv;
                                    } else if (exp[g] < flrLL) {
                                        CGFloat mv = flrLL - exp[g];
                                        CGFloat mx = (CGFloat)(-flrLL / sumW);
                                        if (mv > mx) mv = mx;
                                        exp[g] += mv; exp[slGap] -= mv;
                                    }
                                }
                            }
                        }
                        for (NSUInteger k = 0; k + 1 < m; k++) adv[segStart + k].width += exp[k];
                        for (NSUInteger i = (NSUInteger)trimEnd + 1; i < n; i++) adv[i].width = 0;
                    }
                    free(exp); free(sizes);
                }
            }
        }
        /* A run delegate replaces the advance of every character it covers
           (host probe: a 3-character delegate range adds its width 3 times). */
        if (line->_attributed) {
            CFIndex len = CFAttributedStringGetLength(line->_attributed);
            for (NSUInteger i = 0; i < n && (CFIndex)i < len; i++) {
                CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)i, kCTRunDelegateAttributeName, NULL);
                if (!_EdenCTRunDelegateIsDelegate(v)) continue;
                const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)v);
                if (cb && cb->getWidth) adv[i].width = cb->getWidth(CTRunDelegateGetRefCon((CTRunDelegateRef)v));
            }
        }
        for (NSUInteger g = 0; g < m; g++) {
            unsigned c0 = clusters[g];
            unsigned c1 = (g + 1 < m) ? clusters[g + 1] : (unsigned)n;
            CGFloat delta = 0;
            for (unsigned c = c0; c < c1; c++) delta += adv[c].width - shapedAdv[c].width;
            glyphAdv[g].width += delta;
            glyphAdv[g].height = 0;
        }
        free(charGlyphs); free(shapedAdv); free(isLowSurrogate);
        *charsOut = chars; *glyphsOut = glyphs; *advOut = glyphAdv; *offsOut = glyphOffs;
        *clustersOut = clusters; *nOut = m; *charAdvOut = adv; *attachedOut = attached; *charNomOut = charWidths;
        return;
    }
    free(chars); free(charGlyphs); free(charWidths); free(glyphs); free(glyphAdv); free(glyphOffs);
    free(clusters); free(charAdv); free(shapedAdv); free(attached); free(isLowSurrogate);
}

/* Direction of the first strong character (a minimal bidi class subset:
   Hebrew/Arabic/Syriac/Thaana/NKo are right-to-left). */
static BOOL _EdenStringIsRightToLeft(NSString *string) {
    NSUInteger n = [string length];
    for (NSUInteger i = 0; i < n; i++) {
        unichar c = [string characterAtIndex:i];
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF))
            return YES;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return NO;
    }
    return NO;
}

/* Font for a ruby annotation's text, +1: the annotation's own font when it
   carries one, else the base font scaled by the annotation's size factor. */
static CTFontRef _EdenRubyFontCreate(_EdenCTLine *line, CTRubyAnnotationRef ruby) {
    CFDictionaryRef attrs = _EdenCTRubyAnnotationGetAttributes(ruby);
    if (attrs) {
        CFTypeRef f = CFDictionaryGetValue(attrs, kCTFontAttributeName);
        if (_EdenCTFontIsFont(f)) return (CTFontRef)CFRetain(f);
    }
    if (line->_font == NULL) return NULL;
    return CTFontCreateCopyWithAttributes(line->_font,
        CTFontGetSize(line->_font) * CTRubyAnnotationGetSizeFactor(ruby), NULL, NULL);
}

/* Extra ascent/descent a ruby annotation adds to its line: the full line
   height of the annotation text (host probe: ascent grows by ascent+descent
   of the base font at sizeFactor, or of the annotation font when the
   annotation carries one). */
static CGFloat _EdenRubyLineHeight(_EdenCTLine *line, CTRubyAnnotationRef ruby) {
    CTFontRef rubyFont = _EdenRubyFontCreate(line, ruby);
    if (rubyFont == NULL) return 0;
    CGFloat h = CTFontGetAscent(rubyFont) + CTFontGetDescent(rubyFont);
    CFRelease(rubyFont);
    return h;
}

/* Width an inter-character ruby annotation adds to its line: the font's
   bounding-box width, quantized to a 1024-unit em (host probe: independent
   of the annotation text and of the annotated range length; on 2048-upem
   fonts the width truncates to even font units), scaled by the ruby font
   size. */
static CGFloat _EdenRubyFontBoxWidth(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return 0;
    CGFloat upem = CTFontGetUnitsPerEm(font);
    if (upem <= 0) return 0;
    CGRect box = CGFontGetFontBBox([kt cgFont]);
    CGFloat units = floor(box.size.width * 1024.0 / upem);
    return units * CTFontGetSize(font) / 1024.0;
}

/* Minimal bidi model (host probe): the base direction is the first strong
   character's; right-to-left characters get level 1, left-to-right characters
   level 0 (level 2 when the base is RTL), and neutrals take the base level.
   Full UBA neutral and number resolution is not implemented. */
static BOOL _EdenCharIsRightToLeft(unichar c) {
    return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF);
}

static BOOL _EdenCharIsLeftToRight(unichar c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static void _EdenLevelsForString(NSString *string, int *levels, NSUInteger n) {
    BOOL baseRTL = _EdenStringIsRightToLeft(string);
    for (NSUInteger i = 0; i < n; i++) {
        unichar c = [string characterAtIndex:i];
        if (baseRTL) levels[i] = _EdenCharIsRightToLeft(c) ? 1 : (_EdenCharIsLeftToRight(c) ? 2 : 1);
        else levels[i] = _EdenCharIsRightToLeft(c) ? 1 : 0;
    }
}

/* Standard bidi run reordering (UBA rule L2). */
static void _EdenReorderRuns(NSMutableArray *runs) {
    NSInteger count = (NSInteger)[runs count];
    int maxLevel = 0;
    for (NSInteger i = 0; i < count; i++) {
        int l = ((_EdenCTRun *)[runs objectAtIndex:i])->_level;
        if (l > maxLevel) maxLevel = l;
    }
    for (int level = maxLevel; level >= 1; level--) {
        NSInteger i = 0;
        while (i < count) {
            if (((_EdenCTRun *)[runs objectAtIndex:i])->_level < level) { i++; continue; }
            NSInteger j = i;
            while (j < count && ((_EdenCTRun *)[runs objectAtIndex:j])->_level >= level) j++;
            for (NSInteger a = i, b = j - 1; a < b; a++, b--)
                [runs exchangeObjectAtIndex:a withObjectAtIndex:b];
            i = j;
        }
    }
}

/* Splits the line into visual-order runs at bidi level, font, run delegate
   and ruby annotation boundaries (host-measured: a font change gives one run
   per font with that font's metrics; RTL runs report decreasing string
   indices and left-to-right positions; runs are listed in visual order). A
   line that needs no split keeps the single whole-line run, so existing
   single-run behavior is unchanged. */
static void _EdenBuildRuns(_EdenCTLine *line, CGGlyph *glyphs, CGSize *adv, CGPoint *off, unsigned *clusters,
                           unsigned char *attached, NSUInteger n) {
    if (line->_runs) { CFRelease(line->_runs); line->_runs = NULL; }
    NSUInteger charCount = [line->_string length];
    int *levels = charCount > 0 ? malloc(charCount * sizeof(int)) : NULL;
    if (levels == NULL) {
        const void *ptr = line->_run;
        line->_runs = CFArrayCreate(NULL, &ptr, 1, &kCFTypeArrayCallBacks);
        return;
    }
    _EdenLevelsForString(line->_string, levels, charCount);
    NSMutableArray *runs = [NSMutableArray array];
    NSUInteger start = 0;
    while (start < n) {
        NSUInteger charStart = clusters[start];
        int lvl = levels[charStart];
        CTFontRef font = _EdenFontAt(line, (CFIndex)charStart);
        CFTypeRef del = line->_attributed ? CFAttributedStringGetAttribute(line->_attributed, (CFIndex)charStart, kCTRunDelegateAttributeName, NULL) : NULL;
        CFTypeRef ruby = line->_attributed ? CFAttributedStringGetAttribute(line->_attributed, (CFIndex)charStart, kCTRubyAnnotationAttributeName, NULL) : NULL;
        CFDictionaryRef attrs = line->_attributed ? CFAttributedStringGetAttributes(line->_attributed, (CFIndex)charStart, NULL) : NULL;
        if (!_EdenCTRunDelegateIsDelegate(del)) del = NULL;
        if (!_EdenCTRubyAnnotationIsRuby(ruby)) ruby = NULL;
        NSUInteger end = start + 1;
        while (end < n) {
            NSUInteger charEnd = clusters[end];
            if ((line->_breakAt > 0 && charEnd == (NSUInteger)line->_breakAt) ||
                (line->_breakAt2 > 0 && charEnd == (NSUInteger)line->_breakAt2)) break;
            if (levels[charEnd] != lvl) break;
            if (_EdenFontAt(line, (CFIndex)charEnd) != font) break;
            CFTypeRef d = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)charEnd, kCTRunDelegateAttributeName, NULL);
            CFTypeRef r = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)charEnd, kCTRubyAnnotationAttributeName, NULL);
            if (!_EdenCTRunDelegateIsDelegate(d)) d = NULL;
            if (!_EdenCTRubyAnnotationIsRuby(r)) r = NULL;
            if (d != del || r != ruby) break;
            /* Host runs end at every attribute change (probe: kern, baseline
               offset and run delegate each start a new run). */
            CFDictionaryRef eattrs = line->_attributed ? CFAttributedStringGetAttributes(line->_attributed, (CFIndex)charEnd, NULL) : NULL;
            if (!(attrs == eattrs || (attrs && eattrs && CFEqual(attrs, eattrs)))) break;
            end++;
        }
        _EdenCTRun *run = [[_EdenCTRun alloc] init];
        NSUInteger cnt = end - start;
        NSUInteger charEnd = end < n ? clusters[end] : charCount;
        run->_range = CFRangeMake((CFIndex)charStart, (CFIndex)(charEnd - charStart));
        run->_level = lvl;
        /* Bit 16 is private in the host's CTRunStatus: host probes set it when
           a glyph carries a non-zero GPOS placement offset, and clear it for
           advance-only changes (kerning) and zero-valued adjustments. */
        run->_status = (lvl & 1) ? kCTRunStatusRightToLeft : kCTRunStatusNoStatus;
        if (attached)
            for (NSUInteger i = start; i < end; i++)
                if (attached[i]) { run->_status |= (CTRunStatus)16; break; }
        run->_font = font ? (CTFontRef)[(id)font retain] : NULL;
        run->_color = line->_color ? (CGColorRef)CGColorRetain(line->_color) : NULL;
        run->_attributed = line->_attributed ? (CFAttributedStringRef)CFRetain(line->_attributed) : NULL;
        run->_glyphCount = cnt;
        run->_glyphs = malloc(cnt * sizeof(CGGlyph));
        run->_advances = malloc(cnt * sizeof(CGSize));
        run->_publicAdvances = malloc(cnt * sizeof(CGSize));
        run->_positions = malloc(cnt * sizeof(CGPoint));
        run->_indices = malloc(cnt * sizeof(CFIndex));
        run->_attached = malloc(cnt);
        for (NSUInteger i = start; i < end; i++) {
            NSUInteger j = i - start;
            if (run->_glyphs) run->_glyphs[j] = glyphs[i];
            if (run->_advances) run->_advances[j] = adv[i];
            if (run->_indices) run->_indices[j] = (CFIndex)clusters[i];
            if (run->_attached) run->_attached[j] = attached ? attached[i] : 0;
            if (run->_positions) run->_positions[j] = off ? off[i] : CGPointZero;
        }
        if (lvl & 1) {
            for (NSUInteger a = 0, b = cnt - 1; a < b; a++, b--) {
                CGGlyph g = run->_glyphs[a]; run->_glyphs[a] = run->_glyphs[b]; run->_glyphs[b] = g;
                CGSize s = run->_advances[a]; run->_advances[a] = run->_advances[b]; run->_advances[b] = s;
                CGPoint o = run->_positions[a]; run->_positions[a] = run->_positions[b]; run->_positions[b] = o;
                CFIndex ix = run->_indices[a]; run->_indices[a] = run->_indices[b]; run->_indices[b] = ix;
                unsigned char at = run->_attached[a]; run->_attached[a] = run->_attached[b]; run->_attached[b] = at;
            }
        }
        CGFloat a = font ? CTFontGetAscent(font) : 0;
        CGFloat d = font ? CTFontGetDescent(font) : 0;
        CGFloat l = font ? CTFontGetLeading(font) : 0;
        if (del) {
            const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)del);
            void *refCon = CTRunDelegateGetRefCon((CTRunDelegateRef)del);
            if (cb && cb->getAscent) a = cb->getAscent(refCon);
            if (cb && cb->getDescent) d = cb->getDescent(refCon);
            l = 0;
        }
        if (ruby) {
            CGFloat h = _EdenRubyLineHeight(line, (CTRubyAnnotationRef)ruby);
            if (CTRubyAnnotationGetTextForPosition((CTRubyAnnotationRef)ruby, kCTRubyPositionBefore)) a += h;
            if (CTRubyAnnotationGetTextForPosition((CTRubyAnnotationRef)ruby, kCTRubyPositionAfter)) d += h;
        }
        run->_ascent = a; run->_descent = d; run->_leading = l;
        [runs addObject:run];
        [run release];
        start = end;
    }
    free(levels);
    if ([runs count] == 1) {
        const void *ptr = line->_run;
        line->_runs = CFArrayCreate(NULL, &ptr, 1, &kCFTypeArrayCallBacks);
        return;
    }
    _EdenReorderRuns(runs);
    CGFloat x = 0;
    for (_EdenCTRun *run in runs) {
        CGFloat pos = x;
        run->_originX = x;
        for (NSUInteger j = 0; j < run->_glyphCount; j++) {
            CGPoint o = run->_positions ? run->_positions[j] : CGPointZero;
            if (run->_positions) run->_positions[j] = CGPointMake(pos + o.x, o.y);
            pos += run->_advances ? run->_advances[j].width : 0;
        }
        run->_width = pos - x;
        for (NSUInteger j = 0; j < run->_glyphCount; j++) {
            if (run->_publicAdvances == NULL || run->_positions == NULL) break;
            CGFloat next = j + 1 < run->_glyphCount ? run->_positions[j + 1].x : pos;
            run->_publicAdvances[j] = CGSizeMake(next - run->_positions[j].x, 0);
        }
        x = pos;
    }
    CFMutableArrayRef array = CFArrayCreateMutable(NULL, (CFIndex)[runs count], &kCFTypeArrayCallBacks);
    for (_EdenCTRun *run in runs) CFArrayAppendValue(array, run);
    line->_runs = array;
}

@implementation _EdenCTLine (Measure)
/* Fills the run with logical-order glyphs/advances, then reverses them into
   visual order for a right-to-left run (host-measured: the RTL run reports
   decreasing string indices and left-to-right positions). */
-(void)measure {
    NSUInteger count = [_string length];
    /* Automatic global cascade fallback: resolve any glyph missing from its
       base font via CTFontCreateForString so CTLine shaping and drawing
       produce zero .notdef tofu boxes. */
    if (count > 0 && _font != NULL && _attributed != NULL) {
        BOOL isNSAttr = (CFGetTypeID(_attributed) != CFAttributedStringGetTypeID());
        NSMutableAttributedString *nsMut = nil;
        CFMutableAttributedStringRef cfMut = NULL;
        for (NSUInteger i = 0; i < count; i++) {
            unichar hi = [_string characterAtIndex:i];
            NSUInteger step = 1;
            uint32_t cp = hi;
            if (hi >= 0xD800 && hi <= 0xDBFF && i + 1 < count) {
                unichar lo = [_string characterAtIndex:i + 1];
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    cp = 0x10000u + (((uint32_t)(hi - 0xD800) << 10) | (uint32_t)(lo - 0xDC00));
                    step = 2;
                }
            }
            if (cp < 0x20 || _EdenIsLineBreakChar(hi) || (cp >= 0xFE00 && cp <= 0xFE0F)) { i += step - 1; continue; }
            CTFontRef baseFont = _EdenFontAt(self, (CFIndex)i);
            if (baseFont == NULL) baseFont = _font;
            O2Font *o2 = (O2Font *)[(KTFont *)baseFont cgFont];
            if (o2 != nil && [o2 glyphForCodePoint:cp] == 0) {
                CTFontRef fb = CTFontCreateForString(baseFont, (CFStringRef)_string, CFRangeMake((CFIndex)i, (CFIndex)step));
                if (fb != NULL) {
                    if (fb != baseFont) {
                        if (isNSAttr) {
                            if (nsMut == nil) nsMut = [(NSAttributedString *)_attributed mutableCopy];
                            [nsMut addAttribute:(NSString *)kCTFontAttributeName value:(id)fb range:NSMakeRange(i, step)];
                        } else {
                            if (cfMut == NULL) cfMut = CFAttributedStringCreateMutableCopy(kCFAllocatorDefault, 0, _attributed);
                            if (cfMut != NULL)
                                CFAttributedStringSetAttribute(cfMut, CFRangeMake((CFIndex)i, (CFIndex)step), kCTFontAttributeName, fb);
                        }
                    }
                    CFRelease(fb);
                }
            }
            i += step - 1;
        }
        if (nsMut != nil || cfMut != NULL) {
            CFRelease(_attributed);
            _attributed = nsMut != nil ? (CFAttributedStringRef)nsMut : cfMut;
            if (_run) {
                if (_run->_attributed) CFRelease(_run->_attributed);
                _run->_attributed = (CFAttributedStringRef)CFRetain(_attributed);
            }
        }
    }
    _ascent = _font ? CTFontGetAscent(_font) : 0;
    _descent = _font ? CTFontGetDescent(_font) : 0;
    _leading = _font ? CTFontGetLeading(_font) : 0;
    for (NSUInteger i = 0; i < count; i++) {
        CTFontRef font = _EdenFontAt(self, (CFIndex)i);
        if (font == NULL) continue;
        CGFloat a = CTFontGetAscent(font), d = CTFontGetDescent(font), l = CTFontGetLeading(font);
        if (a > _ascent) _ascent = a;
        if (d > _descent) _descent = d;
        if (l > _leading) _leading = l;
    }
    _run->_ascent = _ascent; _run->_descent = _descent; _run->_leading = _leading;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; CGPoint *offs; unsigned *clusters; NSUInteger n; CGSize *charAdv;
    unsigned char *attached; CGSize *charNom;
    _EdenAdvancesForLine(self, &chars, &glyphs, &adv, &offs, &clusters, &n, &charAdv, &attached, &charNom);
    if (offs && clusters && _attributed)
        for (NSUInteger i = 0; i < n; i++) offs[i].y += _EdenBaselineOffset(self, clusters[i]);
    _run->_glyphCount = n;
    _width = 0;
    _trailingWhitespace = 0;
    if (n > 0 && chars && glyphs && adv && clusters) {
        for (NSUInteger i = 0; i < n; i++) _width += adv[i].width;
        for (NSUInteger i = count; i > 0; i--) {
            unichar c = chars[i - 1];
            if (c != ' ' && c != '\t') break;
            _trailingWhitespace += charAdv ? charAdv[i - 1].width : 0;
        }
        BOOL rtl = _EdenStringIsRightToLeft(_string);
        _run->_status = rtl ? kCTRunStatusRightToLeft : kCTRunStatusNoStatus;
        if (attached)
            for (NSUInteger i = 0; i < n; i++)
                if (attached[i]) { _run->_status |= (CTRunStatus)16; break; }
        free(_run->_glyphs); free(_run->_advances); free(_run->_publicAdvances);
        free(_run->_positions); free(_run->_indices); free(_run->_attached);
        _run->_glyphs = malloc(n * sizeof(CGGlyph));
        _run->_advances = malloc(n * sizeof(CGSize));
        _run->_publicAdvances = malloc(n * sizeof(CGSize));
        _run->_positions = malloc(n * sizeof(CGPoint));
        _run->_indices = malloc(n * sizeof(CFIndex));
        _run->_attached = malloc(n);
        CGFloat pos = 0;
        for (NSUInteger i = 0; i < n; i++) {
            NSUInteger j = rtl ? n - 1 - i : i;
            CGPoint o = offs ? offs[j] : CGPointZero;
            if (_run->_glyphs) _run->_glyphs[i] = glyphs[j];
            if (_run->_advances) _run->_advances[i] = adv[j];
            if (_run->_indices) _run->_indices[i] = (CFIndex)clusters[j];
            if (_run->_attached) _run->_attached[i] = attached ? attached[j] : 0;
            if (_run->_positions) { _run->_positions[i] = CGPointMake(pos + o.x, o.y); pos += adv[j].width; }
        }
        _run->_width = pos;
        for (NSUInteger i = 0; i < n; i++) {
            if (_run->_publicAdvances == NULL || _run->_positions == NULL) break;
            CGFloat next = i + 1 < n ? _run->_positions[i + 1].x : pos;
            _run->_publicAdvances[i] = CGSizeMake(next - _run->_positions[i].x, 0);
        }
    }
    /* Run delegate and ruby annotations change the line metrics even though
       the line keeps a single run: the delegate's ascent/descent join the
       font's (never shrink them), and each ruby range adds the annotation
       line height once, above (before) or below (after) the baseline. */
    if (_attributed) {
        CFIndex len = CFAttributedStringGetLength(_attributed);
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(_attributed, i, kCTRunDelegateAttributeName, &eff);
            if (_EdenCTRunDelegateIsDelegate(v)) {
                const CTRunDelegateCallbacks *cb = _EdenCTRunDelegateCallbacks((CTRunDelegateRef)v);
                void *refCon = CTRunDelegateGetRefCon((CTRunDelegateRef)v);
                if (cb && cb->getAscent) { CGFloat a = cb->getAscent(refCon); if (a > _ascent) _ascent = a; }
                if (cb && cb->getDescent) { CGFloat d = cb->getDescent(refCon); if (d > _descent) _descent = d; }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(_attributed, i, kCTRubyAnnotationAttributeName, &eff);
            if (_EdenCTRubyAnnotationIsRuby(v)) {
                CTRubyAnnotationRef ruby = (CTRubyAnnotationRef)v;
                CGFloat h = _EdenRubyLineHeight(self, ruby);
                if (CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionBefore)) _ascent += h;
                if (CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionAfter)) _descent += h;
                /* Inter-character annotations sit beside the base text and
                   widen the line by the ruby font's box width; inline ones
                   widen it by the annotation advance (host probe:
                   inter-character width ignores the annotation text). */
                CFStringRef side = CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionInterCharacter);
                if (side && CFStringGetLength(side) > 0) {
                    CTFontRef rubyFont = _EdenRubyFontCreate(self, ruby);
                    if (rubyFont) {
                        _width += _EdenRubyFontBoxWidth(rubyFont);
                        CFRelease(rubyFont);
                    }
                }
                CFStringRef inlineAnn = CTRubyAnnotationGetTextForPosition(ruby, kCTRubyPositionInline);
                if (inlineAnn && CFStringGetLength(inlineAnn) > 0) {
                    CTFontRef rubyFont = _EdenRubyFontCreate(self, ruby);
                    if (rubyFont) {
                        _width += _EdenMeasureString((NSString *)inlineAnn, rubyFont, NULL);
                        CFRelease(rubyFont);
                    }
                }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
        _run->_ascent = _ascent;
        _run->_descent = _descent;
        _run->_leading = _leading;
    }
    /* kCTBaselineOffsetAttributeName shifts the glyph origins and the
       typographic bounds but not CTLineGetBoundsWithOptions (host-measured),
       so the bounds keep the pre-shift metrics. */
    _boundsAscent = _ascent;
    _boundsDescent = _descent;
    if (_attributed) {
        BOOL shifted = NO;
        CGFloat maxA = 0, maxD = 0;
        for (NSUInteger i = 0; i < count; i++) {
            CGFloat o = _EdenBaselineOffset(self, i);
            if (o != 0) shifted = YES;
            CTFontRef font = _EdenFontAt(self, (CFIndex)i);
            if (font == NULL) font = _font;
            CGFloat a = (font ? CTFontGetAscent(font) : 0) + o;
            CGFloat d = (font ? CTFontGetDescent(font) : 0) - o;
            if (a > maxA) maxA = a;
            if (d > maxD) maxD = d;
        }
        /* A shifted character's descent can be smaller than the font's, so
           the shifted metrics replace the unshifted ones instead of merging. */
        if (shifted) { _ascent = maxA; _descent = maxD; }
    }
    if (n > 0 && glyphs && adv) {
        _EdenBuildRuns(self, glyphs, adv, offs, clusters, attached, n);
    } else {
        _runs = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    }
    free(chars); free(glyphs); free(adv); free(offs); free(clusters); free(charAdv); free(attached); free(charNom);
}
@end

CFAttributedStringRef _EdenCFAttributedStringSubstring(CFAttributedStringRef string, CFRange range) {
    if (string == NULL) return NULL;
    CFIndex length = CFAttributedStringGetLength(string);
    if (range.location < 0) range.location = 0;
    if (range.location > length) range.location = length;
    if (range.length < 0 || range.location + range.length > length)
        range.length = length - range.location;
    CFStringRef full = CFAttributedStringGetString(string);
    NSMutableAttributedString *result = [[NSMutableAttributedString alloc] initWithString:@""];
    /* Eden CF headers lack CFAttributedStringGetAttributesAtIndex; probe
       the standard CT attribute keys instead (all documented names). */
    CFStringRef attrKeys[] = {
        kCTFontAttributeName, kCTForegroundColorAttributeName, kCTBackgroundColorAttributeName,
        kCTKernAttributeName, kCTLigatureAttributeName, kCTParagraphStyleAttributeName,
        kCTUnderlineStyleAttributeName, kCTUnderlineColorAttributeName, kCTStrokeWidthAttributeName,
        kCTStrokeColorAttributeName, kCTSuperscriptAttributeName, kCTGlyphInfoAttributeName,
        kCTRunDelegateAttributeName, kCTLanguageAttributeName, kCTBaselineOffsetAttributeName,
        kCTWritingDirectionAttributeName, kCTCharacterShapeAttributeName, kCTBaselineClassAttributeName,
        kCTTabColumnTerminatorsAttributeName,
    };
    NSUInteger keyCount = sizeof(attrKeys) / sizeof(attrKeys[0]);
    CFIndex loc = range.location;
    CFIndex end = range.location + range.length;
    while (loc < end) {
        NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
        CFIndex runEnd = end;
        for (NSUInteger i = 0; i < keyCount; i++) {
            CFRange effective = CFRangeMake(loc, 0);
            CFTypeRef value = CFAttributedStringGetAttribute(string, loc, attrKeys[i], &effective);
            if (value != NULL) {
                [attrs setObject:(id)value forKey:(id)attrKeys[i]];
                if (effective.length > 0 && effective.location + effective.length < runEnd)
                    runEnd = effective.location + effective.length;
            }
        }
        if (runEnd <= loc) runEnd = loc + 1;
        CFStringRef piece = CFStringCreateWithSubstring(NULL, full, CFRangeMake(loc, runEnd - loc));
        if (piece == NULL) break;
        NSAttributedString *part = [[NSAttributedString alloc] initWithString:(NSString *)piece attributes:attrs];
        CFRelease(piece);
        [result appendAttributedString:part];
        [part release];
        loc = runEnd;
    }
    CFRetain(result);
    [result release];
    return (CFAttributedStringRef)result;
}

static _EdenCTLine *_EdenCTLineAlloc(CFAttributedStringRef attributed);

CFTypeRef _EdenCTLineCreateWithAttributedStringRange(CFAttributedStringRef string, CFRange range) {
    if (string == NULL) return NULL;
    CFIndex length = CFAttributedStringGetLength(string);
    if (range.location < 0) range.location = 0;
    if (range.length <= 0 || range.location + range.length > length)
        range.length = length - range.location;
    CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(string, range);
    if (sub == NULL) return NULL;
    _EdenCTLine *line = _EdenCTLineAlloc(sub);
    CFRelease(sub);
    if (line) {
        line->_offset = range.location;
        line->_rangeLength = range.length;
        CFStringRef raw = CFAttributedStringGetString(string);
        if (raw) {
            line->_context = (CFStringRef)CFRetain(raw);
            line->_contextOffset = range.location;
        }
        [line measure];
    }
    return line;
}

static _EdenCTLine *_EdenCTLineAlloc(CFAttributedStringRef attributed) {
    if (attributed == NULL) return NULL;
    _EdenCTLine *line = [[_EdenCTLine alloc] init];
    line->_rangeLength = -1;
    line->_attributed = (CFAttributedStringRef)CFRetain(attributed);
    CFStringRef raw = CFAttributedStringGetString(attributed);
    line->_string = raw ? [(NSString *)raw copy] : [@"" copy];
    id fontObj = nil, colorObj = nil;
    if (CFAttributedStringGetLength(attributed) > 0) {
        fontObj = (id)CFAttributedStringGetAttribute(attributed, 0, kCTFontAttributeName, NULL);
        colorObj = (id)CFAttributedStringGetAttribute(attributed, 0, kCTForegroundColorAttributeName, NULL);
    }
    if (fontObj) line->_font = (CTFontRef)[(id)fontObj retain];
    else if (CFAttributedStringGetLength(attributed) > 0) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTLineCreateWithAttributedString no CTFont attr, using Helvetica 12\n"); }
        line->_font = CTFontCreateWithName((CFStringRef)@"Helvetica", 12, NULL);
    }
    if (colorObj) line->_color = (CGColorRef)CFRetain(colorObj);
    line->_run = [[_EdenCTRun alloc] init];
    line->_run->_range = CFRangeMake(0, (CFIndex)[line->_string length]);
    line->_run->_font = line->_font ? (CTFontRef)[(id)line->_font retain] : NULL;
    line->_run->_color = line->_color ? (CGColorRef)CGColorRetain(line->_color) : NULL;
    line->_run->_attributed = line->_attributed ? (CFAttributedStringRef)CFRetain(line->_attributed) : NULL;
    return line;
}

CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef attributed) {
    _EdenCTLine *line = _EdenCTLineAlloc(attributed);
    if (line == NULL) return NULL;
    [line measure];
    return (CTLineRef)line;
}

CGFloat CTLineGetTypographicBounds(CTLineRef lineRef, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    if (ascent) *ascent = line->_ascent;
    if (descent) *descent = line->_descent;
    if (leading) *leading = line->_leading;
    return line->_width;
}

void CTLineDraw(CTLineRef lineRef, CGContextRef ctx) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !ctx || !line->_font) return;
    CFIndex runCount = line->_runs ? CFArrayGetCount(line->_runs) : 0;
    if (runCount <= 0) {
        _EdenCTRun *run = line->_run;
        NSUInteger n = run ? run->_glyphCount : 0;
        if (n == 0 || run->_glyphs == NULL || run->_advances == NULL) return;
        CGContextSaveGState(ctx);
        if (line->_color) CGContextSetFillColorWithColor(ctx, line->_color);
        CGFontRef cgFont = [(KTFont *)line->_font cgFont];
        if (cgFont) CGContextSetFont(ctx, cgFont);
        CGContextSetFontSize(ctx, CTFontGetSize(line->_font));
        CGContextShowGlyphsWithAdvances(ctx, run->_glyphs, run->_advances, (unsigned)n);
    } else {
        CGContextSaveGState(ctx);
        CGPoint basePos = CGContextGetTextPosition(ctx);
        for (CFIndex ri = 0; ri < runCount; ri++) {
            _EdenCTRun *run = (_EdenCTRun *)CFArrayGetValueAtIndex(line->_runs, ri);
            if (run == NULL || run->_glyphCount == 0 || run->_glyphs == NULL || run->_advances == NULL) continue;
            CTFontRef rf = run->_font ? run->_font : line->_font;
            CGColorRef rc = run->_color ? run->_color : line->_color;
            if (rc) CGContextSetFillColorWithColor(ctx, rc);
            CGFontRef cgFont = [(KTFont *)rf cgFont];
            if (cgFont) CGContextSetFont(ctx, cgFont);
            CGContextSetFontSize(ctx, CTFontGetSize(rf));
            CGContextSetTextPosition(ctx, basePos.x + run->_originX, basePos.y);
            CGContextShowGlyphsWithAdvances(ctx, run->_glyphs, run->_advances, (unsigned)run->_glyphCount);
        }
    }
    /* Ruby annotations are drawn above (before) or below (after) the base
       line, centered over their base range. */
    if (line->_attributed) {
        CFIndex len = CFAttributedStringGetLength(line->_attributed);
        for (CFIndex i = 0; i < len; ) {
            CFRange eff = CFRangeMake(i, 1);
            CFTypeRef v = CFAttributedStringGetAttribute(line->_attributed, i, kCTRubyAnnotationAttributeName, &eff);
            if (_EdenCTRubyAnnotationIsRuby(v)) {
                CTRubyAnnotationRef ruby = (CTRubyAnnotationRef)v;
                CGFloat start = CTLineGetOffsetForStringIndex(lineRef, eff.location, NULL);
                CGFloat end = CTLineGetOffsetForStringIndex(lineRef, eff.location + eff.length, NULL);
                if (end < start) { CGFloat t = start; start = end; end = t; }
                for (unsigned pos = kCTRubyPositionBefore; pos <= kCTRubyPositionAfter; pos++) {
                    CFStringRef text = CTRubyAnnotationGetTextForPosition(ruby, (CTRubyPosition)pos);
                    if (text == NULL) continue;
                    CFDictionaryRef attrs = _EdenCTRubyAnnotationGetAttributes(ruby);
                    CTFontRef rubyFont = line->_font;
                    if (attrs) {
                        CFTypeRef f = CFDictionaryGetValue(attrs, kCTFontAttributeName);
                        if (_EdenCTFontIsFont(f)) rubyFont = (CTFontRef)f;
                    }
                    if (rubyFont == line->_font)
                        rubyFont = CTFontCreateCopyWithAttributes(line->_font,
                            CTFontGetSize(line->_font) * CTRubyAnnotationGetSizeFactor(ruby), NULL, NULL);
                    CGFloat rubyW = _EdenMeasureString((NSString *)text, rubyFont, line->_color);
                    CGFloat x = start + ((end - start) - rubyW) / 2;
                    CGFloat y = (pos == kCTRubyPositionBefore)
                        ? CTFontGetAscent(line->_font) + CTFontGetDescent(rubyFont)
                        : -CTFontGetDescent(line->_font) - CTFontGetAscent(rubyFont);
                    CGContextSaveGState(ctx);
                    CGContextTranslateCTM(ctx, x, y);
                    CFAttributedStringRef ras = _EdenAttrString((NSString *)text, rubyFont, line->_color);
                    if (ras) {
                        CTLineRef rline = CTLineCreateWithAttributedString(ras);
                        if (rline) { CTLineDraw(rline, ctx); CFRelease(rline); }
                        CFRelease(ras);
                    }
                    CGContextRestoreGState(ctx);
                    if (rubyFont != line->_font) CFRelease(rubyFont);
                }
            }
            CFIndex next = eff.location + eff.length;
            i = next > i ? next : i + 1;
        }
    }
    CGContextRestoreGState(ctx);
}

CFRange CTLineGetStringRange(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return CFRangeMake(0, 0);
    return CFRangeMake(line->_offset, line->_rangeLength >= 0 ? line->_rangeLength : (CFIndex)[line->_string length]);
}

size_t CTLineGetRunCount(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !line->_runs) return 0;
    return (size_t)CFArrayGetCount(line->_runs);
}

CFIndex CTLineGetGlyphCount(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return (line && line->_run) ? (CFIndex)line->_run->_glyphCount : 0;
}

CFArrayRef CTLineGetGlyphRuns(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return line ? line->_runs : NULL;
}

double CTLineGetTrailingWhitespaceWidth(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    return line ? (double)line->_trailingWhitespace : 0;
}

/* Union of the per-run image bounds; each run measures its glyphs with its
   own font, and run positions are already line-absolute. */
static CGRect _EdenLineImageBounds(_EdenCTLine *line, CGContextRef ctx) {
    CFIndex n = line->_runs ? CFArrayGetCount(line->_runs) : 0;
    CGRect u = CGRectNull;
    for (CFIndex i = 0; i < n; i++) {
        CGRect r = CTRunGetImageBounds((CTRunRef)CFArrayGetValueAtIndex(line->_runs, i), ctx, CFRangeMake(0, 0));
        if (CGRectIsNull(r)) continue;
        u = CGRectIsNull(u) ? r : CGRectUnion(u, r);
    }
    if (CGRectIsNull(u)) return CGRectZero;
    return u;
}

CGRect CTLineGetImageBounds(CTLineRef lineRef, CGContextRef ctx) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return CGRectNull;
    if (!line->_run || line->_run->_glyphCount == 0) return CGRectZero;
    return _EdenLineImageBounds(line, ctx);
}

CGRect CTLineGetBoundsWithOptions(CTLineRef lineRef, CTLineBoundsOptions options) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return CGRectNull;
    /* Host probe: kCTLineBoundsUseOpticalBounds wins over
       kCTLineBoundsUseGlyphPathBounds when both are set (31 and 63 return the
       typographic/language-extent box, not the image bounds). */
    if ((options & kCTLineBoundsUseGlyphPathBounds) && !(options & kCTLineBoundsUseOpticalBounds)) {
        if (!line->_run || line->_run->_glyphCount == 0) return CGRectZero;
        return _EdenLineImageBounds(line, NULL);
    }
    if ((options & kCTLineBoundsUseOpticalBounds) && line->_font &&
        [(KTFont *)line->_font hasOpticalBounds] && line->_run && line->_run->_glyphCount > 0) {
        /* Host probe (tools/tests/F122-probe): a font without optical bounds
           falls back to the typographic bounds, so this path only runs when
           the font carries them. */
        CGRect unionRect = CGRectNull;
        CFIndex n = line->_run->_glyphCount;
        CGRect *rects = malloc((size_t)n * sizeof(CGRect));
        if (rects) {
            CTFontGetOpticalBoundsForGlyphs(line->_font, line->_run->_glyphs, rects, n, 0);
            for (CFIndex i = 0; i < n; i++) {
                CGFloat x = line->_run->_positions ? line->_run->_positions[i].x : 0;
                CGFloat y = line->_run->_positions ? line->_run->_positions[i].y : 0;
                CGRect r = CGRectOffset(rects[i], x, y);
                unionRect = CGRectIsNull(unionRect) ? r : CGRectUnion(unionRect, r);
            }
            free(rects);
        }
        if (!CGRectIsNull(unionRect)) return unionRect;
    }
    CGFloat leading = (options & kCTLineBoundsExcludeTypographicLeading) ? 0 : line->_leading;
    CGFloat width = line->_width;
    /* Host probe: with no optical bounds the fallback is the typographic
       bounds without the trailing whitespace width, and without the tracking
       of the last visible glyph (the visible extent ends at its ink, so a
       kCTKernAttributeName value added after it is padding, not width). */
    if (options & kCTLineBoundsUseOpticalBounds) {
        width -= line->_trailingWhitespace;
        NSUInteger last = [line->_string length];
        while (last > 0) {
            unichar c = [line->_string characterAtIndex:last - 1];
            if (c != ' ' && c != '\t') break;
            last--;
        }
        double kern = 0;
        if (last > 0 && _EdenKernValue(line, last - 1, &kern)) width -= (CGFloat)kern;
    }
    CGRect rect = CGRectMake(0, -line->_boundsDescent, width, line->_boundsAscent + line->_boundsDescent + leading);
    /* Host-measured: the typographic box grows with the glyph origins' vertical
       offsets (marks): ascent by the topmost +y, descent by the lowest -y. A
       baseline offset is not part of this box, so it is taken back out. */
    if (line->_run && line->_run->_positions) {
        CGFloat minY = 0, maxY = 0;
        for (NSUInteger i = 0; i < line->_run->_glyphCount; i++) {
            CGFloat y = line->_run->_positions[i].y;
            if (line->_attributed && line->_run->_indices)
                y -= _EdenBaselineOffset(line, (NSUInteger)line->_run->_indices[i]);
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
        rect.origin.y += minY;
        rect.size.height += maxY - minY;
    }
    if (options & kCTLineBoundsIncludeLanguageExtents) {
        /* Host-measured padding around the typographic bounds (constant per
           point of size for every font tested): left 0.186524, right 0.112001,
           below 0.282064, above 0.142579 (host %.9f probe at sizes 10/17/20/30,
           F154 exp). Apple derives these from internal per-language sample
           letters, which are not public. */
        CGFloat size = line->_font ? CTFontGetSize(line->_font) : 0;
        CGFloat left = 0.186524 * size, right = 0.112001 * size;
        CGFloat below = 0.282064 * size, above = 0.142579 * size;
        CGFloat baseAsc = line->_font ? CTFontGetAscent(line->_font) : 0;
        CGFloat baseDesc = line->_font ? CTFontGetDescent(line->_font) : 0;
        CGFloat top = line->_boundsAscent > baseAsc + above ? line->_boundsAscent : baseAsc + above;
        rect = CGRectMake(-left, -(baseDesc + below), line->_width + left + right,
            top + baseDesc + below);
    }
    return rect;
}

CTRunRef CTLineGetRunWithGlyphIndex(CTLineRef lineRef, size_t glyphIndex) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !line->_runs) return NULL;
    size_t base = 0;
    CFIndex count = CFArrayGetCount(line->_runs);
    for (CFIndex i = 0; i < count; i++) {
        _EdenCTRun *run = (_EdenCTRun *)CFArrayGetValueAtIndex(line->_runs, i);
        if (glyphIndex < base + run->_glyphCount) return (CTRunRef)CFRetain(run);
        base += run->_glyphCount;
    }
    return NULL;
}

double CTLineGetPenOffsetForFlush(CTLineRef lineRef, CGFloat flushFactor, double flushWidth) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    if (flushFactor < 0) flushFactor = 0;
    if (flushFactor > 1) flushFactor = 1;
    /* Host probe: trailing whitespace does not count as line width here, and
       a flush width below the line width gives 0, never a negative offset. */
    double offset = flushFactor * (flushWidth - (line->_width - line->_trailingWhitespace));
    return offset > 0 ? offset : 0;
}

CFTypeID CTLineGetTypeID(void) { return (CFTypeID)11; }
CTLineRef CTLineRetain(CTLineRef line) { return line ? (CTLineRef)CFRetain(line) : NULL; }
void CTLineRelease(CTLineRef line) { if (line) CFRelease(line); }

size_t CTRunGetGlyphCount(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_glyphCount : 0;
}
CTFontRef CTRunGetFont(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_font : NULL;
}
CFRange CTRunGetStringRange(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_range : CFRangeMake(0, 0);
}
CFDictionaryRef CTRunGetAttributes(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run) return NULL;
    if (run->_attributes) return run->_attributes;
    /* Host: a run carries every attribute in effect at its start, with the
       font resolved for the run (fallback included). */
    CFDictionaryRef src = run->_attributed ? CFAttributedStringGetAttributes(run->_attributed, run->_range.location, NULL) : NULL;
    CFMutableDictionaryRef attrs = src ? CFDictionaryCreateMutableCopy(NULL, 0, src)
                                       : CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (attrs == NULL) return NULL;
    if (run->_font) CFDictionarySetValue(attrs, kCTFontAttributeName, run->_font);
    run->_attributes = attrs;
    return attrs;
}
CTRunRef CTRunRetain(CTRunRef run) { return run ? (CTRunRef)CFRetain(run) : NULL; }
void CTRunRelease(CTRunRef run) { if (run) CFRelease(run); }

CFTypeID CTRunGetTypeID(void) { return (CFTypeID)14; }

CTRunStatus CTRunGetStatus(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return run ? run->_status : kCTRunStatusNoStatus;
}

static void _EdenRunRange(CTRunRef runRef, CFRange range, CFRange *resolved) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    *resolved = range;
    if (resolved->location == 0 && resolved->length == 0 && run && run->_glyphCount > 0)
        resolved->length = (CFIndex)run->_glyphCount;
    if (resolved->location < 0 || resolved->length < 0) { resolved->location = 0; resolved->length = 0; }
}

void CTRunGetGlyphs(CTRunRef runRef, CFRange range, CGGlyph *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_glyphs) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_glyphs[r.location + i];
}

void CTRunGetPositions(CTRunRef runRef, CFRange range, CGPoint *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_positions) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_positions[r.location + i];
}

/* Public advances are the deltas between successive glyph origins, so a mark
   whose origin moved away from the pen shows a negative or inflated advance
   (host-measured: they always sum to the run width). A subrange read keeps
   those deltas for every glyph but its last, which spans to the origin of the
   next non-attached glyph (or the run end): host probe out/F156/slice-diag2,
   truncated "A◌́Q◌̧V" runs, e.g. start (0,1)=12.4263 across Q+cedilla and
   (1,1)=8.9524 from the cedilla to V, end (1,1)=12.4263 Q to run end. */
void CTRunGetAdvances(CTRunRef runRef, CFRange range, CGSize *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_publicAdvances) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_publicAdvances[r.location + i];
    if (r.length == 0 || run->_positions == NULL) return;
    CFIndex last = r.location + r.length - 1;
    if ((NSUInteger)last >= run->_glyphCount) return;
    CFIndex j = last + 1;
    while (j < (CFIndex)run->_glyphCount && run->_attached && run->_attached[j]) j++;
    CGFloat end = j < (CFIndex)run->_glyphCount
        ? run->_positions[j].x
        : run->_positions[run->_glyphCount - 1].x + run->_publicAdvances[run->_glyphCount - 1].width;
    buffer[r.length - 1] = CGSizeMake(end - run->_positions[last].x, 0);
}

void CTRunGetStringIndices(CTRunRef runRef, CFRange range, CFIndex *buffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !buffer || !run->_indices) return;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
        buffer[i] = run->_indices[r.location + i];
}

/* Host probes (F64 runptr, F154 ptrtest/exp2): the direct-pointer accessors
   return NULL for glyphs/positions/indices on a run whose glyphs fewer than
   its string range (a ligature merged characters), and CTRunGetAdvancesPtr
   returns NULL for every shaped run tested (advances are derived from the
   positions on copy-out). */
static int _EdenRunPtrsValid(_EdenCTRun *run) {
    return run && !(run->_range.length > 0 && run->_glyphCount < (NSUInteger)run->_range.length);
}

const CGGlyph *CTRunGetGlyphsPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return _EdenRunPtrsValid(run) ? run->_glyphs : NULL;
}

const CGPoint *CTRunGetPositionsPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return _EdenRunPtrsValid(run) ? run->_positions : NULL;
}

const CGSize *CTRunGetAdvancesPtr(CTRunRef runRef) {
    (void)runRef;
    return NULL;
}

const CFIndex *CTRunGetStringIndicesPtr(CTRunRef runRef) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    return _EdenRunPtrsValid(run) ? run->_indices : NULL;
}

double CTRunGetTypographicBounds(CTRunRef runRef, CFRange range, CGFloat *ascent, CGFloat *descent, CGFloat *leading) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run) return 0;
    CFRange r;
    _EdenRunRange(runRef, range, &r);
    if (ascent) *ascent = run->_ascent;
    if (descent) *descent = run->_descent;
    if (leading) *leading = run->_leading;
    double width = 0;
    if (run->_advances)
        for (CFIndex i = 0; i < r.length && (NSUInteger)(r.location + i) < run->_glyphCount; i++)
            width += run->_advances[r.location + i].width;
    return width;
}

CGRect CTRunGetImageBounds(CTRunRef runRef, CGContextRef ctx, CFRange range) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    (void)ctx;
    if (!run || !run->_glyphs || !run->_positions || !run->_font) return CGRectNull;
    CGFloat size = CTFontGetSize(run->_font);
    CGFloat upem = CTFontGetUnitsPerEm(run->_font);
    if (upem <= 0) return CGRectNull;
    if (range.location == 0 && range.length == 0) range.length = (CFIndex)run->_glyphCount;
    double minx = 0, miny = 0, maxx = 0, maxy = 0;
    BOOL any = NO;
    for (CFIndex i = 0; i < range.length && (NSUInteger)(range.location + i) < run->_glyphCount; i++) {
        CGRect g = [(KTFont *)run->_font inkBoundsForGlyph:run->_glyphs[range.location + i]];
        if (CGRectIsEmpty(g)) continue;
        double x0 = run->_positions[range.location + i].x + g.origin.x * size / upem;
        double y0 = run->_positions[range.location + i].y + g.origin.y * size / upem;
        double x1 = x0 + g.size.width * size / upem;
        double y1 = y0 + g.size.height * size / upem;
        if (!any) { minx = x0; miny = y0; maxx = x1; maxy = y1; any = YES; }
        else {
            if (x0 < minx) minx = x0;
            if (y0 < miny) miny = y0;
            if (x1 > maxx) maxx = x1;
            if (y1 > maxy) maxy = y1;
        }
    }
    if (!any) return CGRectNull;
    return CGRectMake(minx, miny, maxx - minx, maxy - miny);
}

CGAffineTransform CTRunGetTextMatrix(CTRunRef runRef) {
    (void)runRef;
    return CGAffineTransformIdentity;
}

/* SDK CTRun.h: a range length of 0 continues from the start index to the
   end of the run. */
static void _EdenRunRangeFromStart(CTRunRef runRef, CFRange range, CFRange *resolved) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    *resolved = range;
    if (run == NULL) { resolved->location = 0; resolved->length = 0; return; }
    if (resolved->location < 0) resolved->location = 0;
    if ((NSUInteger)resolved->location > run->_glyphCount) resolved->location = (CFIndex)run->_glyphCount;
    if (resolved->length == 0) resolved->length = (CFIndex)run->_glyphCount - resolved->location;
    if (resolved->length < 0) resolved->length = 0;
    if (resolved->location + resolved->length > (CFIndex)run->_glyphCount)
        resolved->length = (CFIndex)run->_glyphCount - resolved->location;
}

void CTRunGetBaseAdvancesAndOrigins(CTRunRef runRef, CFRange range, CGSize *advancesBuffer, CGPoint *originsBuffer) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run) return;
    CFRange r;
    _EdenRunRangeFromStart(runRef, range, &r);
    /* Base advances precede the range too: origins are displacements from
       the position those advances reach, counted from the run's pen start in
       line coordinates (host-measured: the second run of a line reports 0,0
       origins, not its 40.97 line offset). */
    CGFloat prefix = run->_originX;
    if (run->_advances)
        for (CFIndex i = 0; i < r.location && (NSUInteger)i < run->_glyphCount; i++)
            prefix += run->_advances[i].width;
    for (CFIndex i = 0; i < r.length; i++) {
        NSUInteger idx = (NSUInteger)(r.location + i);
        if (advancesBuffer && run->_advances) advancesBuffer[i] = run->_advances[idx];
        else if (advancesBuffer) advancesBuffer[i] = CGSizeZero;
        if (originsBuffer) {
            CGPoint origin = CGPointZero;
            if (run->_positions) {
                origin.x = run->_positions[idx].x - prefix;
                origin.y = run->_positions[idx].y;
                /* The baseline shift moves the glyphs, not the pen origin
                   (host probe bl+/bl-: base origins stay at y=0). */
                if (run->_attributed && run->_indices)
                    origin.y -= _EdenBaselineOffsetOf(run->_attributed, (NSUInteger)run->_indices[idx]);
            }
            originsBuffer[i] = origin;
        }
        if (run->_advances) prefix += run->_advances[idx].width;
    }
}

void CTRunDraw(CTRunRef runRef, CGContextRef ctx, CFRange range) {
    _EdenCTRun *run = (_EdenCTRun *)runRef;
    if (!run || !ctx || !run->_glyphs || !run->_publicAdvances || !run->_font) return;
    CFRange r;
    _EdenRunRangeFromStart(runRef, range, &r);
    if (r.length <= 0) return;
    CGContextSaveGState(ctx);
    if (run->_color) CGContextSetFillColorWithColor(ctx, run->_color);
    CGFontRef cgFont = [(KTFont *)run->_font cgFont];
    if (cgFont) CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, CTFontGetSize(run->_font));
    if (run->_positions && r.location > 0)
        CGContextTranslateCTM(ctx, run->_positions[r.location].x, run->_positions[r.location].y);
    CGContextShowGlyphsWithAdvances(ctx, run->_glyphs + r.location, run->_publicAdvances + r.location, (unsigned)r.length);
    CGContextRestoreGState(ctx);
}

/* ---- single-line geometry ---- */

static void _EdenLineGlyphs(_EdenCTLine *line, unichar **charsOut, CGGlyph **glyphsOut, CGSize **advOut,
                            unsigned **clustersOut, NSUInteger *nOut, CGSize **charAdvOut, CGSize **charNomOut) {
    CGPoint *offs = NULL;
    unsigned char *attached = NULL;
    _EdenAdvancesForLine(line, charsOut, glyphsOut, advOut, &offs, clustersOut, nOut, charAdvOut, &attached, charNomOut);
    free(offs);
    free(attached);
}

static int _EdenCharIsMark(_EdenCTLine *line, unichar *chars, NSUInteger i) {
    CTFontRef f = _EdenFontAt(line, (CFIndex)i);
    if (f == NULL) f = line->_font;
    if (f == NULL || chars == NULL) return 0;
    unichar c = chars[i];
    CGGlyph cg = 0;
    [(KTFont *)f getGlyphs:&cg forCharacters:&c length:1];
    return KTGlyphIsMark([(KTFont *)f cgFont], cg);
}

static int _EdenGlyphIsMark(_EdenCTLine *line, CGGlyph *glyphs, unsigned *clusters, NSUInteger g) {
    if (glyphs == NULL || clusters == NULL) return 0;
    CTFontRef f = _EdenFontAt(line, (CFIndex)clusters[g]);
    if (f == NULL) f = line->_font;
    if (f == NULL) return 0;
    return KTGlyphIsMark([(KTFont *)f cgFont], glyphs[g]);
}

/* Nominal advance of the characters one glyph covers: the pre-GSUB character
   advances, combining marks counting 0 (host-measured caret model). */
static CGFloat _EdenClusterNominal(_EdenCTLine *line, unichar *chars, CGSize *charNom, unsigned *clusters,
                                   NSUInteger n, NSUInteger charCount, NSUInteger g) {
    if (charNom == NULL || clusters == NULL || g >= n) return 0;
    NSUInteger c0 = clusters[g];
    NSUInteger c1 = (g + 1 < n) ? clusters[g + 1] : charCount;
    CGFloat sum = 0;
    for (NSUInteger c = c0; c < c1 && c < charCount; c++)
        if (!_EdenCharIsMark(line, chars, c)) sum += charNom[c].width;
    return sum;
}

/* Caret midpoint between a glyph's shaped end and its unkerned end. A run
   delegate's advance is its declared width, not a kerning delta of the font
   advance, so the host puts the caret exactly at its edges (host probe dg:
   2T=39.9551, the delegate end, no midpoint). */
static CGFloat _EdenCaretMidpoint(_EdenCTLine *line, unichar *chars, CGSize *charNom, unsigned *clusters,
                                  NSUInteger n, NSUInteger charCount, NSUInteger g, CGSize *adv) {
    if (g >= n) return 0;
    /* A tab's advance is layout, not a kerning delta: the host puts the caret
       exactly at its glyph edge (host probe: off after a tab = tab position +
       advance). */
    if (chars && clusters && clusters[g] < charCount && chars[clusters[g]] == '\t') return 0;
    CGFloat nominal = _EdenClusterNominal(line, chars, charNom, clusters, n, charCount, g);
    if (line->_attributed) {
        CFTypeRef d = CFAttributedStringGetAttribute(line->_attributed, (CFIndex)clusters[g], kCTRunDelegateAttributeName, NULL);
        if (_EdenCTRunDelegateIsDelegate(d)) nominal = adv[g].width;
    }
    return (nominal - adv[g].width) / 2;
}

CGFloat CTLineGetOffsetForStringIndex(CTLineRef lineRef, CFIndex charIndex, CGFloat *secondaryOffset) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; unsigned *clusters; NSUInteger n; CGSize *charAdv; CGSize *charNom;
    _EdenLineGlyphs(line, &chars, &glyphs, &adv, &clusters, &n, &charAdv, &charNom);
    NSUInteger charCount = [line->_string length];
    if (charIndex < 0) charIndex = 0;
    if ((NSUInteger)charIndex > charCount) charIndex = (CFIndex)charCount;
    NSUInteger s = (NSUInteger)charIndex;
    CGFloat off = 0;
    CGFloat total = 0;
    for (NSUInteger g = 0; g < n; g++) total += adv ? adv[g].width : 0;
    /* Host-measured caret model: past the end the caret is at the line width.
       A combining mark has no caret of its own: it takes the start of the next
       non-mark glyph (0 when none follows). Any other character at a glyph's
       start sits halfway between the glyph's position and where the previous
       glyph would end unkerned. Inside a multi-character cluster the host
       spreads the glyph's advance evenly over its characters. */
    if (s >= charCount || n == 0) {
        off = total;
    } else if (_EdenCharIsMark(line, chars, s)) {
        NSUInteger t = n;
        for (NSUInteger g = 0; g < n; g++)
            if (clusters[g] >= s && !_EdenGlyphIsMark(line, glyphs, clusters, g)) { t = g; break; }
        if (t < n) {
            for (NSUInteger g = 0; g < t; g++) off += adv[g].width;
            if (t > 0) off += _EdenCaretMidpoint(line, chars, charNom, clusters, n, charCount, t - 1, adv);
        }
    } else {
        NSUInteger g = n;
        for (NSUInteger i = 0; i < n; i++) { if (clusters[i] <= s) g = i; else break; }
        if (g < n) {
            for (NSUInteger i = 0; i < g; i++) off += adv[i].width;
            NSUInteger c0 = clusters[g];
            NSUInteger c1 = (g + 1 < n) ? clusters[g + 1] : charCount;
            if (c1 <= c0) c1 = c0 + 1;
            if (s > c0) off += adv[g].width * (CGFloat)(s - c0) / (CGFloat)(c1 - c0);
            else if (g > 0) off += _EdenCaretMidpoint(line, chars, charNom, clusters, n, charCount, g - 1, adv);
        }
    }
    /* An RTL line is laid out from the right edge: the caret offset of a
       string index is the line width minus the logical prefix. */
    if (_EdenStringIsRightToLeft(line->_string)) off = line->_width - off;
    if (secondaryOffset) *secondaryOffset = off;
    free(chars); free(glyphs); free(adv); free(clusters); free(charAdv); free(charNom);
    return off;
}

#if defined(__BLOCKS__)
void CTLineEnumerateCaretOffsets(CTLineRef lineRef, void (^block)(double offset, CFIndex charIndex, bool leadingEdge, bool *stop)) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line || !block || !line->_string) return;
    CFIndex len = (CFIndex)[line->_string length];
    BOOL stop = NO;
    for (CFIndex i = 0; i < len && !stop; i++) {
        block((double)CTLineGetOffsetForStringIndex(lineRef, i, NULL), i, true, &stop);
        if (stop) break;
        block((double)CTLineGetOffsetForStringIndex(lineRef, i + 1, NULL), i, false, &stop);
    }
}
#endif

CFIndex CTLineGetStringIndexForPosition(CTLineRef lineRef, CGPoint position) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (!line) return 0;
    unichar *chars; CGGlyph *glyphs; CGSize *adv; unsigned *clusters; NSUInteger n; CGSize *charAdv; CGSize *charNom;
    _EdenLineGlyphs(line, &chars, &glyphs, &adv, &clusters, &n, &charAdv, &charNom);
    CGFloat x = 0;
    CFIndex result = (CFIndex)[line->_string length];
    for (NSUInteger i = 0; i < n && adv; i++) {
        CGFloat w = adv[i].width;
        if (w > 0 && position.x < x + w / 2) { result = (CFIndex)clusters[i]; break; }
        x += w;
    }
    free(chars); free(glyphs); free(adv); free(clusters); free(charAdv); free(charNom);
    return line->_offset + result;
}

static CFAttributedStringRef _EdenAttrString(NSString *str, CTFontRef font, CGColorRef color) {
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (font) CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (color) CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, color);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, (CFStringRef)str, attrs);
    CFRelease(attrs);
    return as;
}

static CGFloat _EdenMeasureString(NSString *str, CTFontRef font, CGColorRef color) {
    CFAttributedStringRef as = _EdenAttrString(str, font, color);
    if (!as) return 0;
    CTLineRef l = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    if (!l) return 0;
    CGFloat w = CTLineGetTypographicBounds(l, NULL, NULL, NULL);
    CFRelease(l);
    return w;
}

static NSString *_EdenTrimEnd(NSString *s) {
    NSUInteger n = [s length];
    while (n > 0) {
        unichar c = [s characterAtIndex:n - 1];
        if (c != ' ' && c != '\t') break;
        n--;
    }
    return [s substringToIndex:n];
}

static NSString *_EdenTrimStart(NSString *s) {
    NSUInteger n = [s length], i = 0;
    while (i < n) {
        unichar c = [s characterAtIndex:i];
        if (c != ' ' && c != '\t') break;
        i++;
    }
    return [s substringFromIndex:i];
}

/* Truncation keeps the original line's shaped advances for the glyphs it
   keeps: a glyph beside the cut keeps its kerning with the dropped neighbour
   (host probe exp5: 'A' in "AVgy To" keeps 10.5669 kerned with the dropped
   'V', not the standalone 11.7290), and the kept pieces are laid out as
   separate runs from x=0. Token glyphs keep the token line's advances. */
/* Truncation cuts only at grapheme-cluster boundaries (host probe: a cut
   inside "Q◌̧" keeps neither the cedilla alone nor a cluster split).
   Foundation's rangeOfComposedCharacterSequenceAtIndex: is an unimplemented
   stub in ravynOS, so the extension test is local: Grapheme_Extend marks of
   the bundled fonts' scripts, variation selectors, ZWJ and surrogate pairs. */
BOOL _EdenStringClusterExtends(CFStringRef str, CFIndex i) {
    CFIndex len = str ? CFStringGetLength(str) : 0;
    if (i <= 0 || i >= len) return NO;
    unichar c = CFStringGetCharacterAtIndex(str, i), p = CFStringGetCharacterAtIndex(str, i - 1);
    if (c >= 0xDC00 && c <= 0xDFFF && p >= 0xD800 && p <= 0xDBFF) return YES;
    if (p == 0x200D || c == 0x200D) return YES;
    if (c == 0x200C) return YES;
    if (c >= 0x0300 && c <= 0x036F) return YES;
    if (c >= 0x0483 && c <= 0x0489) return YES;
    if (c >= 0x0591 && c <= 0x05C7) return YES;
    if (c >= 0x0610 && c <= 0x061A) return YES;
    if (c >= 0x064B && c <= 0x065F) return YES;
    if (c == 0x0670) return YES;
    if (c >= 0x06D6 && c <= 0x06ED) return YES;
    if (c >= 0x0900 && c <= 0x0903) return YES;
    if (c >= 0x093A && c <= 0x094F) return YES;
    if (c >= 0x0951 && c <= 0x0957) return YES;
    if (c >= 0x0962 && c <= 0x0963) return YES;
    if (c >= 0x0A01 && c <= 0x0A03) return YES;
    if (c == 0x0A3C) return YES;
    if (c >= 0x0A3E && c <= 0x0A4D) return YES;
    if (c >= 0x0A70 && c <= 0x0A71) return YES;
    if (c == 0x0A75) return YES;
    if (c >= 0x0B01 && c <= 0x0B03) return YES;
    if (c >= 0x0B3C && c <= 0x0B57) return YES;
    if (c >= 0x0E31 && c <= 0x0E4E) return YES;
    if (c >= 0x0F71 && c <= 0x0F84) return YES;
    if (c >= 0x102B && c <= 0x103E) return YES;
    if (c >= 0x1712 && c <= 0x1714) return YES;
    if (c >= 0x17B4 && c <= 0x17D3) return YES;
    if (c == 0x17DD) return YES;
    if (c >= 0x1AB0 && c <= 0x1AFF) return YES;
    if (c >= 0x1B00 && c <= 0x1B04) return YES;
    if (c >= 0x1B34 && c <= 0x1B44) return YES;
    if (c >= 0x1DC0 && c <= 0x1DFF) return YES;
    if (c >= 0x20D0 && c <= 0x20F0) return YES;
    if (c >= 0xFE00 && c <= 0xFE0F) return YES;
    if (c >= 0xFE20 && c <= 0xFE2F) return YES;
    if (c >= 0xE0100 && c <= 0xE01EF) return YES;
    return NO;
}

static NSUInteger _EdenClusterFloor(NSString *s, NSUInteger cut) {
    while (cut > 0 && _EdenStringClusterExtends((CFStringRef)s, (CFIndex)cut)) cut--;
    return cut;
}

static NSUInteger _EdenClusterCeil(NSString *s, NSUInteger cut) {
    NSUInteger n = [s length];
    while (cut < n && _EdenStringClusterExtends((CFStringRef)s, (CFIndex)cut)) cut++;
    return cut;
}

static void _EdenTruncatedAdvances(_EdenCTLine *result, _EdenCTLine *line,
                                   _EdenCTLine *token, CFIndex tokenAt,
                                   CFIndex suffixAt, CFIndex suffixOrig) {
    if (result == NULL || line == NULL) return;
    CFIndex n = line->_string ? (CFIndex)[line->_string length] : 0;
    CGFloat *origAdv = n > 0 ? calloc((size_t)n, sizeof(CGFloat)) : NULL;
    CGFloat *origOff = n > 0 ? calloc((size_t)n, sizeof(CGFloat)) : NULL;
    unsigned char *origSet = n > 0 ? calloc((size_t)n, 1) : NULL;
    _EdenCTRun *orig = line->_run;
    if (orig && (origAdv || origOff) && origSet) {
        CGFloat pen = 0;
        for (NSUInteger i = 0; i < orig->_glyphCount; i++) {
            CFIndex si = orig->_indices ? orig->_indices[i] : -1;
            if (si >= 0 && si < n && !origSet[si]) {
                origSet[si] = 1;
                if (origAdv) origAdv[si] = orig->_advances ? orig->_advances[i].width : 0;
                /* Position offset from the pen: the host keeps a mark's x
                   offset when it truncates (truncmark-end-24: the cedilla
                   stays left of the pen). */
                if (origOff) origOff[si] = orig->_positions ? orig->_positions[i].x - pen : 0;
            }
            if (orig->_advances) pen += orig->_advances[i].width;
        }
    }
    _EdenCTRun *tok = token ? token->_run : NULL;
    CFIndex tn = tok ? (CFIndex)tok->_glyphCount : 0;
    CGFloat *tokAdv = tn > 0 ? calloc((size_t)tn, sizeof(CGFloat)) : NULL;
    CGFloat *tokOff = tn > 0 ? calloc((size_t)tn, sizeof(CGFloat)) : NULL;
    if (tok && (tokAdv || tokOff)) {
        CGFloat pen = 0;
        for (CFIndex i = 0; i < tn; i++) {
            if (tokAdv) tokAdv[i] = tok->_advances ? tok->_advances[i].width : 0;
            if (tokOff) tokOff[i] = tok->_positions ? tok->_positions[i].x - pen : 0;
            if (tok->_advances) pen += tok->_advances[i].width;
        }
    }
    CFArrayRef runs = result->_runs;
    CFIndex rc = runs ? CFArrayGetCount(runs) : 0;
    CFArrayRef origRuns = line->_runs;
    CFIndex origRc = origRuns ? CFArrayGetCount(origRuns) : 0;
    CGFloat x = 0;
    for (CFIndex r = 0; r < rc; r++) {
        _EdenCTRun *run = (_EdenCTRun *)CFArrayGetValueAtIndex(runs, r);
        if (run == NULL) continue;
        CGFloat *runOff = run->_glyphCount > 0 ? calloc(run->_glyphCount, sizeof(CGFloat)) : NULL;
        CFIndex statusAt = -1;
        for (NSUInteger k = 0; k < run->_glyphCount; k++) {
            CFIndex si = run->_indices ? run->_indices[k] : -1;
            if (si < 0 || run->_advances == NULL) continue;
            if (tokenAt >= 0 && si >= tokenAt && si - tokenAt < tn && tokAdv) {
                run->_advances[k].width = tokAdv[si - tokenAt];
                if (runOff && tokOff) runOff[k] = tokOff[si - tokenAt];
            } else if (suffixAt >= 0 && si >= suffixAt) {
                CFIndex oi = suffixOrig + (si - suffixAt);
                if (origSet && oi >= 0 && oi < n && origSet[oi]) run->_advances[k].width = origAdv[oi];
                if (runOff && origOff && oi >= 0 && oi < n) runOff[k] = origOff[oi];
                /* Host: a kept suffix glyph reports its original string index
                   (run1 of trunc-middle si=6), not its combined-line index. */
                if (run->_indices) run->_indices[k] = oi;
                if (statusAt < 0 && oi >= 0 && oi < n) statusAt = oi;
            } else {
                if (si < n && origSet && origSet[si]) run->_advances[k].width = origAdv[si];
                if (runOff && origOff && si >= 0 && si < n) runOff[k] = origOff[si];
                if (statusAt < 0) statusAt = si;
            }
        }
        /* Host keeps the source run's private status bits on truncated runs
           (a truncated mark run still reports status=16). */
        if (statusAt >= 0)
            for (CFIndex q = 0; q < origRc; q++) {
                _EdenCTRun *o = (_EdenCTRun *)CFArrayGetValueAtIndex(origRuns, q);
                if (o && statusAt >= o->_range.location && statusAt < o->_range.location + o->_range.length) {
                    run->_status |= o->_status;
                    break;
                }
            }
        run->_originX = x;
        for (NSUInteger k = 0; k < run->_glyphCount; k++) {
            if (run->_positions) run->_positions[k].x = x + (runOff ? runOff[k] : 0);
            x += run->_advances ? run->_advances[k].width : 0;
        }
        run->_width = x - run->_originX;
        for (NSUInteger k = 0; k < run->_glyphCount; k++) {
            if (run->_publicAdvances == NULL || run->_positions == NULL) break;
            CGFloat next = k + 1 < run->_glyphCount ? run->_positions[k + 1].x : x;
            run->_publicAdvances[k] = CGSizeMake(next - run->_positions[k].x, 0);
        }
        free(runOff);
    }
    /* Host: a run's string range spans from its first glyph's original index
       to the next run's first index; the last run ends at the string end
       (trunc-end-4651-none sr=0,11 with line range 0,10). */
    CFIndex nextFirst = n;
    for (CFIndex r = rc - 1; r >= 0; r--) {
        _EdenCTRun *run = (_EdenCTRun *)CFArrayGetValueAtIndex(runs, r);
        if (run == NULL || run->_indices == NULL || run->_glyphCount == 0) continue;
        CFIndex first = run->_indices[0];
        if (first < 0 || first > nextFirst) continue;
        run->_range = CFRangeMake(first, nextFirst - first);
        run->_attributed = line->_attributed;
        if (run->_attributed) CFRetain(run->_attributed);
        nextFirst = first;
    }
    result->_width = x;
    free(origAdv); free(origOff); free(origSet); free(tokAdv); free(tokOff);
}

CTLineRef CTLineCreateTruncatedLine(CTLineRef lineRef, double width, CTLineTruncationType truncationType, CTLineRef tokenLineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    _EdenCTLine *token = (_EdenCTLine *)tokenLineRef;
    if (!line) return NULL;
    if (line->_width <= width) return (CTLineRef)[(id)line retain];
    NSUInteger n = [line->_string length];
    CGFloat tokenW = token ? token->_width : 0;
    CGFloat avail = (CGFloat)width - tokenW;
    if (avail < 0) return NULL;
    if (truncationType == kCTLineTruncationEnd) {
        CFIndex fit = 0;
        for (CFIndex k = 1; k <= (CFIndex)n; k++) {
            NSString *pre = [line->_string substringToIndex:(NSUInteger)k];
            if (_EdenMeasureString(pre, line->_font, line->_color) > avail) break;
            fit = k;
        }
        fit = (CFIndex)_EdenClusterFloor(line->_string, (NSUInteger)fit);
        NSString *prestr = _EdenTrimEnd([line->_string substringToIndex:(NSUInteger)fit]);
        NSString *combined = token ? [prestr stringByAppendingString:token->_string] : prestr;
        if ([combined length] == 0) return NULL;
        CFIndex tokenAt = token ? (CFIndex)[prestr length] : -1;
        CFAttributedStringRef as = _EdenAttrString(combined, line->_font, line->_color);
        CTLineRef result = as ? CTLineCreateWithAttributedString(as) : NULL;
        if (as) CFRelease(as);
        if (result) {
            _EdenCTLine *r = (_EdenCTLine *)result;
            if (token) { r->_breakAt = tokenAt; [r measure]; }
            _EdenTruncatedAdvances(r, line, token, tokenAt, -1, 0);
            r->_offset = line->_offset;
            /* Host: the line range drops the prefix's trimmed trailing spaces
               (no token); a token line always covers the whole string. */
            r->_rangeLength = (CFIndex)[line->_string length] - (token ? 0 : fit - (CFIndex)[prestr length]);
        }
        return result;
    }
    CFIndex fit = 0;
    for (CFIndex k = 1; k <= (CFIndex)n; k++) {
        NSString *suf = [line->_string substringFromIndex:n - (NSUInteger)k];
        if (_EdenMeasureString(suf, line->_font, line->_color) > avail) break;
        fit = k;
    }
    {
        NSUInteger cut = _EdenClusterCeil(line->_string, (NSUInteger)n - (NSUInteger)fit);
        fit = (CFIndex)n - (CFIndex)cut;
    }
    NSString *combined;
    CFIndex pre = 0, suf = 0;
    CFIndex break1 = 0, break2 = 0;
    CFIndex tokenAt = -1, suffixAt = -1, suffixOrig = 0;
    CFIndex prefixTrim = 0;
    if (truncationType == kCTLineTruncationStart) {
        NSString *sufstr = _EdenTrimStart([line->_string substringFromIndex:n - (NSUInteger)fit]);
        combined = token ? [token->_string stringByAppendingString:sufstr] : sufstr;
        tokenAt = token ? 0 : -1;
        suffixAt = token ? (CFIndex)[token->_string length] : 0;
        suffixOrig = n - (CFIndex)[sufstr length];
        if (token) break1 = suffixAt;
    } else {
        CGFloat half = avail / 2;
        for (CFIndex k = 1; k <= (CFIndex)n; k++) {
            if (_EdenMeasureString([line->_string substringToIndex:(NSUInteger)k], line->_font, line->_color) > half) break;
            pre = k;
        }
        for (CFIndex k = 1; k <= (CFIndex)n - pre; k++) {
            if (_EdenMeasureString([line->_string substringFromIndex:n - (NSUInteger)k], line->_font, line->_color) > half) break;
            suf = k;
        }
        pre = (CFIndex)_EdenClusterFloor(line->_string, (NSUInteger)pre);
        {
            NSUInteger cut = _EdenClusterCeil(line->_string, (NSUInteger)n - (NSUInteger)suf);
            suf = (CFIndex)n - (CFIndex)cut;
        }
        NSString *prestr = _EdenTrimEnd([line->_string substringToIndex:(NSUInteger)pre]);
        NSString *sufstr = _EdenTrimStart([line->_string substringFromIndex:n - (NSUInteger)suf]);
        prefixTrim = pre - (CFIndex)[prestr length];
        break1 = (CFIndex)[prestr length];
        tokenAt = token ? break1 : -1;
        suffixAt = break1;
        suffixOrig = n - (CFIndex)[sufstr length];
        if (token) {
            break2 = break1 + (CFIndex)[token->_string length];
            suffixAt = break2;
            combined = [[prestr stringByAppendingString:token->_string] stringByAppendingString:sufstr];
        } else combined = [prestr stringByAppendingString:sufstr];
    }
    if ([combined length] == 0) return NULL;
    CFAttributedStringRef as = _EdenAttrString(combined, line->_font, line->_color);
    CTLineRef result = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (as) CFRelease(as);
    if (result) {
        _EdenCTLine *r = (_EdenCTLine *)result;
        if (break1 > 0 || break2 > 0) {
            r->_breakAt = break1;
            r->_breakAt2 = break2;
            [r measure];
        }
        _EdenTruncatedAdvances(r, line, token, tokenAt, suffixAt, suffixOrig);
        r->_offset = line->_offset;
        /* Host: only the prefix's trimmed trailing spaces leave the range. */
        r->_rangeLength = (CFIndex)[line->_string length] - (token ? 0 : prefixTrim);
    }
    return result;
}

/* Host probe: factor <= 0 leaves the line untouched; factor >= 1 sets the
   width to justificationWidth exactly (also when squishing); partial factors
   interpolate between the line width and justificationWidth, but never squish
   below the line width (host returns NULL there). A non-positive target width
   returns NULL. Distribution is in _EdenAdvancesForLine. */
CTLineRef CTLineCreateJustifiedLine(CTLineRef lineRef, CGFloat justificationFactor, double justificationWidth) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (line == NULL) return NULL;
    if (justificationFactor <= 0) return (CTLineRef)[(id)line retain];
    CGFloat target = justificationFactor >= 1
        ? (CGFloat)justificationWidth
        : line->_width + justificationFactor * ((CGFloat)justificationWidth - line->_width);
    if (target <= 0) return NULL;
    /* Host: a partial factor cannot squish the line below its own width. */
    if (justificationFactor < 1 && target < line->_width) return NULL;
    _EdenCTLine *just = _EdenCTLineAlloc(line->_attributed);
    if (just == NULL) return NULL;
    just->_offset = line->_offset;
    just->_rangeLength = line->_rangeLength;
    if ([just->_string length] > 1) {
        just->_justified = YES;
        just->_justTarget = target;
    }
    [just measure];
    return (CTLineRef)just;
}

/* ---- framesetter / frame ---- */

static const CFArrayCallBacks _EdenNoRetainArrayCallBacks = {0, NULL, NULL, NULL, NULL};

@interface _EdenCTFrame : NSObject {
@public
    CFArrayRef _lines;
    CGPoint *_origins;
    CFIndex _count;
    CGPathRef _path;
    CFDictionaryRef _attrs;
    CFRange _stringRange;
    CFRange _visibleRange;
    CFAttributedStringRef _string;
}
@end

@implementation _EdenCTFrame
-(void)dealloc {
    if (_lines) {
        CFIndex n = CFArrayGetCount(_lines);
        for (CFIndex i = 0; i < n; i++) [(id)CFArrayGetValueAtIndex(_lines, i) release];
        CFRelease(_lines);
    }
    if (_origins) free(_origins);
    if (_path) CGPathRelease(_path);
    if (_attrs) CFRelease(_attrs);
    if (_string) CFRelease(_string);
    [super dealloc];
}
@end

@interface _EdenCTFramesetter : NSObject {
@public
    CFAttributedStringRef _string;
    CTTypesetterRef _typesetter;
}
@end

@implementation _EdenCTFramesetter
-(void)dealloc {
    if (_string) CFRelease(_string);
    if (_typesetter) CFRelease(_typesetter);
    [super dealloc];
}
@end

static CFIndex _EdenLayOutLines(CFAttributedStringRef str, CFRange range, CGFloat maxWidth,
    CGFloat maxHeight, CFMutableArrayRef lines, CGPoint *origins, CGFloat left, CGFloat top,
    CGFloat *maxWidthOut, CGFloat *lineHeightOut, CGFloat *firstAscOut, CGFloat *firstDescOut) {
    CFIndex pos = range.location, end = range.location + range.length;
    CFIndex count = 0;
    CGFloat maxW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    while (pos < end) {
        CFIndex fit = pos;
        CFStringRef s = CFAttributedStringGetString(str);
        for (CFIndex k = pos + 1; k <= end; k++) {
            /* Trailing whitespace does not count against the line width when
               deciding where to break (matches the host's framesetter). */
            CFIndex measured = k;
            while (measured > pos) {
                UniChar c = CFStringGetCharacterAtIndex(s, measured - 1);
                if (c != ' ' && c != '\t') break;
                measured--;
            }
            if (measured == pos) { fit = k; continue; }
            CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, measured - pos));
            if (!sub) break;
            CTLineRef l = CTLineCreateWithAttributedString(sub);
            CFRelease(sub);
            CGFloat w = l ? CTLineGetTypographicBounds(l, NULL, NULL, NULL) : 0;
            if (l) CFRelease(l);
            if (w > maxWidth) break;
            fit = k;
        }
        if (fit == pos) fit = pos + 1;
        CFIndex brk = pos;
        if (fit < end) {
            for (CFIndex i = fit; i > pos; i--) {
                UniChar c = CFStringGetCharacterAtIndex(s, i - 1);
                if (c == ' ' || c == '\t' || c == '\n') { brk = i; break; }
            }
        }
        if (brk == pos) brk = fit;
        CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, brk - pos));
        CTLineRef l = sub ? CTLineCreateWithAttributedString(sub) : NULL;
        if (sub) CFRelease(sub);
        if (!l) break;
        CGFloat asc = 0, desc = 0, lead = 0;
        CGFloat w = CTLineGetTypographicBounds(l, &asc, &desc, &lead);
        /* Host framesetter (measured, tools/tests/F20-offscreen): line origins
           are integers, the step is round(asc)+round(desc)+round(lead) of the
           first line, and the first origin is top-round(asc). */
        if (count == 0) {
            /* Host rule (F20 probes, out/F20/ctfit.txt): fonts whose
               ascent+descent+leading equals the point size exactly
               (Helvetica/Courier/Times/SF at every size) get an effective
               ascent of ascent + 0.2*size in framesetter layout; all other
               fonts use the plain metrics. */
            CGFloat fontSize = CTFontGetSize(((_EdenCTLine *)l)->_font);
            CGFloat effAsc = asc;
            if (fontSize > 0 && fabs((asc + desc + lead) - fontSize) <= 1e-4 * fontSize)
                effAsc = asc + 0.2 * fontSize;
            firstAsc = round(effAsc); firstDesc = desc;
            lineHeight = firstAsc + round(desc) + round(lead);
            if (lineHeight <= 0) lineHeight = 1;
        }
        if (maxHeight > 0 && (count + 1) * lineHeight > maxHeight) { CFRelease(l); break; }
        ((_EdenCTLine *)l)->_offset = pos;
        CFArrayAppendValue(lines, l);
        if (origins) origins[count] = CGPointMake(left, top - firstAsc - count * lineHeight);
        /* The host's suggested width drops each line's trailing whitespace. */
        CFIndex trimmed = brk;
        while (trimmed > pos) {
            UniChar c = CFStringGetCharacterAtIndex(s, trimmed - 1);
            if (c != ' ' && c != '\t') break;
            trimmed--;
        }
        CGFloat lineW = w;
        if (trimmed < brk) {
            CFAttributedStringRef tsub = _EdenCFAttributedStringSubstring(str, CFRangeMake(pos, trimmed - pos));
            CTLineRef tl = tsub ? CTLineCreateWithAttributedString(tsub) : NULL;
            if (tsub) CFRelease(tsub);
            if (tl) { lineW = CTLineGetTypographicBounds(tl, NULL, NULL, NULL); CFRelease(tl); }
        }
        if (lineW > maxW) maxW = lineW;
        pos = brk;
        count++;
    }
    if (maxWidthOut) *maxWidthOut = maxW;
    if (lineHeightOut) *lineHeightOut = lineHeight;
    if (firstAscOut) *firstAscOut = firstAsc;
    if (firstDescOut) *firstDescOut = firstDesc;
    return count;
}

static unsigned _EdenFrameProgression(CFDictionaryRef frameAttributes) {
    if (frameAttributes == NULL) return 0;
    CFTypeRef v = CFDictionaryGetValue(frameAttributes, kCTFrameProgressionAttributeName);
    if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    int progression = 0;
    CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &progression);
    return (unsigned)progression;
}

CFTypeID CTFrameGetTypeID(void) { return (CFTypeID)12; }
CFTypeID CTFramesetterGetTypeID(void) { return (CFTypeID)13; }

CTFramesetterRef CTFramesetterCreateWithAttributedString(CFAttributedStringRef string) {
    if (!string) return NULL;
    _EdenCTFramesetter *fs = [[_EdenCTFramesetter alloc] init];
    fs->_string = (CFAttributedStringRef)CFRetain(string);
    return (CTFramesetterRef)fs;
}

CTFramesetterRef CTFramesetterCreateWithTypesetter(CTTypesetterRef typesetter) {
    if (!typesetter) return NULL;
    CFAttributedStringRef string = _EdenCTTypesetterGetString(typesetter);
    if (!string) return NULL;
    _EdenCTFramesetter *fs = [[_EdenCTFramesetter alloc] init];
    fs->_string = (CFAttributedStringRef)CFRetain(string);
    fs->_typesetter = (CTTypesetterRef)CFRetain(typesetter);
    return (CTFramesetterRef)fs;
}

CTFramesetterRef CTFramesetterRetain(CTFramesetterRef ref) { return ref ? (CTFramesetterRef)[(id)ref retain] : NULL; }
void CTFramesetterRelease(CTFramesetterRef ref) { if (ref) [(id)ref release]; }
CTFrameRef CTFrameRetain(CTFrameRef ref) { return ref ? (CTFrameRef)[(id)ref retain] : NULL; }
void CTFrameRelease(CTFrameRef ref) { if (ref) [(id)ref release]; }

CTTypesetterRef CTFramesetterGetTypesetter(CTFramesetterRef framesetterRef) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (fs == NULL) return NULL;
    /* SDK: the caller must not release the returned typesetter. A
       framesetter created from a typesetter returns that same object. */
    if (fs->_typesetter) return fs->_typesetter;
    return (CTTypesetterRef)[(id)CTTypesetterCreateWithAttributedString(fs->_string) autorelease];
}

void CTFrameDraw(CTFrameRef frameRef, CGContextRef ctx) {
    _EdenCTFrame *frame = (_EdenCTFrame *)frameRef;
    if (!frame || !ctx || !frame->_lines) return;
    CFIndex n = frame->_count;
    if (n > CFArrayGetCount(frame->_lines)) n = CFArrayGetCount(frame->_lines);
    for (CFIndex i = 0; i < n; i++) {
        CTLineRef line = (CTLineRef)CFArrayGetValueAtIndex(frame->_lines, i);
        if (!line) continue;
        CGContextSaveGState(ctx);
        if (frame->_origins) CGContextTranslateCTM(ctx, frame->_origins[i].x, frame->_origins[i].y);
        CTLineDraw(line, ctx);
        CGContextRestoreGState(ctx);
    }
}

CGSize CTFramesetterSuggestFrameSizeWithConstraints(CTFramesetterRef framesetterRef, CFRange stringRange,
    CFDictionaryRef frameAttributes, CGSize constraints, CFRange *fitRange) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (!fs) { if (fitRange) *fitRange = CFRangeMake(0, 0); return CGSizeZero; }
    CFIndex total = CFAttributedStringGetLength(fs->_string);
    if (stringRange.length == 0) stringRange = CFRangeMake(0, total);
    if (stringRange.location < 0) stringRange.location = 0;
    if (stringRange.location + stringRange.length > total) stringRange.length = total - stringRange.location;
    CGFloat maxW = constraints.width > 0 ? constraints.width : 1e9;
    CGFloat maxH = constraints.height > 0 ? constraints.height : 0;
    unsigned progression = _EdenFrameProgression(frameAttributes);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGFloat contentW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    CFIndex n;
    if (progression == 0) {
        n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, NULL, 0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
    } else {
        /* Vertical progression: lines advance horizontally, so the line
           length is the height constraint and the line count the width. */
        n = _EdenLayOutLines(fs->_string, stringRange, maxH > 0 ? maxH : 1e9, maxW, lines, NULL, 0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
    }
    /* Host suggested height: first-line ascent (rounded) + (n-1) steps +
       last-line descent, rounded up (measured, F20 host probes). */
    CGFloat height = n > 0 ? (n - 1) * lineHeight + firstAsc + ceil(firstDesc) : 0;
    CFIndex fit = 0;
    CGFloat limit = progression == 0 ? constraints.height : constraints.width;
    if (limit > 0) {
        CFIndex maxLines = lineHeight > 0 ? (CFIndex)(limit / lineHeight) : n;
        if (maxLines > n) maxLines = n;
        for (CFIndex i = 0; i < maxLines; i++) {
            CTLineRef l = (CTLineRef)CFArrayGetValueAtIndex(lines, i);
            CFRange r = CTLineGetStringRange(l);
            fit = r.location + r.length;
        }
        if (progression == 0 && height > constraints.height) height = constraints.height;
    } else fit = stringRange.location + stringRange.length;
    if (fitRange) *fitRange = CFRangeMake(stringRange.location, fit - stringRange.location);
    CFIndex cnt = CFArrayGetCount(lines);
    for (CFIndex i = 0; i < cnt; i++) [(id)CFArrayGetValueAtIndex(lines, i) release];
    CFRelease(lines);
    if (progression != 0) {
        /* Host: the result is (cross-stream extent, line length); for
           right-to-left the first line starts at the ascent edge. */
        CGFloat cross = n * lineHeight;
        if (progression == kCTFrameProgressionRightToLeft) cross += firstAsc - round(firstDesc);
        return CGSizeMake(cross, contentW);
    }
    if (contentW > maxW) contentW = maxW;
    return CGSizeMake(contentW, height);
}

CTFrameRef CTFramesetterCreateFrame(CTFramesetterRef framesetterRef, CFRange stringRange,
    CGPathRef path, CFDictionaryRef frameAttributes) {
    _EdenCTFramesetter *fs = (_EdenCTFramesetter *)framesetterRef;
    if (!fs) return NULL;
    CFIndex total = CFAttributedStringGetLength(fs->_string);
    if (stringRange.length == 0) stringRange = CFRangeMake(0, total);
    if (stringRange.location < 0) stringRange.location = 0;
    if (stringRange.location + stringRange.length > total) stringRange.length = total - stringRange.location;
    CGRect rect = path ? CGPathGetBoundingBox(path) : CGRectZero;
    CGFloat maxW = rect.size.width > 0 ? rect.size.width : 1e9;
    CGFloat maxH = rect.size.height > 0 ? rect.size.height : 0;
    unsigned progression = _EdenFrameProgression(frameAttributes);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &_EdenNoRetainArrayCallBacks);
    CGPoint *origins = stringRange.length > 0 ? calloc((size_t)stringRange.length, sizeof(CGPoint)) : NULL;
    CGFloat contentW = 0, lineHeight = 0, firstAsc = 0, firstDesc = 0;
    CFIndex n;
    if (progression == 0) {
        n = _EdenLayOutLines(fs->_string, stringRange, maxW, maxH, lines, origins,
            rect.origin.x, rect.origin.y + rect.size.height, &contentW, &lineHeight, &firstAsc, &firstDesc);
    } else {
        n = _EdenLayOutLines(fs->_string, stringRange, maxH > 0 ? maxH : 1e9, maxW, lines, NULL,
            0, 0, &contentW, &lineHeight, &firstAsc, &firstDesc);
        /* Vertical progression: every line starts at the top edge and runs
           down; lines stack in x, right-to-left from the ascent edge or
           left-to-right from the descent edge (host-measured). */
        for (CFIndex i = 0; i < n && origins; i++) {
            CGFloat x = rect.origin.x + rect.size.width;
            if (progression == kCTFrameProgressionRightToLeft)
                x = rect.origin.x + rect.size.width - firstAsc - i * lineHeight;
            else
                x = rect.origin.x + round(firstDesc) + i * lineHeight;
            origins[i] = CGPointMake(x, rect.origin.y + rect.size.height);
        }
    }
    _EdenCTFrame *frame = [[_EdenCTFrame alloc] init];
    frame->_lines = lines;
    frame->_origins = origins;
    frame->_count = n;
    frame->_path = path ? CGPathCreateCopy(path) : NULL;
    frame->_attrs = frameAttributes ? (CFDictionaryRef)CFRetain(frameAttributes) : NULL;
    frame->_stringRange = stringRange;
    frame->_string = (CFAttributedStringRef)CFRetain(fs->_string);
    if (n > 0) {
        CFRange first = CTLineGetStringRange((CTLineRef)CFArrayGetValueAtIndex(lines, 0));
        CFRange last = CTLineGetStringRange((CTLineRef)CFArrayGetValueAtIndex(lines, n - 1));
        frame->_visibleRange = CFRangeMake(first.location, last.location + last.length - first.location);
    } else frame->_visibleRange = CFRangeMake(stringRange.location, 0);
    return (CTFrameRef)frame;
}

CFArrayRef CTFrameGetLines(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_lines : NULL; }

void CTFrameGetLineOrigins(CTFrameRef frameRef, CFRange range, CGPoint origins[]) {
    _EdenCTFrame *f = (_EdenCTFrame *)frameRef;
    if (!f || !origins) return;
    if (range.location < 0) range.location = 0;
    if (range.length == 0) range.length = f->_count - range.location;
    if (range.location + range.length > f->_count) range.length = f->_count - range.location;
    for (CFIndex i = 0; i < range.length; i++) origins[i] = f->_origins[range.location + i];
}

CGPathRef CTFrameGetPath(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_path : NULL; }
CFRange CTFrameGetStringRange(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_stringRange : CFRangeMake(0, 0); }
CFRange CTFrameGetVisibleStringRange(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_visibleRange : CFRangeMake(0, 0); }

/* Host probe: the substring of the frame's attributed string over its
   visible range. */
CFStringRef CTFrameCopyVisibleString(CTFrameRef frameRef) {
    _EdenCTFrame *f = (_EdenCTFrame *)frameRef;
    if (f == NULL || f->_string == NULL) return NULL;
    CFAttributedStringRef as = f->_string;
    CFStringRef full = CFAttributedStringGetString(as);
    CFIndex len = CFAttributedStringGetLength(as);
    CFRange r = f->_visibleRange;
    if (r.location < 0) r.location = 0;
    if (r.location > len) r.location = len;
    if (r.length < 0 || r.location + r.length > len) r.length = len - r.location;
    return CFStringCreateWithSubstring(NULL, full, r);
}

/* Host probe: YES when the line's base direction (first strong character)
   is right-to-left. */
bool CTLineIsRightToLeft(CTLineRef lineRef) {
    _EdenCTLine *line = (_EdenCTLine *)lineRef;
    if (line == NULL || line->_string == nil) return false;
    return _EdenStringIsRightToLeft(line->_string);
}
CFDictionaryRef CTFrameGetFrameAttributes(CTFrameRef frameRef) { _EdenCTFrame *f = (_EdenCTFrame *)frameRef; return f ? f->_attrs : NULL; }
