/* SPDX-License-Identifier: MPL-2.0
 * NSDataDetector.m -- ICU NSRegularExpression-backed data detector for
 * links/URLs, email addresses, phone numbers, dates, and street addresses.
 */
#import <Foundation/NSDataDetector.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>

static NSComparisonResult compareCheckingResults(id a, id b, void *ctx)
{
    (void)ctx;
    NSRange ra = [(NSTextCheckingResult *)a range];
    NSRange rb = [(NSTextCheckingResult *)b range];
    if (ra.location < rb.location) return NSOrderedAscending;
    if (ra.location > rb.location) return NSOrderedDescending;
    if (ra.length > rb.length) return NSOrderedAscending;
    if (ra.length < rb.length) return NSOrderedDescending;
    return NSOrderedSame;
}

@implementation NSDataDetector

+ (NSDataDetector *)dataDetectorWithTypes:(NSTextCheckingTypes)checkingTypes error:(NSError **)error
{
    return [[[self alloc] initWithTypes:checkingTypes error:error] autorelease];
}

- (instancetype)initWithTypes:(NSTextCheckingTypes)checkingTypes error:(NSError **)error
{
    if (checkingTypes == 0) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:2048
                                     userInfo:[NSDictionary dictionaryWithObject:@"No checking types specified"
                                                                          forKey:NSLocalizedDescriptionKey]];
        }
        [self release];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        _checkingTypes = checkingTypes;
        if (checkingTypes & NSTextCheckingTypeLink) {
            _urlRegex = [[NSRegularExpression alloc]
                initWithPattern:@"\\b(?:https?|ftp|file)://[^\\s<>\"'\\)\\]]+"
                        options:NSRegularExpressionCaseInsensitive
                          error:error];
            _emailRegex = [[NSRegularExpression alloc]
                initWithPattern:@"\\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}\\b"
                        options:0
                          error:NULL];
        }
        if (checkingTypes & NSTextCheckingTypePhoneNumber) {
            _phoneRegex = [[NSRegularExpression alloc]
                initWithPattern:@"(?:\\+\\d{1,3}[\\s.-]?)?(?:\\(\\d{3}\\)|\\d{3})[\\s.-]\\d{3}[\\s.-]\\d{4}\\b"
                        options:0
                          error:NULL];
        }
        if (checkingTypes & NSTextCheckingTypeDate) {
            _dateRegex = [[NSRegularExpression alloc]
                initWithPattern:@"\\b(?:\\d{4}-\\d{2}-\\d{2}|\\d{1,2}/\\d{1,2}/\\d{2,4}|(?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)[a-z]*\\s+\\d{1,2},?\\s+\\d{4})\\b"
                        options:NSRegularExpressionCaseInsensitive
                          error:NULL];
        }
        if (checkingTypes & NSTextCheckingTypeAddress) {
            _addressRegex = [[NSRegularExpression alloc]
                initWithPattern:@"\\b\\d{1,6}\\s+[A-Za-z0-9.\\s]{2,40}\\b(?:Street|St|Avenue|Ave|Road|Rd|Boulevard|Blvd|Drive|Dr|Lane|Ln|Way|Court|Ct|Place|Pl)\\b\\.?"
                        options:NSRegularExpressionCaseInsensitive
                          error:NULL];
        }
    }
    return self;
}

- (void)dealloc
{
    [_urlRegex release];
    [_emailRegex release];
    [_phoneRegex release];
    [_dateRegex release];
    [_addressRegex release];
    [super dealloc];
}

- (NSTextCheckingTypes)checkingTypes
{
    return _checkingTypes;
}

- (NSString *)pattern
{
    return nil;
}

- (NSUInteger)options
{
    return 0;
}

- (NSUInteger)numberOfCaptureGroups
{
    return 0;
}

- (NSArray *)_collectMatchesInString:(NSString *)string options:(NSMatchingOptions)options range:(NSRange)range
{
    if (string == nil || range.location == NSNotFound) {
        return [NSArray array];
    }
    NSUInteger len = [string length];
    if (range.location > len) {
        return [NSArray array];
    }
    if (range.location + range.length > len) {
        range.length = len - range.location;
    }

    NSMutableArray *raw = [NSMutableArray array];

    if (_urlRegex != nil) {
        NSArray *matches = [_urlRegex matchesInString:string options:options range:range];
        for (NSTextCheckingResult *m in matches) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            /* Trim trailing punctuation that is normally sentence-ending. */
            while ([sub length] > 0) {
                unichar last = [sub characterAtIndex:[sub length] - 1];
                if (last == '.' || last == ',' || last == ';' || last == ':' || last == '!' || last == '?') {
                    r.length--;
                    sub = [string substringWithRange:r];
                } else {
                    break;
                }
            }
            NSURL *url = [NSURL URLWithString:sub];
            if (url != nil) {
                [raw addObject:[NSTextCheckingResult linkCheckingResultWithRange:r URL:url]];
            }
        }
    }

    if (_emailRegex != nil) {
        NSArray *matches = [_emailRegex matchesInString:string options:options range:range];
        for (NSTextCheckingResult *m in matches) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            NSURL *url = [NSURL URLWithString:[@"mailto:" stringByAppendingString:sub]];
            if (url != nil) {
                [raw addObject:[NSTextCheckingResult linkCheckingResultWithRange:r URL:url]];
            }
        }
    }

    if (_phoneRegex != nil) {
        NSArray *matches = [_phoneRegex matchesInString:string options:options range:range];
        for (NSTextCheckingResult *m in matches) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            [raw addObject:[NSTextCheckingResult phoneNumberCheckingResultWithRange:r phoneNumber:sub]];
        }
    }

    if (_dateRegex != nil) {
        NSArray *matches = [_dateRegex matchesInString:string options:options range:range];
        if ([matches count] > 0) {
            NSDateFormatter *iso = [[[NSDateFormatter alloc] init] autorelease];
            [iso setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
            [iso setDateFormat:@"yyyy-MM-dd"];

            NSDateFormatter *slash = [[[NSDateFormatter alloc] init] autorelease];
            [slash setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
            [slash setDateFormat:@"MM/dd/yyyy"];

            for (NSTextCheckingResult *m in matches) {
                NSRange r = [m range];
                NSString *sub = [string substringWithRange:r];
                NSDate *dt = [iso dateFromString:sub];
                if (dt == nil) dt = [slash dateFromString:sub];
                if (dt == nil) dt = [NSDate date];
                [raw addObject:[NSTextCheckingResult dateCheckingResultWithRange:r date:dt]];
            }
        }
    }

    if (_addressRegex != nil) {
        NSArray *matches = [_addressRegex matchesInString:string options:options range:range];
        for (NSTextCheckingResult *m in matches) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            NSDictionary *comps = [NSDictionary dictionaryWithObject:sub forKey:@"Street"];
            [raw addObject:[NSTextCheckingResult addressCheckingResultWithRange:r components:comps]];
        }
    }

    [raw sortUsingFunction:compareCheckingResults context:NULL];

    /* Deduplicate overlapping ranges, keeping earlier / longer matches. */
    NSMutableArray *filtered = [NSMutableArray arrayWithCapacity:[raw count]];
    NSUInteger lastEnd = 0;
    for (NSTextCheckingResult *res in raw) {
        NSRange r = [res range];
        if (r.location >= lastEnd) {
            [filtered addObject:res];
            lastEnd = r.location + r.length;
        }
    }
    return filtered;
}

- (void)enumerateMatchesInString:(NSString *)string
                         options:(NSMatchingOptions)options
                           range:(NSRange)range
                      usingBlock:(void (^)(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop))block
{
    if (block == nil) return;
    NSArray *matches = [self _collectMatchesInString:string options:options range:range];
    BOOL stop = NO;
    for (NSTextCheckingResult *res in matches) {
        block(res, 0, &stop);
        if (stop) break;
    }
    if (!stop && (options & NSMatchingReportCompletion)) {
        block(nil, NSMatchingCompleted, &stop);
    }
}

- (NSArray *)matchesInString:(NSString *)string options:(NSMatchingOptions)options range:(NSRange)range
{
    return [self _collectMatchesInString:string options:options range:range];
}

- (NSUInteger)numberOfMatchesInString:(NSString *)string options:(NSMatchingOptions)options range:(NSRange)range
{
    return [[self _collectMatchesInString:string options:options range:range] count];
}

- (NSTextCheckingResult *)firstMatchInString:(NSString *)string options:(NSMatchingOptions)options range:(NSRange)range
{
    NSArray *matches = [self _collectMatchesInString:string options:options range:range];
    return [matches count] > 0 ? [matches objectAtIndex:0] : nil;
}

- (NSRange)rangeOfFirstMatchInString:(NSString *)string options:(NSMatchingOptions)options range:(NSRange)range
{
    NSTextCheckingResult *first = [self firstMatchInString:string options:options range:range];
    return first ? [first range] : NSMakeRange(NSNotFound, 0);
}

@end
