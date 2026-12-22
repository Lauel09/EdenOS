// SPDX-License-Identifier: MPL-2.0
// HB-P8-FND-3b-cal-date-num-gate.m
// Host-clean differential parity probe for P8-FND-3b:
//   - Thread-safe ICU NSCalendar (Gregorian + ISO8601, non-UTC TZ, DST, weekend, 8-thread stress)
//   - Thread-safe ICU NSDateFormatter & NSISO8601DateFormatter (5 locales, mutation, templates, options, 8-thread stress)
//   - Thread-safe ICU NSNumberFormatter (5 locales, styles, NSDecimalNumber, rounding modes, 8-thread stress)

#import <Foundation/Foundation.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *key, const char *val, int pass) {
    g_checks++;
    if (!pass) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, val);
}

static void emit_bool(const char *key, BOOL actual, BOOL expected) {
    emit_check(key, actual ? "1" : "0", actual == expected);
}

static void emit_int(const char *key, long long actual, long long expected) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%lld", actual);
    emit_check(key, buf, actual == expected);
}

static void emit_str(const char *key, NSString *actual) {
    if (actual == nil) {
        emit_check(key, "(null)", 0);
        return;
    }
    const unsigned char *u = (const unsigned char *)[actual UTF8String];
    int hasNonASCII = 0;
    for (size_t i = 0; u[i] != 0; i++) {
        if (u[i] >= 0x80 || u[i] < 0x20) {
            hasNonASCII = 1;
            break;
        }
    }
    if (!hasNonASCII) {
        emit_check(key, (const char *)u, [actual length] > 0);
        return;
    }
    char hex[512];
    size_t pos = (size_t)snprintf(hex, sizeof(hex), "utf8:");
    for (size_t i = 0; u[i] != 0 && pos + 3 < sizeof(hex); i++) {
        pos += (size_t)snprintf(hex + pos, sizeof(hex) - pos, "%02x", u[i]);
    }
    emit_check(key, hex, [actual length] > 0);
}

static void emit_epoch(const char *key, NSDate *d) {
    if (d == nil) {
        emit_check(key, "(null)", 0);
        return;
    }
    long long ms = (long long)llround([d timeIntervalSince1970] * 1000.0);
    char buf[64];
    snprintf(buf, sizeof(buf), "%lld", ms);
    emit_check(key, buf, 1);
}

static void test_nscalendar(void) {
    // 1. Gregorian in America/New_York across 2026-03-08 spring-forward DST (02:00 EST -> 03:00 EDT, 07:00 UTC)
    NSCalendar *nyCal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    NSTimeZone *nyTZ = [NSTimeZone timeZoneWithName:@"America/New_York"];
    nyCal.timeZone = nyTZ;
    nyCal.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];

    // 2026-03-08 06:30:00 UTC = 2026-03-08 01:30:00 EST
    NSDate *preDST = [NSDate dateWithTimeIntervalSince1970:1772951400.0];
    // 2026-03-08 07:30:00 UTC = 2026-03-08 03:30:00 EDT
    NSDate *postDST = [NSDate dateWithTimeIntervalSince1970:1772955000.0];

    NSCalendarUnit fullUnits = NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                               NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond |
                               NSCalendarUnitWeekday | NSCalendarUnitWeekOfYear | NSCalendarUnitYearForWeekOfYear;

    NSDateComponents *cPre = [nyCal components:fullUnits fromDate:preDST];
    emit_str("cal_ny_predst_comps", [NSString stringWithFormat:@"%ld-%02ld-%02ld %02ld:%02ld:%02ld wd=%ld",
        (long)cPre.year, (long)cPre.month, (long)cPre.day,
        (long)cPre.hour, (long)cPre.minute, (long)cPre.second, (long)cPre.weekday]);

    NSDateComponents *cPost = [nyCal components:fullUnits fromDate:postDST];
    emit_str("cal_ny_postdst_comps", [NSString stringWithFormat:@"%ld-%02ld-%02ld %02ld:%02ld:%02ld wd=%ld",
        (long)cPost.year, (long)cPost.month, (long)cPost.day,
        (long)cPost.hour, (long)cPost.minute, (long)cPost.second, (long)cPost.weekday]);

    // dateFromComponents on spring-forward day (03:30 EDT -> 07:30 UTC, NOT 08:30 UTC!)
    NSDateComponents *mkPost = [[NSDateComponents alloc] init];
    mkPost.year = 2026; mkPost.month = 3; mkPost.day = 8;
    mkPost.hour = 3; mkPost.minute = 30; mkPost.second = 0;
    NSDate *dMkPost = [nyCal dateFromComponents:mkPost];
    emit_epoch("cal_ny_mk_postdst", dMkPost);

    // dateFromComponents on fall-back day 2026-11-01 03:00 EST -> 08:00 UTC (NOT 07:00 UTC!)
    NSDateComponents *mkFall = [[NSDateComponents alloc] init];
    mkFall.year = 2026; mkFall.month = 11; mkFall.day = 1;
    mkFall.hour = 3; mkFall.minute = 0; mkFall.second = 0;
    NSDate *dMkFall = [nyCal dateFromComponents:mkFall];
    emit_epoch("cal_ny_mk_fallback", dMkFall);

    // dateByAddingComponents: +1 day vs +24 hours across spring-forward DST
    NSDateComponents *noonPre = [[NSDateComponents alloc] init];
    noonPre.year = 2026; noonPre.month = 3; noonPre.day = 7;
    noonPre.hour = 12; noonPre.minute = 0; noonPre.second = 0;
    NSDate *dNoonPre = [nyCal dateFromComponents:noonPre];
    emit_epoch("cal_ny_noon_mar7", dNoonPre);

    NSDateComponents *add1Day = [[NSDateComponents alloc] init];
    add1Day.day = 1;
    NSDate *dPlus1Day = [nyCal dateByAddingComponents:add1Day toDate:dNoonPre options:0];
    emit_epoch("cal_ny_add1day_dst", dPlus1Day);

    NSDateComponents *add24Hr = [[NSDateComponents alloc] init];
    add24Hr.hour = 24;
    NSDate *dPlus24Hr = [nyCal dateByAddingComponents:add24Hr toDate:dNoonPre options:0];
    emit_epoch("cal_ny_add24hr_dst", dPlus24Hr);

    // +1 month clamping: 2026-01-31 -> 2026-02-28
    NSDateComponents *jan31 = [[NSDateComponents alloc] init];
    jan31.year = 2026; jan31.month = 1; jan31.day = 31; jan31.hour = 10;
    NSDate *dJan31 = [nyCal dateFromComponents:jan31];
    NSDateComponents *add1Mo = [[NSDateComponents alloc] init];
    add1Mo.month = 1;
    NSDate *dFebEnd = [nyCal dateByAddingComponents:add1Mo toDate:dJan31 options:0];
    NSDateComponents *cFeb = [nyCal components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour fromDate:dFebEnd];
    emit_str("cal_ny_jan31_plus1mo", [NSString stringWithFormat:@"%ld-%02ld-%02ld %02ld",
        (long)cFeb.year, (long)cFeb.month, (long)cFeb.day, (long)cFeb.hour]);

    // startOfDayForDate on DST day and non-UTC TZ
    NSDate *sodDST = [nyCal startOfDayForDate:postDST];
    emit_epoch("cal_ny_sod_dst", sodDST);

    NSCalendar *tokyoCal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    tokyoCal.timeZone = [NSTimeZone timeZoneWithName:@"Asia/Tokyo"];
    tokyoCal.locale = [NSLocale localeWithLocaleIdentifier:@"ja_JP"];
    NSDate *sodTokyo = [tokyoCal startOfDayForDate:postDST];
    emit_epoch("cal_tokyo_sod", sodTokyo);

    // 2. ISO8601 calendar week-of-year & yearForWeekOfYear
    NSCalendar *isoCal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierISO8601];
    isoCal.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    // 2021-01-01T12:00:00Z -> ISO 2020-W53
    NSDate *d2021Jan1 = [NSDate dateWithTimeIntervalSince1970:1609502400.0];
    NSDateComponents *cIso1 = [isoCal components:NSCalendarUnitYear | NSCalendarUnitWeekOfYear | NSCalendarUnitYearForWeekOfYear | NSCalendarUnitWeekday fromDate:d2021Jan1];
    emit_str("cal_iso_2021_01_01", [NSString stringWithFormat:@"y=%ld ywoy=%ld woy=%ld wd=%ld",
        (long)cIso1.year, (long)cIso1.yearForWeekOfYear, (long)cIso1.weekOfYear, (long)cIso1.weekday]);

    // 2025-12-29T12:00:00Z -> ISO 2026-W01
    NSDate *d2025Dec29 = [NSDate dateWithTimeIntervalSince1970:1767009600.0];
    NSDateComponents *cIso2 = [isoCal components:NSCalendarUnitYear | NSCalendarUnitWeekOfYear | NSCalendarUnitYearForWeekOfYear | NSCalendarUnitWeekday fromDate:d2025Dec29];
    emit_str("cal_iso_2025_12_29", [NSString stringWithFormat:@"y=%ld ywoy=%ld woy=%ld wd=%ld",
        (long)cIso2.year, (long)cIso2.yearForWeekOfYear, (long)cIso2.weekOfYear, (long)cIso2.weekday]);

    // 3. isDateInWeekend across locales (en_US: Sat/Sun, ar_SA: Fri/Sat)
    // 2026-03-06 = Friday, 2026-03-07 = Saturday, 2026-03-08 = Sunday, 2026-03-09 = Monday (all 12:00 UTC)
    NSDate *fri = [NSDate dateWithTimeIntervalSince1970:1772798400.0];
    NSDate *sat = [NSDate dateWithTimeIntervalSince1970:1772884800.0];
    NSDate *sun = [NSDate dateWithTimeIntervalSince1970:1772971200.0];
    NSDate *mon = [NSDate dateWithTimeIntervalSince1970:1773057600.0];

    NSArray<NSString *> *wkLocales = @[@"en_US", @"fr_FR", @"de_DE", @"ja_JP", @"ar_SA"];
    for (NSString *lid in wkLocales) {
        NSCalendar *c = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
        c.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
        c.locale = [NSLocale localeWithLocaleIdentifier:lid];
        NSString *mask = [NSString stringWithFormat:@"%d%d%d%d",
            [c isDateInWeekend:fri] ? 1 : 0,
            [c isDateInWeekend:sat] ? 1 : 0,
            [c isDateInWeekend:sun] ? 1 : 0,
            [c isDateInWeekend:mon] ? 1 : 0];
        emit_str([[NSString stringWithFormat:@"cal_wknd_%@", lid] UTF8String], mask);
    }
}

static void test_nsdateformatter(void) {
    NSArray<NSString *> *locales = @[@"en_US", @"fr_FR", @"de_DE", @"ja_JP", @"ar_SA"];
    // 2026-07-15 14:35:20 UTC (summer EDT = 10:35:20 in America/New_York)
    NSDate *refDate = [NSDate dateWithTimeIntervalSince1970:1784126120.0];
    NSTimeZone *utcTZ = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSTimeZone *nyTZ = [NSTimeZone timeZoneWithName:@"America/New_York"];

    // Reuse a SINGLE NSDateFormatter across mutations to test cache invalidation
    NSDateFormatter *df = [[NSDateFormatter alloc] init];
    df.calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];

    for (NSString *lid in locales) {
        df.locale = [NSLocale localeWithLocaleIdentifier:lid];
        df.timeZone = utcTZ;
        df.dateStyle = NSDateFormatterMediumStyle;
        df.timeStyle = NSDateFormatterShortStyle;
        emit_str([[NSString stringWithFormat:@"df_%@_med_short_utc", lid] UTF8String], [df stringFromDate:refDate]);

        df.timeZone = nyTZ;
        df.dateStyle = NSDateFormatterLongStyle;
        df.timeStyle = NSDateFormatterMediumStyle;
        emit_str([[NSString stringWithFormat:@"df_%@_long_med_ny", lid] UTF8String], [df stringFromDate:refDate]);

        // setLocalizedDateFormatFromTemplate:
        df.timeZone = utcTZ;
        [df setLocalizedDateFormatFromTemplate:@"yMMMd"];
        emit_str([[NSString stringWithFormat:@"df_%@_tpl_yMMMd", lid] UTF8String], [df stringFromDate:refDate]);
    }

    // Explicit dateFormat + parse round-trip
    df.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    df.timeZone = utcTZ;
    df.dateFormat = @"yyyy-MM-dd HH:mm:ss";
    NSString *fmtStr = [df stringFromDate:refDate];
    emit_str("df_custom_fmt", fmtStr);
    NSDate *parsed = [df dateFromString:fmtStr];
    emit_epoch("df_custom_roundtrip", parsed);

    // Mutate dateFormat -> dateStyle -> dateFormat invalidation check
    df.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    df.dateStyle = NSDateFormatterShortStyle;
    df.timeStyle = NSDateFormatterNoStyle;
    emit_str("df_mutate_style", [df stringFromDate:refDate]);
    df.dateFormat = @"yyyy/MM/dd";
    emit_str("df_mutate_fmt", [df stringFromDate:refDate]);
}

static void test_nsiso8601dateformatter(void) {
    // 2026-07-15 14:35:20.375 UTC
    NSDate *refDate = [NSDate dateWithTimeIntervalSince1970:1784126120.375];
    NSTimeZone *utcTZ = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSTimeZone *nyTZ = [NSTimeZone timeZoneWithName:@"America/New_York"];
    NSTimeZone *istTZ = [NSTimeZone timeZoneForSecondsFromGMT:5 * 3600 + 30 * 60];

    NSISO8601DateFormatter *iso = [[NSISO8601DateFormatter alloc] init];
    iso.timeZone = utcTZ;
    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime;
    NSString *s1 = [iso stringFromDate:refDate];
    emit_str("iso_inet_utc_fmt", s1);
    emit_epoch("iso_inet_utc_parse", [iso dateFromString:s1]);

    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithFractionalSeconds;
    NSString *s2 = [iso stringFromDate:refDate];
    emit_str("iso_frac_utc_fmt", s2);
    emit_epoch("iso_frac_utc_parse", [iso dateFromString:s2]);

    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithSpaceBetweenDateAndTime;
    NSString *s3 = [iso stringFromDate:refDate];
    emit_str("iso_space_utc_fmt", s3);
    emit_epoch("iso_space_utc_parse", [iso dateFromString:s3]);

    iso.timeZone = nyTZ;
    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithColonSeparatorInTimeZone;
    NSString *s4 = [iso stringFromDate:refDate];
    emit_str("iso_ny_colon_fmt", s4);
    emit_epoch("iso_ny_colon_parse", [iso dateFromString:s4]);

    iso.timeZone = istTZ;
    iso.formatOptions = NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithTime |
                        NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithTimeZone;
    NSString *s5 = [iso stringFromDate:refDate];
    emit_str("iso_ist_nocolon_fmt", s5);
    emit_epoch("iso_ist_nocolon_parse", [iso dateFromString:s5]);

    iso.formatOptions = NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithFullTime |
                        NSISO8601DateFormatWithTimeZone | NSISO8601DateFormatWithColonSeparatorInTimeZone |
                        NSISO8601DateFormatWithFractionalSeconds;
    NSString *s6 = [iso stringFromDate:refDate];
    emit_str("iso_ist_colon_frac_fmt", s6);
    emit_epoch("iso_ist_colon_frac_parse", [iso dateFromString:s6]);
}

static void test_nsnumberformatter(void) {
    NSArray<NSString *> *locales = @[@"en_US", @"fr_FR", @"de_DE", @"ja_JP", @"ar_SA"];

    for (NSString *lid in locales) {
        NSLocale *loc = [NSLocale localeWithLocaleIdentifier:lid];
        NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
        nf.locale = loc;

        nf.numberStyle = NSNumberFormatterDecimalStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_dec", lid] UTF8String], [nf stringFromNumber:@1234567.89]);
        emit_str([[NSString stringWithFormat:@"nf_%@_decsep", lid] UTF8String], nf.decimalSeparator);
        emit_str([[NSString stringWithFormat:@"nf_%@_grpsep", lid] UTF8String], nf.groupingSeparator);

        nf.numberStyle = NSNumberFormatterCurrencyStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_cur_pos", lid] UTF8String], [nf stringFromNumber:@1234.56]);
        emit_str([[NSString stringWithFormat:@"nf_%@_cur_neg", lid] UTF8String], [nf stringFromNumber:@(-1234.56)]);

        nf.numberStyle = NSNumberFormatterCurrencyAccountingStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_cur_acct", lid] UTF8String], [nf stringFromNumber:@(-1234.56)]);

        nf.numberStyle = NSNumberFormatterCurrencyPluralStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_cur_plur", lid] UTF8String], [nf stringFromNumber:@1234.56]);

        nf.numberStyle = NSNumberFormatterScientificStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_sci", lid] UTF8String], [nf stringFromNumber:@12345.678]);

        nf.numberStyle = NSNumberFormatterSpellOutStyle;
        emit_str([[NSString stringWithFormat:@"nf_%@_spell", lid] UTF8String], [nf stringFromNumber:@42]);

        nf.numberStyle = NSNumberFormatterPercentStyle;
        nf.maximumFractionDigits = 1;
        emit_str([[NSString stringWithFormat:@"nf_%@_pct", lid] UTF8String], [nf stringFromNumber:@0.125]);
    }

    // NSDecimalNumber exact decimal formatting & generatesDecimalNumbers parsing
    NSNumberFormatter *decFmt = [[NSNumberFormatter alloc] init];
    decFmt.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    decFmt.numberStyle = NSNumberFormatterDecimalStyle;
    decFmt.maximumFractionDigits = 6;
    decFmt.generatesDecimalNumbers = YES;

    NSDecimalNumber *bigDec = [NSDecimalNumber decimalNumberWithString:@"12345678901234567890.123456"];
    NSString *bigStr = [decFmt stringFromNumber:bigDec];
    emit_str("nf_dec_big_fmt", bigStr);

    NSNumber *parsedBig = [decFmt numberFromString:bigStr];
    emit_bool("nf_dec_is_decimal", [parsedBig isKindOfClass:[NSDecimalNumber class]], YES);
    emit_str("nf_dec_big_parse", [parsedBig description]);

    // German locale exact decimal parse with generatesDecimalNumbers
    NSNumberFormatter *deDec = [[NSNumberFormatter alloc] init];
    deDec.locale = [NSLocale localeWithLocaleIdentifier:@"de_DE"];
    deDec.numberStyle = NSNumberFormatterDecimalStyle;
    deDec.generatesDecimalNumbers = YES;
    NSNumber *parsedDe = [deDec numberFromString:@"98.765.432.109.876.543,21"];
    emit_bool("nf_de_is_decimal", [parsedDe isKindOfClass:[NSDecimalNumber class]], YES);
    emit_str("nf_de_dec_parse", [parsedDe description]);

    // Rounding modes
    NSNumberFormatterRoundingMode modes[7] = {
        NSNumberFormatterRoundCeiling,
        NSNumberFormatterRoundFloor,
        NSNumberFormatterRoundDown,
        NSNumberFormatterRoundUp,
        NSNumberFormatterRoundHalfEven,
        NSNumberFormatterRoundHalfDown,
        NSNumberFormatterRoundHalfUp
    };
    const char *modeNames[7] = {"ceil", "floor", "down", "up", "halfeven", "halfdown", "halfup"};
    for (int i = 0; i < 7; i++) {
        NSNumberFormatter *rf = [[NSNumberFormatter alloc] init];
        rf.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
        rf.numberStyle = NSNumberFormatterDecimalStyle;
        rf.maximumFractionDigits = 0;
        rf.roundingMode = modes[i];
        NSString *res = [NSString stringWithFormat:@"%@,%@,%@,%@",
            [rf stringFromNumber:@2.5],
            [rf stringFromNumber:@3.5],
            [rf stringFromNumber:@(-2.5)],
            [rf stringFromNumber:@(-3.5)]];
        emit_str([[NSString stringWithFormat:@"nf_round_%s", modeNames[i]] UTF8String], res);
    }
}

typedef struct {
    NSCalendar *__unsafe_unretained cal;
    NSDateFormatter *__unsafe_unretained df;
    NSISO8601DateFormatter *__unsafe_unretained iso;
    NSNumberFormatter *__unsafe_unretained nf;
    int tid;
    int iterations;
    int okCount;
} StressArg;

static void *stress_worker(void *arg) {
    StressArg *w = (StressArg *)arg;
    @autoreleasepool {
        for (int i = 0; i < w->iterations; i++) {
            double ts = 1772951400.0 + (double)((w->tid * 17 + i) * 3600);
            NSDate *d = [NSDate dateWithTimeIntervalSince1970:ts];

            NSDateComponents *c = [w->cal components:(NSCalendarUnitYear | NSCalendarUnitMonth |
                                                      NSCalendarUnitDay | NSCalendarUnitHour)
                                            fromDate:d];
            if (c == nil || c.year < 2026) continue;
            NSDate *sod = [w->cal startOfDayForDate:d];
            if (sod == nil) continue;
            (void)[w->cal isDateInWeekend:d];

            NSString *ds = [w->df stringFromDate:d];
            if ([ds length] != 19) continue;
            NSDate *dp = [w->df dateFromString:ds];
            if (dp == nil || fabs([dp timeIntervalSinceDate:d]) > 1.0) continue;

            NSString *is = [w->iso stringFromDate:d];
            if ([is length] < 20) continue;
            NSDate *ip = [w->iso dateFromString:is];
            if (ip == nil || fabs([ip timeIntervalSinceDate:d]) > 1.0) continue;

            double val = (double)(w->tid * 1000 + i) + 0.25;
            NSString *ns = [w->nf stringFromNumber:@(val)];
            if ([ns length] == 0) continue;
            NSNumber *np = [w->nf numberFromString:ns];
            if (np == nil || fabs([np doubleValue] - val) > 0.001) continue;

            w->okCount++;
        }
    }
    return NULL;
}

static void test_8thread_stress(void) {
    NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    cal.timeZone = [NSTimeZone timeZoneWithName:@"America/New_York"];
    cal.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];

    NSDateFormatter *df = [[NSDateFormatter alloc] init];
    df.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    df.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    df.dateFormat = @"yyyy-MM-dd HH:mm:ss";

    NSISO8601DateFormatter *iso = [[NSISO8601DateFormatter alloc] init];
    iso.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithFractionalSeconds;

    NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
    nf.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    nf.numberStyle = NSNumberFormatterDecimalStyle;
    nf.maximumFractionDigits = 2;

    enum { kThreads = 8, kIters = 150 };
    pthread_t threads[kThreads];
    StressArg args[kThreads];

    for (int t = 0; t < kThreads; t++) {
        args[t].cal = cal;
        args[t].df = df;
        args[t].iso = iso;
        args[t].nf = nf;
        args[t].tid = t + 1;
        args[t].iterations = kIters;
        args[t].okCount = 0;
        pthread_create(&threads[t], NULL, stress_worker, &args[t]);
    }
    int totalOk = 0;
    for (int t = 0; t < kThreads; t++) {
        pthread_join(threads[t], NULL);
        totalOk += args[t].okCount;
    }
    emit_int("stress_8thread_ops", totalOk, kThreads * kIters);
}

int main(void) {
    @autoreleasepool {
        test_nscalendar();
        test_nsdateformatter();
        test_nsiso8601dateformatter();
        test_nsnumberformatter();
        test_8thread_stress();
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-P8-FND-3B-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
