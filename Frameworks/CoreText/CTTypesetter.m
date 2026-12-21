/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTTypesetter.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTStringAttributes.h>
#import <CoreText/CTInternal.h>
#import "KTFont.h"
#include <unicode/ubrk.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const CFStringRef kCTTypesetterOptionAllowUnboundedLayout = (CFStringRef)@"CTTypesetterOptionAllowUnboundedLayout";
const CFStringRef kCTTypesetterOptionDisableBidiProcessing = (CFStringRef)@"CTTypesetterOptionDisableBidiProcessing";
const CFStringRef kCTTypesetterOptionForcedEmbeddingLevel = (CFStringRef)@"CTTypesetterOptionForcedEmbeddingLevel";

@interface _EdenCTTypesetter : NSObject {
@public
    CFAttributedStringRef _string;
    CFDictionaryRef _options;
    BOOL _cacheBuilt;
    CFIndex _length;
    unichar *_chars;
    double *_prefixWidths;
    UBreakIterator *_lineBrk;
    UBreakIterator *_charBrk;
}
- initWithAttributedString:(CFAttributedStringRef)string options:(CFDictionaryRef)options;
- (CFAttributedStringRef)string;
- (void)ensureCache;
@end

BOOL _EdenIsLineBreakChar(UniChar c) {
    return c == 0x0A || c == 0x0B || c == 0x0C || c == 0x0D || c == 0x85 || c == 0x2028 ||
           c == 0x2029;
}

static BOOL _EdenIsKeptBreak(UniChar c) {
    return c == 0x0A || c == 0x0B || c == 0x0C || c == 0x0D || c == 0x2028 || c == 0x2029;
}

static CTFontRef _EdenTypesetterDefaultFont(void) {
    static CTFontRef sDefault = NULL;
    if (sDefault == NULL) {
        sDefault = CTFontCreateWithName(CFSTR("Helvetica"), 12.0, NULL);
    }
    return sDefault;
}

@implementation _EdenCTTypesetter
- initWithAttributedString:(CFAttributedStringRef)string options:(CFDictionaryRef)options {
    self = [super init];
    if (self != nil) {
        _string = string ? (CFAttributedStringRef)CFRetain(string) : NULL;
        _options = options ? (CFDictionaryRef)CFRetain(options) : NULL;
    }
    return self;
}

- (void)dealloc {
    if (_lineBrk)
        ubrk_close(_lineBrk);
    if (_charBrk)
        ubrk_close(_charBrk);
    free(_chars);
    free(_prefixWidths);
    if (_string) CFRelease(_string);
    if (_options) CFRelease(_options);
    [super dealloc];
}

- (CFAttributedStringRef)string { return _string; }

/* Builds O(N) cached UTF-16 buffer, cumulative character advance prefix sums,
   and ICU UAX #14 line + UAX #29 grapheme cluster break iterators once per
   typesetter so every SuggestLineBreak / SuggestClusterBreak is O(log N). */
- (void)ensureCache {
    if (_cacheBuilt)
        return;
    _cacheBuilt = YES;
    if (_string == NULL)
        return;
    _length = CFAttributedStringGetLength(_string);
    if (_length <= 0)
        return;

    _chars = malloc((size_t)_length * sizeof(unichar));
    _prefixWidths = calloc((size_t)(_length + 1), sizeof(double));
    if (_chars == NULL || _prefixWidths == NULL)
        return;

    CFStringRef raw = CFAttributedStringGetString(_string);
    CFStringGetCharacters(raw, CFRangeMake(0, _length), _chars);

    UErrorCode err = U_ZERO_ERROR;
    _lineBrk = ubrk_open(UBRK_LINE, "en", (const UChar *)_chars, (int32_t)_length, &err);
    if (U_FAILURE(err)) {
        _lineBrk = NULL;
    }
    err = U_ZERO_ERROR;
    _charBrk = ubrk_open(UBRK_CHARACTER, "en", (const UChar *)_chars, (int32_t)_length, &err);
    if (U_FAILURE(err)) {
        _charBrk = NULL;
    }

    /* Compute O(N) per-character advance prefix sums across attribute runs. */
    CTFontRef fallbackFont = _EdenTypesetterDefaultFont();
    double running = 0.0;
    _prefixWidths[0] = 0.0;
    CFIndex idx = 0;
    while (idx < _length) {
        CFRange eff = CFRangeMake(idx, 1);
        CFTypeRef fObj = CFAttributedStringGetAttribute(_string, idx, kCTFontAttributeName, &eff);
        CTFontRef font = (fObj != NULL && _EdenCTFontIsFont(fObj)) ? (CTFontRef)fObj : fallbackFont;
        CFIndex runEnd = eff.location + eff.length;
        if (runEnd <= idx)
            runEnd = idx + 1;
        if (runEnd > _length)
            runEnd = _length;

        /* Check explicit kCTKernAttributeName on this subrange. */
        CFRange kernEff = CFRangeMake(idx, runEnd - idx);
        CFTypeRef kObj =
            CFAttributedStringGetAttribute(_string, idx, kCTKernAttributeName, &kernEff);
        if (kernEff.location + kernEff.length < runEnd && kernEff.location + kernEff.length > idx) {
            runEnd = kernEff.location + kernEff.length;
        }
        double extraKern = 0.0;
        if (kObj != NULL && CFGetTypeID(kObj) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)kObj, kCFNumberDoubleType, &extraKern);
        }

        /* Process run in stack-sized chunks for O(N) zero-allocation speed. */
        enum { kChunk = 256 };
        CGGlyph glyphs[kChunk];
        CGSize advs[kChunk];
        KTFont *kt = (KTFont *)font;
        CFIndex p = idx;
        while (p < runEnd) {
            CFIndex chunk = runEnd - p;
            if (chunk > kChunk)
                chunk = kChunk;
            if (kt != nil) {
                [kt getGlyphs:glyphs forCharacters:_chars + p length:(unsigned)chunk];
                [kt getAdvancements:advs forGlyphs:glyphs count:(unsigned)chunk];
            } else {
                memset(advs, 0, (size_t)chunk * sizeof(CGSize));
            }
            for (CFIndex k = 0; k < chunk; k++) {
                CFIndex ci = p + k;
                unichar c = _chars[ci];
                double w = 0.0;
                if (_EdenIsLineBreakChar(c) || (c >= 0xFE00 && c <= 0xFE0F)) {
                    w = 0.0;
                } else if (c >= 0xDC00 && c <= 0xDFFF && ci > 0 && _chars[ci - 1] >= 0xD800 &&
                           _chars[ci - 1] <= 0xDBFF) {
                    w = 0.0;
                } else {
                    w = (double)advs[k].width + extraKern;
                    if (w < 0.0)
                        w = 0.0;
                }
                running += w;
                _prefixWidths[ci + 1] = running;
            }
            p += chunk;
        }
        idx = runEnd;
    }
}
@end

CFTypeID CTTypesetterGetTypeID(void) { return (CFTypeID)_EdenCTTypesetterTypeID; }

CFAttributedStringRef _EdenCTTypesetterGetString(CTTypesetterRef typesetter) {
    if (typesetter == NULL) return NULL;
    return (CFAttributedStringRef)[(_EdenCTTypesetter *)typesetter string];
}

CTTypesetterRef CTTypesetterCreateWithAttributedString(CFAttributedStringRef string) {
    return CTTypesetterCreateWithAttributedStringAndOptions(string, NULL);
}

CTTypesetterRef CTTypesetterCreateWithAttributedStringAndOptions(CFAttributedStringRef string, CFDictionaryRef options) {
    if (string == NULL) return NULL;
    return (CTTypesetterRef)[[_EdenCTTypesetter alloc] initWithAttributedString:string options:options];
}

static CFIndex _EdenFirstMandatoryBreak(const unichar *chars, CFIndex start, CFIndex length,
                                        BOOL pairCRLF) {
    for (CFIndex i = start; i < length; i++) {
        unichar c = chars[i];
        if (!_EdenIsLineBreakChar(c)) continue;
        if (pairCRLF && c == 0x0D && i + 1 < length && chars[i + 1] == 0x0A)
            return i + 2;
        return i + 1;
    }
    return -1;
}

static CFIndex _EdenExtendToCluster(_EdenCTTypesetter *ts, CFIndex index) {
    CFIndex length = ts->_length;
    if (index >= length)
        return length;
    if (ts->_charBrk != NULL) {
        if (!ubrk_isBoundary(ts->_charBrk, (int32_t)index)) {
            int32_t next = ubrk_following(ts->_charBrk, (int32_t)index);
            if (next != UBRK_DONE && next > index)
                return (CFIndex)next;
        }
        return index;
    }
    CFStringRef s = CFAttributedStringGetString(ts->_string);
    while (index < length && _EdenStringClusterExtends(s, index)) index++;
    return index;
}

/* O(log N) binary search over cached prefix sums for the longest prefix
   [start, fit) whose width <= maxWidth, advancing at least one character. */
static CFIndex _EdenFitPrefixFast(_EdenCTTypesetter *ts, CFIndex start, double width) {
    CFIndex length = ts->_length;
    if (start >= length)
        return length;
    if (width <= 0.0 || ts->_prefixWidths == NULL)
        return start + 1;
    double base = ts->_prefixWidths[start];
    double limit = base + width + 1e-6;
    CFIndex lo = start;
    CFIndex hi = length;
    while (lo < hi) {
        CFIndex mid = lo + (hi - lo + 1) / 2;
        if (ts->_prefixWidths[mid] <= limit) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    if (lo == start && start < length)
        return start + 1;
    return lo;
}

static CFIndex _EdenSuggestLineBreak(_EdenCTTypesetter *ts, CFIndex startIndex, double width,
                                     BOOL cluster) {
    if (ts == NULL || ts->_string == NULL)
        return 0;
    [ts ensureCache];
    CFIndex length = ts->_length;
    if (startIndex < 0) startIndex = 0;
    if (startIndex >= length) return (cluster && !(width > 0)) ? -(startIndex + 1) : 0;

    const unichar *chars = ts->_chars;
    CFIndex fit = _EdenFitPrefixFast(ts, startIndex, width);

    /* Forced progress: if even the first cluster exceeds width, take the first
       cluster plus any immediately following spaces/kept line breaks. */
    double firstWidth = (ts->_prefixWidths != NULL)
                            ? (ts->_prefixWidths[startIndex + 1] - ts->_prefixWidths[startIndex])
                            : 0.0;
    BOOL forced = !cluster && fit == startIndex + 1 && firstWidth > width;
    if (forced) {
        CFIndex end = _EdenExtendToCluster(ts, startIndex + 1);
        BOOL sawBreak = NO;
        while (end < length) {
            unichar c = chars[end];
            if (_EdenIsKeptBreak(c)) {
                sawBreak = YES;
                end++;
                continue;
            }
            if (sawBreak || (c != ' ' && c != '\t')) break;
            end++;
        }
        return end - startIndex;
    }

    /* Mandatory break inside the fitted prefix always terminates the line. */
    for (CFIndex i = startIndex; i < fit; i++) {
        unichar c = chars[i];
        if (!_EdenIsLineBreakChar(c)) continue;
        CFIndex end = i + 1;
        if (!cluster && c == 0x0D && i + 1 < length && chars[i + 1] == 0x0A)
            end = i + 2;
        return _EdenExtendToCluster(ts, end) - startIndex;
    }

    if (cluster) {
        CFIndex end = _EdenExtendToCluster(ts, fit);
        if (end <= startIndex)
            end = _EdenExtendToCluster(ts, startIndex + 1);
        return end - startIndex;
    }

    /* If fit lands directly on a mandatory break, consume it. */
    if (fit < length && _EdenIsLineBreakChar(chars[fit])) {
        CFIndex end = _EdenFirstMandatoryBreak(chars, fit, length, YES);
        return _EdenExtendToCluster(ts, end) - startIndex;
    }

    /* Everything from startIndex to length fits on this line. */
    if (fit >= length) {
        return length - startIndex;
    }

    /* UAX #14 line break via ICU ubrk_open(UBRK_LINE) in O(1) amortized time
       (handles Latin, CJK, Thai, hyphens, punctuation, and Unicode rules). */
    CFIndex brk = fit;
    if (ts->_lineBrk != NULL) {
        if (!ubrk_isBoundary(ts->_lineBrk, (int32_t)fit)) {
            int32_t prev = ubrk_preceding(ts->_lineBrk, (int32_t)fit);
            if (prev != UBRK_DONE && (CFIndex)prev > startIndex) {
                brk = (CFIndex)prev;
            } else {
                /* No legal break inside (startIndex, fit]: force break at fit. */
                brk = fit;
            }
        }
    } else {
        /* Fallback if ICU break iterator unavailable. */
        unichar after = chars[fit];
        if (after != ' ' && after != '\t' && after != '\n') {
            while (brk > startIndex) {
                unichar c = chars[brk - 1];
                if (c == ' ' || c == '\t' || c == '\n') break;
                brk--;
            }
            if (brk <= startIndex) brk = fit;
        }
    }

    brk = _EdenExtendToCluster(ts, brk);
    /* A line keeps trailing horizontal whitespace that follows its last word. */
    while (brk < length) {
        unichar c = chars[brk];
        if (c != ' ' && c != '\t') break;
        brk++;
    }
    /* And any kept mandatory break immediately following those spaces. */
    if (brk < length && _EdenIsKeptBreak(chars[brk])) {
        while (brk < length && _EdenIsKeptBreak(chars[brk]))
            brk++;
    }
    if (brk <= startIndex)
        brk = _EdenExtendToCluster(ts, startIndex + 1);
    return brk - startIndex;
}

CFIndex CTTypesetterSuggestLineBreak(CTTypesetterRef typesetter, CFIndex startIndex, double width) {
    return CTTypesetterSuggestLineBreakWithOffset(typesetter, startIndex, width, 0);
}

CFIndex CTTypesetterSuggestLineBreakWithOffset(CTTypesetterRef typesetterRef, CFIndex startIndex, double width, double offset) {
    (void)offset;
    _EdenCTTypesetter *ts = (_EdenCTTypesetter *)typesetterRef;
    if (ts == NULL) return 0;
    return _EdenSuggestLineBreak(ts, startIndex, width, NO);
}

CFIndex CTTypesetterSuggestClusterBreak(CTTypesetterRef typesetter, CFIndex startIndex, double width) {
    return CTTypesetterSuggestClusterBreakWithOffset(typesetter, startIndex, width, 0);
}

CFIndex CTTypesetterSuggestClusterBreakWithOffset(CTTypesetterRef typesetterRef, CFIndex startIndex, double width, double offset) {
    (void)offset;
    _EdenCTTypesetter *ts = (_EdenCTTypesetter *)typesetterRef;
    if (ts == NULL) return 0;
    return _EdenSuggestLineBreak(ts, startIndex, width, YES);
}

CTLineRef CTTypesetterCreateLine(CTTypesetterRef typesetter, CFRange stringRange) {
    return CTTypesetterCreateLineWithOffset(typesetter, stringRange, 0);
}

CTLineRef CTTypesetterCreateLineWithOffset(CTTypesetterRef typesetterRef, CFRange stringRange, double offset) {
    (void)offset;
    _EdenCTTypesetter *ts = (_EdenCTTypesetter *)typesetterRef;
    if (ts == NULL) return NULL;
    CFIndex length = CFAttributedStringGetLength(ts->_string);
    if (stringRange.location < 0) stringRange.location = 0;
    if (stringRange.length <= 0 || stringRange.location + stringRange.length > length)
        stringRange.length = length - stringRange.location;
    return (CTLineRef)_EdenCTLineCreateWithAttributedStringRange(ts->_string, stringRange);
}
