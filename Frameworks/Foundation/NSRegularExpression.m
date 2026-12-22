/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSString.h>
#import <Foundation/NSException.h>
#include <os/lock.h>
#include <unicode/uregex.h>
#include <unicode/utypes.h>
#include <stdlib.h>
#include <string.h>

@interface NSTextCheckingResult (A8RegularExpression)
- (id)initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range
    ranges:(NSRange *)ranges count:(NSUInteger)count properties:(NSDictionary *)properties;
@end

#define NSREGEX_CLONE_POOL_CAP 8

typedef struct {
    void (^block)(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop);
    BOOL stopped;
    int32_t steps;
} NSRegexProgressCtx;

static UBool _NSRegexMatchProgressCallback(const void *context, int32_t steps) {
    NSRegexProgressCtx *ctx = (NSRegexProgressCtx *)context;
    if (ctx == NULL || ctx->stopped) return FALSE;
    ctx->steps = steps;
    if (ctx->block != nil) {
        BOOL stop = NO;
        ctx->block(nil, NSMatchingProgress, &stop);
        if (stop) {
            ctx->stopped = YES;
            return FALSE;
        }
    }
    return TRUE;
}

@interface NSRegularExpression () <NSSecureCoding>
@end

@implementation NSRegularExpression {
    os_unfair_lock _poolLock;
    URegularExpression *_clonePool[NSREGEX_CLONE_POOL_CAP];
    int _clonePoolCount;
    NSUInteger _captureGroupCount;
}

+ (NSRegularExpression *)regularExpressionWithPattern:(NSString *)pattern
                                              options:(NSRegularExpressionOptions)options
                                                error:(NSError **)error {
    return [[[self alloc] initWithPattern:pattern options:options error:error] autorelease];
}

- (instancetype)initWithPattern:(NSString *)pattern
                        options:(NSRegularExpressionOptions)options
                          error:(NSError **)error {
    if (pattern == nil) {
        [self release];
        [NSException raise:NSInvalidArgumentException
                    format:@"NSRegularExpression pattern cannot be nil"];
        return nil;
    }
    self = [super init];
    if (!self) return nil;

    _pattern = [pattern copy];
    _options = options;
    _poolLock = OS_UNFAIR_LOCK_INIT;
    _clonePoolCount = 0;
    memset(_clonePool, 0, sizeof(_clonePool));

    uint32_t flags = 0;
    if (options & NSRegularExpressionCaseInsensitive)          flags |= UREGEX_CASE_INSENSITIVE;
    if (options & NSRegularExpressionAllowCommentsAndWhitespace) flags |= UREGEX_COMMENTS;
    if (options & NSRegularExpressionIgnoreMetacharacters)     flags |= UREGEX_LITERAL;
    if (options & NSRegularExpressionDotMatchesLineSeparators) flags |= UREGEX_DOTALL;
    if (options & NSRegularExpressionAnchorsMatchLines)        flags |= UREGEX_MULTILINE;
    if (options & NSRegularExpressionUseUnixLineSeparators)    flags |= UREGEX_UNIX_LINES;
    if (options & NSRegularExpressionUseUnicodeWordBoundaries) flags |= UREGEX_UWORD;

    NSUInteger len = [pattern length];
    UChar stackBuf[256];
    UChar *buf = (len <= 256) ? stackBuf : (UChar *)malloc(sizeof(UChar) * (len ? len : 1));
    if (!buf) {
        [self release];
        return nil;
    }
    if (len > 0) {
        [pattern getCharacters:buf range:NSMakeRange(0, len)];
    }

    UParseError pe;
    memset(&pe, 0, sizeof(pe));
    UErrorCode status = U_ZERO_ERROR;
    URegularExpression *rx = uregex_open(buf, (int32_t)len, flags, &pe, &status);
    if (buf != stackBuf) free(buf);

    if (U_FAILURE(status) || rx == NULL) {
        if (error) {
            NSString *desc = [NSString stringWithFormat:@"ICU regex compile error (%s) at offset %d",
                              u_errorName(status), pe.offset];
            NSDictionary *info = [NSDictionary dictionaryWithObject:desc forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:info];
        }
        [self release];
        return nil;
    }

    _internal = rx;
    UErrorCode gcStatus = U_ZERO_ERROR;
    int32_t gc = uregex_groupCount(rx, &gcStatus);
    _captureGroupCount = (U_SUCCESS(gcStatus) && gc > 0) ? (NSUInteger)gc : 0;
    return self;
}

- (void)dealloc {
    os_unfair_lock_lock(&_poolLock);
    for (int i = 0; i < _clonePoolCount; i++) {
        if (_clonePool[i] != NULL) {
            uregex_close(_clonePool[i]);
            _clonePool[i] = NULL;
        }
    }
    _clonePoolCount = 0;
    os_unfair_lock_unlock(&_poolLock);

    if (_internal) {
        uregex_close((URegularExpression *)_internal);
        _internal = NULL;
    }
    [_pattern release];
    [super dealloc];
}

- (URegularExpression *)_acquireRegexClone:(UErrorCode *)statusOut {
    URegularExpression *clone = NULL;
    UErrorCode status = U_ZERO_ERROR;
    os_unfair_lock_lock(&_poolLock);
    if (_clonePoolCount > 0) {
        clone = _clonePool[--_clonePoolCount];
        _clonePool[_clonePoolCount] = NULL;
    } else if (_internal != NULL) {
        clone = uregex_clone((const URegularExpression *)_internal, &status);
    }
    os_unfair_lock_unlock(&_poolLock);
    if (statusOut) *statusOut = status;
    return clone;
}

- (void)_releaseRegexClone:(URegularExpression *)clone {
    if (clone == NULL) return;
    UErrorCode s = U_ZERO_ERROR;
    uregex_setMatchCallback(clone, NULL, NULL, &s);
    s = U_ZERO_ERROR;
    UChar empty = 0;
    uregex_setText(clone, &empty, 0, &s);

    BOOL pooled = NO;
    os_unfair_lock_lock(&_poolLock);
    if (_clonePoolCount < NSREGEX_CLONE_POOL_CAP) {
        _clonePool[_clonePoolCount++] = clone;
        pooled = YES;
    }
    os_unfair_lock_unlock(&_poolLock);

    if (!pooled) {
        uregex_close(clone);
    }
}

- (NSString *)pattern { return _pattern; }
- (NSRegularExpressionOptions)options { return _options; }

- (NSUInteger)numberOfCaptureGroups {
    return _captureGroupCount;
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[NSRegularExpression class]]) return NO;
    NSRegularExpression *other = (NSRegularExpression *)object;
    return _options == other->_options &&
           (_pattern == other->_pattern || [_pattern isEqualToString:other->_pattern]);
}

- (NSUInteger)hash {
    return [_pattern hash] ^ (NSUInteger)_options;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_pattern forKey:@"NSPattern"];
    [coder encodeInt64:(int64_t)_options forKey:@"NSOptions"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *pattern = [coder decodeObjectOfClass:[NSString class] forKey:@"NSPattern"];
    NSRegularExpressionOptions options = (NSRegularExpressionOptions)[coder decodeInt64ForKey:@"NSOptions"];
    if (pattern == nil) {
        [self release];
        return nil;
    }
    return [self initWithPattern:pattern options:options error:NULL];
}

+ (NSString *)escapedPatternForString:(NSString *)string {
    if (!string) return nil;
    static NSString *const metachars = @"\\*?+[(){}^$|.[]";
    NSMutableString *out = [NSMutableString stringWithCapacity:[string length] + 8];
    NSUInteger len = [string length];
    for (NSUInteger i = 0; i < len; i++) {
        unichar c = [string characterAtIndex:i];
        if ([metachars rangeOfString:[NSString stringWithCharacters:&c length:1]].location != NSNotFound) {
            [out appendString:@"\\"];
        }
        [out appendFormat:@"%C", c];
    }
    return out;
}

+ (NSString *)escapedTemplateForString:(NSString *)string {
    if (!string) return nil;
    NSMutableString *out = [NSMutableString stringWithCapacity:[string length] + 8];
    NSUInteger len = [string length];
    for (NSUInteger i = 0; i < len; i++) {
        unichar c = [string characterAtIndex:i];
        if (c == '\\' || c == '$') [out appendString:@"\\"];
        [out appendFormat:@"%C", c];
    }
    return out;
}

- (void)enumerateMatchesInString:(NSString *)string
                         options:(NSMatchingOptions)options
                           range:(NSRange)range
                      usingBlock:(void (^)(NSTextCheckingResult *result,
                                           NSMatchingFlags flags,
                                           BOOL *stop))block {
    if (!string || !block || !_internal) return;
    NSUInteger slen = [string length];
    if (range.location > slen || range.length > slen - range.location) {
        [NSException raise:NSRangeException
                    format:@"Range {%lu, %lu} out of bounds for length %lu",
                           (unsigned long)range.location, (unsigned long)range.length,
                           (unsigned long)slen];
    }

    UErrorCode status = U_ZERO_ERROR;
    URegularExpression *rx = [self _acquireRegexClone:&status];
    if (U_FAILURE(status) || rx == NULL) {
        BOOL stop = NO;
        block(nil, NSMatchingInternalError, &stop);
        return;
    }

    UChar stackBuf[512];
    UChar *buf = (slen <= 512) ? stackBuf : (UChar *)malloc(sizeof(UChar) * (slen ? slen : 1));
    if (!buf) {
        [self _releaseRegexClone:rx];
        BOOL stop = NO;
        block(nil, NSMatchingInternalError, &stop);
        return;
    }
    if (slen > 0) {
        [string getCharacters:buf range:NSMakeRange(0, slen)];
    }

    uregex_setText(rx, buf, (int32_t)slen, &status);
    if (U_SUCCESS(status)) {
        uregex_setRegion(rx, (int32_t)range.location, (int32_t)(range.location + range.length), &status);
    }
    if (U_SUCCESS(status)) {
        uregex_useAnchoringBounds(rx, (options & NSMatchingWithoutAnchoringBounds) ? FALSE : TRUE, &status);
    }
    if (U_SUCCESS(status)) {
        uregex_useTransparentBounds(rx, (options & NSMatchingWithTransparentBounds) ? TRUE : FALSE, &status);
    }

    NSRegexProgressCtx progCtx;
    progCtx.block = block;
    progCtx.stopped = NO;
    progCtx.steps = 0;
    if (U_SUCCESS(status) && (options & NSMatchingReportProgress)) {
        uregex_setMatchCallback(rx, _NSRegexMatchProgressCallback, &progCtx, &status);
    }

    int32_t groupCount = U_SUCCESS(status) ? uregex_groupCount(rx, &status) : 0;
    if (groupCount < 0) groupCount = 0;
    NSUInteger numRanges = (NSUInteger)groupCount + 1;
    NSRange stackRanges[16];
    NSRange *ranges = (numRanges <= 16) ? stackRanges : (NSRange *)malloc(sizeof(NSRange) * numRanges);
    if (!ranges) {
        if (buf != stackBuf) free(buf);
        [self _releaseRegexClone:rx];
        BOOL stop = NO;
        block(nil, NSMatchingInternalError, &stop);
        return;
    }

    BOOL stop = NO;
    BOOL anchored = (options & NSMatchingAnchored) != 0;

    if (U_SUCCESS(status)) {
        uregex_reset(rx, (int32_t)range.location, &status);
    }

    while (U_SUCCESS(status) && !stop && !progCtx.stopped) {
        UBool found = anchored ? uregex_lookingAt(rx, -1, &status) : uregex_findNext(rx, &status);
        if (U_FAILURE(status) || !found) break;

        for (NSUInteger g = 0; g < numRanges; g++) {
            UErrorCode gs = U_ZERO_ERROR;
            int32_t s = uregex_start(rx, (int32_t)g, &gs);
            int32_t e = uregex_end(rx, (int32_t)g, &gs);
            if (U_SUCCESS(gs) && s >= 0 && e >= s) {
                ranges[g] = NSMakeRange((NSUInteger)s, (NSUInteger)(e - s));
            } else {
                ranges[g] = NSMakeRange(NSNotFound, 0);
            }
        }

        NSMatchingFlags mflags = 0;
        UErrorCode fs = U_ZERO_ERROR;
        if (uregex_hitEnd(rx, &fs) && U_SUCCESS(fs)) mflags |= NSMatchingHitEnd;
        fs = U_ZERO_ERROR;
        if (uregex_requireEnd(rx, &fs) && U_SUCCESS(fs)) mflags |= NSMatchingRequiredEnd;

        NSTextCheckingResult *res = [[[NSTextCheckingResult alloc]
            initWithResultType:NSTextCheckingTypeRegularExpression
                         range:ranges[0]
                        ranges:ranges
                         count:numRanges
                    properties:nil] autorelease];
        block(res, mflags, &stop);
        if (anchored) break;
    }

    if (!stop && !progCtx.stopped) {
        if (U_FAILURE(status) && status != U_REGEX_STOPPED_BY_CALLER) {
            block(nil, NSMatchingInternalError, &stop);
        } else if (options & NSMatchingReportCompletion) {
            NSMatchingFlags cflags = NSMatchingCompleted;
            UErrorCode fs = U_ZERO_ERROR;
            if (uregex_hitEnd(rx, &fs) && U_SUCCESS(fs)) cflags |= NSMatchingHitEnd;
            fs = U_ZERO_ERROR;
            if (uregex_requireEnd(rx, &fs) && U_SUCCESS(fs)) cflags |= NSMatchingRequiredEnd;
            block(nil, cflags, &stop);
        }
    }

    if (ranges != stackRanges) free(ranges);
    if (buf != stackBuf) free(buf);
    [self _releaseRegexClone:rx];
}

- (NSArray *)matchesInString:(NSString *)string
                     options:(NSMatchingOptions)options
                       range:(NSRange)range {
    NSMutableArray *arr = [NSMutableArray array];
    [self enumerateMatchesInString:string options:options range:range
                        usingBlock:^(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop) {
        if (result) [arr addObject:result];
    }];
    return arr;
}

- (NSUInteger)numberOfMatchesInString:(NSString *)string
                              options:(NSMatchingOptions)options
                                range:(NSRange)range {
    __block NSUInteger count = 0;
    [self enumerateMatchesInString:string options:options range:range
                        usingBlock:^(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop) {
        if (result) count++;
    }];
    return count;
}

- (NSTextCheckingResult *)firstMatchInString:(NSString *)string
                                     options:(NSMatchingOptions)options
                                       range:(NSRange)range {
    __block NSTextCheckingResult *first = nil;
    [self enumerateMatchesInString:string options:options range:range
                        usingBlock:^(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop) {
        if (result) {
            first = [result retain];
            *stop = YES;
        }
    }];
    return [first autorelease];
}

- (NSRange)rangeOfFirstMatchInString:(NSString *)string
                             options:(NSMatchingOptions)options
                               range:(NSRange)range {
    NSTextCheckingResult *res = [self firstMatchInString:string options:options range:range];
    return res ? [res range] : NSMakeRange(NSNotFound, 0);
}

- (NSString *)replacementStringForResult:(NSTextCheckingResult *)result
                                inString:(NSString *)string
                                  offset:(NSInteger)offset
                                template:(NSString *)templ {
    if (!templ) return @"";
    NSMutableString *out = [NSMutableString stringWithCapacity:[templ length]];
    NSUInteger tlen = [templ length];
    for (NSUInteger i = 0; i < tlen; i++) {
        unichar c = [templ characterAtIndex:i];
        if (c == '\\' && i + 1 < tlen) {
            i++;
            unichar n = [templ characterAtIndex:i];
            [out appendFormat:@"%C", n];
        } else if (c == '$' && i + 1 < tlen && result && string) {
            NSUInteger j = i + 1;
            NSUInteger group = 0;
            BOOL hasDigits = NO;
            while (j < tlen) {
                unichar d = [templ characterAtIndex:j];
                if (d >= '0' && d <= '9') {
                    group = group * 10 + (NSUInteger)(d - '0');
                    hasDigits = YES;
                    j++;
                } else {
                    break;
                }
            }
            if (hasDigits) {
                i = j - 1;
                if (group < [result numberOfRanges]) {
                    NSRange r = [result rangeAtIndex:group];
                    if (r.location != NSNotFound) {
                        NSInteger loc = (NSInteger)r.location + offset;
                        if (loc >= 0 && (NSUInteger)loc + r.length <= [string length]) {
                            [out appendString:[string substringWithRange:NSMakeRange((NSUInteger)loc, r.length)]];
                        }
                    }
                }
            } else {
                [out appendString:@"$"];
            }
        } else {
            [out appendFormat:@"%C", c];
        }
    }
    return out;
}

- (NSString *)stringByReplacingMatchesInString:(NSString *)string
                                       options:(NSMatchingOptions)options
                                         range:(NSRange)range
                                  withTemplate:(NSString *)templ {
    if (!string) return nil;
    NSMutableString *ms = [[string mutableCopy] autorelease];
    [self replaceMatchesInString:ms options:options range:range withTemplate:templ];
    return ms;
}

- (NSUInteger)replaceMatchesInString:(NSMutableString *)string
                             options:(NSMatchingOptions)options
                               range:(NSRange)range
                        withTemplate:(NSString *)templ {
    if (!string) return 0;
    NSArray *matches = [self matchesInString:string options:options range:range];
    NSInteger offset = 0;
    NSUInteger count = 0;
    for (NSTextCheckingResult *res in matches) {
        NSString *rep = [self replacementStringForResult:res inString:string offset:offset template:templ];
        NSRange r = [res range];
        NSRange adj = NSMakeRange((NSUInteger)((NSInteger)r.location + offset), r.length);
        [string replaceCharactersInRange:adj withString:rep];
        offset += (NSInteger)[rep length] - (NSInteger)r.length;
        count++;
    }
    return count;
}

@end
