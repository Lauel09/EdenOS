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
#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSZone.h>
#include <unicode/uregex.h>
#include <stdlib.h>

/* NSTextCheckingResult's designated initialiser exists in ravyn's
 * implementation but is not public API. */
@interface NSTextCheckingResult (A8RegularExpression)
- (id)initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range
    properties:(NSDictionary *)properties;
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
            *error = [NSError errorWithDomain:@"NSCocoaErrorDomain" code:2048 userInfo:nil];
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
        if (c == '\\' || c == '.' || c == '^' || c == '$' || c == '|' ||
            c == '?' || c == '*' || c == '+' || c == '(' || c == ')' ||
            c == '[' || c == ']' || c == '{' || c == '}')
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
    int32_t start = (int32_t)range.location;
    int32_t end = start + (int32_t)range.length;
    while (!U_FAILURE(status) && uregex_find((URegularExpression *)_internal, start, &status)) {
        int32_t ms = uregex_start((URegularExpression *)_internal, 0, &status);
        int32_t me = uregex_end((URegularExpression *)_internal, 0, &status);
        if (U_FAILURE(status) || me > end) break;
        NSTextCheckingResult *match = [[NSTextCheckingResult alloc]
            initWithResultType:NSTextCheckingTypeRegularExpression
                         range:NSMakeRange(ms, me - ms) properties:nil];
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

- (NSString *)stringByReplacingMatchesInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range withTemplate:(NSString *)templ
{
    NSMutableString *result = [NSMutableString string];
    NSUInteger cursor = 0;
    NSUInteger end = range.location + range.length;
    NSArray *matches = [self matchesInString:string options:options range:range];
    for (NSTextCheckingResult *match in matches) {
        NSRange r = [match range];
        if (r.location > cursor)
            [result appendString:[string substringWithRange:NSMakeRange(cursor, r.location - cursor)]];
        [result appendString:templ];
        cursor = r.location + r.length;
    }
    if (cursor < [string length])
        [result appendString:[string substringFromIndex:cursor]];
    return result;
}

@end
