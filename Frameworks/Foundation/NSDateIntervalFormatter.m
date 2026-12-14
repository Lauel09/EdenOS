/* ravynOS NSDateIntervalFormatter, clean-room from the public SDK header
   and host behaviour probes (en_US_POSIX goldens in tools/tests/F34-fmt). */
#import <Foundation/NSDateIntervalFormatter.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSDateComponents.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <Foundation/NSMutableString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSCharacterSet.h>
#import <CoreFoundation/CoreFoundation.h>
extern const CFStringRef kCFDateFormatterTimeZoneKey;
extern const CFStringRef kCFDateFormatterCalendar;

enum {
    F34TokLiteral = 0,
    F34TokDate,
    F34TokTimeCore,
    F34TokTimeSuffix,
    F34TokOther
};

@implementation NSDateIntervalFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _locale = [[NSLocale currentLocale] copy];
        id cal = [_locale objectForKey:NSLocaleCalendar];
        _calendar = cal ? [cal copy] : [[NSCalendar currentCalendar] copy];
        _timeZone = [[NSTimeZone defaultTimeZone] copy];
        _dateTemplate = [@"" copy];
        _dateStyle = NSDateIntervalFormatterNoStyle;
        _timeStyle = NSDateIntervalFormatterNoStyle;
    }
    return self;
}

- (void)dealloc {
    [_locale release];
    [_calendar release];
    [_timeZone release];
    [_dateTemplate release];
    [super dealloc];
}

- (NSLocale *)locale { return _locale; }
- (void)setLocale:(NSLocale *)locale {
    [_locale release];
    _locale = locale ? [locale copy] : [[NSLocale currentLocale] copy];
}

- (NSCalendar *)calendar { return _calendar; }
- (void)setCalendar:(NSCalendar *)calendar {
    [_calendar release];
    _calendar = calendar ? [calendar copy] : [[[NSLocale currentLocale] objectForKey:NSLocaleCalendar] copy];
    if (_calendar == nil)
        _calendar = [[NSCalendar currentCalendar] copy];
}

- (NSTimeZone *)timeZone { return _timeZone; }
- (void)setTimeZone:(NSTimeZone *)timeZone {
    [_timeZone release];
    _timeZone = timeZone ? [timeZone copy] : [[NSTimeZone defaultTimeZone] copy];
}

- (NSDateIntervalFormatterStyle)dateStyle { return _dateStyle; }
- (void)setDateStyle:(NSDateIntervalFormatterStyle)style {
    _dateStyle = style;
    [_dateTemplate release];
    _dateTemplate = [@"" copy];
}

- (NSDateIntervalFormatterStyle)timeStyle { return _timeStyle; }
- (void)setTimeStyle:(NSDateIntervalFormatterStyle)style {
    _timeStyle = style;
    [_dateTemplate release];
    _dateTemplate = [@"" copy];
}

- (CFLocaleRef)_cfLocaleCreate {
    NSString *ident = [_locale respondsToSelector:@selector(localeIdentifier)] ? [_locale localeIdentifier] : nil;
    CFLocaleRef loc = NULL;
    if ([ident length] > 0)
        loc = CFLocaleCreate(NULL, (CFStringRef)ident);
    if (loc == NULL)
        loc = (CFLocaleRef)CFLocaleGetSystem();
    return loc;
}

- (NSString *)_patternFromStyles {
    if (_dateStyle == NSDateIntervalFormatterNoStyle && _timeStyle == NSDateIntervalFormatterNoStyle)
        return @"";
    CFLocaleRef loc = [self _cfLocaleCreate];
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, (CFDateFormatterStyle)_timeStyle);
    CFStringRef pattern = fmt ? CFDateFormatterGetFormat(fmt) : NULL;
    NSString *result = pattern ? [[(NSString *)pattern retain] autorelease] : @"";
    if (fmt) CFRelease(fmt);
    NSString *ident = [_locale respondsToSelector:@selector(localeIdentifier)] ? [_locale localeIdentifier] : nil;
    if ([result length] > 0 && _dateStyle != NSDateIntervalFormatterNoStyle && _timeStyle != NSDateIntervalFormatterNoStyle && [ident hasPrefix:@"en_US"]) {
        CFDateFormatterRef dfmt = CFDateFormatterCreate(NULL, loc, (CFDateFormatterStyle)_dateStyle, kCFDateFormatterNoStyle);
        CFStringRef dpat = dfmt ? CFDateFormatterGetFormat(dfmt) : NULL;
        NSString *datePat = dpat ? (NSString *)dpat : nil;
        CFDateFormatterRef tfmt = CFDateFormatterCreate(NULL, loc, kCFDateFormatterNoStyle, (CFDateFormatterStyle)_timeStyle);
        CFStringRef tpat = tfmt ? CFDateFormatterGetFormat(tfmt) : NULL;
        NSString *timePat = tpat ? (NSString *)tpat : nil;
        if ([datePat length] > 0 && [timePat length] > 0 &&
            [result hasPrefix:datePat] && [result hasSuffix:timePat] &&
            [result length] >= [datePat length] + [timePat length])
            result = [NSString stringWithFormat:@"%@ 'at' %@", datePat, timePat];
        if (dfmt) CFRelease(dfmt);
        if (tfmt) CFRelease(tfmt);
    }
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    return result;
}

- (NSString *)_patternFromTemplate:(NSString *)templateString {
    CFLocaleRef loc = [self _cfLocaleCreate];
    CFStringRef pattern = CFDateFormatterCreateDateFormatFromTemplate(NULL, (CFStringRef)templateString, 0, loc);
    NSString *result = pattern ? [[(NSString *)pattern retain] autorelease] : @"";
    if (pattern) CFRelease(pattern);
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    return result;
}

- (void)setDateTemplate:(NSString *)dateTemplate {
    [_dateTemplate release];
    _dateTemplate = dateTemplate ? [dateTemplate copy] : [@"" copy];
    _dateStyle = NSDateIntervalFormatterNoStyle;
    _timeStyle = NSDateIntervalFormatterNoStyle;
}

- (NSString *)dateTemplate {
    if ([_dateTemplate length] > 0)
        return _dateTemplate;
    return [self _patternFromStyles];
}

- (NSString *)_stringWithPattern:(NSString *)pattern date:(NSDate *)date {
    if ([pattern length] == 0)
        return @"";
    CFLocaleRef loc = [self _cfLocaleCreate];
    CFDateFormatterRef fmt = CFDateFormatterCreate(NULL, loc, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    NSString *result = @"";
    if (fmt) {
        CFDateFormatterSetFormat(fmt, (CFStringRef)pattern);
        NSString *tzName = [_timeZone respondsToSelector:@selector(name)] ? [_timeZone name] : nil;
        CFTimeZoneRef tz = NULL;
        if ([tzName length] > 0)
            tz = CFTimeZoneCreateWithName(NULL, (CFStringRef)tzName, true);
        if (tz == NULL && _timeZone)
            tz = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, (CFTimeInterval)[_timeZone secondsFromGMTForDate:date]);
        if (tz != NULL) {
            CFDateFormatterSetProperty(fmt, kCFDateFormatterTimeZoneKey, tz);
            CFRelease(tz);
        }
        if (_calendar) {
            CFCalendarRef cal = CFCalendarCreateWithIdentifier(NULL, (CFStringRef)[_calendar calendarIdentifier]);
            if (cal != NULL) {
                CFDateFormatterSetProperty(fmt, kCFDateFormatterCalendar, cal);
                CFRelease(cal);
            }
        }
        CFAbsoluteTime at = [date timeIntervalSince1970] - 978307200.0;
        CFStringRef out = CFDateFormatterCreateStringWithAbsoluteTime(NULL, fmt, at);
        if (out) {
            result = [[(NSString *)out retain] autorelease];
            CFRelease(out);
        }
        CFRelease(fmt);
    }
    if (loc != (CFLocaleRef)CFLocaleGetSystem()) CFRelease(loc);
    return result;
}

static int f34CategoryForLetter(unichar c) {
    if (c == 0)
        return F34TokLiteral;
    const char *dateLetters = "GyYuUrQqMLlwWIcDdFweE";
    const char *coreLetters = "hHKk" "msS";
    const char *suffixLetters = "aBbzZvVXxOo";
    for (const char *p = dateLetters; *p; p++)
        if (*p == (char)c) return F34TokDate;
    for (const char *p = coreLetters; *p; p++)
        if (*p == (char)c) return F34TokTimeCore;
    for (const char *p = suffixLetters; *p; p++)
        if (*p == (char)c) return F34TokTimeSuffix;
    return F34TokOther;
}

/* Tokenize a date pattern into parallel arrays of token text and category. */
static void f34Tokenize(NSString *pattern, NSMutableArray **textsOut, NSMutableArray **catsOut) {
    NSUInteger length = [pattern length];
    NSMutableArray *texts = [NSMutableArray array];
    NSMutableArray *cats = [NSMutableArray array];
    NSUInteger i = 0;
    while (i < length) {
        unichar c = [pattern characterAtIndex:i];
        if (c == '\'') {
            if (i + 1 < length && [pattern characterAtIndex:i + 1] == '\'') {
                [texts addObject:@"'"];
                [cats addObject:@(F34TokLiteral)];
                i += 2;
            } else {
                NSMutableString *lit = [NSMutableString string];
                NSUInteger j = i + 1;
                while (j < length) {
                    unichar cj = [pattern characterAtIndex:j];
                    if (cj == '\'') {
                        if (j + 1 < length && [pattern characterAtIndex:j + 1] == '\'') {
                            [lit appendString:@"'"];
                            j += 2;
                        } else {
                            j++;
                            break;
                        }
                    } else {
                        [lit appendFormat:@"%C", cj];
                        j++;
                    }
                }
                [texts addObject:lit];
                [cats addObject:@(F34TokLiteral)];
                i = j;
            }
        } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            NSUInteger j = i + 1;
            while (j < length && [pattern characterAtIndex:j] == c)
                j++;
            [texts addObject:[pattern substringWithRange:NSMakeRange(i, j - i)]];
            [cats addObject:@(f34CategoryForLetter(c))];
            i = j;
        } else {
            NSUInteger j = i + 1;
            while (j < length) {
                unichar cj = [pattern characterAtIndex:j];
                if (cj == '\'' || (cj >= 'A' && cj <= 'Z') || (cj >= 'a' && cj <= 'z'))
                    break;
                j++;
            }
            [texts addObject:[pattern substringWithRange:NSMakeRange(i, j - i)]];
            [cats addObject:@(F34TokLiteral)];
            i = j;
        }
    }
    *textsOut = texts;
    *catsOut = cats;
}

- (NSArray *)_renderTokens:(NSArray *)texts categories:(NSArray *)cats date:(NSDate *)date {
    NSMutableArray *rendered = [NSMutableArray arrayWithCapacity:[texts count]];
    for (NSUInteger i = 0; i < [texts count]; i++) {
        if ([cats[i] intValue] == F34TokLiteral)
            [rendered addObject:texts[i]];
        else
            [rendered addObject:[self _stringWithPattern:texts[i] date:date]];
    }
    return rendered;
}

static NSString *f34JoinRange(NSArray *rendered, NSInteger from, NSInteger toInclusive) {
    NSMutableString *result = [NSMutableString string];
    for (NSInteger i = from; i <= toInclusive && i < (NSInteger)[rendered count]; i++)
        if (i >= 0)
            [result appendString:rendered[i]];
    return result;
}

/* Range from the first token index to the last, inclusive. */
- (NSString *)_timeIntervalStringWithRenderedA:(NSArray *)renderedA renderedB:(NSArray *)renderedB
                                      categories:(NSArray *)cats
                                            from:(NSInteger)from to:(NSInteger)to {
    NSString *sep = @"\u2009\u2013\u2009";
    NSInteger firstCore = -1, lastCore = -1;
    for (NSInteger i = from; i <= to; i++) {
        if ([cats[i] intValue] == F34TokTimeCore) {
            if (firstCore < 0) firstCore = i;
            lastCore = i;
        }
    }
    if (firstCore < 0)
        return [NSString stringWithFormat:@"%@%@%@", f34JoinRange(renderedA, from, to), sep, f34JoinRange(renderedB, from, to)];
    NSInteger rangeEnd = lastCore;
    for (NSInteger i = lastCore + 1; i <= to; i++) {
        if ([cats[i] intValue] != F34TokLiteral && ![renderedA[i] isEqual:renderedB[i]])
            rangeEnd = i;
    }
    return [NSString stringWithFormat:@"%@%@%@%@%@%@",
            f34JoinRange(renderedA, from, firstCore - 1),
            f34JoinRange(renderedA, firstCore, rangeEnd), sep,
            f34JoinRange(renderedB, firstCore, rangeEnd),
            f34JoinRange(renderedA, rangeEnd + 1, to), @""];
}

- (BOOL)_calendarDaysDifferFrom:(NSDate *)from to:(NSDate *)to {
    NSCalendar *cal = [_calendar copy];
    if (cal == nil)
        cal = [[NSCalendar currentCalendar] copy];
    if (_timeZone)
        [cal setTimeZone:_timeZone];
    NSUInteger flags = (NSYearCalendarUnit | NSMonthCalendarUnit | NSDayCalendarUnit);
    NSDateComponents *a = [cal components:flags fromDate:from];
    NSDateComponents *b = [cal components:flags fromDate:to];
    BOOL differ = ([a year] != [b year] || [a month] != [b month] || [a day] != [b day]);
    [cal release];
    return differ;
}

- (NSString *)stringFromDate:(NSDate *)fromDate toDate:(NSDate *)toDate {
    if (fromDate == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: fromDate != nil"];
    if (toDate == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: toDate != nil"];
    NSString *pattern = [_dateTemplate length] > 0 ? [self _patternFromTemplate:_dateTemplate] : [self _patternFromStyles];
    if ([pattern length] == 0)
        return @"";
    NSString *singleA = [self _stringWithPattern:pattern date:fromDate];
    NSString *singleB = [self _stringWithPattern:pattern date:toDate];
    if ([singleA isEqual:singleB])
        return singleA;

    NSMutableArray *texts = nil, *cats = nil;
    f34Tokenize(pattern, &texts, &cats);
    NSArray *renderedA = [self _renderTokens:texts categories:cats date:fromDate];
    NSArray *renderedB = [self _renderTokens:texts categories:cats date:toDate];
    NSString *sep = @"\u2009\u2013\u2009";
    NSInteger count = (NSInteger)[texts count];
    NSInteger firstDate = -1, lastDate = -1, firstTime = -1, lastTimeCore = -1;
    BOOL dateEqual = YES;
    for (NSInteger i = 0; i < count; i++) {
        int cat = [cats[i] intValue];
        if (cat == F34TokDate) {
            if (firstDate < 0) firstDate = i;
            lastDate = i;
            if (![renderedA[i] isEqual:renderedB[i]]) dateEqual = NO;
        } else if (cat == F34TokTimeCore || cat == F34TokTimeSuffix) {
            if (firstTime < 0) firstTime = i;
            if (cat == F34TokTimeCore) lastTimeCore = i;
        }
    }
    BOOL hasDate = firstDate >= 0;
    BOOL hasTime = lastTimeCore >= 0;
    (void)firstTime;

    if (hasDate && hasTime) {
        if (!dateEqual)
            return [NSString stringWithFormat:@"%@%@%@", singleA, sep, singleB];
        NSString *datePart = f34JoinRange(renderedA, 0, lastDate);
        NSInteger timeStart = lastDate + 1;
        while (timeStart < count && [cats[timeStart] intValue] == F34TokLiteral)
            timeStart++;
        NSString *glue = f34JoinRange(renderedA, lastDate + 1, timeStart - 1);
        NSString *trimmed = [glue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
        NSString *useGlue = ([trimmed isEqualToString:@"at"] || [glue length] == 0) ? @", " : glue;
        NSString *timePart = [self _timeIntervalStringWithRenderedA:renderedA renderedB:renderedB
                                                        categories:cats from:timeStart to:count - 1];
        return [NSString stringWithFormat:@"%@%@%@", datePart, useGlue, timePart];
    }
    if (hasDate) {
        NSInteger firstDiff = -1, lastDiff = -1;
        for (NSInteger i = 0; i < count; i++) {
            if ([cats[i] intValue] != F34TokLiteral && ![renderedA[i] isEqual:renderedB[i]]) {
                if (firstDiff < 0) firstDiff = i;
                lastDiff = i;
            }
        }
        if (firstDiff < 0)
            return singleA;
        return [NSString stringWithFormat:@"%@%@%@%@%@%@",
                f34JoinRange(renderedA, 0, firstDiff - 1),
                f34JoinRange(renderedA, firstDiff, lastDiff), sep,
                f34JoinRange(renderedB, firstDiff, lastDiff),
                f34JoinRange(renderedA, lastDiff + 1, count - 1), @""];
    }
    if (hasTime) {
        if (!hasDate && [self _calendarDaysDifferFrom:fromDate to:toDate]) {
            NSString *datePattern = [self _patternFromTemplate:@"yMd"];
            NSString *sideA = [NSString stringWithFormat:@"%@, %@", [self _stringWithPattern:datePattern date:fromDate], singleA];
            NSString *sideB = [NSString stringWithFormat:@"%@, %@", [self _stringWithPattern:datePattern date:toDate], singleB];
            return [NSString stringWithFormat:@"%@%@%@", sideA, sep, sideB];
        }
        return [self _timeIntervalStringWithRenderedA:renderedA renderedB:renderedB
                                          categories:cats from:0 to:count - 1];
    }
    return [NSString stringWithFormat:@"%@%@%@", singleA, sep, singleB];
}

- (NSString *)stringFromDateInterval:(NSDateInterval *)dateInterval {
    if (dateInterval == nil)
        [NSException raise:NSInternalInconsistencyException format:@"Invalid parameter not satisfying: dateInterval != nil"];
    return [self stringFromDate:[dateInterval startDate] toDate:[dateInterval endDate]];
}

- (NSString *)stringForObjectValue:(id)object {
    if ([object isKindOfClass:[NSDateInterval class]])
        return [self stringFromDateInterval:(NSDateInterval *)object];
    return nil;
}

@end
