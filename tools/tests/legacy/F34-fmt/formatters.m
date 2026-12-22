// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static NSLocale *POSIX(void) { return [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]; }
static NSTimeZone *GMT(void) { return [NSTimeZone timeZoneForSecondsFromGMT:0]; }
static NSDate *D2020(void) { return [NSDate dateWithTimeIntervalSince1970:1583334367]; }
static NSDate *D2020b(void) { return [NSDate dateWithTimeIntervalSince1970:1583526720]; }

static NSString *S(NSString *x) { return x ? x : @"<nil>"; }

static void secNum(void) {
    printf("=== num ===\n");
    NSNumberFormatter *f = [[NSNumberFormatter alloc] init];
    f.locale = POSIX();
    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    long long vals[] = {0, 1, -1, 1234567, -1234};
    for (int i = 0; i < 5; i++)
        printf("dec %lld=%s\n", vals[i], [S([f stringFromNumber:@(vals[i])]) UTF8String]);
    printf("dec 1.2345=%s\n", [S([f stringFromNumber:@1.2345]) UTF8String]);
    printf("dec -0.5=%s\n", [S([f stringFromNumber:@-0.5]) UTF8String]);
    printf("dec nil=%s\n", [S([f stringFromNumber:nil]) UTF8String]);
    printf("dec nan=%s\n", [S([f stringFromNumber:[NSNumber numberWithDouble:NAN]]) UTF8String]);
    printf("dec inf=%s\n", [S([f stringFromNumber:[NSNumber numberWithDouble:INFINITY]]) UTF8String]);
    printf("dec -inf=%s\n", [S([f stringFromNumber:[NSNumber numberWithDouble:-INFINITY]]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterNoStyle];
    printf("nostyle 1234567=%s\n", [S([f stringFromNumber:@1234567]) UTF8String]);
    printf("nostyle 1.5=%s\n", [S([f stringFromNumber:@1.5]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterPercentStyle];
    printf("pct 0.25=%s\n", [S([f stringFromNumber:@0.25]) UTF8String]);
    printf("pct 1=%s\n", [S([f stringFromNumber:@1]) UTF8String]);
    printf("pct -0.5=%s\n", [S([f stringFromNumber:@-0.5]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterScientificStyle];
    printf("sci 12345=%s\n", [S([f stringFromNumber:@12345]) UTF8String]);
    printf("sci 0.00123=%s\n", [S([f stringFromNumber:@0.00123]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterCurrencyStyle];
    printf("cur 1234.5=%s\n", [S([f stringFromNumber:@1234.5]) UTF8String]);
    printf("cur -1234.5=%s\n", [S([f stringFromNumber:@-1234.5]) UTF8String]);
    printf("cur 0=%s\n", [S([f stringFromNumber:@0]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterSpellOutStyle];
    printf("spell 42=%s\n", [S([f stringFromNumber:@42]) UTF8String]);
    printf("spell 1000=%s\n", [S([f stringFromNumber:@1000]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterOrdinalStyle];
    printf("ord 1=%s\n", [S([f stringFromNumber:@1]) UTF8String]);
    printf("ord 2=%s\n", [S([f stringFromNumber:@2]) UTF8String]);
    printf("ord 23=%s\n", [S([f stringFromNumber:@23]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterCurrencyISOCodeStyle];
    printf("curiso 99.5=%s\n", [S([f stringFromNumber:@99.5]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterCurrencyAccountingStyle];
    printf("curacc -5=%s\n", [S([f stringFromNumber:@-5]) UTF8String]);
    printf("curacc 5=%s\n", [S([f stringFromNumber:@5]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterCurrencyPluralStyle];
    printf("curplur 1=%s\n", [S([f stringFromNumber:@1]) UTF8String]);
    printf("curplur 2=%s\n", [S([f stringFromNumber:@2]) UTF8String]);

    printf("locdec=%s\n", [S([NSNumberFormatter localizedStringFromNumber:@1234567 numberStyle:NSNumberFormatterDecimalStyle]) UTF8String]);

    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    f.minimumFractionDigits = 2;
    f.maximumFractionDigits = 2;
    printf("frac2 1.5=%s\n", [S([f stringFromNumber:@1.5]) UTF8String]);
    printf("frac2 1.005=%s\n", [S([f stringFromNumber:@1.005]) UTF8String]);
    f.minimumFractionDigits = 0;
    f.maximumFractionDigits = 0;
    printf("frac0 1.9=%s\n", [S([f stringFromNumber:@1.9]) UTF8String]);
    f.minimumIntegerDigits = 3;
    f.minimumFractionDigits = 1;
    f.maximumFractionDigits = 3;
    printf("minint3 5=%s\n", [S([f stringFromNumber:@5]) UTF8String]);
    f.minimumIntegerDigits = 1;
    f.usesGroupingSeparator = NO;
    printf("nogroup 1234567=%s\n", [S([f stringFromNumber:@1234567]) UTF8String]);
    f.usesGroupingSeparator = YES;
    f.groupingSize = 2;
    printf("group2 1234567=%s\n", [S([f stringFromNumber:@1234567]) UTF8String]);
    f.groupingSize = 0;
    f.multiplier = @1000;
    printf("mult1000 1.5=%s\n", [S([f stringFromNumber:@1.5]) UTF8String]);
    f.multiplier = nil;
    f.roundingIncrement = @0.5;
    printf("roundinc 1.24=%s\n", [S([f stringFromNumber:@1.24]) UTF8String]);
    printf("roundinc 1.26=%s\n", [S([f stringFromNumber:@1.26]) UTF8String]);
    f.roundingIncrement = nil;
    f.alwaysShowsDecimalSeparator = YES;
    printf("alwaysep 5=%s\n", [S([f stringFromNumber:@5]) UTF8String]);
    f.alwaysShowsDecimalSeparator = NO;
    f.usesSignificantDigits = YES;
    f.minimumSignificantDigits = 2;
    f.maximumSignificantDigits = 3;
    printf("sigdig 12345=%s\n", [S([f stringFromNumber:@12345]) UTF8String]);
    printf("sigdig 0.0012345=%s\n", [S([f stringFromNumber:@0.0012345]) UTF8String]);
}

static void secNumParse(void) {
    printf("=== numparse ===\n");
    NSNumberFormatter *f = [[NSNumberFormatter alloc] init];
    f.locale = POSIX();
    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    f.usesGroupingSeparator = YES;
    NSArray *cases = @[@"1,234", @"1234", @"-42", @"1.5", @"  3.25  ", @"abc", @"", @"12x", @"1,23,4", @"$5", @".5", @"5."];
    for (NSString *c in cases) {
        NSNumber *n = [f numberFromString:c];
        printf("parse [%s]=%s\n", [c UTF8String], n ? [[n stringValue] UTF8String] : "<nil>");
    }
    printf("parse nil=%s\n", [f numberFromString:nil] ? "set" : "<nil>");
    [f setNumberStyle:NSNumberFormatterPercentStyle];
    NSNumber *p = [f numberFromString:@"50%"];
    printf("parsepct 50%%=%s\n", p ? [[p stringValue] UTF8String] : "<nil>");
    NSNumber *pd = [f numberFromString:@"50"];
    printf("parsepct 50=%s\n", pd ? [[pd stringValue] UTF8String] : "<nil>");
    [f setNumberStyle:NSNumberFormatterCurrencyStyle];
    NSNumber *cur = [f numberFromString:@"$1,234.50"];
    printf("parsecur=%s\n", cur ? [[cur stringValue] UTF8String] : "<nil>");
    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    f.minimum = @0;
    f.maximum = @10;
    NSNumber *hi = [f numberFromString:@"99"];
    NSNumber *lo = [f numberFromString:@"-5"];
    printf("clamp hi=%s lo=%s\n", hi ? [[hi stringValue] UTF8String] : "<nil>", lo ? [[lo stringValue] UTF8String] : "<nil>");
    id obj = nil;
    BOOL ok = [f getObjectValue:&obj forString:@"7" errorDescription:NULL];
    printf("getobj ok=%d val=%s\n", ok, obj ? [[(NSNumber *)obj stringValue] UTF8String] : "<nil>");
}

static void secDate(void) {
    printf("=== date ===\n");
    NSDateFormatter *f = [[NSDateFormatter alloc] init];
    f.locale = POSIX();
    f.timeZone = GMT();
    NSDate *d = D2020();
    NSDateFormatterStyle styles[] = {NSDateFormatterNoStyle, NSDateFormatterShortStyle, NSDateFormatterMediumStyle, NSDateFormatterLongStyle, NSDateFormatterFullStyle};
    const char *names[] = {"none", "short", "medium", "long", "full"};
    for (int i = 0; i < 5; i++) {
        [f setDateStyle:styles[i]];
        [f setTimeStyle:NSDateFormatterNoStyle];
        printf("dateonly %s=%s fmt=[%s]\n", names[i], [S([f stringFromDate:d]) UTF8String], [S([f dateFormat]) UTF8String]);
    }
    for (int i = 0; i < 5; i++) {
        [f setDateStyle:NSDateFormatterNoStyle];
        [f setTimeStyle:styles[i]];
        printf("timeonly %s=%s\n", names[i], [S([f stringFromDate:d]) UTF8String]);
    }
    [f setDateStyle:NSDateFormatterMediumStyle];
    [f setTimeStyle:NSDateFormatterShortStyle];
    printf("medshort=%s fmt=[%s]\n", [S([f stringFromDate:d]) UTF8String], [S([f dateFormat]) UTF8String]);
    f.dateFormat = @"yyyy-MM-dd HH:mm:ss";
    printf("custom=%s fmt=[%s]\n", [S([f stringFromDate:d]) UTF8String], [S([f dateFormat]) UTF8String]);
    f.dateFormat = @"yyyy-MM-dd'T'HH:mm:ssXXXXX";
    printf("customtz=%s\n", [S([f stringFromDate:d]) UTF8String]);
    f.dateFormat = @"EEEE, MMMM d, yyyy";
    printf("customlong=%s\n", [S([f stringFromDate:d]) UTF8String]);
    f.dateFormat = @"yyyy-MM-dd HH:mm:ss";
    NSDate *back = [f dateFromString:@"2020-03-04 15:06:07"];
    printf("parse ok=%d ts=%s\n", back != nil, back ? [[NSString stringWithFormat:@"%.0f", [back timeIntervalSince1970]] UTF8String] : "<nil>");
    NSDate *bad = [f dateFromString:@"not a date"];
    printf("parsebad=%s\n", bad ? "set" : "<nil>");
    NSDate *e1 = [f dateFromString:@""];
    printf("parseempty=%s\n", e1 ? "set" : "<nil>");
    printf("parsenil=%s\n", [f dateFromString:nil] ? "set" : "<nil>");
    [f setDateStyle:NSDateFormatterShortStyle];
    [f setTimeStyle:NSDateFormatterNoStyle];
    NSDate *s1 = [f dateFromString:@"3/4/20"];
    printf("parseshort=%s\n", s1 ? [[NSString stringWithFormat:@"%.0f", [s1 timeIntervalSince1970]] UTF8String] : "<nil>");
    printf("strforobj=%s\n", [S([f stringForObjectValue:d]) UTF8String]);
    printf("strforbad=%s\n", [S([f stringForObjectValue:@"x"]) UTF8String]);
}

static void secInterval(void) {
    printf("=== interval ===\n");
    NSDateIntervalFormatter *f = [[NSDateIntervalFormatter alloc] init];
    f.locale = POSIX();
    f.timeZone = GMT();
    [f setCalendar:[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian]];
    NSDate *a = D2020();
    NSDate *same = [NSDate dateWithTimeIntervalSince1970:1583334367 + 3600];
    NSDate *later = D2020b();
    [f setDateStyle:NSDateIntervalFormatterMediumStyle];
    [f setTimeStyle:NSDateIntervalFormatterShortStyle];
    printf("medshort same=%s\n", [S([f stringFromDate:a toDate:a]) UTF8String]);
    printf("medshort hour=%s\n", [S([f stringFromDate:a toDate:same]) UTF8String]);
    printf("medshort days=%s\n", [S([f stringFromDate:a toDate:later]) UTF8String]);
    printf("medshort rev=%s\n", [S([f stringFromDate:later toDate:a]) UTF8String]);
    [f setDateStyle:NSDateIntervalFormatterNoStyle];
    [f setTimeStyle:NSDateIntervalFormatterShortStyle];
    printf("timehour=%s\n", [S([f stringFromDate:a toDate:same]) UTF8String]);
    [f setDateTemplate:@"jm"];
    [f setDateStyle:NSDateIntervalFormatterNoStyle];
    [f setTimeStyle:NSDateIntervalFormatterNoStyle];
    printf("tpljm hour=%s\n", [S([f stringFromDate:a toDate:same]) UTF8String]);
    printf("tpljm days=%s\n", [S([f stringFromDate:a toDate:later]) UTF8String]);
    [f setDateTemplate:@"MMMEd"];
    printf("tplMMMEd days=%s\n", [S([f stringFromDate:a toDate:later]) UTF8String]);
    printf("tplMMMEd same=%s\n", [S([f stringFromDate:a toDate:a]) UTF8String]);
    NSDateInterval *iv = [[NSDateInterval alloc] initWithStartDate:a endDate:later];
    printf("fromiv=%s\n", [S([f stringFromDateInterval:iv]) UTF8String]);
    printf("niliv=%s\n", [S([f stringFromDateInterval:nil]) UTF8String]);
}

static void secByte(void) {
    printf("=== byte ===\n");
    long long vals[] = {0, 1, 2, 999, 1000, 1023, 1024, 1536, 1234567, -5, 1099511627776LL};
    NSByteCountFormatterCountStyle styles[] = {NSByteCountFormatterCountStyleFile, NSByteCountFormatterCountStyleMemory, NSByteCountFormatterCountStyleDecimal, NSByteCountFormatterCountStyleBinary};
    const char *names[] = {"file", "memory", "decimal", "binary"};
    for (int s = 0; s < 4; s++) {
        for (int i = 0; i < 11; i++) {
            NSString *out = [NSByteCountFormatter stringFromByteCount:vals[i] countStyle:styles[s]];
            printf("%s %lld=%s\n", names[s], vals[i], [S(out) UTF8String]);
        }
    }
    NSByteCountFormatter *f = [[NSByteCountFormatter alloc] init];
    [f setCountStyle:NSByteCountFormatterCountStyleBinary];
    [f setAdaptive:NO];
    printf("noadapt 1536=%s\n", [S([f stringFromByteCount:1536]) UTF8String]);
    printf("noadapt 1234567=%s\n", [S([f stringFromByteCount:1234567]) UTF8String]);
    [f setAdaptive:YES];
    [f setZeroPadsFractionDigits:YES];
    printf("zeropad 1536=%s\n", [S([f stringFromByteCount:1536]) UTF8String]);
    [f setZeroPadsFractionDigits:NO];
    [f setIncludesActualByteCount:YES];
    printf("actual 1536=%s\n", [S([f stringFromByteCount:1536]) UTF8String]);
    [f setIncludesActualByteCount:NO];
    [f setIncludesUnit:NO];
    printf("nounit 1536=%s\n", [S([f stringFromByteCount:1536]) UTF8String]);
    [f setIncludesUnit:YES];
    [f setIncludesCount:NO];
    printf("nocount 1536=%s\n", [S([f stringFromByteCount:1536]) UTF8String]);
    [f setIncludesCount:YES];
    [f setAllowsNonnumericFormatting:NO];
    printf("numeric0=%s\n", [S([f stringFromByteCount:0]) UTF8String]);
    [f setAllowsNonnumericFormatting:YES];
    printf("nonnumeric0=%s\n", [S([f stringFromByteCount:0]) UTF8String]);
    [f setAllowedUnits:NSByteCountFormatterUseKB];
    printf("onlykb 1234567=%s\n", [S([f stringFromByteCount:1234567]) UTF8String]);
    printf("objval=%s\n", [S([f stringForObjectValue:@2048]) UTF8String]);
}

static void secISO(void) {
    printf("=== iso ===\n");
    NSISO8601DateFormatter *f = [[NSISO8601DateFormatter alloc] init];
    NSDate *d = D2020();
    printf("def=%s\n", [S([f stringFromDate:d]) UTF8String]);
    printf("defnil=%s\n", [S([f stringFromDate:nil]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithFullDate];
    printf("fulldate=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithFullTime];
    printf("fulltime=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime];
    printf("internet=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithFullTime | NSISO8601DateFormatWithTimeZone];
    printf("fulldtz=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithYear | NSISO8601DateFormatWithMonth | NSISO8601DateFormatWithDay | NSISO8601DateFormatWithTime | NSISO8601DateFormatWithTimeZone | NSISO8601DateFormatWithDashSeparatorInDate | NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithColonSeparatorInTimeZone | NSISO8601DateFormatWithFractionalSeconds];
    printf("frac=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setFormatOptions:NSISO8601DateFormatWithYear | NSISO8601DateFormatWithWeekOfYear | NSISO8601DateFormatWithDay];
    printf("week=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:8 * 3600]];
    [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime];
    printf("tzplus8=%s\n", [S([f stringFromDate:d]) UTF8String]);
    [f setTimeZone:GMT()];
    [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime];
    NSDate *b1 = [f dateFromString:@"2020-03-04T15:06:07Z"];
    printf("parseZ=%s\n", b1 ? [[NSString stringWithFormat:@"%.0f", [b1 timeIntervalSince1970]] UTF8String] : "<nil>");
    NSDate *b2 = [f dateFromString:@"2020-03-04T15:06:07+02:00"];
    printf("parseoff=%s\n", b2 ? [[NSString stringWithFormat:@"%.0f", [b2 timeIntervalSince1970]] UTF8String] : "<nil>");
    NSDate *bad = [f dateFromString:@"2020-13-40T99:99:99Z"];
    printf("parsebad=%s\n", bad ? "set" : "<nil>");
    printf("parsenil=%s\n", [f dateFromString:nil] ? "set" : "<nil>");
    printf("classmethod=%s\n", [S([NSISO8601DateFormatter stringFromDate:d timeZone:GMT() formatOptions:NSISO8601DateFormatWithFullDate]) UTF8String]);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        NSDictionary *sections = @{
            @"num": ^{ secNum(); },
            @"numparse": ^{ secNumParse(); },
            @"date": ^{ secDate(); },
            @"interval": ^{ secInterval(); },
            @"byte": ^{ secByte(); },
            @"iso": ^{ secISO(); },
        };
        NSArray *order = @[@"num", @"numparse", @"date", @"interval", @"byte", @"iso"];
        NSString *sel = argc > 1 ? [NSString stringWithUTF8String:argv[1]] : nil;
        for (NSString *name in order) {
            if (sel && ![name isEqualToString:sel]) continue;
            void (^block)(void) = sections[name];
            @try { block(); }
            @catch (NSException *e) { printf("SECTION %s EXCEPTION %s %s\n", [name UTF8String], [[e name] UTF8String], [[[e reason] description] UTF8String]); }
        }
    }
    printf("F34-FMT-DONE\n");
    return 0;
}
