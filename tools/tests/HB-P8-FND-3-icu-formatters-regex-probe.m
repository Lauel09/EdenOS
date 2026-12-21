/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

#if !defined(__APPLE__) || defined(EDENOS_PROBE_BUILD)
/* Forward declarations for APIs implemented in P8-FND-3 when compiling against EdenOS headers */
@interface NSDateFormatter (P8FND3Compat)
- (void)setLocale:(id)locale;
- (NSCalendar *)calendar;
- (void)setCalendar:(NSCalendar *)calendar;
@end

@interface NSCalendar (P8FND3Compat)
- (void)enumerateDatesStartingAfterDate:(NSDate *)start
                     matchingComponents:(NSDateComponents *)comps
                                options:(NSUInteger)opts
                             usingBlock:(void (^)(NSDate *date, BOOL exactMatch, BOOL *stop))block;
- (NSComparisonResult)compareDate:(NSDate *)date1
                           toDate:(NSDate *)date2
                toUnitGranularity:(NSCalendarUnit)unit;
- (BOOL)isDateInToday:(NSDate *)date;
- (BOOL)isDateInYesterday:(NSDate *)date;
- (BOOL)isDateInTomorrow:(NSDate *)date;
- (NSDate *)dateByAddingUnit:(NSCalendarUnit)unit
                       value:(NSInteger)value
                      toDate:(NSDate *)date
                     options:(NSUInteger)options;
@end
#endif

/* Portable hex-escape for non-ASCII or control chars so diffs are unambiguous,
   while printing clean UTF-8 alongside for readability. */
static void print_kv(const char *key, NSString *val) {
    if (val == nil) {
        printf("%s=<nil>\n", key);
        return;
    }
    const char *utf8 = [val UTF8String];
    printf("%s=%s\n", key, utf8 ? utf8 : "");
}

static void run_bytecount_only(const char *locId) {
    NSByteCountFormatterCountStyle styles[4] = {
        NSByteCountFormatterCountStyleFile,
        NSByteCountFormatterCountStyleMemory,
        NSByteCountFormatterCountStyleDecimal,
        NSByteCountFormatterCountStyleBinary
    };
    const char *styleNames[4] = { "file", "memory", "decimal", "binary" };
    long long vals[5] = { 0LL, 512LL, 1500LL, 1048576LL, 1500000000LL };
    const char *valNames[5] = { "0", "512", "1500", "1MiB", "1.5GB" };

    for (int s = 0; s < 4; s++) {
        NSByteCountFormatter *bcf = [[NSByteCountFormatter alloc] init];
        bcf.countStyle = styles[s];
        for (int v = 0; v < 5; v++) {
            NSString *out = [bcf stringFromByteCount:vals[v]];
            char key[128];
            snprintf(key, sizeof(key), "bytecount.%s.%s.%s", locId, styleNames[s], valNames[v]);
            print_kv(key, out);
        }
        [bcf release];
    }
}

static void spawn_bytecount_for_locale(const char *argv0, const char *locId) {
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        printf("bytecount.%s.error=pipe\n", locId);
        return;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, pipefd[0]);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipefd[1]);

    char *child_argv[6];
    child_argv[0] = (char *)argv0;
    child_argv[1] = (char *)"-AppleLocale";
    child_argv[2] = (char *)locId;
    child_argv[3] = (char *)"--bytecount-only";
    child_argv[4] = (char *)locId;
    child_argv[5] = NULL;

    pid_t pid = -1;
    int rc = posix_spawn(&pid, argv0, &actions, NULL, child_argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipefd[1]);
    if (rc != 0) {
        close(pipefd[0]);
        printf("bytecount.%s.error=spawn_%d\n", locId, rc);
        return;
    }
    char buf[4096];
    ssize_t n;
    while ((n = read(pipefd[0], buf, sizeof(buf))) > 0) {
        fwrite(buf, 1, (size_t)n, stdout);
    }
    close(pipefd[0]);
    int status = 0;
    waitpid(pid, &status, 0);
}

/* 8-thread NSRegularExpression stress test */
typedef struct {
    NSRegularExpression *regex;
    int thread_id;
    int mismatches;
    int total_matches;
} RegexThreadCtx;

static void *regex_stress_worker(void *arg) {
    RegexThreadCtx *ctx = (RegexThreadCtx *)arg;
    @autoreleasepool {
        /* Contains 4-byte UTF-8 / UTF-16 surrogate pairs (😀 = 2 UTF-16 code units,
           🚀 = 2, 👨‍👩‍👧‍👦 = 11 UTF-16 code units). */
        NSString *s1 = @"prefix \U0001F600alpha-123\U0001F680 mid \U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466 \U0001F600beta-456\U0001F680 end";
        NSString *s2 = @"\U0001F600gamma-7890\U0001F680 tail \U0001F600delta-42\U0001F680";
        /* Precompute expected ranges in UTF-16 units:
           s1: "prefix " (7) + 😀(2) + "alpha-123"(9) + 🚀(2) => match0: loc=7, len=13; cap1="alpha" loc=9,len=5; cap2="123" loc=15,len=3
               + " mid "(5) + family(11) + " "(1) => offset 7+13+5+11+1 = 37
               match1: loc=37, len=12; cap1="beta" loc=39,len=4; cap2="456" loc=44,len=3
        */
        for (int i = 0; i < 10000; i++) {
            @autoreleasepool {
                NSString *target = ((i + ctx->thread_id) & 1) ? s2 : s1;
                NSArray *matches = [ctx->regex matchesInString:target options:0 range:NSMakeRange(0, [target length])];
                if ([matches count] != 2) {
                    ctx->mismatches++;
                    continue;
                }
                NSTextCheckingResult *m0 = [matches objectAtIndex:0];
                NSTextCheckingResult *m1 = [matches objectAtIndex:1];
                if (target == s1) {
                    NSRange r0 = [m0 range];
                    NSRange r1 = [m1 range];
                    NSString *c01 = [target substringWithRange:[m0 rangeAtIndex:1]];
                    NSString *c02 = [target substringWithRange:[m0 rangeAtIndex:2]];
                    NSString *c11 = [target substringWithRange:[m1 rangeAtIndex:1]];
                    NSString *c12 = [target substringWithRange:[m1 rangeAtIndex:2]];
                    if (r0.location != 7 || r0.length != 13 ||
                        r1.location != 37 || r1.length != 12 ||
                        ![c01 isEqualToString:@"alpha"] || ![c02 isEqualToString:@"123"] ||
                        ![c11 isEqualToString:@"beta"] || ![c12 isEqualToString:@"456"]) {
                        ctx->mismatches++;
                    }
                } else {
                    NSRange r0 = [m0 range];
                    NSRange r1 = [m1 range];
                    NSString *c01 = [target substringWithRange:[m0 rangeAtIndex:1]];
                    NSString *c02 = [target substringWithRange:[m0 rangeAtIndex:2]];
                    NSString *c11 = [target substringWithRange:[m1 rangeAtIndex:1]];
                    NSString *c12 = [target substringWithRange:[m1 rangeAtIndex:2]];
                    if (r0.location != 0 || r0.length != 14 ||
                        r1.location != 20 || r1.length != 12 ||
                        ![c01 isEqualToString:@"gamma"] || ![c02 isEqualToString:@"7890"] ||
                        ![c11 isEqualToString:@"delta"] || ![c12 isEqualToString:@"42"]) {
                        ctx->mismatches++;
                    }
                }
                ctx->total_matches += (int)[matches count];
            }
        }
    }
    return NULL;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--bytecount-only") == 0 && i + 1 < argc) {
                run_bytecount_only(argv[i + 1]);
                return 0;
            }
        }

        const char *locales[5] = { "en_US", "fr_FR", "de_DE", "ja_JP", "ar_SA" };
        NSTimeZone *utc = [NSTimeZone timeZoneWithAbbreviation:@"UTC"];
        /* Reference date: 2025-07-15 14:35:22 UTC = 1752590122.0 Unix */
        NSDate *refDate = [NSDate dateWithTimeIntervalSince1970:1752590122.0];
        /* 2025-07-15 14:35:22.250 UTC */
        NSDate *refDateFrac = [NSDate dateWithTimeIntervalSince1970:1752590122.25];
        /* 2025-01-01 12:00:00 UTC = 1735732800.0 */
        NSDate *jan1Date = [NSDate dateWithTimeIntervalSince1970:1735732800.0];
        /* Fri 2025-07-18, Sat 2025-07-19, Sun 2025-07-20, Mon 2025-07-21 at 12:00:00 UTC */
        NSDate *friDate = [NSDate dateWithTimeIntervalSince1970:1752840000.0];
        NSDate *satDate = [NSDate dateWithTimeIntervalSince1970:1752926400.0];
        NSDate *sunDate = [NSDate dateWithTimeIntervalSince1970:1753012800.0];
        NSDate *monDate = [NSDate dateWithTimeIntervalSince1970:1753099200.0];

        /* ===== 1. NSCalendar (5 locales) ===== */
        for (int li = 0; li < 5; li++) {
            const char *locId = locales[li];
            NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:[NSString stringWithUTF8String:locId]];
            NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
            cal.locale = loc;
            cal.timeZone = utc;

            /* dateByAddingUnit */
            NSDate *plus5d = [cal dateByAddingUnit:NSCalendarUnitDay value:5 toDate:refDate options:0];
            NSDate *plus2m = [cal dateByAddingUnit:NSCalendarUnitMonth value:2 toDate:refDate options:0];
            NSDate *plusNs = [cal dateByAddingUnit:NSCalendarUnitNanosecond value:500000000 toDate:refDate options:0];
            printf("cal.%s.add5d=%.0f\n", locId, [plus5d timeIntervalSince1970]);
            printf("cal.%s.add2m=%.0f\n", locId, [plus2m timeIntervalSince1970]);
            printf("cal.%s.add500ms=%.3f\n", locId, [plusNs timeIntervalSince1970]);

            /* compareDate:toDate:toUnitGranularity: */
            NSDate *sameDayLater = [NSDate dateWithTimeIntervalSince1970:1752590122.0 + 3600.0];
            printf("cal.%s.cmpDay=%ld\n", locId, (long)[cal compareDate:refDate toDate:sameDayLater toUnitGranularity:NSCalendarUnitDay]);
            printf("cal.%s.cmpHour=%ld\n", locId, (long)[cal compareDate:refDate toDate:sameDayLater toUnitGranularity:NSCalendarUnitHour]);
            printf("cal.%s.cmpMonth=%ld\n", locId, (long)[cal compareDate:refDate toDate:plus2m toUnitGranularity:NSCalendarUnitMonth]);

            /* isDateInWeekend: */
            printf("cal.%s.wknd=%d,%d,%d,%d\n", locId,
                   [cal isDateInWeekend:friDate] ? 1 : 0,
                   [cal isDateInWeekend:satDate] ? 1 : 0,
                   [cal isDateInWeekend:sunDate] ? 1 : 0,
                   [cal isDateInWeekend:monDate] ? 1 : 0);

            /* weekOfYear / yearForWeekOfYear / nanosecond */
            NSCalendarUnit fullUnits = NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
                                       NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond |
                                       NSCalendarUnitNanosecond | NSCalendarUnitWeekOfYear | NSCalendarUnitYearForWeekOfYear;
            NSDateComponents *c1 = [cal components:fullUnits fromDate:refDateFrac];
            NSDateComponents *c2 = [cal components:fullUnits fromDate:jan1Date];
            printf("cal.%s.compsRef=%ld-%02ld-%02ld_%02ld:%02ld:%02ld_ns=%ld_woy=%ld_yfwoy=%ld\n",
                   locId, (long)c1.year, (long)c1.month, (long)c1.day,
                   (long)c1.hour, (long)c1.minute, (long)c1.second,
                   (long)(llround((double)c1.nanosecond / 1000000.0)),
                   (long)c1.weekOfYear, (long)c1.yearForWeekOfYear);
            printf("cal.%s.compsJan1=woy=%ld_yfwoy=%ld\n", locId, (long)c2.weekOfYear, (long)c2.yearForWeekOfYear);

            /* enumerateDatesStartingAfterDate:matchingComponents:options:usingBlock: */
            NSDateComponents *matchComps = [[NSDateComponents alloc] init];
            matchComps.hour = 9;
            matchComps.minute = 30;
            matchComps.second = 0;
            NSMutableArray *enumDates = [NSMutableArray array];
            [cal enumerateDatesStartingAfterDate:refDate
                              matchingComponents:matchComps
                                         options:NSCalendarMatchNextTime
                                      usingBlock:^(NSDate *date, BOOL exactMatch, BOOL *stop) {
                [enumDates addObject:[NSString stringWithFormat:@"%.0f:%d", [date timeIntervalSince1970], exactMatch ? 1 : 0]];
                if ([enumDates count] >= 3) {
                    *stop = YES;
                }
            }];
            char ekey[64];
            snprintf(ekey, sizeof(ekey), "cal.%s.enum3", locId);
            print_kv(ekey, [enumDates componentsJoinedByString:@","]);
            [matchComps release];
            [cal release];
            [loc release];
        }

        /* ===== 2. NSDateFormatter (5 locales) ===== */
        for (int li = 0; li < 5; li++) {
            const char *locId = locales[li];
            NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:[NSString stringWithUTF8String:locId]];
            NSDateFormatterStyle dstyles[4] = {
                NSDateFormatterShortStyle, NSDateFormatterMediumStyle,
                NSDateFormatterLongStyle, NSDateFormatterFullStyle
            };
            const char *snames[4] = { "short", "medium", "long", "full" };

            for (int si = 0; si < 4; si++) {
                NSDateFormatter *df = [[NSDateFormatter alloc] init];
                [df setLocale:loc];
                [df setTimeZone:utc];
                [df setDateStyle:dstyles[si]];
                [df setTimeStyle:dstyles[si]];
                NSString *s = [df stringFromDate:refDate];
                char key[96];
                snprintf(key, sizeof(key), "df.%s.%s", locId, snames[si]);
                print_kv(key, s);
                if (si == 1) {
                    /* Round-trip Medium style */
                    NSDate *parsed = [df dateFromString:s];
                    printf("df.%s.rt_medium=%.0f\n", locId, parsed ? [parsed timeIntervalSince1970] : -1.0);
                }
                [df release];
            }

            /* Custom template */
            NSDateFormatter *tdf = [[NSDateFormatter alloc] init];
            [tdf setLocale:loc];
            [tdf setTimeZone:utc];
            NSString *tmpl = [NSDateFormatter dateFormatFromTemplate:@"yMMMMdjm" options:0 locale:loc];
            [tdf setDateFormat:tmpl];
            char tkey[96];
            snprintf(tkey, sizeof(tkey), "df.%s.tmpl", locId);
            print_kv(tkey, [tdf stringFromDate:refDate]);

            /* Custom fixed format round-trip */
            [tdf setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
            NSString *fixed = [tdf stringFromDate:refDate];
            NSDate *rtFixed = [tdf dateFromString:fixed];
            printf("df.%s.rt_fixed=%s|%.0f\n", locId, [fixed UTF8String], rtFixed ? [rtFixed timeIntervalSince1970] : -1.0);
            [tdf release];
            [loc release];
        }

        /* ===== 3. NSNumberFormatter (5 locales) ===== */
        for (int li = 0; li < 5; li++) {
            const char *locId = locales[li];
            NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:[NSString stringWithUTF8String:locId]];
            NSNumberFormatterStyle nstyles[7] = {
                NSNumberFormatterDecimalStyle,
                NSNumberFormatterCurrencyStyle,
                NSNumberFormatterCurrencyISOCodeStyle,
                NSNumberFormatterCurrencyPluralStyle,
                NSNumberFormatterCurrencyAccountingStyle,
                NSNumberFormatterPercentStyle,
                NSNumberFormatterScientificStyle
            };
            const char *nsnames[7] = {
                "decimal", "currency", "currencyISO", "currencyPlural",
                "currencyAccounting", "percent", "scientific"
            };
            for (int si = 0; si < 7; si++) {
                NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
                [nf setLocale:loc];
                [nf setNumberStyle:nstyles[si]];
                NSNumber *posVal = (si == 5) ? @0.256 : @1234567.89;
                NSNumber *negVal = (si == 5) ? @(-0.125) : @(-42.5);
                if (si == 5) {
                    [nf setMaximumFractionDigits:1];
                }
                char keyP[96], keyN[96];
                snprintf(keyP, sizeof(keyP), "nf.%s.%s.pos", locId, nsnames[si]);
                snprintf(keyN, sizeof(keyN), "nf.%s.%s.neg", locId, nsnames[si]);
                print_kv(keyP, [nf stringFromNumber:posVal]);
                print_kv(keyN, [nf stringFromNumber:negVal]);
                [nf release];
            }

            /* High-precision NSDecimalNumber */
            NSNumberFormatter *dnf = [[NSNumberFormatter alloc] init];
            [dnf setLocale:loc];
            [dnf setNumberStyle:NSNumberFormatterDecimalStyle];
            [dnf setMaximumFractionDigits:5];
            [dnf setMinimumFractionDigits:5];
            NSDecimalNumber *bigDec = [NSDecimalNumber decimalNumberWithString:@"12345678901234567890.12345"];
            char dkey[96];
            snprintf(dkey, sizeof(dkey), "nf.%s.highprec", locId);
            print_kv(dkey, [dnf stringFromNumber:bigDec]);
            [dnf release];
            [loc release];
        }

        /* ===== 4. NSByteCountFormatter (5 locales via -AppleLocale) ===== */
        for (int li = 0; li < 5; li++) {
            spawn_bytecount_for_locale(argv[0], locales[li]);
        }

        /* ===== 5. NSMeasurementFormatter (5 locales) ===== */
        NSMeasurement *mKm = [[NSMeasurement alloc] initWithDoubleValue:12.5 unit:[NSUnitLength kilometers]];
        NSMeasurement *mM  = [[NSMeasurement alloc] initWithDoubleValue:100.0 unit:[NSUnitLength meters]];
        NSMeasurement *mKg = [[NSMeasurement alloc] initWithDoubleValue:2.5 unit:[NSUnitMass kilograms]];
        NSMeasurement *mC  = [[NSMeasurement alloc] initWithDoubleValue:23.4 unit:[NSUnitTemperature celsius]];
        NSMeasurement *measures[4] = { mKm, mM, mKg, mC };
        const char *mnames[4] = { "km", "m", "kg", "celsius" };
        NSFormattingUnitStyle ustyles[3] = {
            NSFormattingUnitStyleShort,
            NSFormattingUnitStyleMedium,
            NSFormattingUnitStyleLong
        };
        const char *unames[3] = { "short", "medium", "long" };

        for (int li = 0; li < 5; li++) {
            const char *locId = locales[li];
            NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:[NSString stringWithUTF8String:locId]];
            for (int ui = 0; ui < 3; ui++) {
                NSMeasurementFormatter *mf = [[NSMeasurementFormatter alloc] init];
                mf.locale = loc;
                mf.unitStyle = ustyles[ui];
                mf.unitOptions = NSMeasurementFormatterUnitOptionsProvidedUnit;
                for (int mi = 0; mi < 4; mi++) {
                    char key[96];
                    snprintf(key, sizeof(key), "mf.%s.%s.%s", locId, unames[ui], mnames[mi]);
                    print_kv(key, [mf stringFromMeasurement:measures[mi]]);
                }
                [mf release];
            }
            [loc release];
        }
        [mKm release]; [mM release]; [mKg release]; [mC release];

        /* ===== 6. NSISO8601DateFormatter ===== */
        {
            NSISO8601DateFormatter *iso = [[NSISO8601DateFormatter alloc] init];
            iso.timeZone = utc;
            iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithFractionalSeconds;
            NSString *sUtc = [iso stringFromDate:refDateFrac];
            print_kv("iso.utc_frac", sUtc);
            NSDate *pUtc = [iso dateFromString:sUtc];
            printf("iso.rt_utc_frac=%.3f\n", pUtc ? [pUtc timeIntervalSince1970] : -1.0);

            /* +05:30 with colon */
            iso.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:5 * 3600 + 30 * 60];
            NSString *sIst = [iso stringFromDate:refDateFrac];
            print_kv("iso.ist_colon", sIst);
            NSDate *pIst = [iso dateFromString:sIst];
            printf("iso.rt_ist_colon=%.3f\n", pIst ? [pIst timeIntervalSince1970] : -1.0);

            /* +0530 without colon */
            iso.formatOptions = NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithTime |
                                NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithTimeZone;
            NSString *sNoColon = [iso stringFromDate:refDate];
            print_kv("iso.ist_nocolon", sNoColon);
            NSDate *pNoColon = [iso dateFromString:sNoColon];
            printf("iso.rt_ist_nocolon=%.0f\n", pNoColon ? [pNoColon timeIntervalSince1970] : -1.0);

            /* Week of year YYYY-Www-D */
            iso.timeZone = utc;
            iso.formatOptions = NSISO8601DateFormatWithYear | NSISO8601DateFormatWithWeekOfYear |
                                NSISO8601DateFormatWithDay | NSISO8601DateFormatWithDashSeparatorInDate;
            NSString *sWoy = [iso stringFromDate:refDate];
            print_kv("iso.woy", sWoy);
            NSDate *pWoy = [iso dateFromString:sWoy];
            printf("iso.rt_woy=%.0f\n", pWoy ? [pWoy timeIntervalSince1970] : -1.0);

            /* NSSecureCoding round-trip */
            NSError *err = nil;
            NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:iso requiringSecureCoding:YES error:&err];
            NSISO8601DateFormatter *unarch = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSISO8601DateFormatter class] fromData:arch error:&err];
            printf("iso.secure_coding=%d,%lu\n",
                   (unarch != nil && [unarch isKindOfClass:[NSISO8601DateFormatter class]]) ? 1 : 0,
                   (unsigned long)(unarch ? unarch.formatOptions : 0));
            [iso release];
        }

        /* ===== 7. NSRegularExpression 8-thread stress + flags + NSSecureCoding ===== */
        {
            NSError *err = nil;
            NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"\U0001F600([a-z]+)-([0-9]+)\U0001F680"
                                                                                options:0
                                                                                  error:&err];
            pthread_t threads[8];
            RegexThreadCtx ctxs[8];
            for (int t = 0; t < 8; t++) {
                ctxs[t].regex = re;
                ctxs[t].thread_id = t;
                ctxs[t].mismatches = 0;
                ctxs[t].total_matches = 0;
                pthread_create(&threads[t], NULL, regex_stress_worker, &ctxs[t]);
            }
            int totalMismatches = 0;
            int totalMatches = 0;
            for (int t = 0; t < 8; t++) {
                pthread_join(threads[t], NULL);
                totalMismatches += ctxs[t].mismatches;
                totalMatches += ctxs[t].total_matches;
            }
            printf("regex.stress.mismatches=%d\n", totalMismatches);
            printf("regex.stress.matches=%d\n", totalMatches);

            /* Flags: NSMatchingReportCompletion + NSMatchingHitEnd + NSMatchingReportProgress */
            NSRegularExpression *flagRe = [NSRegularExpression regularExpressionWithPattern:@"abc+" options:0 error:&err];
            __block int sawCompletion = 0;
            __block int sawHitEnd = 0;
            __block int matchCount = 0;
            [flagRe enumerateMatchesInString:@"xx abccc"
                                     options:(NSMatchingReportCompletion | NSMatchingReportProgress)
                                       range:NSMakeRange(0, 8)
                                  usingBlock:^(NSTextCheckingResult *result, NSMatchingFlags flags, BOOL *stop) {
                if (result != nil) matchCount++;
                if (flags & NSMatchingCompleted) sawCompletion = 1;
                if (flags & NSMatchingHitEnd) sawHitEnd = 1;
            }];
            printf("regex.flags=matches:%d,completed:%d,hitEnd:%d\n", matchCount, sawCompletion, sawHitEnd);

            /* NSSecureCoding round-trip */
            NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:re requiringSecureCoding:YES error:&err];
            NSRegularExpression *unarch = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSRegularExpression class] fromData:arch error:&err];
            printf("regex.secure_coding=%d,%d\n",
                   (unarch != nil && [unarch.pattern isEqualToString:re.pattern]) ? 1 : 0,
                   (unarch != nil && unarch.options == re.options) ? 1 : 0);
        }

        /* ===== 8. NSDataDetector ===== */
        {
            NSError *err = nil;
            NSTextCheckingTypes types = NSTextCheckingTypeLink | NSTextCheckingTypePhoneNumber | NSTextCheckingTypeDate;
            NSDataDetector *dd = [NSDataDetector dataDetectorWithTypes:types error:&err];

            NSString *urlText = @"Visit https://example.org/path?q=1 today";
            NSArray *urlMatches = [dd matchesInString:urlText options:0 range:NSMakeRange(0, [urlText length])];
            int foundUrl = 0;
            NSString *urlStr = @"<none>";
            for (NSTextCheckingResult *r in urlMatches) {
                if (r.resultType == NSTextCheckingTypeLink && r.URL != nil) {
                    foundUrl = 1;
                    urlStr = [r.URL absoluteString];
                    break;
                }
            }
            printf("dd.url=%d|%s\n", foundUrl, [urlStr UTF8String]);

            NSString *phoneText = @"Call +1 (415) 555-0199 now";
            NSArray *phoneMatches = [dd matchesInString:phoneText options:0 range:NSMakeRange(0, [phoneText length])];
            int foundPhone = 0;
            NSString *phoneStr = @"<none>";
            for (NSTextCheckingResult *r in phoneMatches) {
                if (r.resultType == NSTextCheckingTypePhoneNumber && r.phoneNumber != nil) {
                    foundPhone = 1;
                    phoneStr = r.phoneNumber;
                    break;
                }
            }
            printf("dd.phone=%d|%s\n", foundPhone, [phoneStr UTF8String]);

            NSString *dateText = @"Meeting on 2025-07-15";
            NSArray *dateMatches = [dd matchesInString:dateText options:0 range:NSMakeRange(0, [dateText length])];
            int foundDate = 0;
            for (NSTextCheckingResult *r in dateMatches) {
                if (r.resultType == NSTextCheckingTypeDate && r.date != nil) {
                    foundDate = 1;
                    break;
                }
            }
            printf("dd.date=%d\n", foundDate);

            /* NSSecureCoding round-trip */
            NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:dd requiringSecureCoding:YES error:&err];
            NSDataDetector *unarch = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSDataDetector class] fromData:arch error:&err];
            printf("dd.secure_coding=%d,%llu\n",
                   (unarch != nil && [unarch isKindOfClass:[NSDataDetector class]]) ? 1 : 0,
                   (unsigned long long)(unarch ? unarch.checkingTypes : 0));
        }
    }
    return 0;
}
