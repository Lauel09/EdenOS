// SPDX-License-Identifier: MPL-2.0
// HB-P8-FND-3a-regex-unitfmt-gate.m
// Host-clean differential parity probe for P8-FND-3a:
//   - Thread-safe ICU NSRegularExpression (8-thread concurrent stress)
//   - Structured NSDataDetector (URL, email, phone, date, address)
//   - ICU-backed NSByteCountFormatter & NSMeasurementFormatter across 5 locales

#import <Foundation/Foundation.h>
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

typedef struct {
    NSRegularExpression *__unsafe_unretained regex;
    int tid;
    int iterations;
    int okCount;
} RegexWorkerArg;

static void *regex_worker(void *arg) {
    RegexWorkerArg *w = (RegexWorkerArg *)arg;
    @autoreleasepool {
        for (int i = 0; i < w->iterations; i++) {
            int n = w->tid * 1000 + i;
            NSString *input = [NSString stringWithFormat:@"tok%d-%d and end%d-%d", w->tid, n, w->tid, n + 1];
            NSRange full = NSMakeRange(0, [input length]);
            NSArray<NSTextCheckingResult *> *matches = [w->regex matchesInString:input options:0 range:full];
            if ([matches count] != 2) continue;
            NSString *g1 = [input substringWithRange:[matches[0] rangeAtIndex:1]];
            NSString *g2 = [input substringWithRange:[matches[0] rangeAtIndex:2]];
            NSString *wantG1 = [NSString stringWithFormat:@"tok%d", w->tid];
            NSString *wantG2 = [NSString stringWithFormat:@"%d", n];
            if (![g1 isEqualToString:wantG1] || ![g2 isEqualToString:wantG2]) continue;

            NSString *rep = [w->regex stringByReplacingMatchesInString:input
                                                               options:0
                                                                 range:full
                                                          withTemplate:@"$2:$1"];
            NSString *wantRep = [NSString stringWithFormat:@"%d:tok%d and %d:end%d", n, w->tid, n + 1, w->tid];
            if ([rep isEqualToString:wantRep]) {
                w->okCount++;
            }
        }
    }
    return NULL;
}

static void test_regex_8thread_stress(void) {
    NSError *err = nil;
    NSRegularExpression *rx = [NSRegularExpression regularExpressionWithPattern:@"([A-Za-z]+[0-9]*)-([0-9]+)"
                                                                        options:0
                                                                          error:&err];
    emit_bool("regex_compile_ok", rx != nil && err == nil, YES);
    emit_int("regex_capture_groups", (long long)[rx numberOfCaptureGroups], 2);

    NSString *sample = @"item-42";
    NSString *rep = [rx stringByReplacingMatchesInString:sample
                                                 options:0
                                                   range:NSMakeRange(0, [sample length])
                                            withTemplate:@"$2:$1"];
    emit_check("regex_replace_sample", [rep UTF8String], [rep isEqualToString:@"42:item"]);

    enum { kThreads = 8, kIters = 200 };
    pthread_t threads[kThreads];
    RegexWorkerArg args[kThreads];

    for (int t = 0; t < kThreads; t++) {
        args[t].regex = rx;
        args[t].tid = t + 1;
        args[t].iterations = kIters;
        args[t].okCount = 0;
        pthread_create(&threads[t], NULL, regex_worker, &args[t]);
    }
    int totalOk = 0;
    for (int t = 0; t < kThreads; t++) {
        pthread_join(threads[t], NULL);
        totalOk += args[t].okCount;
    }
    emit_int("regex_8thread_ops", totalOk, kThreads * kIters);
}

static void test_data_detector(void) {
    NSError *err = nil;
    NSTextCheckingTypes allTypes = NSTextCheckingTypeLink |
                                   NSTextCheckingTypePhoneNumber |
                                   NSTextCheckingTypeDate |
                                   NSTextCheckingTypeAddress;
    NSDataDetector *det = [NSDataDetector dataDetectorWithTypes:allTypes error:&err];
    emit_bool("dd_init_ok", det != nil && err == nil, YES);

    NSString *scheme = @"https";
    NSString *text = [NSString stringWithFormat:
        @"Visit %@://edenos.org/docs or email alice@edenos.org, call (415) 555-0199 "
         "on 2026-12-22 14:30 UTC at 1 Infinite Loop, Cupertino, CA 95014.", scheme];
    NSArray<NSTextCheckingResult *> *results = [det matchesInString:text
                                                            options:0
                                                              range:NSMakeRange(0, [text length])];

    BOOL sawHttps = NO;
    BOOL sawMailto = NO;
    BOOL sawPhone = NO;
    BOOL sawDate = NO;
    BOOL sawAddr = NO;

    for (NSTextCheckingResult *r in results) {
        if (r.resultType == NSTextCheckingTypeLink && r.URL != nil) {
            if ([[r.URL scheme] isEqualToString:@"https"] && [[r.URL host] isEqualToString:@"edenos.org"]) {
                sawHttps = YES;
            } else if ([[r.URL scheme] isEqualToString:@"mailto"]) {
                sawMailto = YES;
            }
        } else if (r.resultType == NSTextCheckingTypePhoneNumber && r.phoneNumber != nil) {
            if ([r.phoneNumber rangeOfString:@"555-0199"].location != NSNotFound) {
                sawPhone = YES;
            }
        } else if (r.resultType == NSTextCheckingTypeDate && r.date != nil) {
            NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
            [cal setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
            NSDateComponents *dc = [cal components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay
                                          fromDate:r.date];
            if (dc.year == 2026 && dc.month == 12 && dc.day == 22) {
                sawDate = YES;
            }
        } else if (r.resultType == NSTextCheckingTypeAddress && r.addressComponents != nil) {
            NSString *state = r.addressComponents[NSTextCheckingStateKey];
            NSString *zip = r.addressComponents[NSTextCheckingZIPKey];
            NSString *city = r.addressComponents[NSTextCheckingCityKey];
            if ([state isEqualToString:@"CA"] && [zip isEqualToString:@"95014"] &&
                [city isEqualToString:@"Cupertino"]) {
                sawAddr = YES;
            }
        }
    }

    emit_bool("dd_url_https", sawHttps, YES);
    emit_bool("dd_url_mailto", sawMailto, YES);
    emit_bool("dd_phone", sawPhone, YES);
    emit_bool("dd_date_iso", sawDate, YES);
    emit_bool("dd_address_components", sawAddr, YES);
}

static void test_byte_count_formatter(void) {
    emit_str("bcf_dec_0", [NSByteCountFormatter stringFromByteCount:0 countStyle:NSByteCountFormatterCountStyleDecimal]);
    emit_str("bcf_dec_1", [NSByteCountFormatter stringFromByteCount:1 countStyle:NSByteCountFormatterCountStyleDecimal]);
    emit_str("bcf_dec_1000", [NSByteCountFormatter stringFromByteCount:1000 countStyle:NSByteCountFormatterCountStyleDecimal]);
    emit_str("bcf_bin_1000", [NSByteCountFormatter stringFromByteCount:1000 countStyle:NSByteCountFormatterCountStyleBinary]);
    emit_str("bcf_bin_1024", [NSByteCountFormatter stringFromByteCount:1024 countStyle:NSByteCountFormatterCountStyleBinary]);
    emit_str("bcf_dec_1500000", [NSByteCountFormatter stringFromByteCount:1500000 countStyle:NSByteCountFormatterCountStyleDecimal]);
    emit_str("bcf_bin_1048576", [NSByteCountFormatter stringFromByteCount:1048576 countStyle:NSByteCountFormatterCountStyleBinary]);
    emit_str("bcf_dec_1gib", [NSByteCountFormatter stringFromByteCount:1073741824LL countStyle:NSByteCountFormatterCountStyleDecimal]);
    emit_str("bcf_bin_1gib", [NSByteCountFormatter stringFromByteCount:1073741824LL countStyle:NSByteCountFormatterCountStyleBinary]);

    NSByteCountFormatter *kbOnly = [[NSByteCountFormatter alloc] init];
    kbOnly.countStyle = NSByteCountFormatterCountStyleDecimal;
    kbOnly.allowedUnits = NSByteCountFormatterUseKB;
    emit_str("bcf_allowed_kb", [kbOnly stringFromByteCount:1500000]);

    NSByteCountFormatter *actual = [[NSByteCountFormatter alloc] init];
    actual.countStyle = NSByteCountFormatterCountStyleBinary;
    actual.includesActualByteCount = YES;
    emit_str("bcf_actual_1024", [actual stringFromByteCount:1024]);
}

static void test_measurement_formatter_locales(void) {
    NSArray<NSString *> *locales = @[@"en_US", @"fr_FR", @"de_DE", @"ja_JP", @"ar_SA"];
    NSMeasurement *mKm = [[NSMeasurement alloc] initWithDoubleValue:12.345 unit:[NSUnitLength kilometers]];
    NSMeasurement *mC  = [[NSMeasurement alloc] initWithDoubleValue:25.0 unit:[NSUnitTemperature celsius]];
    NSMeasurement *mKg = [[NSMeasurement alloc] initWithDoubleValue:2.5 unit:[NSUnitMass kilograms]];

    for (NSString *lid in locales) {
        NSMeasurementFormatter *mf = [[NSMeasurementFormatter alloc] init];
        mf.locale = [NSLocale localeWithLocaleIdentifier:lid];
        mf.unitOptions = NSMeasurementFormatterUnitOptionsProvidedUnit;

        mf.unitStyle = NSFormattingUnitStyleShort;
        emit_str([[NSString stringWithFormat:@"mf_%@_km_short", lid] UTF8String], [mf stringFromMeasurement:mKm]);

        mf.unitStyle = NSFormattingUnitStyleMedium;
        emit_str([[NSString stringWithFormat:@"mf_%@_km_med", lid] UTF8String], [mf stringFromMeasurement:mKm]);
        emit_str([[NSString stringWithFormat:@"mf_%@_c_med", lid] UTF8String], [mf stringFromMeasurement:mC]);
        emit_str([[NSString stringWithFormat:@"mf_%@_kg_med", lid] UTF8String], [mf stringFromMeasurement:mKg]);

        mf.unitStyle = NSFormattingUnitStyleLong;
        emit_str([[NSString stringWithFormat:@"mf_%@_km_long", lid] UTF8String], [mf stringFromMeasurement:mKm]);

        // Locale-driven unit conversion (unitOptions = 0)
        mf.unitOptions = 0;
        mf.unitStyle = NSFormattingUnitStyleMedium;
        emit_str([[NSString stringWithFormat:@"mf_%@_conv_km", lid] UTF8String], [mf stringFromMeasurement:mKm]);
        emit_str([[NSString stringWithFormat:@"mf_%@_conv_c", lid] UTF8String], [mf stringFromMeasurement:mC]);
    }

    // Rounding check
    NSMeasurementFormatter *rf = [[NSMeasurementFormatter alloc] init];
    rf.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    rf.unitOptions = NSMeasurementFormatterUnitOptionsProvidedUnit;
    rf.unitStyle = NSFormattingUnitStyleMedium;
    rf.numberFormatter.maximumFractionDigits = 1;
    rf.numberFormatter.roundingMode = NSNumberFormatterRoundHalfUp;
    NSMeasurement *mRound = [[NSMeasurement alloc] initWithDoubleValue:12.35 unit:[NSUnitLength kilometers]];
    emit_str("mf_round_halfup_en", [rf stringFromMeasurement:mRound]);
}

int main(void) {
    @autoreleasepool {
        test_regex_8thread_stress();
        test_data_detector();
        test_byte_count_formatter();
        test_measurement_formatter_locales();
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-P8-FND-3A-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
