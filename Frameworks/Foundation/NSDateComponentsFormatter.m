/* ravynOS NSDateComponentsFormatter, clean-room from the public
   Foundation/NSDateComponentsFormatter.h interface and host probes. */
#import <Foundation/NSDateComponentsFormatter.h>
#import <Foundation/NSDateComponents.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSException.h>
#import <Foundation/NSTimeZone.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

enum {
    F12UnitYear = 0,
    F12UnitMonth,
    F12UnitWeek,
    F12UnitDay,
    F12UnitHour,
    F12UnitMinute,
    F12UnitSecond,
    F12UnitCount
};

typedef struct {
    long long year;
    int month;
    int day;
    int hour;
    int minute;
    double second;
} F12Civil;

static long long F12FloorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

static int F12IsLeap(long long y) {
    long long m = ((y % 4) + 4) % 4;
    long long h = ((y % 100) + 100) % 100;
    long long c = ((y % 400) + 400) % 400;
    return m == 0 && (h != 0 || c == 0);
}

static int F12DaysInMonth(long long y, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) return days[1] + (F12IsLeap(y) ? 1 : 0);
    return days[month - 1];
}

static long long F12DaysFromCivil(long long y, int m, int d) {
    y -= m <= 2;
    long long era = F12FloorDiv(y, 400);
    long long yoe = y - era * 400;
    long long mp = m > 2 ? m - 3 : m + 9;
    long long doy = (153 * mp + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void F12CivilFromDays(long long z, long long *y, int *m, int *d) {
    z += 719468;
    long long era = F12FloorDiv(z, 146097);
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long yy = yoe + era * 400;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    long long dd = doy - (153 * mp + 2) / 5 + 1;
    long long mm = mp < 10 ? mp + 3 : mp - 9;
    yy += mm <= 2;
    *y = yy;
    *m = (int)mm;
    *d = (int)dd;
}

static int F12CmpCivil(const F12Civil *a, const F12Civil *b) {
    if (a->year != b->year) return a->year < b->year ? -1 : 1;
    if (a->month != b->month) return a->month < b->month ? -1 : 1;
    if (a->day != b->day) return a->day < b->day ? -1 : 1;
    if (a->hour != b->hour) return a->hour < b->hour ? -1 : 1;
    if (a->minute != b->minute) return a->minute < b->minute ? -1 : 1;
    if (a->second != b->second) return a->second < b->second ? -1 : 1;
    return 0;
}

static void F12AddDays(F12Civil *c, long long n) {
    long long z = F12DaysFromCivil(c->year, c->month, c->day) + n;
    F12CivilFromDays(z, &c->year, &c->month, &c->day);
}

static F12Civil F12AddUnit(F12Civil c, int unit, long long n) {
    if (n == 0) return c;
    switch (unit) {
        case F12UnitYear: {
            c.year += n;
            int dim = F12DaysInMonth(c.year, c.month);
            if (c.day > dim) c.day = dim;
            break;
        }
        case F12UnitMonth: {
            long long total = c.year * 12 + (c.month - 1) + n;
            long long y = F12FloorDiv(total, 12);
            int m = (int)(total - y * 12) + 1;
            c.year = y;
            c.month = m;
            int dim = F12DaysInMonth(c.year, c.month);
            if (c.day > dim) c.day = dim;
            break;
        }
        case F12UnitWeek:
            F12AddDays(&c, n * 7);
            break;
        case F12UnitDay:
            F12AddDays(&c, n);
            break;
        default: {
            double secs = c.hour * 3600.0 + c.minute * 60.0 + c.second;
            double mult = unit == F12UnitHour ? 3600.0 : unit == F12UnitMinute ? 60.0 : 1.0;
            double total = secs + n * mult;
            long long days = (long long)floor(total / 86400.0);
            double rem = total - days * 86400.0;
            if (days) F12AddDays(&c, days);
            c.hour = (int)(rem / 3600.0);
            rem -= c.hour * 3600.0;
            c.minute = (int)(rem / 60.0);
            c.second = rem - c.minute * 60.0;
            break;
        }
    }
    return c;
}

static double F12CivilSeconds(const F12Civil *c) {
    return F12DaysFromCivil(c->year, c->month, c->day) * 86400.0
        + c->hour * 3600.0 + c->minute * 60.0 + c->second;
}

static F12Civil F12CivilFromInstant(double t, NSInteger offset) {
    double local = t + offset;
    long long days = (long long)floor(local / 86400.0);
    double rem = local - days * 86400.0;
    F12Civil c;
    F12CivilFromDays(days, &c.year, &c.month, &c.day);
    c.hour = (int)(rem / 3600.0);
    rem -= c.hour * 3600.0;
    c.minute = (int)(rem / 60.0);
    c.second = rem - c.minute * 60.0;
    return c;
}

static void F12Diff(F12Civil start, F12Civil end, const BOOL allowed[F12UnitCount], long long vals[F12UnitCount], int *signOut) {
    int sign = 1;
    if (F12CmpCivil(&end, &start) < 0) {
        F12Civil tmp = start;
        start = end;
        end = tmp;
        sign = -1;
    }
    *signOut = sign;
    for (int i = 0; i < F12UnitCount; i++) vals[i] = 0;
    F12Civil cur = start;
    if (allowed[F12UnitYear]) {
        long long n = end.year - cur.year;
        if (n < 0) n = 0;
        while (n > 0) { F12Civil t = F12AddUnit(cur, F12UnitYear, n); if (F12CmpCivil(&t, &end) <= 0) break; n--; }
        while (1) { F12Civil t = F12AddUnit(cur, F12UnitYear, n + 1); if (F12CmpCivil(&t, &end) > 0) break; n++; }
        vals[F12UnitYear] = n;
        cur = F12AddUnit(cur, F12UnitYear, n);
    }
    if (allowed[F12UnitMonth]) {
        long long n = (end.year - cur.year) * 12 + (end.month - cur.month);
        if (n < 0) n = 0;
        while (n > 0) { F12Civil t = F12AddUnit(cur, F12UnitMonth, n); if (F12CmpCivil(&t, &end) <= 0) break; n--; }
        while (1) { F12Civil t = F12AddUnit(cur, F12UnitMonth, n + 1); if (F12CmpCivil(&t, &end) > 0) break; n++; }
        vals[F12UnitMonth] = n;
        cur = F12AddUnit(cur, F12UnitMonth, n);
    }
    double rem = F12CivilSeconds(&end) - F12CivilSeconds(&cur);
    if (rem < 0) rem = 0;
    struct { int unit; double secs; } table[] = {
        {F12UnitWeek, 604800.0}, {F12UnitDay, 86400.0},
        {F12UnitHour, 3600.0}, {F12UnitMinute, 60.0}, {F12UnitSecond, 1.0}
    };
    for (int i = 0; i < 5; i++) {
        if (!allowed[table[i].unit]) continue;
        long long n = (long long)floor(rem / table[i].secs);
        vals[table[i].unit] = n;
        rem -= n * table[i].secs;
    }
}

static BOOL F12UnitAllowedBit(int unit, NSUInteger allowed, BOOL *supported) {
    *supported = YES;
    switch (unit) {
        case F12UnitYear: return (allowed & NSCalendarUnitYear) != 0;
        case F12UnitMonth: return (allowed & NSCalendarUnitMonth) != 0;
        case F12UnitWeek: return (allowed & (NSCalendarUnitWeekOfMonth | NSWeekCalendarUnit)) != 0;
        case F12UnitDay: return (allowed & NSCalendarUnitDay) != 0;
        case F12UnitHour: return (allowed & NSCalendarUnitHour) != 0;
        case F12UnitMinute: return (allowed & NSCalendarUnitMinute) != 0;
        case F12UnitSecond: return (allowed & NSCalendarUnitSecond) != 0;
    }
    return NO;
}

static const NSUInteger F12SupportedUnitsMask = NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitWeekOfMonth |
    NSCalendarUnitDay | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond;

static void F12ValidateAllowed(NSUInteger allowed) {
    if (allowed & ~F12SupportedUnitsMask) {
        [NSException raise:NSInternalInconsistencyException
            format:@"Invalid parameter not satisfying: allowedUnits == 0 || !(allowedUnits & ~(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitWeekOfMonth | NSCalendarUnitDay | NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond))"];
    }
}

static NSString *F12Grouped(long long v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%lld", v < 0 ? -v : v);
    NSUInteger len = strlen(buf);
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) [out appendString:@","];
        [out appendFormat:@"%c", buf[i]];
    }
    return out;
}

static NSString *F12NumberWords(long long v) {
    static const char *ones[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
        "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static const char *tens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    if (v < 0) return [NSString stringWithFormat:@"minus %@", F12NumberWords(-v)];
    if (v < 20) return [NSString stringWithUTF8String:ones[v]];
    if (v < 100) {
        long long t = v / 10, r = v % 10;
        if (r == 0) return [NSString stringWithUTF8String:tens[t]];
        return [NSString stringWithFormat:@"%s-%s", tens[t], ones[r]];
    }
    if (v < 1000) {
        long long h = v / 100, r = v % 100;
        if (r == 0) return [NSString stringWithFormat:@"%s hundred", ones[h]];
        return [NSString stringWithFormat:@"%s hundred %s", ones[h], [F12NumberWords(r) UTF8String]];
    }
    if (v < 1000000) {
        long long th = v / 1000, r = v % 1000;
        if (r == 0) return [NSString stringWithFormat:@"%s thousand", [F12NumberWords(th) UTF8String]];
        return [NSString stringWithFormat:@"%s thousand %s", [F12NumberWords(th) UTF8String], [F12NumberWords(r) UTF8String]];
    }
    if (v < 1000000000LL) {
        long long m = v / 1000000, r = v % 1000000;
        if (r == 0) return [NSString stringWithFormat:@"%s million", [F12NumberWords(m) UTF8String]];
        return [NSString stringWithFormat:@"%s million %s", [F12NumberWords(m) UTF8String], [F12NumberWords(r) UTF8String]];
    }
    return [NSString stringWithFormat:@"%lld", v];
}

static const char *F12UnitName(int style, int unit, BOOL plural, BOOL *spaceAfterNumber) {
    *spaceAfterNumber = style == NSDateComponentsFormatterUnitsStyleFull ||
        style == NSDateComponentsFormatterUnitsStyleShort ||
        style == NSDateComponentsFormatterUnitsStyleSpellOut;
    switch (style) {
        case NSDateComponentsFormatterUnitsStyleAbbreviated: {
            static const char *names[] = {"y", "mo", "w", "d", "h", "m", "s"};
            return names[unit];
        }
        case NSDateComponentsFormatterUnitsStyleShort: {
            static const char *sing[] = {"yr", "mth", "wk", "day", "hr", "min", "sec"};
            static const char *plur[] = {"yrs", "mths", "wks", "days", "hr", "min", "sec"};
            return plural ? plur[unit] : sing[unit];
        }
        case NSDateComponentsFormatterUnitsStyleBrief: {
            *spaceAfterNumber = NO;
            static const char *sing[] = {"yr", "mth", "wk", "day", "hr", "min", "sec"};
            static const char *plur[] = {"yrs", "mths", "wks", "days", "hr", "min", "sec"};
            return plural ? plur[unit] : sing[unit];
        }
        default: {
            static const char *sing[] = {"year", "month", "week", "day", "hour", "minute", "second"};
            static const char *plur[] = {"years", "months", "weeks", "days", "hours", "minutes", "seconds"};
            return plural ? plur[unit] : sing[unit];
        }
    }
}

@interface NSDateComponentsFormatter ()
- (NSCalendar *)_effectiveCalendar;
- (BOOL)_isGregorian;
- (NSString *)_formatVals:(long long *)vals sign:(int)sign allowedList:(int *)units count:(int)nunits;
- (NSString *)_stringFromComponents:(NSDateComponents *)comp;
- (NSString *)_stringFromStart:(NSDate *)start end:(NSDate *)end;
@end

@implementation NSDateComponentsFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitsStyle = NSDateComponentsFormatterUnitsStylePositional;
        _allowedUnits = 0;
        _zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDefault;
        _allowsFractionalUnits = NO;
        _maximumUnitCount = 0;
        _collapsesLargestUnit = NO;
        _includesApproximationPhrase = NO;
        _includesTimeRemainingPhrase = NO;
        _formattingContext = 0;
        _calendar = [[NSCalendar autoupdatingCurrentCalendar] copy];
        _referenceDate = nil;
    }
    return self;
}

- (void)dealloc {
    [_calendar release];
    [_referenceDate release];
    [super dealloc];
}

- (NSInteger)unitsStyle { return _unitsStyle; }
- (void)setUnitsStyle:(NSInteger)v { _unitsStyle = v; }
- (NSUInteger)allowedUnits { return _allowedUnits; }
- (void)setAllowedUnits:(NSUInteger)v {
    F12ValidateAllowed(v);
    _allowedUnits = v;
}
- (NSUInteger)zeroFormattingBehavior { return _zeroFormattingBehavior; }
- (void)setZeroFormattingBehavior:(NSUInteger)v { _zeroFormattingBehavior = v; }
- (NSCalendar *)calendar { return _calendar; }
- (void)setCalendar:(NSCalendar *)v { [_calendar release]; _calendar = [v copy]; }
- (NSDate *)referenceDate { return _referenceDate; }
- (void)setReferenceDate:(NSDate *)v { [_referenceDate release]; _referenceDate = [v copy]; }
- (BOOL)allowsFractionalUnits { return _allowsFractionalUnits; }
- (void)setAllowsFractionalUnits:(BOOL)v { _allowsFractionalUnits = v; }
- (NSInteger)maximumUnitCount { return _maximumUnitCount; }
- (void)setMaximumUnitCount:(NSInteger)v { _maximumUnitCount = v; }
- (BOOL)collapsesLargestUnit { return _collapsesLargestUnit; }
- (void)setCollapsesLargestUnit:(BOOL)v { _collapsesLargestUnit = v; }
- (BOOL)includesApproximationPhrase { return _includesApproximationPhrase; }
- (void)setIncludesApproximationPhrase:(BOOL)v { _includesApproximationPhrase = v; }
- (BOOL)includesTimeRemainingPhrase { return _includesTimeRemainingPhrase; }
- (void)setIncludesTimeRemainingPhrase:(BOOL)v { _includesTimeRemainingPhrase = v; }
- (NSInteger)formattingContext { return _formattingContext; }
- (void)setFormattingContext:(NSInteger)v { _formattingContext = v; }

- (NSCalendar *)_effectiveCalendar {
    if (_calendar) return _calendar;
    return [NSCalendar autoupdatingCurrentCalendar];
}

- (BOOL)_isGregorian {
    NSCalendar *cal = [self _effectiveCalendar];
    NSString *identifier = [cal calendarIdentifier];
    return identifier == nil || [identifier isEqualToString:@"gregorian"] || [identifier isEqualToString:NSGregorianCalendar];
}

- (NSInteger)_tzOffsetForDate:(NSDate *)date {
    NSCalendar *cal = [self _effectiveCalendar];
    NSTimeZone *tz = [cal timeZone];
    if (!tz) tz = [NSTimeZone defaultTimeZone];
    return [tz secondsFromGMTForDate:date];
}

static BOOL F12IsSet(NSInteger v) { return v != NSUndefinedDateComponent; }

- (NSString *)_stringFromComponents:(NSDateComponents *)comp {
    if (!comp) {
        [NSException raise:NSInternalInconsistencyException format:@"components is nil"];
    }
    if (_allowedUnits) F12ValidateAllowed(_allowedUnits);
    NSInteger fieldVals[F12UnitCount];
    fieldVals[F12UnitYear] = [comp year];
    fieldVals[F12UnitMonth] = [comp month];
    fieldVals[F12UnitWeek] = [comp weekOfMonth];
    fieldVals[F12UnitDay] = [comp day];
    fieldVals[F12UnitHour] = [comp hour];
    fieldVals[F12UnitMinute] = [comp minute];
    fieldVals[F12UnitSecond] = [comp second];

    BOOL positional = _unitsStyle == NSDateComponentsFormatterUnitsStylePositional;
    BOOL allowed[F12UnitCount];
    int allowedList[F12UnitCount];
    int nallowed = 0;
    if (positional) {
        BOOL used[F12UnitCount];
        for (int u = 0; u < F12UnitCount; u++) {
            if (_allowedUnits) {
                BOOL sup;
                used[u] = F12UnitAllowedBit(u, _allowedUnits, &sup);
            } else {
                used[u] = F12IsSet(fieldVals[u]);
            }
        }
        if (used[F12UnitYear] || used[F12UnitMonth] || used[F12UnitWeek] || used[F12UnitDay]) {
            [NSException raise:NSInvalidArgumentException
                format:@"Specifying positional units with gaps is ambiguous, and therefore unsupported"];
        }
        int hi = -1, lo = -1, cnt = 0;
        for (int u = F12UnitHour; u < F12UnitCount; u++) {
            if (used[u]) {
                if (hi < 0) hi = u;
                lo = u;
                cnt++;
            }
        }
        if (hi < 0) return nil;
        if (!_allowedUnits && cnt != lo - hi + 1) {
            [NSException raise:NSInvalidArgumentException
                format:@"Specifying positional units with gaps is ambiguous, and therefore unsupported"];
        }
        for (int u = 0; u < F12UnitCount; u++) allowed[u] = (u >= hi && u <= lo);
    } else {
        for (int u = 0; u < F12UnitCount; u++) {
            if (_allowedUnits) {
                BOOL sup;
                allowed[u] = F12UnitAllowedBit(u, _allowedUnits, &sup);
            } else {
                allowed[u] = F12IsSet(fieldVals[u]);
            }
        }
    }
    for (int u = 0; u < F12UnitCount; u++) if (allowed[u]) allowedList[nallowed++] = u;
    if (nallowed == 0) return nil;

    NSDate *refDate = _referenceDate ?: [NSDate dateWithTimeIntervalSinceReferenceDate:0];
    long long vals[F12UnitCount];
    int sign = 1;
    if ([self _isGregorian]) {
        NSInteger offset = [self _tzOffsetForDate:refDate];
        F12Civil ref = F12CivilFromInstant([refDate timeIntervalSince1970], offset);
        F12Civil end = ref;
        for (int u = 0; u < F12UnitCount; u++) {
            if (F12IsSet(fieldVals[u])) end = F12AddUnit(end, u, fieldVals[u]);
        }
        F12Diff(ref, end, allowed, vals, &sign);
    } else {
        NSCalendar *cal = [self _effectiveCalendar];
        NSDate *endDate = [cal dateByAddingComponents:comp toDate:refDate options:0];
        NSUInteger flags = 0;
        static const NSUInteger flagFor[] = {NSCalendarUnitYear, NSCalendarUnitMonth, NSCalendarUnitWeekOfMonth,
            NSCalendarUnitDay, NSCalendarUnitHour, NSCalendarUnitMinute, NSCalendarUnitSecond};
        for (int u = 0; u < F12UnitCount; u++) if (allowed[u]) flags |= flagFor[u];
        NSDateComponents *diff = [cal components:flags fromDate:refDate toDate:endDate options:0];
        vals[F12UnitYear] = [diff year];
        vals[F12UnitMonth] = [diff month];
        vals[F12UnitWeek] = [diff weekOfMonth];
        vals[F12UnitDay] = [diff day];
        vals[F12UnitHour] = [diff hour];
        vals[F12UnitMinute] = [diff minute];
        vals[F12UnitSecond] = [diff second];
        for (int u = 0; u < F12UnitCount; u++) {
            if (F12IsSet(fieldVals[u]) && !allowed[u]) {
                // Non-gregorian fallback is approximate; gregorian path above is exact.
            }
        }
        sign = 1;
        for (int u = 0; u < F12UnitCount; u++) if (vals[u] < 0) { sign = -1; break; }
        if (sign < 0) for (int u = 0; u < F12UnitCount; u++) if (vals[u] < 0) vals[u] = -vals[u];
    }

    return [self _formatVals:vals sign:sign allowedList:allowedList count:nallowed];
}

- (NSString *)_stringFromStart:(NSDate *)start end:(NSDate *)end {
    if (!start || !end) {
        [NSException raise:NSInternalInconsistencyException format:@"date is nil"];
    }
    if (_allowedUnits) F12ValidateAllowed(_allowedUnits);
    BOOL positional = _unitsStyle == NSDateComponentsFormatterUnitsStylePositional;
    BOOL allowed[F12UnitCount];
    int allowedList[F12UnitCount];
    int nallowed = 0;
    if (_allowedUnits) {
        for (int u = 0; u < F12UnitCount; u++) {
            BOOL sup;
            allowed[u] = F12UnitAllowedBit(u, _allowedUnits, &sup);
        }
    } else {
        for (int u = 0; u < F12UnitCount; u++) allowed[u] = YES;
    }
    for (int u = 0; u < F12UnitCount; u++) if (allowed[u]) allowedList[nallowed++] = u;

    long long vals[F12UnitCount];
    int sign = 1;
    if ([self _isGregorian]) {
        NSInteger offS = [self _tzOffsetForDate:start];
        NSInteger offE = [self _tzOffsetForDate:end];
        F12Civil s = F12CivilFromInstant([start timeIntervalSince1970], offS);
        F12Civil e = F12CivilFromInstant([end timeIntervalSince1970], offE);
        F12Diff(s, e, allowed, vals, &sign);
    } else {
        NSCalendar *cal = [self _effectiveCalendar];
        NSUInteger flags = 0;
        static const NSUInteger flagFor[] = {NSCalendarUnitYear, NSCalendarUnitMonth, NSCalendarUnitWeekOfMonth,
            NSCalendarUnitDay, NSCalendarUnitHour, NSCalendarUnitMinute, NSCalendarUnitSecond};
        for (int u = 0; u < F12UnitCount; u++) if (allowed[u]) flags |= flagFor[u];
        NSDateComponents *diff = [cal components:flags fromDate:start toDate:end options:0];
        vals[F12UnitYear] = [diff year];
        vals[F12UnitMonth] = [diff month];
        vals[F12UnitWeek] = [diff weekOfMonth];
        vals[F12UnitDay] = [diff day];
        vals[F12UnitHour] = [diff hour];
        vals[F12UnitMinute] = [diff minute];
        vals[F12UnitSecond] = [diff second];
        for (int u = 0; u < F12UnitCount; u++) if (vals[u] < 0) { sign = -1; break; }
        if (sign < 0) for (int u = 0; u < F12UnitCount; u++) if (vals[u] < 0) vals[u] = -vals[u];
    }

    return [self _formatVals:vals sign:sign allowedList:allowedList count:nallowed];
}

- (NSString *)_formatVals:(long long *)vals sign:(int)sign allowedList:(int *)units count:(int)nunits {
    long long v[F12UnitCount];
    for (int u = 0; u < F12UnitCount; u++) v[u] = vals[u] < 0 ? -vals[u] : vals[u];
    BOOL negative = sign < 0;

    if (_collapsesLargestUnit && nunits >= 2) {
        int largest = units[0];
        if (v[largest] == 1) {
            double largestSecs = 0;
            BOOL worth = NO;
            double remSecs = 0;
            for (int i = 1; i < nunits; i++) {
                int u = units[i];
                double mult = u == F12UnitMonth ? 0 : u == F12UnitWeek ? 604800.0 : u == F12UnitDay ? 86400.0 :
                    u == F12UnitHour ? 3600.0 : u == F12UnitMinute ? 60.0 : 1.0;
                if (u == F12UnitYear) mult = 31536000.0;
                if (u == F12UnitMonth) mult = 2592000.0;
                remSecs += v[u] * mult;
            }
            largestSecs = largest == F12UnitYear ? 31536000.0 : largest == F12UnitMonth ? 2592000.0 :
                largest == F12UnitWeek ? 604800.0 : largest == F12UnitDay ? 86400.0 :
                largest == F12UnitHour ? 3600.0 : largest == F12UnitMinute ? 60.0 : 1.0;
            worth = largestSecs > 0 && remSecs * 10.0 < largestSecs;
            if (worth) {
                int next = units[1];
                double ratio;
                if (largest == F12UnitYear && next == F12UnitMonth) ratio = 12;
                else if (largest == F12UnitMonth && next == F12UnitWeek) ratio = 30.0 / 7.0;
                else if (largest == F12UnitWeek && next == F12UnitDay) ratio = 7;
                else if (largest == F12UnitDay && next == F12UnitHour) ratio = 24;
                else if (largest == F12UnitHour && next == F12UnitMinute) ratio = 60;
                else if (largest == F12UnitMinute && next == F12UnitSecond) ratio = 60;
                else ratio = 0;
                if (ratio > 0) {
                    v[next] += (long long)ratio;
                    v[largest] = 0;
                    BOOL allLowerZero = YES;
                    for (int i = 2; i < nunits; i++) if (v[units[i]] != 0) allLowerZero = NO;
                    if (sign < 0 && allLowerZero) negative = NO;
                    memmove(units, units + 1, sizeof(int) * (nunits - 1));
                    nunits--;
                }
            }
        }
    }

    NSString *body = nil;
    BOOL positional = _unitsStyle == NSDateComponentsFormatterUnitsStylePositional;
    if (positional) {
        int list[F12UnitCount];
        long long lvals[F12UnitCount];
        int n = nunits;
        for (int i = 0; i < n; i++) { list[i] = units[i]; lvals[i] = v[units[i]]; }
        NSUInteger behavior = _zeroFormattingBehavior;
        NSUInteger drops = behavior & (NSDateComponentsFormatterZeroFormattingBehaviorDropLeading |
            NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle |
            NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing);
        if ((behavior & NSDateComponentsFormatterZeroFormattingBehaviorDefault) && drops == 0) {
            drops = NSDateComponentsFormatterZeroFormattingBehaviorDropLeading;
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropLeading) {
            while (n > 1 && lvals[0] == 0) {
                memmove(list, list + 1, sizeof(int) * (n - 1));
                memmove(lvals, lvals + 1, sizeof(long long) * (n - 1));
                n--;
            }
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing) {
            while (n > 1 && lvals[n - 1] == 0) n--;
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle) {
            int w = 0;
            for (int i = 0; i < n; i++) {
                BOOL isMiddle = i > 0 && i < n - 1;
                if (isMiddle && lvals[i] == 0) continue;
                list[w] = list[i];
                lvals[w] = lvals[i];
                w++;
            }
            n = w;
        }
        if (n <= 0) return nil;
        if (_maximumUnitCount > 0 && n > _maximumUnitCount) n = _maximumUnitCount;
        BOOL anyNonzero = NO;
        for (int i = 0; i < n; i++) if (lvals[i] != 0) anyNonzero = YES;
        if (!anyNonzero) negative = NO;
        int split = n;
        while (split > 0 && list[split - 1] >= F12UnitHour) split--;
        static const char *abbr[] = {"y", "mo", "w", "d", "h", "m", "s"};
        NSMutableString *s = [NSMutableString string];
        if (split > 0) {
            if (negative) [s appendString:@"-"];
            for (int i = 0; i < split; i++) {
                if (i > 0) [s appendString:@" "];
                [s appendFormat:@"%lld%s", lvals[i], abbr[list[i]]];
            }
            if (split < n) [s appendString:@" "];
        }
        int timeCount = n - split;
        if (timeCount >= 2) {
            if (negative) [s appendString:@"-"];
            BOOL padAll = (behavior & NSDateComponentsFormatterZeroFormattingBehaviorPad) != 0;
            for (int i = split; i < n; i++) {
                if (i > split) [s appendString:@":"];
                if (i == split && !padAll && split == 0) [s appendFormat:@"%lld", lvals[i]];
                else if (i == split && !padAll) [s appendFormat:@"%lld", lvals[i]];
                else [s appendFormat:@"%02lld", lvals[i]];
            }
        } else if (timeCount == 1) {
            if (negative && split == 0) [s appendString:@"-"];
            if (split == 0) [s appendFormat:@"%lld", lvals[split]];
            else [s appendFormat:@"%lld%s", lvals[split], abbr[list[split]]];
        }
        body = s;
    } else {
        int list[F12UnitCount];
        long long lvals[F12UnitCount];
        int n = nunits;
        for (int i = 0; i < n; i++) { list[i] = units[i]; lvals[i] = v[units[i]]; }
        NSUInteger behavior = _zeroFormattingBehavior;
        NSUInteger drops = behavior & (NSDateComponentsFormatterZeroFormattingBehaviorDropLeading |
            NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle |
            NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing);
        if ((behavior & NSDateComponentsFormatterZeroFormattingBehaviorDefault) && drops == 0) {
            drops = NSDateComponentsFormatterZeroFormattingBehaviorDropAll;
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropLeading) {
            while (n > 0 && lvals[0] == 0) {
                memmove(list, list + 1, sizeof(int) * (n - 1));
                memmove(lvals, lvals + 1, sizeof(long long) * (n - 1));
                n--;
            }
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing) {
            while (n > 0 && lvals[n - 1] == 0) n--;
        }
        if (drops & NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle) {
            int w = 0;
            for (int i = 0; i < n; i++) {
                BOOL isMiddle = i > 0 && i < n - 1;
                if (isMiddle && lvals[i] == 0) continue;
                list[w] = list[i];
                lvals[w] = lvals[i];
                w++;
            }
            n = w;
        }
        if (n == 0) {
            list[0] = units[nunits - 1];
            lvals[0] = 0;
            n = 1;
        }
        if (_maximumUnitCount > 0 && n > _maximumUnitCount) n = _maximumUnitCount;

        BOOL anyNonzero = NO;
        for (int i = 0; i < nunits; i++) if (v[units[i]] != 0) anyNonzero = YES;
        if (!anyNonzero) negative = NO;

        NSMutableArray *parts = [NSMutableArray array];
        BOOL briefJoin = _unitsStyle == NSDateComponentsFormatterUnitsStyleBrief ||
            _unitsStyle == NSDateComponentsFormatterUnitsStyleAbbreviated;
        for (int i = 0; i < n; i++) {
            int u = list[i];
            long long val = lvals[i];
            BOOL spaceAfter = YES;
            const char *name = F12UnitName((int)_unitsStyle, u, val != 1, &spaceAfter);
            NSString *part;
            if (_unitsStyle == NSDateComponentsFormatterUnitsStyleSpellOut) {
                part = [NSString stringWithFormat:@"%s %s", [F12NumberWords(val) UTF8String], name];
            } else if (spaceAfter) {
                part = [NSString stringWithFormat:@"%s %s", [F12Grouped(val) UTF8String], name];
            } else {
                part = [NSString stringWithFormat:@"%s%s", [F12Grouped(val) UTF8String], name];
            }
            [parts addObject:part];
        }
        body = [parts componentsJoinedByString:briefJoin ? @" " : @", "];
        if (negative) body = [NSString stringWithFormat:@"-%@", body];
    }

    if (_includesApproximationPhrase) body = [NSString stringWithFormat:@"About %@", body];
    if (_includesTimeRemainingPhrase) body = [NSString stringWithFormat:@"%@ remaining", body];
    return body;
}

- (NSString *)stringFromDateComponents:(NSDateComponents *)components {
    return [self _stringFromComponents:components];
}

- (NSString *)stringFromDate:(NSDate *)startDate toDate:(NSDate *)endDate {
    return [self _stringFromStart:startDate end:endDate];
}

- (NSString *)stringFromTimeInterval:(double)ti {
    NSDate *ref = _referenceDate ?: [NSDate dateWithTimeIntervalSinceReferenceDate:0];
    NSDate *end = [NSDate dateWithTimeIntervalSince1970:[ref timeIntervalSince1970] + ti];
    return [self _stringFromStart:ref end:end];
}

- (NSString *)stringForObjectValue:(id)obj {
    if (!obj) return nil;
    if ([obj isKindOfClass:[NSDateComponents class]]) {
        return [self _stringFromComponents:(NSDateComponents *)obj];
    }
    return nil;
}

+ (NSString *)localizedStringFromDateComponents:(NSDateComponents *)components unitsStyle:(NSDateComponentsFormatterUnitsStyle)unitsStyle {
    NSDateComponentsFormatter *f = [[NSDateComponentsFormatter alloc] init];
    f.unitsStyle = unitsStyle;
    NSString *s = [f stringFromDateComponents:components];
    [f release];
    return [s autorelease];
}

- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error {
    (void)string;
    fprintf(stderr, "NSDateComponentsFormatter does not implement parsing.\n");
    if (obj) *obj = nil;
    if (error) *error = nil;
    return NO;
}

@end
