/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSDataDetector.h>
#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSError.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSString.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSURL.h>
#include <unicode/udat.h>
#include <unicode/utypes.h>
#include <stdlib.h>
#include <string.h>

@interface NSDataDetector () <NSSecureCoding>
@end

@implementation NSDataDetector {
    NSRegularExpression *_isoDateRegex;
    NSRegularExpression *_slashDateRegex;
    NSRegularExpression *_namedDateRegex;
}

+ (NSDataDetector *)dataDetectorWithTypes:(NSTextCheckingTypes)checkingTypes
                                    error:(NSError **)error {
    return [[[self alloc] initWithTypes:checkingTypes error:error] autorelease];
}

- (instancetype)initWithTypes:(NSTextCheckingTypes)checkingTypes
                        error:(NSError **)error {
    NSTextCheckingTypes supported = NSTextCheckingTypeDate |
                                    NSTextCheckingTypeAddress |
                                    NSTextCheckingTypeLink |
                                    NSTextCheckingTypePhoneNumber |
                                    NSTextCheckingTypeTransitInformation;
    if ((checkingTypes & supported) == 0) {
        if (error) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:@"No supported checking types specified"
                                                             forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:info];
        }
        [self release];
        return nil;
    }

    self = [super initWithPattern:@"\\A\\z" options:0 error:error];
    if (!self) return nil;
    _checkingTypes = checkingTypes;

    if (checkingTypes & NSTextCheckingTypeLink) {
        _urlRegex = [[NSRegularExpression alloc]
            initWithPattern:@"\\b(?:https?|ftp)://[^\\s<>\"'\\)\\]]+|\\bwww\\.[A-Za-z0-9.-]+\\.[A-Za-z]{2,}(?:/[^\\s<>\"'\\)\\]]*)?"
                    options:NSRegularExpressionCaseInsensitive
                      error:NULL];
        _emailRegex = [[NSRegularExpression alloc]
            initWithPattern:@"\\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}\\b"
                    options:0
                      error:NULL];
    }
    if (checkingTypes & NSTextCheckingTypePhoneNumber) {
        _phoneRegex = [[NSRegularExpression alloc]
            initWithPattern:@"(?:\\+\\d{1,3}[\\s.-]?)?(?:\\(\\d{2,4}\\)[\\s.-]?|\\d{2,4}[\\s.-])\\d{3,4}[\\s.-]\\d{3,4}\\b"
                    options:0
                      error:NULL];
    }
    if (checkingTypes & NSTextCheckingTypeDate) {
        _isoDateRegex = [[NSRegularExpression alloc]
            initWithPattern:@"\\b(\\d{4}-\\d{2}-\\d{2})(?:[T ](\\d{2}:\\d{2}(?::\\d{2})?))?(?:\\s*(UTC|GMT|[+-]\\d{2}:?\\d{2}|Z))?\\b"
                    options:0
                      error:NULL];
        _slashDateRegex = [[NSRegularExpression alloc]
            initWithPattern:@"\\b(\\d{1,2})/(\\d{1,2})/(\\d{2,4})\\b"
                    options:0
                      error:NULL];
        _namedDateRegex = [[NSRegularExpression alloc]
            initWithPattern:@"\\b(?:Jan(?:uary)?|Feb(?:ruary)?|Mar(?:ch)?|Apr(?:il)?|May|Jun(?:e)?|Jul(?:y)?|Aug(?:ust)?|Sep(?:t(?:ember)?)?|Oct(?:ober)?|Nov(?:ember)?|Dec(?:ember)?)\\s+\\d{1,2},?\\s+\\d{4}\\b"
                    options:NSRegularExpressionCaseInsensitive
                      error:NULL];
    }
    if (checkingTypes & NSTextCheckingTypeAddress) {
        _addressRegex = [[NSRegularExpression alloc]
            initWithPattern:@"(?<![:\\d-])\\b(\\d{1,6}\\s+[A-Za-z0-9.'-]+(?:\\s+[A-Za-z0-9.'-]+){0,3}\\s+(?:St(?:reet)?|Ave(?:nue)?|Rd|Road|Blvd|Boulevard|Dr(?:ive)?|Ln|Lane|Way|Ct|Court|Pl(?:ace)?|Pkwy|Parkway|Loop|Cir(?:cle)?|Ter(?:race)?|Sq(?:uare)?|Trl|Trail)\\.?)(?:,\\s*([A-Za-z .'-]+),\\s*([A-Z]{2})\\s+(\\d{5}(?:-\\d{4})?))?\\b"
                    options:0
                      error:NULL];
    }
    return self;
}

- (void)dealloc {
    [_urlRegex release];
    [_emailRegex release];
    [_phoneRegex release];
    [_isoDateRegex release];
    [_slashDateRegex release];
    [_namedDateRegex release];
    [_addressRegex release];
    [super dealloc];
}

- (NSTextCheckingTypes)checkingTypes { return _checkingTypes; }

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInt64:(int64_t)_checkingTypes forKey:@"NSCheckingTypes"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSTextCheckingTypes types = (NSTextCheckingTypes)[coder decodeInt64ForKey:@"NSCheckingTypes"];
    return [self initWithTypes:types error:NULL];
}

static NSDate *_NSDataDetectorParseICUDate(NSString *str, const char *patternUTF8, NSTimeZone *tz) {
    if (str == nil || patternUTF8 == NULL) return nil;
    UErrorCode status = U_ZERO_ERROR;
    UChar pat[64];
    int32_t patLen = 0;
    for (const char *p = patternUTF8; *p && patLen < 63; p++) {
        pat[patLen++] = (UChar)(unsigned char)*p;
    }
    UChar tzBuf[64];
    int32_t tzLen = 0;
    NSString *tzName = tz ? [tz name] : @"UTC";
    if (tzName != nil) {
        NSUInteger n = [tzName length];
        if (n > 63) n = 63;
        [tzName getCharacters:tzBuf range:NSMakeRange(0, n)];
        tzLen = (int32_t)n;
    }

    UDateFormat *fmt = udat_open(UDAT_PATTERN, UDAT_PATTERN, "en_US_POSIX",
                                 tzLen > 0 ? tzBuf : NULL, tzLen,
                                 pat, patLen, &status);
    if (U_FAILURE(status) || fmt == NULL) return nil;

    NSUInteger slen = [str length];
    UChar stackBuf[128];
    UChar *sbuf = (slen <= 128) ? stackBuf : (UChar *)malloc(sizeof(UChar) * (slen ? slen : 1));
    if (!sbuf) {
        udat_close(fmt);
        return nil;
    }
    if (slen > 0) [str getCharacters:sbuf range:NSMakeRange(0, slen)];

    int32_t parsePos = 0;
    UDate ud = udat_parse(fmt, sbuf, (int32_t)slen, &parsePos, &status);
    if (sbuf != stackBuf) free(sbuf);
    udat_close(fmt);

    if (U_FAILURE(status) || parsePos == 0) return nil;
    return [NSDate dateWithTimeIntervalSince1970:(ud / 1000.0)];
}

static NSTimeZone *_NSDataDetectorParseTZ(NSString *tzStr) {
    if (tzStr == nil || [tzStr length] == 0) return nil;
    if ([tzStr isEqualToString:@"Z"] || [tzStr isEqualToString:@"UTC"] || [tzStr isEqualToString:@"GMT"]) {
        return [NSTimeZone timeZoneForSecondsFromGMT:0];
    }
    const char *s = [tzStr UTF8String];
    if (s && (s[0] == '+' || s[0] == '-')) {
        int sign = (s[0] == '-') ? -1 : 1;
        int hh = 0, mm = 0;
        if (strlen(s) == 6 && s[3] == ':') {
            hh = (s[1] - '0') * 10 + (s[2] - '0');
            mm = (s[4] - '0') * 10 + (s[5] - '0');
            return [NSTimeZone timeZoneForSecondsFromGMT:sign * (hh * 3600 + mm * 60)];
        } else if (strlen(s) == 5) {
            hh = (s[1] - '0') * 10 + (s[2] - '0');
            mm = (s[3] - '0') * 10 + (s[4] - '0');
            return [NSTimeZone timeZoneForSecondsFromGMT:sign * (hh * 3600 + mm * 60)];
        }
    }
    return [NSTimeZone timeZoneWithAbbreviation:tzStr];
}

- (void)enumerateMatchesInString:(NSString *)string
                         options:(NSMatchingOptions)options
                           range:(NSRange)range
                      usingBlock:(void (^)(NSTextCheckingResult *result,
                                           NSMatchingFlags flags,
                                           BOOL *stop))block {
    if (!string || !block) return;
    NSMutableArray *found = [NSMutableArray array];

    if (_urlRegex) {
        for (NSTextCheckingResult *m in [_urlRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            while ([sub length] > 0) {
                unichar last = [sub characterAtIndex:[sub length] - 1];
                if (last == '.' || last == ',' || last == ';' || last == ':' || last == '!' || last == '?') {
                    r.length--;
                    sub = [string substringWithRange:r];
                } else {
                    break;
                }
            }
            NSString *urlStr = ([sub rangeOfString:@"://"].location == NSNotFound)
                ? [@"http://" stringByAppendingString:sub]
                : sub;
            NSURL *url = [NSURL URLWithString:urlStr];
            if (url) {
                [found addObject:[NSTextCheckingResult linkCheckingResultWithRange:r URL:url]];
            }
        }
    }
    if (_emailRegex) {
        for (NSTextCheckingResult *m in [_emailRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            NSURL *url = [NSURL URLWithString:[@"mailto:" stringByAppendingString:sub]];
            if (url) {
                [found addObject:[NSTextCheckingResult linkCheckingResultWithRange:r URL:url]];
            }
        }
    }
    if (_phoneRegex) {
        for (NSTextCheckingResult *m in [_phoneRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            [found addObject:[NSTextCheckingResult phoneNumberCheckingResultWithRange:r phoneNumber:sub]];
        }
    }
    if (_isoDateRegex) {
        for (NSTextCheckingResult *m in [_isoDateRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSRange dateR = [m rangeAtIndex:1];
            NSRange timeR = [m rangeAtIndex:2];
            NSRange tzR   = [m rangeAtIndex:3];
            NSString *datePart = [string substringWithRange:dateR];
            NSString *timePart = (timeR.location != NSNotFound) ? [string substringWithRange:timeR] : nil;
            NSString *tzPart   = (tzR.location != NSNotFound) ? [string substringWithRange:tzR] : nil;
            NSTimeZone *tz = _NSDataDetectorParseTZ(tzPart);
            NSTimeZone *parseTZ = tz ? tz : [NSTimeZone timeZoneForSecondsFromGMT:0];
            NSDate *parsed = nil;
            NSTimeInterval duration = 0.0;
            if (timePart != nil) {
                NSString *combined = [NSString stringWithFormat:@"%@ %@", datePart, timePart];
                const char *pat = ([timePart length] == 8) ? "yyyy-MM-dd HH:mm:ss" : "yyyy-MM-dd HH:mm";
                parsed = _NSDataDetectorParseICUDate(combined, pat, parseTZ);
                duration = 3600.0;
            } else {
                parsed = _NSDataDetectorParseICUDate(datePart, "yyyy-MM-dd", parseTZ);
                duration = 86400.0;
            }
            if (parsed != nil) {
                [found addObject:[NSTextCheckingResult dateCheckingResultWithRange:r
                                                                              date:parsed
                                                                          timeZone:tz
                                                                          duration:duration]];
            }
        }
    }
    if (_slashDateRegex) {
        for (NSTextCheckingResult *m in [_slashDateRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            NSDate *parsed = _NSDataDetectorParseICUDate(sub, "M/d/yyyy", [NSTimeZone timeZoneForSecondsFromGMT:0]);
            if (parsed != nil) {
                [found addObject:[NSTextCheckingResult dateCheckingResultWithRange:r
                                                                              date:parsed
                                                                          timeZone:nil
                                                                          duration:86400.0]];
            }
        }
    }
    if (_namedDateRegex) {
        for (NSTextCheckingResult *m in [_namedDateRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSString *sub = [string substringWithRange:r];
            NSDate *parsed = _NSDataDetectorParseICUDate(sub, "MMMM d, yyyy", [NSTimeZone timeZoneForSecondsFromGMT:0]);
            if (parsed == nil) {
                parsed = _NSDataDetectorParseICUDate(sub, "MMM d, yyyy", [NSTimeZone timeZoneForSecondsFromGMT:0]);
            }
            if (parsed == nil) {
                parsed = _NSDataDetectorParseICUDate(sub, "MMMM d yyyy", [NSTimeZone timeZoneForSecondsFromGMT:0]);
            }
            if (parsed != nil) {
                [found addObject:[NSTextCheckingResult dateCheckingResultWithRange:r
                                                                              date:parsed
                                                                          timeZone:nil
                                                                          duration:86400.0]];
            }
        }
    }
    if (_addressRegex) {
        for (NSTextCheckingResult *m in [_addressRegex matchesInString:string options:0 range:range]) {
            NSRange r = [m range];
            NSMutableDictionary *comps = [NSMutableDictionary dictionary];
            NSRange streetR = [m rangeAtIndex:1];
            if (streetR.location != NSNotFound) {
                [comps setObject:[string substringWithRange:streetR] forKey:NSTextCheckingStreetKey];
            }
            if ([m numberOfRanges] > 2) {
                NSRange cityR = [m rangeAtIndex:2];
                if (cityR.location != NSNotFound) {
                    [comps setObject:[[string substringWithRange:cityR] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]]
                              forKey:NSTextCheckingCityKey];
                }
            }
            if ([m numberOfRanges] > 3) {
                NSRange stateR = [m rangeAtIndex:3];
                if (stateR.location != NSNotFound) {
                    [comps setObject:[string substringWithRange:stateR] forKey:NSTextCheckingStateKey];
                }
            }
            if ([m numberOfRanges] > 4) {
                NSRange zipR = [m rangeAtIndex:4];
                if (zipR.location != NSNotFound) {
                    [comps setObject:[string substringWithRange:zipR] forKey:NSTextCheckingZIPKey];
                }
            }
            [found addObject:[NSTextCheckingResult addressCheckingResultWithRange:r components:comps]];
        }
    }

    [found sortUsingComparator:^NSComparisonResult(NSTextCheckingResult *a, NSTextCheckingResult *b) {
        NSUInteger la = [a range].location, lb = [b range].location;
        if (la < lb) return NSOrderedAscending;
        if (la > lb) return NSOrderedDescending;
        NSUInteger na = [a range].length, nb = [b range].length;
        if (na > nb) return NSOrderedAscending;
        if (na < nb) return NSOrderedDescending;
        return NSOrderedSame;
    }];

    BOOL stop = NO;
    NSUInteger lastEnd = 0;
    for (NSTextCheckingResult *res in found) {
        NSRange rr = [res range];
        if (rr.location < lastEnd) continue;
        lastEnd = rr.location + rr.length;
        block(res, 0, &stop);
        if (stop) break;
    }

    if (!stop && (options & NSMatchingReportCompletion)) {
        block(nil, NSMatchingCompleted, &stop);
    }
}

@end
