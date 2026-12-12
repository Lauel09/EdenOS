/*
 * A8CFStringTokenizer.c -- CFStringTokenizer for ravynOS.
 *
 * Clean-room implementation from the public CFStringTokenizer.h interface
 * and host-observed behaviour (tools/tests/diff-cf/probes/32-cfstringtokenizer.m),
 * using ICU break iterators (the same engine the host uses).
 *
 * UnitWord drops whitespace/punctuation tokens; UnitWordBoundary keeps them.
 * Numeric word tokens carry HasSubTokens|HasNumbers and their subtokens come
 * from word breaks inside the token.  The language attribute and
 * CFStringTokenizerCopyBestStringLanguage are not implemented and say so on
 * stderr.
 */

#include "CFInternal.h"
#include <CoreFoundation/CFStringTokenizer.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/utrans.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct __CFStringTokenizer {
    CFRuntimeBase base;
    CFStringRef string;
    CFRange range;
    CFOptionFlags options;
    CFLocaleRef locale;
    UBreakIterator *iterator;
    UniChar *buffer;
    CFIndex bufferLength;
    CFRange tokenRange;
    CFStringTokenizerTokenType tokenType;
};

static CFTypeID __kCFStringTokenizerTypeID = _kCFRuntimeNotATypeID;

static void __CFStringTokenizerDeallocate(CFTypeRef cf) {
    CFStringTokenizerRef tokenizer = (CFStringTokenizerRef)cf;
    if (tokenizer->iterator) ubrk_close(tokenizer->iterator);
    if (tokenizer->string) CFRelease(tokenizer->string);
    if (tokenizer->locale) CFRelease(tokenizer->locale);
    free(tokenizer->buffer);
}

static const CFRuntimeClass __CFStringTokenizerClass = {
    0,
    "CFStringTokenizer",
    NULL,
    NULL,
    __CFStringTokenizerDeallocate,
    NULL,
    NULL,
    NULL,
    NULL,
};

CFTypeID CFStringTokenizerGetTypeID(void) {
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{ __kCFStringTokenizerTypeID = _CFRuntimeRegisterClass(&__CFStringTokenizerClass); });
    return __kCFStringTokenizerTypeID;
}

static CFIndex __CFStringTokenizerUnit(CFOptionFlags options) {
    return options & 0xFFFF;
}

static void __CFStringTokenizerReset(CFStringTokenizerRef tokenizer) {
    if (tokenizer->iterator) ubrk_close(tokenizer->iterator);
    tokenizer->iterator = NULL;
    free(tokenizer->buffer);
    tokenizer->buffer = NULL;
    tokenizer->bufferLength = tokenizer->range.length;
    tokenizer->buffer = (UniChar *)malloc((tokenizer->bufferLength + 1) * sizeof(UniChar));
    if (!tokenizer->buffer) return;
    CFStringGetCharacters(tokenizer->string, tokenizer->range, tokenizer->buffer);
    char localeName[128] = "en";
    if (tokenizer->locale) {
        CFStringRef identifier = CFLocaleGetIdentifier(tokenizer->locale);
        if (identifier) CFStringGetCString(identifier, localeName, sizeof(localeName), kCFStringEncodingUTF8);
    }
    UBreakIteratorType type = UBRK_WORD;
    switch (__CFStringTokenizerUnit(tokenizer->options)) {
        case kCFStringTokenizerUnitSentence: type = UBRK_SENTENCE; break;
        case kCFStringTokenizerUnitParagraph:
        case kCFStringTokenizerUnitLineBreak: type = UBRK_LINE; break;
        default: type = UBRK_WORD; break;
    }
    UErrorCode status = U_ZERO_ERROR;
    tokenizer->iterator = ubrk_open(type, localeName, tokenizer->buffer, (int32_t)tokenizer->bufferLength, &status);
    if (U_FAILURE(status) && type != UBRK_WORD) {
        status = U_ZERO_ERROR;
        tokenizer->iterator = ubrk_open(UBRK_WORD, localeName, tokenizer->buffer, (int32_t)tokenizer->bufferLength, &status);
    }
    tokenizer->tokenRange = CFRangeMake(kCFNotFound, 0);
    tokenizer->tokenType = kCFStringTokenizerTokenNone;
    if (tokenizer->iterator) ubrk_first(tokenizer->iterator);
}

CFStringTokenizerRef CFStringTokenizerCreate(CFAllocatorRef alloc, CFStringRef string, CFRange range, CFOptionFlags options, CFLocaleRef locale) {
    CFIndex size = sizeof(struct __CFStringTokenizer) - sizeof(CFRuntimeBase);
    CFStringTokenizerRef tokenizer = (CFStringTokenizerRef)_CFRuntimeCreateInstance(alloc, CFStringTokenizerGetTypeID(), size, NULL);
    tokenizer->string = (CFStringRef)CFRetain(string);
    tokenizer->range = range;
    tokenizer->options = options;
    tokenizer->locale = locale ? (CFLocaleRef)CFRetain(locale) : NULL;
    __CFStringTokenizerReset(tokenizer);
    return tokenizer;
}

void CFStringTokenizerSetString(CFStringTokenizerRef tokenizer, CFStringRef string, CFRange range) {
    CFRetain(string);
    CFRelease(tokenizer->string);
    tokenizer->string = string;
    tokenizer->range = range;
    __CFStringTokenizerReset(tokenizer);
}

static CFStringTokenizerTokenType __CFStringTokenizerNext(CFStringTokenizerRef tokenizer) {
    if (!tokenizer->iterator) return kCFStringTokenizerTokenNone;
    CFIndex unit = __CFStringTokenizerUnit(tokenizer->options);
    int32_t paragraphStart = -1;
    for (;;) {
        int32_t start = ubrk_current(tokenizer->iterator);
        int32_t end = ubrk_next(tokenizer->iterator);
        if (end == UBRK_DONE) {
            tokenizer->tokenRange = CFRangeMake(kCFNotFound, 0);
            tokenizer->tokenType = kCFStringTokenizerTokenNone;
            return kCFStringTokenizerTokenNone;
        }
        int status = ubrk_getRuleStatus(tokenizer->iterator);
        CFStringTokenizerTokenType type = kCFStringTokenizerTokenNormal;
        Boolean keep = true;
        if (unit == kCFStringTokenizerUnitWord) {
            if (status == UBRK_WORD_NONE) {
                keep = false;
            } else if (status >= UBRK_WORD_NUMBER && status < UBRK_WORD_LETTER) {
                type |= kCFStringTokenizerTokenHasSubTokensMask | kCFStringTokenizerTokenHasHasNumbersMask;
            }
        } else if (unit == kCFStringTokenizerUnitWordBoundary) {
            if (status == UBRK_WORD_NONE) {
                type |= kCFStringTokenizerTokenHasNonLettersMask;
            } else if (status >= UBRK_WORD_NUMBER && status < UBRK_WORD_LETTER) {
                type |= kCFStringTokenizerTokenHasHasNumbersMask;
            }
        } else if (unit == kCFStringTokenizerUnitParagraph) {
            if (paragraphStart < 0) paragraphStart = start;
            if (status != UBRK_LINE_HARD && end < tokenizer->bufferLength) continue;
            start = paragraphStart;
            paragraphStart = -1;
        }
        if (!keep) continue;
        tokenizer->tokenRange = CFRangeMake(start + tokenizer->range.location, end - start);
        tokenizer->tokenType = type;
        return type;
    }
}

CFStringTokenizerTokenType CFStringTokenizerAdvanceToNextToken(CFStringTokenizerRef tokenizer) {
    return __CFStringTokenizerNext(tokenizer);
}

CFStringTokenizerTokenType CFStringTokenizerGoToTokenAtIndex(CFStringTokenizerRef tokenizer, CFIndex index) {
    tokenizer->tokenRange = CFRangeMake(kCFNotFound, 0);
    tokenizer->tokenType = kCFStringTokenizerTokenNone;
    if (!tokenizer->iterator || index < 0 || index >= tokenizer->bufferLength) return kCFStringTokenizerTokenNone;
    int32_t start = ubrk_preceding(tokenizer->iterator, (int32_t)index + 1);
    if (start == UBRK_DONE) return kCFStringTokenizerTokenNone;
    int32_t end = ubrk_next(tokenizer->iterator);
    if (end == UBRK_DONE) return kCFStringTokenizerTokenNone;
    int status = ubrk_getRuleStatus(tokenizer->iterator);
    CFIndex unit = __CFStringTokenizerUnit(tokenizer->options);
    if (unit == kCFStringTokenizerUnitWord && status == UBRK_WORD_NONE) return kCFStringTokenizerTokenNone;
    CFStringTokenizerTokenType type = kCFStringTokenizerTokenNormal;
    if (unit == kCFStringTokenizerUnitWord && status >= UBRK_WORD_NUMBER && status < UBRK_WORD_LETTER) {
        type |= kCFStringTokenizerTokenHasSubTokensMask | kCFStringTokenizerTokenHasHasNumbersMask;
    } else if (unit == kCFStringTokenizerUnitWordBoundary) {
        if (status == UBRK_WORD_NONE) type |= kCFStringTokenizerTokenHasNonLettersMask;
        else if (status >= UBRK_WORD_NUMBER && status < UBRK_WORD_LETTER) type |= kCFStringTokenizerTokenHasHasNumbersMask;
    }
    tokenizer->tokenRange = CFRangeMake(start + tokenizer->range.location, end - start);
    tokenizer->tokenType = type;
    return type;
}

CFRange CFStringTokenizerGetCurrentTokenRange(CFStringTokenizerRef tokenizer) {
    return tokenizer->tokenRange;
}

static CFStringRef __CFStringTokenizerTransliterate(CFStringTokenizerRef tokenizer, CFStringRef icuID) {
    if (tokenizer->tokenRange.location == kCFNotFound) return NULL;
    CFStringRef token = CFStringCreateWithSubstring(NULL, tokenizer->string, tokenizer->tokenRange);
    CFMutableStringRef result = CFStringCreateMutableCopy(NULL, 0, token);
    CFRelease(token);
    if (!result) return NULL;
    CFStringTransform(result, NULL, icuID, false);
    return result;
}

CFTypeRef CFStringTokenizerCopyCurrentTokenAttribute(CFStringTokenizerRef tokenizer, CFOptionFlags attribute) {
    if (tokenizer->tokenRange.location == kCFNotFound) return NULL;
    if (attribute == kCFStringTokenizerAttributeLatinTranscription) {
        return __CFStringTokenizerTransliterate(tokenizer, CFSTR("Any-Latin"));
    }
    if (attribute == kCFStringTokenizerAttributeLanguage) {
        fprintf(stderr, "CFStringTokenizerCopyCurrentTokenAttribute: language attribute not implemented on ravynOS\n");
        return NULL;
    }
    return NULL;
}

static int __CFStringTokenizerCharClass(UniChar c) {
    if (u_isdigit(c)) return 0;
    if (u_isalpha(c)) return 1;
    return 2;
}

CFIndex CFStringTokenizerGetCurrentSubTokens(CFStringTokenizerRef tokenizer, CFRange *ranges, CFIndex maxRangeLength, CFMutableArrayRef derivedSubTokens) {
    if (tokenizer->tokenRange.location == kCFNotFound) return 0;
    if (derivedSubTokens) {
        fprintf(stderr, "CFStringTokenizerGetCurrentSubTokens: derivedSubTokens not implemented on ravynOS\n");
    }
    if (!(tokenizer->tokenType & kCFStringTokenizerTokenHasSubTokensMask)) {
        if (maxRangeLength > 0 && ranges) ranges[0] = tokenizer->tokenRange;
        return 1;
    }
    CFIndex length = tokenizer->tokenRange.length;
    CFIndex count = 0, runStart = 0;
    int runClass = -1;
    for (CFIndex i = 0; i <= length; i++) {
        int cls = i < length ? __CFStringTokenizerCharClass(CFStringGetCharacterAtIndex(tokenizer->string, tokenizer->tokenRange.location + i)) : -1;
        if (cls != runClass) {
            if (runClass >= 0) {
                if (ranges && count < maxRangeLength) {
                    ranges[count] = CFRangeMake(tokenizer->tokenRange.location + runStart, i - runStart);
                }
                count++;
            }
            runStart = i;
            runClass = cls;
        }
    }
    return count;
}

CFStringRef CFStringTokenizerCopyBestStringLanguage(CFStringRef string, CFRange range) {
    fprintf(stderr, "CFStringTokenizerCopyBestStringLanguage: language guessing not implemented on ravynOS\n");
    return NULL;
}
