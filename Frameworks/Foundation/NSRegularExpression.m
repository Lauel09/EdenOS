/* NSRegularExpression.m -- ravynOS Foundation, ICU-backed.
 *
 * Apple: NSRegularExpression.h documents ICU-compatible pattern syntax and
 * the option bit values below.  ICU: unicode/uregex.h.  Match ranges are
 * returned in NSString (UTF-16) indices, as Apple does.
 */

#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSZone.h>
#include <unicode/uregex.h>
#include <stdlib.h>

/* NSTextCheckingResult's designated initialiser exists in ravyn's
 * implementation but is not public API. */
@interface NSTextCheckingResult (A8RegularExpression)
- (id)initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range
    properties:(NSDictionary *)properties;
- (id)initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range
    ranges:(NSRange *)ranges count:(NSUInteger)count properties:(NSDictionary *)properties;
@end

static UChar *A8UChars(NSString *string, NSUInteger *lengthp) {
    NSUInteger length = [string length];
    UChar *buffer = (UChar *)malloc((length + 1) * sizeof(UChar));
    if (buffer == NULL) return NULL;
    [string getCharacters:(unichar *)buffer range:NSMakeRange(0, length)];
    buffer[length] = 0;
    if (lengthp) *lengthp = length;
    return buffer;
}

static int32_t A8ICUOptions(NSRegularExpressionOptions options) {
    int32_t flags = 0;
    if (options & NSRegularExpressionCaseInsensitive)            flags |= UREGEX_CASE_INSENSITIVE;
    if (options & NSRegularExpressionAllowCommentsAndWhitespace) flags |= UREGEX_COMMENTS;
    if (options & NSRegularExpressionIgnoreMetacharacters)       flags |= UREGEX_LITERAL;
    if (options & NSRegularExpressionDotMatchesLineSeparators)   flags |= UREGEX_DOTALL;
    if (options & NSRegularExpressionAnchorsMatchLines)          flags |= UREGEX_MULTILINE;
    if (options & NSRegularExpressionUseUnixLineSeparators)      flags |= UREGEX_UNIX_LINES;
    if (options & NSRegularExpressionUseUnicodeWordBoundaries)   flags |= UREGEX_UWORD;
    return flags;
}

@implementation NSRegularExpression

+ (NSRegularExpression *)regularExpressionWithPattern:(NSString *)pattern
    options:(NSRegularExpressionOptions)options error:(NSError **)error
{
    return [[[self alloc] initWithPattern:pattern options:options error:error] autorelease];
}

- (id)initWithPattern:(NSString *)pattern options:(NSRegularExpressionOptions)options
    error:(NSError **)error
{
    self = [super init];
    if (self == nil) return nil;
    NSUInteger length = 0;
    UChar *chars = A8UChars(pattern, &length);
    if (chars == NULL) { [self release]; return nil; }
    UErrorCode status = U_ZERO_ERROR;
    URegularExpression *re = uregex_open(chars, (int32_t)length,
                                         A8ICUOptions(options), NULL, &status);
    free(chars);
    if (U_FAILURE(status) || re == NULL) {
        if (error != NULL)
            *error = [NSError errorWithDomain:@"NSCocoaErrorDomain" code:2048 userInfo:[NSDictionary dictionaryWithObject:[NSString stringWithFormat:@"The value \u201c%@\u201d is invalid.", pattern] forKey:NSLocalizedDescriptionKey]];
        [self release];
        return nil;
    }
    _pattern = [pattern copy];
    _options = options;
    _internal = re;
    return self;
}

- (void)dealloc {
    if (_internal != NULL) uregex_close((URegularExpression *)_internal);
    [_pattern release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (NSString *)pattern { return _pattern; }
- (NSUInteger)options { return _options; }

- (NSUInteger)numberOfCaptureGroups {
    if (_internal == NULL) return 0;
    UErrorCode status = U_ZERO_ERROR;
    int32_t count = uregex_groupCount((URegularExpression *)_internal, &status);
    return U_FAILURE(status) ? 0 : (NSUInteger)count;
}

+ (NSString *)escapedPatternForString:(NSString *)string {
    NSMutableString *result = [NSMutableString stringWithCapacity:[string length]];
    NSUInteger i, length = [string length];
    for (i = 0; i < length; i++) {
        unichar c = [string characterAtIndex:i];
        /* Host-pinned set: ] is not escaped (F168 survey escaped). */
        if (c == '\\' || c == '.' || c == '^' || c == '$' || c == '|' ||
            c == '?' || c == '*' || c == '+' || c == '(' || c == ')' ||
            c == '[' || c == '{' || c == '}')
            [result appendString:@"\\"];
        [result appendFormat:@"%C", c];
    }
    return result;
}

- (NSArray *)matchesInString:(NSString *)string options:(NSMatchingOptions)options
    range:(NSRange)range
{
    NSMutableArray *result = [NSMutableArray array];
    if (_internal == NULL) return result;
    NSUInteger length = 0;
    UChar *chars = A8UChars(string, &length);
    if (chars == NULL) return result;
    UErrorCode status = U_ZERO_ERROR;
    uregex_setText((URegularExpression *)_internal, chars, (int32_t)length, &status);
    int32_t regionStart = (int32_t)range.location;
    int32_t start = regionStart;
    int32_t end = start + (int32_t)range.length;
    uregex_setRegion((URegularExpression *)_internal, start, end, &status);
    uregex_useTransparentBounds((URegularExpression *)_internal, (options & NSMatchingWithTransparentBounds) ? true : false, &status);
    uregex_useAnchoringBounds((URegularExpression *)_internal, (options & NSMatchingWithoutAnchoringBounds) ? false : true, &status);
    BOOL anchored = (options & NSMatchingAnchored) != 0;
    /* uregex_find(re, pos) restarts at pos and drops the region settings,
       so position the matcher with reset (which keeps the region) and
       iterate with findNext, which honours it. ICU: uregex.h. */
    uregex_reset((URegularExpression *)_internal, start, &status);
    while (!U_FAILURE(status) &&
           uregex_findNext((URegularExpression *)_internal, &status)) {
        int32_t ms = uregex_start((URegularExpression *)_internal, 0, &status);
        int32_t me = uregex_end((URegularExpression *)_internal, 0, &status);
        if (U_FAILURE(status) || ms >= end) break;
        /* A match that runs past the region end is clipped to it, not
           dropped (host: [0-9]+ over "a12b345" region {1,4}). */
        if (me > end) me = end;
        if (anchored && ms != regionStart) break;
        int32_t groups = uregex_groupCount((URegularExpression *)_internal, &status);
        NSUInteger rangeCount = (groups > 0) ? (NSUInteger)groups + 1 : 1;
        NSRange *ranges = (NSRange *)malloc(sizeof(NSRange) * rangeCount);
        ranges[0] = NSMakeRange(ms, me - ms);
        int32_t g;
        for (g = 1; g <= groups; g++) {
            int32_t gs = uregex_start((URegularExpression *)_internal, g, &status);
            int32_t ge = uregex_end((URegularExpression *)_internal, g, &status);
            if (U_FAILURE(status) || gs < 0 || ge < gs)
                ranges[g] = NSMakeRange(NSNotFound, 0);
            else
                ranges[g] = NSMakeRange(gs, ge - gs);
        }
        NSTextCheckingResult *match = [[NSTextCheckingResult alloc]
            initWithResultType:NSTextCheckingTypeRegularExpression
                         range:NSMakeRange(ms, me - ms)
                        ranges:ranges count:rangeCount properties:nil];
        free(ranges);
        if (match != nil) { [result addObject:match]; [match release]; }
        start = (me > ms) ? me : ms + 1;
        if (start > end) break;
    }
    free(chars);
    return result;
}

- (NSUInteger)numberOfMatchesInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range
{
    return [[self matchesInString:string options:options range:range] count];
}

- (void)enumerateMatchesInString:(NSString *)string options:(NSMatchingOptions)options
    range:(NSRange)range usingBlock:(void (^)(NSTextCheckingResult *result,
    NSMatchingFlags flags, BOOL *stop))block
{
    BOOL stop = NO;
    if (block == nil) {
        [NSException raise:NSInvalidArgumentException format:
            @"*** -[NSRegularExpression enumerateMatchesInString:options:range:usingBlock:]: block is nil"];
        return;
    }
    for (NSTextCheckingResult *match in [self matchesInString:string options:options range:range]) {
        block(match, 0, &stop);
        if (stop) break;
    }
    if (!stop && (options & NSMatchingReportCompletion))
        block(nil, NSMatchingCompleted, &stop);
}

- (NSTextCheckingResult *)firstMatchInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range
{
    NSArray *matches = [self matchesInString:string options:options range:range];
    return [matches count] > 0 ? [matches objectAtIndex:0] : nil;
}

- (NSRange)rangeOfFirstMatchInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range
{
    NSTextCheckingResult *match = [self firstMatchInString:string options:options range:range];
    return match == nil ? NSMakeRange(NSNotFound, 0) : [match range];
}

static NSString *A8ExpandTemplate(NSString *templ, NSTextCheckingResult *match, NSString *source, NSInteger offset) {
    NSMutableString *out = [NSMutableString stringWithCapacity:[templ length]];
    NSUInteger i, n = [templ length];
    for (i = 0; i < n; i++) {
        unichar c = [templ characterAtIndex:i];
        if (c == '\\' && i + 1 < n) {
            [out appendFormat:@"%C", [templ characterAtIndex:i + 1]];
            i++;
        } else if (c == '$' && i + 1 < n) {
            NSUInteger j = i + 1, index = 0;
            BOOL digits = NO;
            while (j < n) {
                unichar d = [templ characterAtIndex:j];
                if (d < '0' || d > '9') break;
                index = index * 10 + (d - '0');
                digits = YES;
                j++;
            }
            if (!digits) {
                [out appendString:@"$"];
                continue;
            }
            NSRange r = [match rangeAtIndex:index];
            if (r.location != NSNotFound)
                [out appendString:[source substringWithRange:
                    NSMakeRange(r.location + offset, r.length)]];
            i = j - 1;
        } else {
            [out appendFormat:@"%C", c];
        }
    }
    return out;
}

- (NSString *)replacementStringForResult:(NSTextCheckingResult *)result
    inString:(NSString *)string offset:(NSInteger)offset template:(NSString *)templ
{
    if (result == nil || string == nil || templ == nil)
        [NSException raise:NSInvalidArgumentException format:
            @"*** -[NSRegularExpression replacementStringForResult:inString:offset:template:]: nil argument"];
    return A8ExpandTemplate(templ, result, string, offset);
}

+ (NSString *)escapedTemplateForString:(NSString *)string {
    NSMutableString *result = [NSMutableString stringWithCapacity:[string length]];
    NSUInteger i, length = [string length];
    for (i = 0; i < length; i++) {
        unichar c = [string characterAtIndex:i];
        if (c == '\\' || c == '$')
            [result appendString:@"\\"];
        [result appendFormat:@"%C", c];
    }
    return result;
}

- (NSString *)stringByReplacingMatchesInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range withTemplate:(NSString *)templ
{
    NSMutableString *result = [NSMutableString string];
    NSUInteger cursor = 0;
    NSArray *matches = [self matchesInString:string options:options range:range];
    for (NSTextCheckingResult *match in matches) {
        NSRange r = [match range];
        if (r.location > cursor)
            [result appendString:[string substringWithRange:NSMakeRange(cursor, r.location - cursor)]];
        [result appendString:A8ExpandTemplate(templ, match, string, 0)];
        cursor = r.location + r.length;
    }
    if (cursor < [string length])
        [result appendString:[string substringFromIndex:cursor]];
    return result;
}

- (void)replaceMatchesInString:(NSMutableString *)string
    options:(NSMatchingOptions)options range:(NSRange)range withTemplate:(NSString *)templ
{
    NSString *replaced = [self stringByReplacingMatchesInString:string options:options
        range:range withTemplate:templ];
    [string setString:replaced];
}

@end
