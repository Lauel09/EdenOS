/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSRelativeDateTimeFormatter: clean-room from the public SDK header
   and en_US host behaviour probes (tools/tests/F42-probe/formatters.m golden).
   Only the en locale is measured; other locales fall back to en. */
#import <Foundation/NSRelativeDateTimeFormatter.h>
#import <Foundation/NSDateComponents.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSString.h>
#include <math.h>

enum { F42UnitYear = 0, F42UnitMonth, F42UnitWeek, F42UnitDay, F42UnitHour, F42UnitMinute, F42UnitSecond };

static const char *kUnitFull[7][2] = {
    { "year", "years" }, { "month", "months" }, { "week", "weeks" }, { "day", "days" },
    { "hour", "hours" }, { "minute", "minutes" }, { "second", "seconds" }
};
static const char *kUnitShort[7][2] = {
    { "yr.", "yr." }, { "mo.", "mo." }, { "wk.", "wk." }, { "day", "days" },
    { "hr.", "hr." }, { "min.", "min." }, { "sec.", "sec." }
};
static const char *kUnitAbbrev[7][2] = {
    { "y", "y" }, { "mo", "mo" }, { "w", "w" }, { "d", "d" },
    { "h", "h" }, { "m", "m" }, { "s", "s" }
};
static const char *kUnitNamedPast[7] = { "last year", "last month", "last week", "yesterday", NULL, NULL, NULL };
static const char *kUnitNamedFuture[7] = { "next year", "next month", "next week", "tomorrow", NULL, NULL, NULL };

static NSString *F42SpellOut(long long n) {
    static const char *ones[] = { "zero", "one", "two", "three", "four", "five", "six", "seven",
                                  "eight", "nine", "ten", "eleven", "twelve", "thirteen",
                                  "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen" };
    static const char *tens[] = { "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety" };
    if (n < 0) n = -n;
    if (n < 20) return [NSString stringWithUTF8String:ones[n]];
    if (n < 100) {
        long long t = n / 10, o = n % 10;
        if (o == 0) return [NSString stringWithUTF8String:tens[t]];
        return [NSString stringWithFormat:@"%s-%s", tens[t], ones[o]];
    }
    return [NSString stringWithFormat:@"%lld", n];
}

static id F42CopyOrRetain(id object) {
    if (object == nil) return nil;
    if ([object respondsToSelector:@selector(copyWithZone:)]) return [object copy];
    return [object retain];
}

@implementation NSRelativeDateTimeFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _dateTimeStyle = NSRelativeDateTimeFormatterStyleNumeric;
        _unitsStyle = NSRelativeDateTimeFormatterUnitsStyleFull;
        _formattingContext = NSFormattingContextUnknown;
    }
    return self;
}

- (void)dealloc {
    [_calendar release];
    [_locale release];
    [super dealloc];
}

- (NSRelativeDateTimeFormatterStyle)dateTimeStyle { return _dateTimeStyle; }
- (void)setDateTimeStyle:(NSRelativeDateTimeFormatterStyle)style { _dateTimeStyle = style; }
- (NSRelativeDateTimeFormatterUnitsStyle)unitsStyle { return _unitsStyle; }
- (void)setUnitsStyle:(NSRelativeDateTimeFormatterUnitsStyle)style { _unitsStyle = style; }
- (NSFormattingContext)formattingContext { return _formattingContext; }
- (void)setFormattingContext:(NSFormattingContext)context { _formattingContext = context; }

- (NSCalendar *)calendar {
    if (_calendar == nil) _calendar = [[NSCalendar currentCalendar] copy];
    return _calendar;
}

- (void)setCalendar:(NSCalendar *)calendar {
    NSCalendar *old = _calendar;
    _calendar = F42CopyOrRetain(calendar);
    [old release];
}

- (NSLocale *)locale {
    if (_locale == nil) _locale = [[NSLocale currentLocale] copy];
    return _locale;
}

- (void)setLocale:(NSLocale *)locale {
    NSLocale *old = _locale;
    _locale = F42CopyOrRetain(locale);
    [old release];
}

- (NSString *)unitName:(int)unit plural:(BOOL)plural {
    switch (_unitsStyle) {
        case NSRelativeDateTimeFormatterUnitsStyleShort:
            return [NSString stringWithUTF8String:kUnitShort[unit][plural ? 1 : 0]];
        case NSRelativeDateTimeFormatterUnitsStyleAbbreviated:
            return [NSString stringWithUTF8String:kUnitAbbrev[unit][plural ? 1 : 0]];
        default:
            return [NSString stringWithUTF8String:kUnitFull[unit][plural ? 1 : 0]];
    }
}

- (NSString *)stringForUnit:(int)unit value:(long long)value {
    BOOL plural = value != 1 && value != -1;
    NSString *number;
    if (_unitsStyle == NSRelativeDateTimeFormatterUnitsStyleSpellOut)
        number = F42SpellOut(value);
    else
        number = [NSString stringWithFormat:@"%lld", value];
    if (_unitsStyle == NSRelativeDateTimeFormatterUnitsStyleAbbreviated)
        return [NSString stringWithFormat:@"%@%@", number, [self unitName:unit plural:plural]];
    return [NSString stringWithFormat:@"%@ %@", number, [self unitName:unit plural:plural]];
}

- (NSString *)stringForCount:(long long)count unit:(int)unit {
    long long magnitude = count < 0 ? -count : count;
    if (_dateTimeStyle == NSRelativeDateTimeFormatterStyleNamed && magnitude == 1) {
        const char *name = count < 0 ? kUnitNamedPast[unit] : kUnitNamedFuture[unit];
        if (name != NULL) return [NSString stringWithUTF8String:name];
    }
    NSString *body = [self stringForUnit:unit value:magnitude];
    if (count < 0) return [NSString stringWithFormat:@"%@ ago", body];
    return [NSString stringWithFormat:@"in %@", body];
}

- (NSString *)localizedStringFromDateComponents:(NSDateComponents *)dateComponents {
    if (dateComponents == nil) return nil;
    long long values[7] = {
        [dateComponents year], [dateComponents month], [dateComponents weekOfMonth],
        [dateComponents day], [dateComponents hour], [dateComponents minute], [dateComponents second]
    };
    for (int i = 0; i < 7; i++)
        if (values[i] != 0)
            return [self stringForCount:values[i] unit:i];
    return [self stringForCount:0 unit:F42UnitSecond];
}

- (NSString *)localizedStringFromTimeInterval:(NSTimeInterval)timeInterval {
    double magnitude = fabs(timeInterval);
    long long sign = timeInterval < 0 ? -1 : 1;
    int unit;
    long long value;
    if (magnitude >= 365.0 * 86400.0) {
        unit = F42UnitYear; value = (long long)(magnitude / (365.0 * 86400.0));
    } else if (magnitude >= 30.0 * 86400.0) {
        unit = F42UnitMonth; value = (long long)(magnitude / (30.0 * 86400.0));
    } else if (magnitude >= 7.0 * 86400.0) {
        unit = F42UnitWeek; value = (long long)(magnitude / (7.0 * 86400.0));
    } else if (magnitude >= 86400.0) {
        unit = F42UnitDay; value = (long long)(magnitude / 86400.0);
    } else if (magnitude >= 3600.0) {
        unit = F42UnitHour; value = (long long)(magnitude / 3600.0);
    } else if (magnitude >= 60.0) {
        unit = F42UnitMinute; value = (long long)(magnitude / 60.0);
    } else {
        unit = F42UnitSecond; value = (long long)magnitude;
    }
    return [self stringForCount:sign * value unit:unit];
}

@end
