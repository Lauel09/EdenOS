/* X5-fprobe.m -- deterministic Foundation/CF parity probe for sprint 3 X5.
 *
 * One "X5_KEY value" line per check.  The SAME source is compiled against the
 * host macOS SDK (Apple Foundation == the spec) and against the ravynOS SDK
 * (ravyn Foundation).  X5-parity.sh runs both and diffs per key.
 *
 * Everything that varies (locale, time zone, dates, temp dir) is pinned or
 * normalised.  No pids, no absolute paths that differ, no wall-clock output.
 */
#ifdef X5_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSException.h>
#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSCalendarDate.h>
#import <Foundation/NSDateComponents.h>
#endif

/* ravyn's NSDateFormatter header omits setLocale:; declare it here and guard
 * the call with respondsToSelector: so the probe runs on both systems. */
@interface NSDateFormatter (X5Locale)
- (void)setLocale:(id)loc;
@end

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/param.h>

/* Local declaration so the JSON check compiles against the ravyn SDK, which
 * ships no NSJSONSerialization header (or implementation). */
@protocol X5JSONProto
+ (NSData *)dataWithJSONObject:(id)obj options:(NSUInteger)opts error:(id *)err;
+ (id)JSONObjectWithData:(NSData *)data options:(NSUInteger)opts error:(id *)err;
@end

static const char *esc(const char *s) {
    static char buf[8192];
    size_t j = 0;
    if (!s) return "(nil)";
    for (; *s && j < sizeof(buf) - 4; s++) {
        if (*s == '\n') { buf[j++] = '\\'; buf[j++] = 'n'; }
        else if (*s == '\t') { buf[j++] = '\\'; buf[j++] = 't'; }
        else if ((unsigned char)*s >= 0x80) {
            // The QEMU serial transport is 7-bit: raw UTF-8 bytes are
            // delivered with bit 7 cleared.  Escape them on BOTH host and
            // guest so the parity diff compares Foundation, not the wire.
            snprintf(buf + j, sizeof(buf) - j, "\\x%02x", (unsigned char)*s);
            j += 4;
        }
        else buf[j++] = *s;
    }
    buf[j] = 0;
    return buf;
}
static void out(const char *key, id val) {
    const char *s = val ? [[val description] UTF8String] : "(nil)";
    printf("X5_%s %s\n", key, esc(s));
    fflush(stdout);
}
static void outc(const char *key, const char *val) {
    printf("X5_%s %s\n", key, val ? esc(val) : "(nil)");
    fflush(stdout);
}
static const char *bstr(BOOL b) { return b ? "YES" : "NO"; }
static const char *hexof(NSData *d) {
    static char buf[4096];
    const unsigned char *p = [d bytes];
    NSUInteger n = [d length], i;
    if (n > 1024) n = 1024;
    for (i = 0; i < n; i++) sprintf(buf + i * 2, "%02x", p[i]);
    buf[i * 2] = 0;
    return buf;
}

int main(void) {
    setenv("LC_ALL", "en_US_POSIX", 1);
    setenv("LANG", "en_US_POSIX", 1);
    setenv("TZ", "UTC", 1);
    tzset();
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* ---- section 1: strings ---- */
    outc("S1_fmt_mix", [[NSString stringWithFormat:@"%@ %d %lu %f %.3g %x %e",
        @"abc", -42, (unsigned long)123456UL, 3.14159, 1234.5678, 0x2A, 1.23e4] UTF8String]);
    outc("S1_fmt_pos", [[NSString stringWithFormat:@"%2$d %1$d", 7, 42] UTF8String]);
    outc("S1_fmt_float", [[NSString stringWithFormat:@"%f|%.3g|%e|%g",
        1.5, 0.0012345, 123456.0, 2.5] UTF8String]);
    out("S1_components", [@"a,b,,c," componentsSeparatedByString:@","]);
    out("S1_trim", [@"  hi \n" stringByTrimmingCharactersInSet:
        [NSCharacterSet whitespaceAndNewlineCharacterSet]]);
    out("S1_upper", [@"H\u00e9llo" uppercaseString]);
    out("S1_lower", [@"H\u00c9LLO" lowercaseString]);
    outc("S1_cmp_ci", [@"abc" compare:@"ABC" options:NSCaseInsensitiveSearch] == NSOrderedSame ? "same" : "diff");
    outc("S1_cmp_num", [@"item2" compare:@"item10" options:NSNumericSearch] == NSOrderedAscending ? "asc" : "other");
    {
        NSString *uni = @"\u00e9\u65e5\u672c\U0001F600";
        char n[32];
        snprintf(n, sizeof(n), "%lu", (unsigned long)[[uni dataUsingEncoding:NSUTF8StringEncoding] length]);
        outc("S1_utf8_len", n);
        snprintf(n, sizeof(n), "%lu", (unsigned long)[uni length]);
        outc("S1_utf16_len", n);
    }
    out("S1_desc_array", [NSArray arrayWithObjects:@"x", @"y", nil]);
    out("S1_desc_dict", [NSDictionary dictionaryWithObject:@"v" forKey:@"k"]);
    out("S1_desc_numdbl", [NSNumber numberWithDouble:3.14]);
    out("S1_desc_numint", [NSNumber numberWithInt:42]);
    out("S1_desc_numbool", [NSNumber numberWithBool:YES]);

    /* ---- section 2: paths and files ---- */
    out("S2_append", [@"/tmp/foo" stringByAppendingPathComponent:@"bar"]);
    out("S2_last", [@"/a/b/c.txt" lastPathComponent]);
    out("S2_ext", [@"/a/b/c.txt" pathExtension]);
    out("S2_standardize", [@"/a/../b/./c//d" stringByStandardizingPath]);
    /* Apple's contract: NSTemporaryDirectory == confstr(_CS_DARWIN_USER_TEMP_DIR),
     * or its documented $TMPDIR/P_tmpdir fallback when confstr fails.  Compare
     * against that contract (not a hard-coded path) so host and guest agree
     * even while A5's per-user /var/folders dirs are pending. */
    {
        const char *tmp = [[NSTemporaryDirectory() description] UTF8String];
        char conf[PATH_MAX];
        size_t clen = confstr(_CS_DARWIN_USER_TEMP_DIR, conf, sizeof(conf));
        const char *expected = (clen > 0) ? conf : getenv("TMPDIR");
        if (expected == NULL) expected = "/tmp";
        outc("S2_tmpdir", (tmp != NULL && strcmp(tmp, expected) == 0) ?
             "APPLE_CONTRACT" : "OTHER");
    }
    /* The home directory is user/environment dependent (host user vs guest
     * root); only its shape is deterministic. */
    outc("S2_home", [[NSHomeDirectory() description] hasPrefix:@"/"] ? "ABS_HOME" : "OTHER_HOME");
    {
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:@"/tmp/x5" error:NULL];
        outc("S2_mkdir", bstr([fm createDirectoryAtPath:@"/tmp/x5" withIntermediateDirectories:YES
                                attributes:nil error:NULL]));
        outc("S2_write", bstr([@"hello" writeToFile:@"/tmp/x5/a.txt" atomically:YES
                                encoding:NSUTF8StringEncoding error:NULL]));
        BOOL isdir = NO;
        outc("S2_exists_file", bstr([fm fileExistsAtPath:@"/tmp/x5/a.txt" isDirectory:&isdir]));
        outc("S2_isdir_f", bstr(!isdir));
        isdir = NO;
        outc("S2_exists_dir", bstr([fm fileExistsAtPath:@"/tmp/x5" isDirectory:&isdir]));
        outc("S2_isdir_d", bstr(isdir));
        outc("S2_copy", bstr([fm copyItemAtPath:@"/tmp/x5/a.txt" toPath:@"/tmp/x5/b.txt" error:NULL]));
        outc("S2_move", bstr([fm moveItemAtPath:@"/tmp/x5/b.txt" toPath:@"/tmp/x5/c.txt" error:NULL]));
        outc("S2_attrs", bstr([[fm attributesOfItemAtPath:@"/tmp/x5/c.txt" error:NULL] objectForKey:NSFileSize] != nil));
        outc("S2_remove", bstr([fm removeItemAtPath:@"/tmp/x5" error:NULL]));
    }

    /* ---- section 3: dates and numbers ---- */
    {
        outc("STEP_s3_0", "enter");
        NSDate *d = [NSDate dateWithTimeIntervalSince1970:1234567890];
        outc("STEP_s3_1", "date");
        NSLocale *posix = [[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"];
        outc("STEP_s3_2", "locale");
        NSTimeZone *utc = [NSTimeZone timeZoneWithAbbreviation:@"UTC"];
        outc("STEP_s3_3", "tz");
        NSUserDefaults *sud = [NSUserDefaults standardUserDefaults];
        outc("STEP_s3_3a", "sud");
        NSDictionary *dr = [sud dictionaryRepresentation];
        outc("STEP_s3_3b", "dictrep");
        NSTimeZone *dtz = [NSTimeZone defaultTimeZone];
        outc("STEP_s3_3c", "deftz");
        NSDateFormatter *df = [[NSDateFormatter alloc] init];
        outc("STEP_s3_4", "dfalloc");
        if ([df respondsToSelector:@selector(setLocale:)]) [df setLocale:posix];
        outc("STEP_s3_5", "setLocale");
        [df setTimeZone:utc];
        outc("STEP_s3_6", "setTZ");
        @try {
            [df setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
            outc("STEP_s3_7", "setFormat1");
            out("S3_datefmt", [df stringFromDate:d]);
            [df setDateFormat:@"yyyy-MM-dd'T'HH:mm:ssZZZZZ"];
            outc("STEP_s3_8", "setFormat2");
            out("S3_iso8601", [df stringFromDate:d]);
        } @catch (NSException *e) { outc("S3_datefmt", "EXCEPTION"); }
        NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
        outc("STEP_s3_9", "nfalloc");
        [nf setLocale:posix];
        outc("STEP_s3_10", "nfsetLocale");
        @try {
            [nf setNumberStyle:NSNumberFormatterDecimalStyle];
            out("S3_num_dec", [nf stringFromNumber:[NSNumber numberWithDouble:1234.5678]]);
            [nf setNumberStyle:NSNumberFormatterPercentStyle];
            out("S3_num_pct", [nf stringFromNumber:[NSNumber numberWithDouble:0.125]]);
            [nf setNumberStyle:NSNumberFormatterScientificStyle];
            out("S3_num_sci", [nf stringFromNumber:[NSNumber numberWithDouble:12345.0]]);
        } @catch (NSException *e) { outc("S3_num_dec", "EXCEPTION"); }
        outc("STEP_s3_11", "pre_decimal");
        @try {
            NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.1"];
            NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.2"];
            out("S3_dec_add", [a decimalNumberByAdding:b]);
        } @catch (NSException *e) { outc("S3_dec_add", "EXCEPTION"); }
        outc("S3_date_roundtrip", [d timeIntervalSince1970] == 1234567890 ? "ok" : "bad");
    }

    /* ---- section 4: collections, archiving, JSON, plist ---- */
    {
        NSDictionary *pd = [NSDictionary dictionaryWithObject:@"v" forKey:@"k"];
        @try {
            NSData *xml = [NSPropertyListSerialization dataFromPropertyList:pd
                            format:NSPropertyListXMLFormat_v1_0 errorDescription:NULL];
            outc("S4_plist_xml", hexof(xml));
            NSData *bin = [NSPropertyListSerialization dataFromPropertyList:pd
                            format:NSPropertyListBinaryFormat_v1_0 errorDescription:NULL];
            outc("S4_plist_bin", hexof(bin));
        } @catch (NSException *e) { outc("S4_plist_xml", "EXCEPTION"); }
        @try {
            NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:pd];
            id un = [NSKeyedUnarchiver unarchiveObjectWithData:arch];
            out("S4_keyed_roundtrip", un);
        } @catch (NSException *e) { outc("S4_keyed_roundtrip", "EXCEPTION"); }
        Class JSONCls = NSClassFromString(@"NSJSONSerialization");
        if (!JSONCls) {
            outc("S4_json", "MISSING");
        } else {
            @try {
                id<X5JSONProto> jc = (id)JSONCls;
                NSData *jd = [jc dataWithJSONObject:pd options:0 error:NULL];
                outc("S4_json", hexof(jd));
            } @catch (NSException *e) { outc("S4_json", "EXCEPTION"); }
        }
    }

    /* ---- section 5: run loop and defaults ---- */
    {
        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        [ud setObject:@"x5val" forKey:@"X5TestKey"];
        [ud synchronize];
        out("S5_defaults", [ud stringForKey:@"X5TestKey"]);
    }

    /* ---- section 6: new API rows (regex / JSON edges / calendar) ---- */
    {
        NSRegularExpression *re = [NSRegularExpression
            regularExpressionWithPattern:@"[0-9]+" options:0 error:NULL];
        outc("S6_regex_count", [[NSString stringWithFormat:@"%lu",
            (unsigned long)[re numberOfMatchesInString:@"a12b345c6" options:0
                                                 range:NSMakeRange(0,9)]] UTF8String]);
        re = [NSRegularExpression regularExpressionWithPattern:@"[a-z]+"
                                                      options:0 error:NULL];
        NSRange rr = [re rangeOfFirstMatchInString:@"12abc345def" options:0
                                             range:NSMakeRange(0,11)];
        outc("S6_regex_first", [[NSString stringWithFormat:@"%lu,%lu",
            (unsigned long)rr.location,(unsigned long)rr.length] UTF8String]);
        re = [NSRegularExpression regularExpressionWithPattern:@"abc"
            options:NSRegularExpressionCaseInsensitive error:NULL];
        outc("S6_regex_ci", [[NSString stringWithFormat:@"%lu",
            (unsigned long)[re numberOfMatchesInString:@"xxABCyy" options:0
                                                 range:NSMakeRange(0,7)]] UTF8String]);
        re = [NSRegularExpression regularExpressionWithPattern:@"([a-z]+)-([0-9]+)"
                                                      options:0 error:NULL];
        outc("S6_regex_groups", [[NSString stringWithFormat:@"%lu",
            (unsigned long)[re numberOfCaptureGroups]] UTF8String]);
        out("S6_regex_invalid", [NSRegularExpression regularExpressionWithPattern:@"["
                                                   options:0 error:NULL]);
        out("S6_regex_escape", [NSRegularExpression escapedPatternForString:@"a.b"]);
    }
    {
        id<X5JSONProto> jc = (id)[NSClassFromString(@"NSJSONSerialization") class];
        @try {
            out("S6_json_scalar", [jc dataWithJSONObject:@42 options:0 error:NULL]);
        } @catch (NSException *e) { outc("S6_json_scalar", "EXCEPTION"); }
        @try {
            NSData *jd = [jc dataWithJSONObject:@[@1,@2] options:0 error:NULL];
            out("S6_json_array", [[[[NSString alloc] initWithData:jd
                 encoding:NSUTF8StringEncoding] autorelease] description]);
        } @catch (NSException *e) { outc("S6_json_array", "EXCEPTION"); }
        @try {
            out("S6_json_bad", [jc JSONObjectWithData:[@"{" dataUsingEncoding:NSUTF8StringEncoding]
                                              options:0 error:NULL]);
        } @catch (NSException *e) { outc("S6_json_bad", "EXCEPTION"); }
    }
    {
        NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSGregorianCalendar];
        [cal setTimeZone:[NSTimeZone timeZoneWithAbbreviation:@"UTC"]];
        NSDate *date = [NSDate dateWithTimeIntervalSince1970:978307200];
        NSDateComponents *c = [cal components:NSYearCalendarUnit|NSMonthCalendarUnit|
            NSDayCalendarUnit|NSHourCalendarUnit fromDate:date];
        outc("S6_cal_components", [[NSString stringWithFormat:@"%ld-%ld-%ld-%ld",
            (long)[c year],(long)[c month],(long)[c day],(long)[c hour]] UTF8String]);
        NSDateComponents *add = [NSDateComponents new];
        [add setDay:1];
        NSDate *date2 = [cal dateByAddingComponents:add toDate:date options:0];
        NSDateComponents *c2 = [cal components:NSYearCalendarUnit|NSMonthCalendarUnit|
            NSDayCalendarUnit fromDate:date2];
        outc("S6_cal_add", [[NSString stringWithFormat:@"%ld-%ld-%ld",
            (long)[c2 year],(long)[c2 month],(long)[c2 day]] UTF8String]);
    }

    outc("DONE", "1");
    [pool release];
    return 0;
}
