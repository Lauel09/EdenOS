/* NSRegularExpression.h -- ravynOS Foundation (Apple-compatible API).
 *
 * The pattern syntax and option values match Apple's NSRegularExpression;
 * the implementation uses ICU regular expressions (Apple documents ICU as
 * its pattern syntax).
 */

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSError.h>

typedef NSUInteger NSRegularExpressionOptions;
enum {
    NSRegularExpressionCaseInsensitive             = 1 << 0,
    NSRegularExpressionAllowCommentsAndWhitespace  = 1 << 1,
    NSRegularExpressionIgnoreMetacharacters        = 1 << 2,
    NSRegularExpressionDotMatchesLineSeparators    = 1 << 3,
    NSRegularExpressionAnchorsMatchLines           = 1 << 4,
    NSRegularExpressionUseUnixLineSeparators       = 1 << 5,
    NSRegularExpressionUseUnicodeWordBoundaries    = 1 << 6
};

typedef NSUInteger NSMatchingOptions;
enum {
    NSMatchingReportProgress         = 1 << 0,
    NSMatchingReportCompletion       = 1 << 1,
    NSMatchingAnchored               = 1 << 2,
    NSMatchingWithTransparentBounds  = 1 << 3,
    NSMatchingWithoutAnchoringBounds = 1 << 4
};

typedef NSUInteger NSMatchingFlags;
enum {
    NSMatchingProgress      = 1 << 0,
    NSMatchingCompleted     = 1 << 1,
    NSMatchingHitEnd        = 1 << 2,
    NSMatchingRequiredEnd   = 1 << 3,
    NSMatchingInternalError = 1 << 4
};

@class NSArray;
@class NSMutableString;
@class NSTextCheckingResult;

@interface NSRegularExpression : NSObject
{
    NSString *_pattern;
    NSUInteger _options;
    void *_internal;
}

+ (NSRegularExpression *)regularExpressionWithPattern:(NSString *)pattern
    options:(NSRegularExpressionOptions)options error:(NSError **)error;
- (id)initWithPattern:(NSString *)pattern options:(NSRegularExpressionOptions)options
    error:(NSError **)error;

- (NSString *)pattern;
- (NSUInteger)options;
- (NSUInteger)numberOfCaptureGroups;

+ (NSString *)escapedPatternForString:(NSString *)string;
+ (NSString *)escapedTemplateForString:(NSString *)string;

- (NSArray *)matchesInString:(NSString *)string options:(NSMatchingOptions)options
    range:(NSRange)range;
- (void)enumerateMatchesInString:(NSString *)string options:(NSMatchingOptions)options
    range:(NSRange)range usingBlock:(void (^)(NSTextCheckingResult *result,
    NSMatchingFlags flags, BOOL *stop))block;
- (NSUInteger)numberOfMatchesInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range;
- (NSTextCheckingResult *)firstMatchInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range;
- (NSRange)rangeOfFirstMatchInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range;
- (NSString *)stringByReplacingMatchesInString:(NSString *)string
    options:(NSMatchingOptions)options range:(NSRange)range withTemplate:(NSString *)templ;
- (NSString *)replacementStringForResult:(NSTextCheckingResult *)result
    inString:(NSString *)string offset:(NSInteger)offset template:(NSString *)templ;
- (void)replaceMatchesInString:(NSMutableString *)string
    options:(NSMatchingOptions)options range:(NSRange)range withTemplate:(NSString *)templ;
@end
