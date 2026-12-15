/* ravynOS NSISO8601DateFormatter, clean-room from the public
   Foundation/NSISO8601DateFormatter.h interface and host behaviour probes. */
#import <Foundation/NSISO8601DateFormatter.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSError.h>
#import <Foundation/NSDictionary.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static long long daysFromCivil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

static void civilFromDays(long long z, long long *y, unsigned *m, unsigned *d) {
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long yy = (long long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = yy + (*m <= 2);
}

static long long floorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

static unsigned isoWeekday(long long z) {
    long long r = (z + 3) % 7;
    if (r < 0) r += 7;
    return (unsigned)(r + 1);
}

static void isoWeekDate(long long z, long long *isoYear, unsigned *week) {
    long long thursday = z + (4 - (long long)isoWeekday(z));
    long long y;
    unsigned m, d;
    civilFromDays(thursday, &y, &m, &d);
    *isoYear = y;
    *week = (unsigned)(floorDiv(thursday - daysFromCivil(y, 1, 1), 7) + 1);
}

@interface NSISO8601DateFormatter (ISO8601Private)
- (NSDate *)_dateFromString:(NSString *)string consumed:(NSUInteger *)consumed;
@end

@implementation NSISO8601DateFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _formatOptions = NSISO8601DateFormatWithInternetDateTime;
        _timeZone = [[NSTimeZone timeZoneForSecondsFromGMT:0] retain];
    }
    return self;
}
- (void)dealloc {
    [_timeZone release];
    [super dealloc];
}

- (NSTimeZone *)timeZone { return _timeZone; }
- (void)setTimeZone:(NSTimeZone *)timeZone {
    [_timeZone release];
    _timeZone = [timeZone ? timeZone : [NSTimeZone timeZoneForSecondsFromGMT:0] retain];
}
- (NSISO8601DateFormatOptions)formatOptions { return _formatOptions; }
- (void)setFormatOptions:(NSISO8601DateFormatOptions)options { _formatOptions = options; }

- (NSString *)stringFromDate:(NSDate *)date {
    if (date == nil) return nil;
    NSISO8601DateFormatOptions o = _formatOptions;
    long long offset = (long long)[_timeZone secondsFromGMTForDate:date];
    long long tms = (long long)llround([date timeIntervalSince1970] * 1000.0);
    long long localMs = tms + offset * 1000;
    long long days = floorDiv(localMs, 86400000LL);
    long long rem = localMs - days * 86400000LL;
    long long hh = rem / 3600000, mm = (rem / 60000) % 60, ss = (rem / 1000) % 60;
    long long ms = rem % 1000;

    long long y;
    unsigned mo, d;
    civilFromDays(days, &y, &mo, &d);

    NSMutableString *result = [NSMutableString string];
    BOOL hasDate = (o & (NSISO8601DateFormatWithYear | NSISO8601DateFormatWithMonth |
        NSISO8601DateFormatWithWeekOfYear | NSISO8601DateFormatWithDay)) != 0;
    BOOL hasTime = (o & NSISO8601DateFormatWithTime) != 0;

    if (hasDate) {
        char sep = (o & NSISO8601DateFormatWithDashSeparatorInDate) ? '-' : 0;
        if (o & NSISO8601DateFormatWithWeekOfYear) {
            long long isoY;
            unsigned week;
            isoWeekDate(days, &isoY, &week);
            if (o & NSISO8601DateFormatWithYear)
                [result appendFormat:@"%04lld", isoY];
            if (sep && (result.length > 0)) [result appendFormat:@"%c", sep];
            [result appendFormat:@"W%02u", week];
            if (o & NSISO8601DateFormatWithDay) {
                if (sep) [result appendFormat:@"%c", sep];
                [result appendFormat:@"%02u", isoWeekday(days)];
            }
        } else {
            BOOL first = YES;
            if (o & NSISO8601DateFormatWithYear) {
                [result appendFormat:@"%04lld", y];
                first = NO;
            }
            if (o & NSISO8601DateFormatWithMonth) {
                if (!first && sep) [result appendFormat:@"%c", sep];
                [result appendFormat:@"%02u", mo];
                first = NO;
            }
            if (o & NSISO8601DateFormatWithDay) {
                if (!first && sep) [result appendFormat:@"%c", sep];
                if (o & NSISO8601DateFormatWithMonth) {
                    [result appendFormat:@"%02u", d];
                } else {
                    long long doy = days - daysFromCivil(y, 1, 1) + 1;
                    [result appendFormat:@"%03lld", doy];
                }
            }
        }
    }

    if (hasTime) {
        if (hasDate)
            [result appendString:(o & NSISO8601DateFormatWithSpaceBetweenDateAndTime) ? @" " : @"T"];
        char tsep = (o & NSISO8601DateFormatWithColonSeparatorInTime) ? ':' : 0;
        [result appendFormat:@"%02lld", hh];
        if (tsep) [result appendFormat:@"%c", tsep];
        [result appendFormat:@"%02lld", mm];
        if (tsep) [result appendFormat:@"%c", tsep];
        [result appendFormat:@"%02lld", ss];
        if (o & NSISO8601DateFormatWithFractionalSeconds)
            [result appendFormat:@".%03lld", ms];
    }

    if (o & NSISO8601DateFormatWithTimeZone) {
        if (offset == 0) {
            [result appendString:@"Z"];
        } else {
            long long a = offset < 0 ? -offset : offset;
            [result appendFormat:@"%c%02lld", offset < 0 ? '-' : '+', a / 3600];
            if (o & NSISO8601DateFormatWithColonSeparatorInTimeZone)
                [result appendString:@":"];
            [result appendFormat:@"%02lld", (a % 3600) / 60];
        }
    }
    return result;
}

+ (NSString *)stringFromDate:(NSDate *)date timeZone:(NSTimeZone *)timeZone formatOptions:(NSISO8601DateFormatOptions)formatOptions {
    NSISO8601DateFormatter *f = [[[self alloc] init] autorelease];
    [f setFormatOptions:formatOptions];
    if (timeZone != nil) [f setTimeZone:timeZone];
    return [f stringFromDate:date];
}

- (NSString *)stringForObjectValue:(id)obj {
    if ([obj isKindOfClass:[NSDate class]]) return [self stringFromDate:obj];
    return nil;
}

- (void)updateFormatter {
}

typedef struct {
    const char *p;
} Cursor;

static BOOL readInt(Cursor *c, int digits, long long *out) {
    long long v = 0;
    for (int i = 0; i < digits; i++) {
        if (c->p[i] < '0' || c->p[i] > '9') return NO;
        v = v * 10 + (c->p[i] - '0');
    }
    c->p += digits;
    *out = v;
    return YES;
}

static void skipChar(Cursor *c, char ch) {
    if (*c->p == ch) c->p++;
}

- (NSDate *)dateFromString:(NSString *)string {
    return [self _dateFromString:string consumed:NULL];
}

- (NSDate *)_dateFromString:(NSString *)string consumed:(NSUInteger *)consumed {
    if (string == nil) return nil;
    const char *s = [string UTF8String];
    if (s == NULL) return nil;
    NSISO8601DateFormatOptions o = _formatOptions;
    Cursor cur = {s};
    while (*cur.p == ' ' || *cur.p == '\t' || *cur.p == '\n' || *cur.p == '\r') cur.p++;
    long long year = 1970, month = 1, day = 1, hour = 0, min = 0, sec = 0, ms = 0;
    long long week = 0, weekday = 1;
    BOOL hasDate = NO, hasTime = NO, weekdayDate = NO;

    long long sign = 1;
    if (*cur.p == '-') { sign = -1; cur.p++; }
    if (o & NSISO8601DateFormatWithWeekOfYear) {
        if (!(o & NSISO8601DateFormatWithYear))
            return nil;
        long long y;
        if (!readInt(&cur, 4, &y)) return nil;
        year = sign * y;
        hasDate = YES;
        weekdayDate = YES;
        skipChar(&cur, '-');
        if (*cur.p != 'W' && *cur.p != 'w') return nil;
        cur.p++;
        if (!readInt(&cur, 2, &week)) return nil;
        skipChar(&cur, '-');
        if (o & NSISO8601DateFormatWithDay) {
            if (cur.p[0] >= '0' && cur.p[0] <= '9' && cur.p[1] >= '0' && cur.p[1] <= '9') {
                if (!readInt(&cur, 2, &weekday)) return nil;
            } else if (!readInt(&cur, 1, &weekday)) return nil;
        } else {
            weekday = 1;
        }
    } else if (o & NSISO8601DateFormatWithYear) {
        long long y;
        if (!readInt(&cur, 4, &y)) return nil;
        year = sign * y;
        hasDate = YES;
        if (o & NSISO8601DateFormatWithMonth) {
            skipChar(&cur, '-');
            if (!readInt(&cur, 2, &month)) return nil;
        }
        if (o & NSISO8601DateFormatWithDay) {
            skipChar(&cur, '-');
            if (o & NSISO8601DateFormatWithMonth) {
                if (!readInt(&cur, 2, &day)) return nil;
            } else {
                long long doy;
                if (!readInt(&cur, 3, &doy)) return nil;
                long long jan1 = daysFromCivil(year, 1, 1);
                long long backY;
                unsigned backM, backD;
                if (doy < 1 || doy > 366) return nil;
                civilFromDays(jan1 + doy - 1, &backY, &backM, &backD);
                if (backY != year) return nil;
                month = backM;
                day = backD;
            }
        }
    } else if (o & NSISO8601DateFormatWithMonth) {
        if (!readInt(&cur, 2, &month)) return nil;
        hasDate = YES;
        if (o & NSISO8601DateFormatWithDay) {
            skipChar(&cur, '-');
            if (!readInt(&cur, 2, &day)) return nil;
        }
    }

    if (o & NSISO8601DateFormatWithTime) {
        if (hasDate) {
            if (*cur.p == 'T' || *cur.p == 't' || *cur.p == ' ') cur.p++;
            else return nil;
        }
        hasTime = YES;
        if (!readInt(&cur, 2, &hour)) return nil;
        skipChar(&cur, ':');
        if (!readInt(&cur, 2, &min)) return nil;
        skipChar(&cur, ':');
        if (!readInt(&cur, 2, &sec)) return nil;
        if (*cur.p == '.') {
            if (!(o & NSISO8601DateFormatWithFractionalSeconds)) return nil;
            cur.p++;
            long digits = 0;
            long long frac = 0;
            while (*cur.p >= '0' && *cur.p <= '9') {
                if (digits < 3) frac = frac * 10 + (*cur.p - '0');
                digits++;
                cur.p++;
            }
            if (digits == 0) return nil;
            while (digits < 3) { frac *= 10; digits++; }
            ms = frac;
        }
    }

    long long offset = 0;
    BOOL haveOffset = NO;
    if (o & NSISO8601DateFormatWithTimeZone) {
        if (*cur.p == 'Z' || *cur.p == 'z') {
            cur.p++;
            haveOffset = YES;
        } else if (*cur.p == '+' || *cur.p == '-') {
            long long osign = (*cur.p == '-') ? -1 : 1;
            long long oh, om = 0;
            cur.p++;
            if (!readInt(&cur, 2, &oh)) return nil;
            skipChar(&cur, ':');
            if (!readInt(&cur, 2, &om)) return nil;
            if (oh > 23 || om > 59) return nil;
            offset = osign * (oh * 3600 + om * 60);
            haveOffset = YES;
        }
    }
    if (hour > 23 || min > 59 || sec > 59) return nil;
    long long days;
    if (weekdayDate) {
        if (week < 1 || week > 53 || weekday < 1 || weekday > 7) return nil;
        long long jan4 = daysFromCivil(year, 1, 4);
        long long week1Monday = jan4 - ((long long)isoWeekday(jan4) - 1);
        days = week1Monday + (week - 1) * 7 + (weekday - 1);
        long long isoY;
        unsigned isoW;
        isoWeekDate(days, &isoY, &isoW);
        if (isoY != year || isoW != (unsigned)week) return nil;
    } else {
        if (month < 1 || month > 12 || day < 1 || day > 31) return nil;
        days = daysFromCivil(year, (unsigned)month, (unsigned)day);
        long long backY;
        unsigned backM, backD;
        civilFromDays(days, &backY, &backM, &backD);
        if (backY != year || backM != (unsigned)month || backD != (unsigned)day) return nil;
    }

    NSTimeInterval interval = (NSTimeInterval)(days * 86400 + hour * 3600 + min * 60 + sec)
        + (NSTimeInterval)ms / 1000.0;
    if (haveOffset) {
        interval -= (NSTimeInterval)offset;
    } else {
        NSDate *probe = [NSDate dateWithTimeIntervalSince1970:interval];
        interval -= (NSTimeInterval)[_timeZone secondsFromGMTForDate:probe];
    }
    if (consumed != NULL) *consumed = (NSUInteger)(cur.p - s);
    return [NSDate dateWithTimeIntervalSince1970:interval];
}

- (BOOL)getObjectValue:(id *)object forString:(NSString *)string errorDescription:(NSString **)error {
    if (string == nil || [string length] == 0) {
        if (object != NULL) *object = nil;
        return YES;
    }
    NSDate *date = [self dateFromString:string];
    if (date == nil) {
        if (error != NULL)
            *error = [NSString stringWithFormat:@"The value \u201C%@\u201D is invalid.", string];
        return NO;
    }
    if (object != NULL) *object = date;
    return YES;
}

- (BOOL)getObjectValue:(id *)object forString:(NSString *)string range:(NSRange *)range error:(NSError **)error {
    if (string == nil || [string length] == 0) {
        if (object != NULL) *object = nil;
        return YES;
    }
    NSUInteger len = [string length];
    NSRange r = (range != NULL) ? *range : NSMakeRange(0, len);
    NSDate *date = nil;
    NSUInteger consumed = 0;
    if (r.location < len) {
        NSUInteger subLen = r.length;
        if (subLen > len - r.location) subLen = len - r.location;
        NSString *sub = [string substringWithRange:NSMakeRange(r.location, subLen)];
        date = [self _dateFromString:sub consumed:&consumed];
    }
    if (date == nil) {
        if (error != NULL) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:string forKey:@"NSInvalidValue"];
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:2048 userInfo:info];
        }
        return NO;
    }
    if (object != NULL) *object = date;
    if (range != NULL) *range = NSMakeRange(r.location, consumed);
    return YES;
}

+ (BOOL)supportsSecureCoding { return YES; }
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:(NSInteger)_formatOptions forKey:@"NS.formatOptions"];
    [coder encodeObject:_timeZone forKey:@"NS.timeZone"];
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _formatOptions = (NSISO8601DateFormatOptions)[coder decodeIntegerForKey:@"NS.formatOptions"];
        _timeZone = [[coder decodeObjectForKey:@"NS.timeZone"] retain];
        if (_timeZone == nil) _timeZone = [[NSTimeZone timeZoneForSecondsFromGMT:0] retain];
    }
    return self;
}

@end
