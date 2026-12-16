/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTTypesetter.h>
#import <CoreText/CTInternal.h>
#include <math.h>

const CFStringRef kCTTypesetterOptionAllowUnboundedLayout = (CFStringRef)@"CTTypesetterOptionAllowUnboundedLayout";
const CFStringRef kCTTypesetterOptionDisableBidiProcessing = (CFStringRef)@"CTTypesetterOptionDisableBidiProcessing";
const CFStringRef kCTTypesetterOptionForcedEmbeddingLevel = (CFStringRef)@"CTTypesetterOptionForcedEmbeddingLevel";

@interface _EdenCTTypesetter : NSObject {
@public
    CFAttributedStringRef _string;
    CFDictionaryRef _options;
}
- initWithAttributedString:(CFAttributedStringRef)string options:(CFDictionaryRef)options;
- (CFAttributedStringRef)string;
@end

@implementation _EdenCTTypesetter
- initWithAttributedString:(CFAttributedStringRef)string options:(CFDictionaryRef)options {
    self = [super init];
    _string = string ? (CFAttributedStringRef)CFRetain(string) : NULL;
    _options = options ? (CFDictionaryRef)CFRetain(options) : NULL;
    return self;
}
- (void)dealloc {
    if (_string) CFRelease(_string);
    if (_options) CFRelease(_options);
    [super dealloc];
}
- (CFAttributedStringRef)string { return _string; }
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

/* Width of a substring as the typesetter would lay it out: a range line
   keeps the full string as context, so Arabic joining at the edge uses the
   neighbours' forms (host: "بس" of "بسم الله" is 22.7939, not the isolated
   26.7700). */
static CGFloat _EdenTypesetterWidth(CFAttributedStringRef string, CFIndex location, CFIndex length) {
    if (length <= 0) return 0;
    CTLineRef line = (CTLineRef)_EdenCTLineCreateWithAttributedStringRange(string, CFRangeMake(location, length));
    if (line == NULL) return 0;
    CGFloat width = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    CFRelease(line);
    return width;
}

/* Longest prefix that fits, at least one character. */
static CFIndex _EdenFitPrefix(CFAttributedStringRef string, CFIndex start, CFIndex end, double width) {
    CFIndex fit = start;
    for (CFIndex k = start + 1; k <= end; k++) {
        if (_EdenTypesetterWidth(string, start, k - start) > width) break;
        fit = k;
    }
    if (fit == start && start < end) fit = start + 1;
    return fit;
}

BOOL _EdenIsLineBreakChar(UniChar c) {
    return c == 0x0A || c == 0x0B || c == 0x0C || c == 0x0D || c == 0x85 || c == 0x2028 || c == 0x2029;
}

/* End index of the first mandatory break at or after start, or -1. A line
   suggestion keeps a CRLF pair together; a cluster suggestion stops after
   the CR (host probe: crlf line=4 cluster=3). */
static CFIndex _EdenFirstMandatoryBreak(CFStringRef s, CFIndex start, CFIndex length, BOOL pairCRLF) {
    for (CFIndex i = start; i < length; i++) {
        UniChar c = CFStringGetCharacterAtIndex(s, i);
        if (!_EdenIsLineBreakChar(c)) continue;
        if (pairCRLF && c == 0x0D && i + 1 < length && CFStringGetCharacterAtIndex(s, i + 1) == 0x0A) return i + 2;
        return i + 1;
    }
    return -1;
}

/* A suggested break never falls inside a grapheme cluster: host probe on
   "A◌́B◌̧" returns 2 (not 1) for a width below the base's advance. */
static CFIndex _EdenExtendToCluster(CFStringRef s, CFIndex index, CFIndex length) {
    while (index < length && _EdenStringClusterExtends(s, index)) index++;
    return index;
}

/* Break characters a suggestion keeps after its last cluster. NEL is a
   mandatory break for layout but is not kept this way (host probe:
   "ab\u0085cd" from 1 suggests 1 at width 0, while LF suggests 2). */
static BOOL _EdenIsKeptBreak(UniChar c) {
    return c == 0x0A || c == 0x0B || c == 0x0C || c == 0x0D || c == 0x2028 || c == 0x2029;
}

/* Host probe: a cluster suggestion past the end returns -(startIndex+1)
   only when the width is not positive (empty string: -1 at 0, -2 at 1 at
   width 0, but 0 at width 1e9), while a line suggestion returns 0. */
static CFIndex _EdenSuggestLineBreak(CFAttributedStringRef string, CFIndex startIndex, double width, BOOL cluster) {
    CFIndex length = CFAttributedStringGetLength(string);
    if (startIndex < 0) startIndex = 0;
    if (startIndex >= length) return (cluster && !(width > 0)) ? -(startIndex + 1) : 0;
    CFIndex fit = _EdenFitPrefix(string, startIndex, length, width);
    /* Host probe: a width too small for the first cluster still takes it,
       then keeps the trailing spaces and break characters with the line
       ("a\n\nb" suggests 3, "b\r\ncd" from 1 suggests 3, "ab  cd" from 1
       suggests 3 at width 0), so empty lines never stall layout. */
    BOOL forced = !cluster && fit == startIndex + 1 && _EdenTypesetterWidth(string, startIndex, 1) > width;
    CFStringRef s = CFAttributedStringGetString(string);
    if (forced) {
        CFIndex end = _EdenExtendToCluster(s, startIndex + 1, length);
        BOOL sawBreak = NO;
        while (end < length) {
            UniChar c = CFStringGetCharacterAtIndex(s, end);
            /* Host probe: once a break is kept, only further breaks follow it
               ("b  \n  cd" from 1 suggests 4, "b\n\tcd" 2); NEL is never kept
               after the first cluster ("ab\u0085cd" from 1 suggests 1). */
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
    /* A mandatory break inside the fitted prefix always ends the line: the
       host never lays out past it (probe: crlf st=1 w=W/2 line=3 cluster=2). */
    for (CFIndex i = startIndex; i < fit; i++) {
        UniChar c = CFStringGetCharacterAtIndex(s, i);
        if (!_EdenIsLineBreakChar(c)) continue;
        CFIndex end = i + 1;
        if (!cluster && c == 0x0D && i + 1 < length && CFStringGetCharacterAtIndex(s, i + 1) == 0x0A) end = i + 2;
        return _EdenExtendToCluster(s, end, length) - startIndex;
    }
    if (cluster) return _EdenExtendToCluster(s, fit, length) - startIndex;
    CFIndex brk = fit;
    if (fit < length && _EdenIsLineBreakChar(CFStringGetCharacterAtIndex(s, fit))) {
        CFIndex end = _EdenFirstMandatoryBreak(s, fit, length, YES);
        return _EdenExtendToCluster(s, end, length) - startIndex;
    }
    if (fit < length) {
        UniChar after = CFStringGetCharacterAtIndex(s, fit);
        if (after != ' ' && after != '\t' && after != '\n') {
            while (brk > startIndex) {
                UniChar c = CFStringGetCharacterAtIndex(s, brk - 1);
                if (c == ' ' || c == '\t' || c == '\n') break;
                brk--;
            }
            /* Host probe: a width too small for the first cluster still returns
               startIndex+1, so layout always makes progress. */
            if (brk <= startIndex) brk = fit;
        }
    }
    brk = _EdenExtendToCluster(s, brk, length);
    /* A line keeps the whitespace that follows its last word. */
    while (brk < length) {
        UniChar c = CFStringGetCharacterAtIndex(s, brk);
        if (c != ' ' && c != '\t') break;
        brk++;
    }
    /* Host probe: a break after those spaces is kept too ("ab  \n  cd" at
       the width of "ab" suggests 5, "ab  \n" not "ab  "), and only further
       breaks follow it. */
    if (brk < length && _EdenIsKeptBreak(CFStringGetCharacterAtIndex(s, brk))) {
        while (brk < length && _EdenIsKeptBreak(CFStringGetCharacterAtIndex(s, brk))) brk++;
    }
    /* The API returns a count of characters from startIndex, not an end index. */
    return brk - startIndex;
}

CFIndex CTTypesetterSuggestLineBreak(CTTypesetterRef typesetter, CFIndex startIndex, double width) {
    return CTTypesetterSuggestLineBreakWithOffset(typesetter, startIndex, width, 0);
}

CFIndex CTTypesetterSuggestLineBreakWithOffset(CTTypesetterRef typesetterRef, CFIndex startIndex, double width, double offset) {
    (void)offset;
    _EdenCTTypesetter *ts = (_EdenCTTypesetter *)typesetterRef;
    if (ts == NULL) return 0;
    return _EdenSuggestLineBreak(ts->_string, startIndex, width, NO);
}

CFIndex CTTypesetterSuggestClusterBreak(CTTypesetterRef typesetter, CFIndex startIndex, double width) {
    return CTTypesetterSuggestClusterBreakWithOffset(typesetter, startIndex, width, 0);
}

CFIndex CTTypesetterSuggestClusterBreakWithOffset(CTTypesetterRef typesetterRef, CFIndex startIndex, double width, double offset) {
    (void)offset;
    _EdenCTTypesetter *ts = (_EdenCTTypesetter *)typesetterRef;
    if (ts == NULL) return 0;
    return _EdenSuggestLineBreak(ts->_string, startIndex, width, YES);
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
