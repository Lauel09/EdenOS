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

/* Width of a substring, measured with the line's real glyph advances. */
static CGFloat _EdenTypesetterWidth(CFAttributedStringRef string, CFIndex location, CFIndex length) {
    if (length <= 0) return 0;
    CFAttributedStringRef sub = _EdenCFAttributedStringSubstring(string, CFRangeMake(location, length));
    if (sub == NULL) return 0;
    CTLineRef line = CTLineCreateWithAttributedString(sub);
    CFRelease(sub);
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

static CFIndex _EdenSuggestLineBreak(CFAttributedStringRef string, CFIndex startIndex, double width, BOOL cluster) {
    CFIndex length = CFAttributedStringGetLength(string);
    if (startIndex < 0) startIndex = 0;
    if (startIndex >= length) return 0;
    CFIndex fit = _EdenFitPrefix(string, startIndex, length, width);
    if (cluster) return fit;
    CFStringRef s = CFAttributedStringGetString(string);
    CFIndex brk = fit;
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
    /* A line keeps the whitespace that follows its last word. */
    while (brk < length) {
        UniChar c = CFStringGetCharacterAtIndex(s, brk);
        if (c != ' ' && c != '\t') break;
        brk++;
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
