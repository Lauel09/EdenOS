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
#include <os/lock.h>

static long long gregDaysFromCivil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

static void gregCivilFromDays(long long z, long long *y, unsigned *m, unsigned *d) {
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

static long long julianDaysFromCivil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 3) / 4;
    unsigned yoe = (unsigned)(y - era * 4);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + doy;
    return era * 1461 + (long long)doe - 719470;
}

static void julianCivilFromDays(long long z, long long *y, unsigned *m, unsigned *d) {
    z += 719470;
    long long era = (z >= 0 ? z : z - 1460) / 1461;
    unsigned doe = (unsigned)(z - era * 1461);
    unsigned yoe = (doe - doe / 1460) / 365;
    long long yy = (long long)yoe + era * 4;
    unsigned doy = doe - 365 * yoe;
    unsigned mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = yy + (*m <= 2);
}

static long long daysFromCivil(long long y, unsigned m, unsigned d) {
    if (y > 1582 || (y == 1582 && (m > 10 || (m == 10 && d >= 15))))
        return gregDaysFromCivil(y, m, d);
    return julianDaysFromCivil(y, m, d);
}

static void civilFromDays(long long z, long long *y, unsigned *m, unsigned *d) {
    if (z >= -141427) gregCivilFromDays(z, y, m, d);
    else julianCivilFromDays(z, y, m, d);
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

@implementation NSISO8601DateFormatter {
    os_unfair_lock _isoLock;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _isoLock = OS_UNFAIR_LOCK_INIT;
        _formatOptions = NSISO8601DateFormatWithInternetDateTime;
        _timeZone = [[NSTimeZone timeZoneForSecondsFromGMT:0] retain];
    }
    return self;
}
- (void)dealloc {
    [_timeZone release];
    [super dealloc];
}

- (NSTimeZone *)timeZone {
    os_unfair_lock_lock(&_isoLock);
    NSTimeZone *tz = [_timeZone retain];
    os_unfair_lock_unlock(&_isoLock);
    return [tz autorelease];
}
- (void)setTimeZone:(NSTimeZone *)timeZone {
    os_unfair_lock_lock(&_isoLock);
    NSTimeZone *old = _timeZone;
    _timeZone = [timeZone ? timeZone : [NSTimeZone timeZoneForSecondsFromGMT:0] retain];
    os_unfair_lock_unlock(&_isoLock);
    [old release];
}
- (NSISO8601DateFormatOptions)formatOptions {
    os_unfair_lock_lock(&_isoLock);
    NSISO8601DateFormatOptions o = _formatOptions;
    os_unfair_lock_unlock(&_isoLock);
    return o;
}
- (void)setFormatOptions:(NSISO8601DateFormatOptions)options {
    os_unfair_lock_lock(&_isoLock);
    _formatOptions = options;
    os_unfair_lock_unlock(&_isoLock);
}

- (NSString *)stringFromDate:(NSDate *)date {
    if (date == nil) return nil;
    os_unfair_lock_lock(&_isoLock);
    NSISO8601DateFormatOptions o = _formatOptions;
    NSTimeZone *tz = [_timeZone retain];
    os_unfair_lock_unlock(&_isoLock);
    long long offset = (long long)[tz secondsFromGMTForDate:date];
    [tz release];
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

static BOOL isDigitChar(char ch) { return ch >= '0' && ch <= '9'; }

static int digitRunLen(const char *p) {
    int n = 0;
    while (isDigitChar(p[n])) n++;
    return n;
}

static long long digitsValue(const char *p, int n) {
    long long v = 0;
    for (int i = 0; i < n; i++) v = v * 10 + (p[i] - '0');
    return v;
}

static BOOL readRun(Cursor *c, long long *out) {
    int n = digitRunLen(c->p);
    if (n == 0) return NO;
    *out = digitsValue(c->p, n);
    c->p += n;
    return YES;
}

static BOOL requireChar(Cursor *c, char ch) {
    if (*c->p != ch) return NO;
    c->p++;
    return YES;
}

- (NSDate *)dateFromString:(NSString *)string {
    return [self _dateFromString:string consumed:NULL];
}

- (NSDate *)_dateFromString:(NSString *)string consumed:(NSUInteger *)consumed {
    if (string == nil) return nil;
    const char *s = [string UTF8String];
    if (s == NULL) return nil;
    os_unfair_lock_lock(&_isoLock);
    NSISO8601DateFormatOptions o = _formatOptions;
    NSTimeZone *tz = [_timeZone retain];
    os_unfair_lock_unlock(&_isoLock);
    [tz autorelease];
    BOOL dash = (o & NSISO8601DateFormatWithDashSeparatorInDate) != 0;
    BOOL colon = (o & NSISO8601DateFormatWithColonSeparatorInTime) != 0;
    Cursor cur = {s};
    while (*cur.p == ' ' || *cur.p == '\t' || *cur.p == '\n' || *cur.p == '\r') cur.p++;
    long long year = 2000, month = 1, day = 1, hour = 0, min = 0, sec = 0, ms = 0;
    long long week = 0, weekday = 1, ordinal = 1;
    BOOL hasDate = NO, weekdayDate = NO, ordinalDate = NO;

    long long sign = 1;
    if (*cur.p == '-') { sign = -1; cur.p++; }
    if (o & NSISO8601DateFormatWithWeekOfYear) {
        if (o & NSISO8601DateFormatWithYear) {
            if (!readRun(&cur, &year)) return nil;
            year *= sign;
        }
        if (dash && (o & NSISO8601DateFormatWithYear)) {
            if (!requireChar(&cur, '-')) return nil;
        }
        if (!requireChar(&cur, 'W')) return nil;
        hasDate = YES;
        weekdayDate = YES;
        if (o & NSISO8601DateFormatWithDay) {
            if (dash) {
                if (!readRun(&cur, &week)) return nil;
                if (!requireChar(&cur, '-')) return nil;
                if (!readRun(&cur, &weekday)) return nil;
            } else {
                int runLen = digitRunLen(cur.p);
                if (runLen == 0) return nil;
                char tsep = (o & NSISO8601DateFormatWithSpaceBetweenDateAndTime) ? ' ' : 'T';
                if ((o & NSISO8601DateFormatWithTime) && cur.p[runLen] == tsep) {
                    if (runLen < 3 || runLen - 2 > 2) return nil;
                    week = digitsValue(cur.p, 2);
                    weekday = digitsValue(cur.p + 2, runLen - 2);
                    cur.p += runLen;
                } else {
                    int n = runLen < 4 ? runLen : 4;
                    if (n < 3 && cur.p[n] == '\0') return nil;
                    long long v = digitsValue(cur.p, n);
                    cur.p += n;
                    week = v / 100;
                    weekday = v % 100;
                }
            }
        } else {
            if (!readRun(&cur, &week)) return nil;
            weekday = 1;
        }
    } else if (dash) {
        BOOL hasField = NO;
        if (o & NSISO8601DateFormatWithYear) {
            if (!readRun(&cur, &year)) return nil;
            year *= sign;
            hasField = YES;
        }
        if (o & NSISO8601DateFormatWithMonth) {
            if (hasField && !requireChar(&cur, '-')) return nil;
            if (!readRun(&cur, &month)) return nil;
            hasField = YES;
        }
        if (o & NSISO8601DateFormatWithDay) {
            if (hasField && !requireChar(&cur, '-')) return nil;
            if (!(o & NSISO8601DateFormatWithMonth)) {
                if (!readRun(&cur, &ordinal)) return nil;
                ordinalDate = YES;
            } else {
                if (!readRun(&cur, &day)) return nil;
            }
            hasField = YES;
        }
        hasDate = hasField;
    } else {
        BOOL hasY = (o & NSISO8601DateFormatWithYear) != 0;
        BOOL hasM = (o & NSISO8601DateFormatWithMonth) != 0;
        BOOL hasD = (o & NSISO8601DateFormatWithDay) != 0;
        if (hasY || hasM || hasD) {
            const char *runStart = cur.p;
            int L = digitRunLen(cur.p);
            if (L == 0) return nil;
            cur.p += L;
            hasDate = YES;
            if (hasY && hasM && hasD) {
                if (L < 5) return nil;
                year = sign * digitsValue(runStart, L - 4);
                month = digitsValue(runStart + (L - 4), 2);
                day = digitsValue(runStart + (L - 2), 2);
            } else if (hasY && hasM) {
                if (L < 3) return nil;
                year = sign * digitsValue(runStart, L - 2);
                month = digitsValue(runStart + (L - 2), 2);
            } else if (hasY && hasD) {
                if (L < 4) return nil;
                year = sign * digitsValue(runStart, L - 3);
                ordinal = digitsValue(runStart + (L - 3), 3);
                ordinalDate = YES;
            } else if (hasM && hasD) {
                if (L < 3) return nil;
                month = digitsValue(runStart, L - 2);
                day = digitsValue(runStart + (L - 2), 2);
            } else if (hasY) {
                year = sign * digitsValue(runStart, L);
            } else if (hasM) {
                month = digitsValue(runStart, L);
            } else {
                ordinal = digitsValue(runStart, L);
                ordinalDate = YES;
            }
        }
    }

    if (o & NSISO8601DateFormatWithTime) {
        if (hasDate) {
            char sep = (o & NSISO8601DateFormatWithSpaceBetweenDateAndTime) ? ' ' : 'T';
            if (!requireChar(&cur, sep)) return nil;
        }
        if (colon) {
            if (!readRun(&cur, &hour)) return nil;
            if (!requireChar(&cur, ':')) return nil;
            if (!readRun(&cur, &min)) return nil;
            if (!requireChar(&cur, ':')) return nil;
            if (!readRun(&cur, &sec)) return nil;
        } else {
            const char *runStart = cur.p;
            int L = digitRunLen(cur.p);
            if (L < 5) return nil;
            cur.p += L;
            sec = digitsValue(runStart + (L - 2), 2);
            min = digitsValue(runStart + (L - 4), 2);
            hour = digitsValue(runStart, L - 4);
        }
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
            long long oh = 0, om = 0;
            cur.p++;
            const char *runStart = cur.p;
            int L = digitRunLen(cur.p);
            if (L == 0) return nil;
            cur.p += L;
            if (*cur.p == ':') {
                oh = digitsValue(runStart, L);
                cur.p++;
                if (!readRun(&cur, &om)) return nil;
            } else if (L <= 2) {
                oh = digitsValue(runStart, L);
            } else {
                oh = digitsValue(runStart, L - 2);
                om = digitsValue(runStart + (L - 2), 2);
            }
            if (oh > 23 || om > 59) return nil;
            offset = osign * (oh * 3600 + om * 60);
            haveOffset = YES;
        }
    }
    if (hour > 24 || min > 59 || sec > 59) return nil;
    long long days;
    if (weekdayDate) {
        long long jan4 = daysFromCivil(year, 1, 4);
        long long week1Monday = jan4 - ((long long)isoWeekday(jan4) - 1);
        long long weekdayOffset = (weekday - 1) % 7;
        if (weekdayOffset < 0) weekdayOffset += 7;
        days = week1Monday + (week - 1) * 7 + weekdayOffset;
    } else if (ordinalDate) {
        days = daysFromCivil(year, 1, 1) + (ordinal - 1);
    } else {
        if (month < 1 || month > 12 || day < 1 || day > 31) return nil;
        days = daysFromCivil(year, (unsigned)month, (unsigned)day);
    }

    NSTimeInterval interval = (NSTimeInterval)(days * 86400 + hour * 3600 + min * 60 + sec)
        + (NSTimeInterval)ms / 1000.0;
    if (haveOffset) {
        interval -= (NSTimeInterval)offset;
    } else {
        NSDate *probe = [NSDate dateWithTimeIntervalSince1970:interval];
        interval -= (NSTimeInterval)[tz secondsFromGMTForDate:probe];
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
- (id)copyWithZone:(NSZone *)zone {
    NSISO8601DateFormatter *c = [[[self class] allocWithZone:zone] init];
    c.formatOptions = _formatOptions;
    c.timeZone = _timeZone;
    return c;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:(NSInteger)_formatOptions forKey:@"NS.formatOptions"];
    if (_timeZone != nil) {
        NSString *tzName = [_timeZone name];
        if ([tzName length] > 0) {
            [coder encodeObject:tzName forKey:@"NS.timeZoneName"];
        }
        [coder encodeInteger:[_timeZone secondsFromGMT] forKey:@"NS.timeZoneOffset"];
        [coder encodeBool:YES forKey:@"NS.hasTimeZoneOffset"];
    }
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _isoLock = OS_UNFAIR_LOCK_INIT;
        _formatOptions = (NSISO8601DateFormatOptions)[coder decodeIntegerForKey:@"NS.formatOptions"];
        NSTimeZone *tz = nil;
        NSString *tzName = [coder decodeObjectOfClass:[NSString class] forKey:@"NS.timeZoneName"];
        if ([tzName length] > 0 && ![tzName hasPrefix:@"GMT"] && ![tzName hasPrefix:@"UTC"]) {
            tz = [NSTimeZone timeZoneWithName:tzName];
        }
        if (tz == nil && [coder decodeBoolForKey:@"NS.hasTimeZoneOffset"]) {
            NSInteger offset = [coder decodeIntegerForKey:@"NS.timeZoneOffset"];
            tz = [NSTimeZone timeZoneForSecondsFromGMT:offset];
        }
        if (tz == nil && [tzName length] > 0) {
            tz = [NSTimeZone timeZoneWithName:tzName];
        }
        if (tz == nil) {
            tz = [NSTimeZone timeZoneForSecondsFromGMT:0];
        }
        _timeZone = [tz retain];
    }
    return self;
}

@end
