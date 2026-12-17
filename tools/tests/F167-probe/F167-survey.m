/* SPDX-License-Identifier: MPL-2.0 */
/* F167 survey: Foundation breadth-34 differential probe (fork per case).
   Host golden = two identical host runs against macOS Foundation, -AppleLocale en_US pinned, TZ=GMT. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <float.h>
#include <pthread.h>
#include <objc/runtime.h>
#include <objc/objc-sync.h>
#include <sys/wait.h>


typedef struct { const char *name; void (*fn)(void); } Case;
static const char *g_locale = NULL;
static NSString *g_tmp = nil;

static NSString *esc(NSString *s) {
    if (!s) return nil;
    s = [s stringByReplacingOccurrencesOfString:@"\r" withString:@"\\r"];
    s = [s stringByReplacingOccurrencesOfString:@"\n" withString:@"\\n"];
    s = [s stringByReplacingOccurrencesOfString:@"\t" withString:@"\\t"];
    return s;
}
static void P(const char *label, id v) {
    if ([v isKindOfClass:[NSString class]])
        printf("%s=[%s]\n", label, [(NSString *)v UTF8String]);
    else
        printf("%s=%s\n", label, v ? [[v description] UTF8String] : "(nil)");
}
static void S(const char *label, NSString *s) {
    printf("%s=[%s]\n", label, s ? [esc(s) UTF8String] : "(nil)");
}
static void A(const char *label, NSArray *a) {
    printf("%s=[%s]\n", label, a ? [[a componentsJoinedByString:@","] UTF8String] : "(nil)");
}
static void R(const char *label, NSRange r) {
    printf("%s={%lu,%lu}\n", label, (unsigned long)r.location, (unsigned long)r.length);
}
static void I(const char *label, long long v) { printf("%s=%lld\n", label, v); }
static void U(const char *label, unsigned long long v) { printf("%s=%llu\n", label, v); }
static void B(const char *label, BOOL v) { printf("%s=%d\n", label, v ? 1 : 0); }
static void D(const char *label, double v) { printf("%s=%.17g\n", label, v); }
static void Hx(const char *label, NSData *d) {
    const unsigned char *b = [d bytes];
    printf("%s=", label);
    for (NSUInteger i = 0; i < [d length]; i++) printf("%02x", b[i]);
    printf("\n");
}
static void XC(const char *label, void (^blk)(void)) {
    @try { blk(); printf("%s=noexc\n", label); }
    @catch (NSException *e) { printf("%s=EXC:%s\n", label, [[e name] UTF8String]); }
    @catch (id e) { printf("%s=EXC:other\n", label); }
}
static void errLine(const char *label, NSError *e) {
    printf("%s=%s/%ld\n", label, e ? [[e domain] UTF8String] : "(nil)", e ? (long)[e code] : 0L);
}
static const char *C(NSString *s) { return s ? [s UTF8String] : "(nil)"; }
static const char *CS(id v) { return v ? [[v description] UTF8String] : "(nil)"; }
static void Ty(const char *label, id obj) { printf("%s type=%s\n", label, [obj objCType]); }
static NSString *sortedDesc(id obj) {
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"{"];
        for (NSString *k in [[obj allKeys] sortedArrayUsingSelector:@selector(compare:)])
            [ms appendFormat:@"%@=%@;", k, sortedDesc([obj objectForKey:k])];
        return [ms stringByAppendingString:@"}"];
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"["];
        for (id v in obj) [ms appendFormat:@"%@;", sortedDesc(v)];
        return [ms stringByAppendingString:@"]"];
    }
    if ([obj isKindOfClass:[NSSet class]])
        return [[[obj allObjects] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","];
    return [obj description];
}
static NSString *norm(NSString *p) {
    if (p == nil) return nil;
    if (g_tmp && [p hasPrefix:g_tmp]) return [@"<TMP>" stringByAppendingString:[p substringFromIndex:[g_tmp length]]];
    NSString *home = NSHomeDirectory();
    if (home && [p hasPrefix:home]) return [@"<HOME>" stringByAppendingString:[p substringFromIndex:[home length]]];
    return p;
}
static void run_case(const char *self, const char *name);

static void case_body(const char *name) {
    extern const Case cases[];
    for (int i = 0; cases[i].name; i++) {
        if (strcmp(cases[i].name, name) == 0) {
            @autoreleasepool {
                @try { cases[i].fn(); }
                @catch (NSException *e) { printf("EXC %s\n", [[e name] UTF8String]); }
                @catch (id e) { printf("EXC other\n"); }
            }
            return;
        }
    }
}
static void run_case(const char *self, const char *name) {
    char path[] = "/tmp/F167-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(60);
        setvbuf(stdout, NULL, _IONBF, 0);
        if (g_locale) execl(self, self, "-AppleLocale", g_locale, "--case", name, (char *)NULL);
        else execl(self, self, "--case", name, (char *)NULL);
        _exit(127);
    }
    close(fd);
    int status = 0; waitpid(pid, &status, 0);
    static char buf[1048576]; size_t total = 0;
    FILE *f = fopen(path, "r");
    if (f) { total = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); }
    unlink(path); buf[total] = 0;
    for (size_t i = 0; i + 2 < total; i++) {
        if (buf[i] == '0' && buf[i + 1] == 'x') {
            size_t j = i + 2;
            while (j < total && ((buf[j] >= '0' && buf[j] <= '9') ||
                   (buf[j] >= 'a' && buf[j] <= 'f') || (buf[j] >= 'A' && buf[j] <= 'F'))) j++;
            if (j > i + 2) { buf[i + 2] = 'P'; memmove(buf + i + 3, buf + j, total - j);
                             total -= j - (i + 3); i += 2; }
        }
    }
    buf[total] = 0;
    printf("== %s\n", name);
    if (total) fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name, WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static NSString *tmpDir(NSString *name) {
    NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
    [[NSFileManager defaultManager] createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:NULL];
    return p;
}

/* ---------- NSFileHandle edges ---------- */
static void c_fh2(void) {
    g_tmp = tmpDir(@"F167-fh2");
    NSString *path = [g_tmp stringByAppendingPathComponent:@"a.txt"];
    [[NSFileManager defaultManager] createFileAtPath:path contents:[@"abcdef" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    NSFileHandle *w = [NSFileHandle fileHandleForWritingAtPath:path];
    B("wNonNil", w != nil);
    B("wFdPos", [w fileDescriptor] >= 0);
    [w seekToEndOfFile];
    U("wEnd", (unsigned long long)[w offsetInFile]);
    [w writeData:[@"XY" dataUsingEncoding:NSUTF8StringEncoding]];
    [w synchronizeFile];
    [w closeFile];
    S("afterWrite", [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL]);

    NSFileHandle *r = [NSFileHandle fileHandleForReadingAtPath:path];
    Hx("r3", [r readDataOfLength:3]);
    U("rOff", (unsigned long long)[r offsetInFile]);
    [r seekToFileOffset:1];
    Hx("r1", [r readDataOfLength:2]);
    [r seekToEndOfFile];
    Hx("rEnd", [r readDataOfLength:10]);
    B("rAtEnd", [[r readDataOfLength:1] length] == 0);
    [r closeFile];
    XC("readClosed", ^{ [r readDataOfLength:1]; });

    NSFileHandle *ro = [NSFileHandle fileHandleForReadingAtPath:path];
    XC("writeReadOnly", ^{ [ro writeData:[@"q" dataUsingEncoding:NSUTF8StringEncoding]]; });
    [ro closeFile];

    NSFileHandle *u = [NSFileHandle fileHandleForUpdatingAtPath:path];
    [u seekToFileOffset:0];
    [u writeData:[@"Z" dataUsingEncoding:NSUTF8StringEncoding]];
    [u seekToFileOffset:0];
    Hx("uRead", [u readDataOfLength:2]);
    [u truncateFileAtOffset:3];
    [u closeFile];
    S("afterTrunc", [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL]);

    NSFileHandle *nul = [NSFileHandle fileHandleWithNullDevice];
    [nul writeData:[@"ignored" dataUsingEncoding:NSUTF8StringEncoding]];
    Hx("nullRead", [nul readDataOfLength:4]);
    [nul closeFile];

    NSError *e = nil;
    NSFileHandle *ur = [NSFileHandle fileHandleForReadingFromURL:[NSURL fileURLWithPath:path] error:&e];
    B("urlRead", ur != nil);
    errLine("urlReadErr", e);
    Hx("urlByte", [ur readDataOfLength:1]);
    [ur closeFile];
    B("missingNil", [NSFileHandle fileHandleForReadingAtPath:[g_tmp stringByAppendingPathComponent:@"nope"]] == nil);
    NSError *e2 = nil;
    NSFileHandle *uw = [NSFileHandle fileHandleForWritingToURL:[NSURL fileURLWithPath:[g_tmp stringByAppendingPathComponent:@"o.txt"]] error:&e2];
    B("urlWrite", uw != nil);
    errLine("urlWriteErr", e2);
    [uw writeData:[@"out" dataUsingEncoding:NSUTF8StringEncoding]];
    [uw closeFile];

    NSPipe *p = [NSPipe pipe];
    NSFileHandle *pr = [p fileHandleForReading];
    NSFileHandle *pw = [p fileHandleForWriting];
    [pw writeData:[@"pipe" dataUsingEncoding:NSUTF8StringEncoding]];
    [pw closeFile];
    Hx("pipeRead", [pr readDataToEndOfFile]);
    XC("pipeOffset", ^{ [pr offsetInFile]; });
    [pr closeFile];
}

/* ---------- NSFileCoordinator edges ---------- */
static void c_coord1(void) {
    g_tmp = tmpDir(@"F167-coord");
    NSString *p = [g_tmp stringByAppendingPathComponent:@"f.txt"];
    [[NSFileManager defaultManager] createFileAtPath:p contents:[@"one" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    NSURL *u = [NSURL fileURLWithPath:p];
    NSFileCoordinator *fc = [[[NSFileCoordinator alloc] initWithFilePresenter:nil] autorelease];
    B("purposeNil", [fc purposeIdentifier] == nil);
    [fc setPurposeIdentifier:@"F167"];
    S("purpose", [fc purposeIdentifier]);
    __block int calls = 0;
    NSError *e = nil;
    [fc coordinateReadingItemAtURL:u options:0 error:&e byAccessor:^(NSURL *nu) {
        calls++;
        B("readSameURL", [nu isEqual:u]);
        S("readContents", [NSString stringWithContentsOfURL:nu encoding:NSUTF8StringEncoding error:NULL]);
    }];
    I("readCalls", calls);
    errLine("readErr", e);

    __block NSString *written = nil;
    e = nil;
    [fc coordinateWritingItemAtURL:u options:0 error:&e byAccessor:^(NSURL *nu) {
        calls++;
        written = [[NSString alloc] initWithContentsOfURL:nu encoding:NSUTF8StringEncoding error:NULL];
        [[@"two" dataUsingEncoding:NSUTF8StringEncoding] writeToURL:nu atomically:YES];
    }];
    I("writeCalls", calls);
    S("writeSaw", [written autorelease]);
    errLine("writeErr", e);
    S("afterWrite", [NSString stringWithContentsOfURL:u encoding:NSUTF8StringEncoding error:NULL]);

    e = nil;
    [fc coordinateReadingItemAtURL:u options:NSFileCoordinatorReadingWithoutChanges error:&e byAccessor:^(NSURL *nu) {
        B("noChangesSame", [nu isEqual:u]);
    }];
    errLine("noChangesErr", e);

    e = nil;
    NSURL *wurl = [NSURL fileURLWithPath:[g_tmp stringByAppendingPathComponent:@"w.txt"]];
    [fc coordinateReadingItemAtURL:u options:0 writingItemAtURL:wurl options:NSFileCoordinatorWritingForMerging error:&e byAccessor:^(NSURL *r, NSURL *wr) {
        B("rwRead", [r isEqual:u]);
        B("rwWrite", [wr isEqual:wurl]);
        [[@"merge" dataUsingEncoding:NSUTF8StringEncoding] writeToURL:wr atomically:YES];
    }];
    errLine("rwErr", e);
    S("rwAfter", [NSString stringWithContentsOfURL:wurl encoding:NSUTF8StringEncoding error:NULL]);

    NSURL *gone = [NSURL fileURLWithPath:[g_tmp stringByAppendingPathComponent:@"gone.txt"]];
    e = nil;
    __block BOOL goneCalled = NO;
    [fc coordinateWritingItemAtURL:gone options:NSFileCoordinatorWritingForDeleting error:&e byAccessor:^(NSURL *nu) {
        goneCalled = YES;
        B("goneSame", [nu isEqual:gone]);
    }];
    B("goneCalled", goneCalled);
    errLine("goneErr", e);
    [fc cancel];
}

/* ---------- Formatter family ---------- */
static void c_fmt1(void) {
    NSLocale *en = [[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease];
    NSByteCountFormatter *bf = [[[NSByteCountFormatter alloc] init] autorelease];
    S("b1000", [bf stringFromByteCount:1000]);
    S("b1024", [bf stringFromByteCount:1024]);
    S("b1500", [bf stringFromByteCount:1500]);
    S("b999", [bf stringFromByteCount:999]);
    S("b0", [bf stringFromByteCount:0]);
    S("bNeg", [bf stringFromByteCount:-1500]);
    S("class1000", [NSByteCountFormatter stringFromByteCount:1000 countStyle:NSByteCountFormatterCountStyleFile]);
    S("class1024", [NSByteCountFormatter stringFromByteCount:1024 countStyle:NSByteCountFormatterCountStyleMemory]);
    S("classDec", [NSByteCountFormatter stringFromByteCount:1000 countStyle:NSByteCountFormatterCountStyleDecimal]);
    S("classBin", [NSByteCountFormatter stringFromByteCount:1000 countStyle:NSByteCountFormatterCountStyleBinary]);
    [bf setCountStyle:NSByteCountFormatterCountStyleMemory];
    S("bStyleMem", [bf stringFromByteCount:1024]);
    [bf setIncludesUnit:NO]; S("bNoUnit", [bf stringFromByteCount:1024]);
    [bf setIncludesCount:NO]; S("bNoCount", [bf stringFromByteCount:1024]);
    [bf setIncludesActualByteCount:YES]; S("bActual", [bf stringFromByteCount:1024]);
    [bf setAdaptive:YES]; S("bAdaptive", [bf stringFromByteCount:1024]);
    [bf setAllowedUnits:NSByteCountFormatterUseKB]; S("bKBOnly", [bf stringFromByteCount:1500]);
    [bf setZeroPadsFractionDigits:YES]; S("bZeroPad", [bf stringFromByteCount:1500]);
    XC("bObjNum", ^{ P("bObjNumV", [bf stringForObjectValue:@1024]); });
    XC("bObjStr", ^{ P("bObjStrV", [bf stringForObjectValue:@"x"]); });

    NSNumberFormatter *nf = [[[NSNumberFormatter alloc] init] autorelease];
    [nf setLocale:en];
    [nf setNumberStyle:NSNumberFormatterDecimalStyle];
    S("d1234567", [nf stringFromNumber:@1234567.891]);
    S("dNeg", [nf stringFromNumber:@(-0.5)]);
    S("dInt", [nf stringFromNumber:@42]);
    P("dBack", [nf numberFromString:@"1,234.5"]);
    P("dBackBad", [nf numberFromString:@"x"]);
    [nf setMaximumFractionDigits:2];
    S("dMaxFrac", [nf stringFromNumber:@1.23456]);
    [nf setMinimumFractionDigits:3];
    S("dMinFrac", [nf stringFromNumber:@1.2]);
    [nf setUsesGroupingSeparator:NO];
    S("dNoGroup", [nf stringFromNumber:@1234567]);
    [nf setNumberStyle:NSNumberFormatterCurrencyStyle];
    S("dCur", [nf stringFromNumber:@1234.5]);
    [nf setNumberStyle:NSNumberFormatterPercentStyle];
    S("dPct", [nf stringFromNumber:@0.25]);
    [nf setNumberStyle:NSNumberFormatterScientificStyle];
    S("dSci", [nf stringFromNumber:@12345]);
    [nf setNumberStyle:NSNumberFormatterSpellOutStyle];
    S("dSpell", [nf stringFromNumber:@42]);
    S("dSpellNeg", [nf stringFromNumber:@-7]);
    S("dGroupSep", [nf groupingSeparator]);
    S("dDecSep", [nf decimalSeparator]);

    NSLengthFormatter *lf = [[[NSLengthFormatter alloc] init] autorelease];
    [lf setForPersonHeightUse:YES];
    S("len1", [lf stringFromMeters:1.8]);
    [lf setForPersonHeightUse:NO];
    S("len2", [lf stringFromValue:5 unit:NSLengthFormatterUnitMile]);
    NSMassFormatter *mf = [[[NSMassFormatter alloc] init] autorelease];
    S("mass1", [mf stringFromKilograms:70]);
    S("mass2", [mf stringFromValue:2 unit:NSMassFormatterUnitPound]);
    NSEnergyFormatter *ef = [[[NSEnergyFormatter alloc] init] autorelease];
    S("energy1", [ef stringFromJoules:1000]);
    S("energy2", [ef stringFromValue:1 unit:NSEnergyFormatterUnitCalorie]);
    NSDateComponentsFormatter *df = [[[NSDateComponentsFormatter alloc] init] autorelease];
    [df setAllowedUnits:NSCalendarUnitHour|NSCalendarUnitMinute|NSCalendarUnitSecond];
    [df setUnitsStyle:NSDateComponentsFormatterUnitsStylePositional];
    S("dc3661", [df stringFromTimeInterval:3661]);
    NSDateComponents *dc = [[[NSDateComponents alloc] init] autorelease];
    [dc setHour:1]; [dc setMinute:2]; [dc setSecond:3];
    S("dcComp", [df stringFromDateComponents:dc]);
    [df setUnitsStyle:NSDateComponentsFormatterUnitsStyleFull];
    S("dcFull", [df stringFromTimeInterval:3661]);
    [df setMaximumUnitCount:1];
    S("dcMax1", [df stringFromTimeInterval:3661]);
}

/* ---------- NSCalendar / NSDateComponents matrix ---------- */
static void c_cal5(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSinceReferenceDate:746000000];
    NSLocale *en = [[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease];
    NSCalendar *g = [[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian] autorelease];
    [g setTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
    [g setLocale:en];
    S("ident", [g calendarIdentifier]);
    I("firstWeekday", [g firstWeekday]);
    I("minDays", [g minimumDaysInFirstWeek]);
    S("tzName", [[g timeZone] name]);
    S("localeId", [[g locale] localeIdentifier]);
    NSUInteger flags = NSCalendarUnitEra|NSCalendarUnitYear|NSCalendarUnitMonth|NSCalendarUnitDay|
        NSCalendarUnitHour|NSCalendarUnitMinute|NSCalendarUnitSecond|NSCalendarUnitWeekday|
        NSCalendarUnitWeekOfYear|NSCalendarUnitDayOfYear|NSCalendarUnitQuarter|NSCalendarUnitWeekOfMonth|
        NSCalendarUnitWeekdayOrdinal|NSCalendarUnitYearForWeekOfYear|NSCalendarUnitNanosecond;
    NSDateComponents *c = [g components:flags fromDate:d];
    printf("comp e=%ld y=%ld q=%ld m=%ld d=%ld h=%ld mi=%ld s=%ld wd=%ld woy=%ld wm=%ld doy=%ld wo=%ld yw=%ld ns=%ld\n",
      (long)[c era],(long)[c year],(long)[c quarter],(long)[c month],(long)[c day],(long)[c hour],
      (long)[c minute],(long)[c second],(long)[c weekday],(long)[c weekOfYear],(long)[c weekOfMonth],
      (long)[c dayOfYear],(long)[c weekdayOrdinal],(long)[c yearForWeekOfYear],(long)[c nanosecond]);
    B("valid", [c isValidDateInCalendar:g]);
    D("roundtrip", [[g dateFromComponents:c] timeIntervalSinceReferenceDate]);
    NSDateComponents *c2 = [[[NSDateComponents alloc] init] autorelease];
    [c2 setYear:2024]; [c2 setMonth:2]; [c2 setDay:29]; [c2 setHour:12];
    D("leap", [[g dateFromComponents:c2] timeIntervalSinceReferenceDate]);
    [g setTimeZone:[NSTimeZone timeZoneWithName:@"America/New_York"]];
    D("nyLeap", [[g dateFromComponents:c2] timeIntervalSinceReferenceDate]);
    [g setTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
    R("rangeMonth", [g rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:d]);
    R("rangeWeek", [g rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitWeekOfYear forDate:d]);
    U("ordDayInYear", [g ordinalityOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitYear forDate:d]);
    U("ordWeekInYear", [g ordinalityOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitYear forDate:d]);
    R("maxDay", [g maximumRangeOfUnit:NSCalendarUnitDay]);
    R("minDay", [g minimumRangeOfUnit:NSCalendarUnitDay]);
    NSDate *start = nil; NSTimeInterval iv = 0;
    B("rangeStart", [g rangeOfUnit:NSCalendarUnitDay startDate:&start interval:&iv forDate:d]);
    D("startDate", [start timeIntervalSinceReferenceDate]);
    D("interval", iv);
    D("startOfDay", [[g startOfDayForDate:d] timeIntervalSinceReferenceDate]);
    B("sameDay", [g isDate:d inSameDayAsDate:[NSDate dateWithTimeIntervalSinceReferenceDate:746000100]]);
    B("sameDayNo", [g isDate:d inSameDayAsDate:[NSDate dateWithTimeIntervalSinceReferenceDate:746100000]]);
    I("cmpDay", [g compareDate:d toDate:[NSDate dateWithTimeIntervalSinceReferenceDate:746000100] toUnitGranularity:NSCalendarUnitDay]);
    I("cmpSec", [g compareDate:d toDate:[NSDate dateWithTimeIntervalSinceReferenceDate:746000100] toUnitGranularity:NSCalendarUnitSecond]);
    NSDateComponents *add = [[[NSDateComponents alloc] init] autorelease];
    [add setMonth:1]; [add setDay:10];
    D("addComp", [[g dateByAddingComponents:add toDate:d options:0] timeIntervalSinceReferenceDate]);
    D("addUnit", [[g dateByAddingUnit:NSCalendarUnitMonth value:1 toDate:d options:0] timeIntervalSinceReferenceDate]);
    D("addUnitWrap", [[g dateByAddingUnit:NSCalendarUnitMonth value:14 toDate:d options:NSCalendarWrapComponents] timeIntervalSinceReferenceDate]);
    NSDateComponents *between = [g components:NSCalendarUnitDay|NSCalendarUnitHour fromDate:d toDate:[NSDate dateWithTimeIntervalSinceReferenceDate:746100000] options:0];
    I("betweenDay", (long)[between day]);
    I("betweenHour", (long)[between hour]);
    NSDateComponents *match = [[[NSDateComponents alloc] init] autorelease];
    [match setHour:0]; [match setMinute:0];
    D("nextMatch", [[g nextDateAfterDate:d matchingComponents:match options:NSCalendarMatchNextTime] timeIntervalSinceReferenceDate]);
    D("nextMatchStrict", [[g nextDateAfterDate:d matchingUnit:NSCalendarUnitHour value:7 options:NSCalendarMatchStrictly] timeIntervalSinceReferenceDate]);
    NSDateComponents *sat = [[[NSDateComponents alloc] init] autorelease];
    [sat setYear:2024]; [sat setMonth:8]; [sat setDay:24]; [sat setHour:12];
    NSDate *satD = [g dateFromComponents:sat];
    B("inWeekendSat", [g isDateInWeekend:satD]);
    NSCalendar *jp = [[[NSCalendar alloc] initWithCalendarIdentifier:@"japanese"] autorelease];
    NSDateComponents *jpc = [jp components:NSCalendarUnitEra|NSCalendarUnitYear fromDate:d];
    I("jpEra", [jpc era]);
    I("jpYear", [jpc year]);
    NSCalendar *iso = [[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierISO8601] autorelease];
    I("isoFirst", [iso firstWeekday]);
    I("isoMin", [iso minimumDaysInFirstWeek]);
    NSCalendar *he = [[[NSCalendar alloc] initWithCalendarIdentifier:@"hebrew"] autorelease];
    NSDateComponents *hc = [he components:NSCalendarUnitYear|NSCalendarUnitMonth|NSCalendarUnitDay fromDate:d];
    printf("hebrew %ld %ld %ld\n", (long)[hc year], (long)[hc month], (long)[hc day]);
    B("autoId", [[NSCalendar autoupdatingCurrentCalendar] calendarIdentifier] != nil);
    B("currentId", [[NSCalendar currentCalendar] calendarIdentifier] != nil);
    B("sameCurrent", [NSCalendar currentCalendar] == [NSCalendar currentCalendar]);
}

/* ---------- NSTimeZone matrix ---------- */
static void tzLine(const char *label, NSTimeZone *tz, NSDate *d) {
    if (!tz) { printf("%s=(nil)\n", label); return; }
    printf("%s name=%s sec=%ld abbr=%s dst=%d off=%.0f\n", label, C([tz name]), (long)[tz secondsFromGMT],
           C([tz abbreviation]), [tz isDaylightSavingTime] ? 1 : 0, [tz daylightSavingTimeOffset]);
    printf("%s d sec=%ld abbr=%s dst=%d off=%.0f next=%s\n", label, (long)[tz secondsFromGMTForDate:d],
           C([tz abbreviationForDate:d]), [tz isDaylightSavingTimeForDate:d] ? 1 : 0,
           [tz daylightSavingTimeOffsetForDate:d], C([[tz nextDaylightSavingTimeTransitionAfterDate:d] description]));
}
static void c_tz2(void) {
    NSTimeZone *gmt = [NSTimeZone timeZoneWithName:@"GMT"];
    NSTimeZone *ny = [NSTimeZone timeZoneWithName:@"America/New_York"];
    NSTimeZone *kol = [NSTimeZone timeZoneWithName:@"Asia/Kolkata"];
    NSTimeZone *utc = [NSTimeZone timeZoneWithAbbreviation:@"UTC"];
    NSDate *winter = [NSDate dateWithTimeIntervalSinceReferenceDate:725000000];
    NSDate *summer = [NSDate dateWithTimeIntervalSinceReferenceDate:740000000];
    tzLine("gmt", gmt, winter);
    tzLine("nyW", ny, winter);
    tzLine("nyS", ny, summer);
    tzLine("kol", kol, summer);
    tzLine("utc", utc, winter);
    B("gmtEqUtc", [gmt isEqualToTimeZone:utc]);
    B("nyNeGmt", [ny isEqualToTimeZone:gmt]);
    NSTimeZone *sec0 = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSTimeZone *sec5 = [NSTimeZone timeZoneForSecondsFromGMT:-18000];
    NSTimeZone *secHalf = [NSTimeZone timeZoneForSecondsFromGMT:19800];
    tzLine("sec0", sec0, winter);
    tzLine("sec5", sec5, winter);
    tzLine("secHalf", secHalf, winter);
    S("sec0name", [sec0 name]);
    S("secHalfname", [secHalf name]);
    B("secHalfSec", [secHalf secondsFromGMT] == 19800);
    NSTimeZone *def = [NSTimeZone defaultTimeZone];
    S("defName", [def name]);
    NSTimeZone *custom = [NSTimeZone timeZoneWithName:@"GMT"];
    [NSTimeZone setDefaultTimeZone:custom];
    B("defSet", [[NSTimeZone defaultTimeZone] isEqualToTimeZone:custom]);
    [NSTimeZone setDefaultTimeZone:def];
    B("defRestored", [[NSTimeZone defaultTimeZone] isEqualToTimeZone:def]);
    S("localName", [[NSTimeZone localTimeZone] name]);
    B("sysSameLocal", [[NSTimeZone systemTimeZone] isEqualToTimeZone:[NSTimeZone localTimeZone]]);
    B("unknownNil", [NSTimeZone timeZoneWithName:@"Not/AZone"] == nil);
    B("abbrEST", [NSTimeZone timeZoneWithAbbreviation:@"EST"] != nil);
    NSDictionary *abbr = [NSTimeZone abbreviationDictionary];
    B("abbrCount", [abbr count] > 50);
    NSTimeZone *copy = [[ny copy] autorelease];
    B("copyEq", [copy isEqualToTimeZone:ny]);
}

/* ---------- NSLocale matrix ---------- */
static void locLine(const char *label, NSLocale *l) {
    if (!l) { printf("%s=(nil)\n", label); return; }
    id cal = [l objectForKey:NSLocaleCalendar];
    const char *calStr = [cal respondsToSelector:@selector(calendarIdentifier)]
        ? [[cal calendarIdentifier] UTF8String] : CS(cal);
    printf("%s id=%s lang=%s country=%s script=%s variant=%s cal=%s dec=%s grp=%s cur=%s curcode=%s meas=%s coll=%s\n", label,
      C([l localeIdentifier]), CS([l objectForKey:NSLocaleLanguageCode]), CS([l objectForKey:NSLocaleCountryCode]),
      CS([l objectForKey:NSLocaleScriptCode]), CS([l objectForKey:NSLocaleVariantCode]),
      calStr, CS([l objectForKey:NSLocaleDecimalSeparator]),
      CS([l objectForKey:NSLocaleGroupingSeparator]), CS([l objectForKey:NSLocaleCurrencySymbol]),
      CS([l objectForKey:NSLocaleCurrencyCode]), CS([l objectForKey:NSLocaleMeasurementSystem]),
      CS([l objectForKey:NSLocaleCollationIdentifier]));
}
static void c_locale6(void) {
    locLine("en", [NSLocale localeWithLocaleIdentifier:@"en_US"]);
    locLine("de", [NSLocale localeWithLocaleIdentifier:@"de_DE"]);
    locLine("fr", [NSLocale localeWithLocaleIdentifier:@"fr_FR"]);
    locLine("ja", [NSLocale localeWithLocaleIdentifier:@"ja_JP"]);
    locLine("posix", [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]);
    locLine("bogus", [NSLocale localeWithLocaleIdentifier:@"xx_YY"]);
    locLine("cur", [NSLocale currentLocale]);
    locLine("auto", [NSLocale autoupdatingCurrentLocale]);
    B("curEqAuto", [[NSLocale currentLocale] isEqual:[NSLocale autoupdatingCurrentLocale]]);
    NSLocale *en = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    S("displayUS", [en displayNameForKey:NSLocaleIdentifier value:@"de_DE"]);
    S("displayLang", [en displayNameForKey:NSLocaleLanguageCode value:@"fr"]);
    S("displayUnknown", [en displayNameForKey:NSLocaleCurrencyCode value:@"ZZZ"]);
    S("canon1", [NSLocale canonicalLocaleIdentifierFromString:@"en-US"]);
    S("canon2", [NSLocale canonicalLocaleIdentifierFromString:@"zh-Hant-TW"]);
    S("canon3", [NSLocale canonicalLocaleIdentifierFromString:@"de_DE@currency=EUR"]);
    S("canonLang", [NSLocale canonicalLanguageIdentifierFromString:@"en-US"]);
    P("comps", [NSLocale componentsFromLocaleIdentifier:@"zh-Hant-TW@calendar=gregorian"]);
    S("fromComps", [NSLocale localeIdentifierFromComponents:@{NSLocaleLanguageCode:@"fr", NSLocaleCountryCode:@"CA", NSLocaleCalendar:@"gregorian"}]);
    NSArray *avail = [NSLocale availableLocaleIdentifiers];
    B("availMany", [avail count] > 100);
    B("availEn", [avail containsObject:@"en_US"]);
    B("langMany", [[NSLocale ISOLanguageCodes] count] > 100);
    B("countryMany", [[NSLocale ISOCountryCodes] count] > 100);
    B("currencyMany", [[NSLocale ISOCurrencyCodes] count] > 50);
    NSArray *pref = [NSLocale preferredLanguages];
    B("prefNonEmpty", [pref count] > 0 && [[pref objectAtIndex:0] length] > 0);
    B("equalSame", [[NSLocale localeWithLocaleIdentifier:@"en_US"] isEqual:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    B("equalDiff", [[NSLocale localeWithLocaleIdentifier:@"en_US"] isEqual:[NSLocale localeWithLocaleIdentifier:@"en_GB"]]);
    B("systemNonNil", [NSLocale systemLocale] != nil);
}

/* ---------- NSKeyedArchiver / NSKeyedUnarchiver round trips ---------- */
@interface F167Box : NSObject <NSCoding> {
    int _v;
    NSString *_s;
}
- (id)initWithV:(int)v s:(NSString *)s;
@end
@implementation F167Box
- (id)initWithV:(int)v s:(NSString *)s {
    if ((self = [super init])) { _v = v; _s = [s copy]; }
    return self;
}
- (void)dealloc { [_s release]; [super dealloc]; }
- (void)encodeWithCoder:(NSCoder *)c { [c encodeInt:_v forKey:@"v"]; [c encodeObject:_s forKey:@"s"]; }
- (id)initWithCoder:(NSCoder *)c {
    if ((self = [super init])) { _v = [c decodeIntForKey:@"v"]; _s = [[c decodeObjectForKey:@"s"] retain]; }
    return self;
}
- (BOOL)isEqual:(id)o {
    return [o isKindOfClass:[F167Box class]] && ((F167Box *)o)->_v == _v && [((F167Box *)o)->_s isEqual:_s];
}
- (NSUInteger)hash { return (NSUInteger)_v ^ [_s hash]; }
@end

static void c_karch2(void) {
    NSArray *mixed = @[@"s", @42, @(1.5), @YES, [NSData dataWithBytes:"ab" length:2],
                       [NSDate dateWithTimeIntervalSinceReferenceDate:0],
                       @{@"k": @[@"v", [NSNull null]]},
                       [NSURL URLWithString:@"http://example.com/x"]];
    NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:mixed];
    B("archNonNil", arch != nil && [arch length] > 0);
    id back = [NSKeyedUnarchiver unarchiveObjectWithData:arch];
    S("mixedBack", [back description]);
    B("mixedEqual", [back isEqual:mixed]);

    NSMutableString *shared = [NSMutableString stringWithString:@"shared"];
    NSArray *two = @[shared, shared];
    NSArray *twoBack = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:two]];
    B("sharedIdentity", [twoBack objectAtIndex:0] == [twoBack objectAtIndex:1]);

    NSSet *set = [NSSet setWithObjects:@"a", @"b", nil];
    id setBack = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:set]];
    B("setKind", [setBack isKindOfClass:[NSSet class]]);
    S("setBack", [[[setBack allObjects] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);

    NSDictionary *dict = @{@"a": @1, @"b": @[@1, @2]};
    id dictBack = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:dict]];
    B("dictEqual", [dictBack isEqual:dict]);
    B("dictMutable", [dictBack isKindOfClass:[NSMutableDictionary class]]);

    id nullBack = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:[NSNull null]]];
    B("nullBack", nullBack == [NSNull null]);

    F167Box *box = [[[F167Box alloc] initWithV:9 s:@"boxed"] autorelease];
    id boxBack = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:box]];
    B("boxEqual", [boxBack isEqual:box]);

    B("garbageNil", [NSKeyedUnarchiver unarchiveObjectWithData:[NSData dataWithBytes:"not an archive" length:14]] == nil);
    B("emptyNil", [NSKeyedUnarchiver unarchiveObjectWithData:[NSData data]] == nil);

    NSError *e = nil;
    id secure = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSArray class] fromData:arch error:&e];
    B("secureClassNil", secure == nil);
    errLine("secureClassErr", e);
    e = nil;
    NSSet *ok = [NSSet setWithObjects:[NSArray class],[NSString class],[NSNumber class],[NSData class],
                 [NSDate class],[NSDictionary class],[NSNull class],[NSURL class], nil];
    id secure2 = [NSKeyedUnarchiver unarchivedObjectOfClasses:ok fromData:arch error:&e];
    B("secureClassesOk", secure2 != nil);
    errLine("secureClassesErr", e);

    NSError *ae = nil;
    NSData *secureArch = [NSKeyedArchiver archivedDataWithRootObject:@[@"x", @1] requiringSecureCoding:YES error:&ae];
    B("secureArchOK", secureArch != nil);
    errLine("secureArchErr", ae);

    NSMutableData *md = [NSMutableData data];
    NSKeyedArchiver *ka = [[[NSKeyedArchiver alloc] initForWritingWithMutableData:md] autorelease];
    [ka encodeObject:@"first" forKey:@"a"];
    [ka encodeInt:7 forKey:@"i"];
    [ka encodeBool:YES forKey:@"b"];
    [ka encodeDouble:2.5 forKey:@"d"];
    [ka finishEncoding];
    NSKeyedUnarchiver *ku = [[[NSKeyedUnarchiver alloc] initForReadingWithData:md] autorelease];
    S("decA", [ku decodeObjectForKey:@"a"]);
    I("decI", [ku decodeIntForKey:@"i"]);
    B("decB", [ku decodeBoolForKey:@"b"]);
    D("decD", [ku decodeDoubleForKey:@"d"]);
    B("decContains", [ku containsValueForKey:@"a"]);
    B("decMissing", [ku decodeObjectForKey:@"zz"] == nil);
    [ku finishDecoding];

    NSMutableData *xd = [NSMutableData data];
    NSKeyedArchiver *xka = [[[NSKeyedArchiver alloc] initForWritingWithMutableData:xd] autorelease];
    [xka setOutputFormat:NSPropertyListXMLFormat_v1_0];
    [xka encodeObject:@"v" forKey:@"root"];
    [xka finishEncoding];
    NSString *xmlStr = [[[NSString alloc] initWithData:xd encoding:NSUTF8StringEncoding] autorelease];
    S("xmlHead", [xmlStr substringToIndex:5]);
    id xback = [NSKeyedUnarchiver unarchiveObjectWithData:xd];
    S("xmlBack", xback);
}

/* ---------- NSScanner matrix ---------- */
static void c_scan2(void) {
    NSScanner *s = [NSScanner scannerWithString:@"  42 -7 +8 0x1f 1.5e3 foo bar123"];
    I("loc0", (long long)[s scanLocation]);
    B("skipDef", [[s charactersToBeSkipped] isEqual:[NSCharacterSet whitespaceAndNewlineCharacterSet]]);
    int iv = 0;
    B("int42", [s scanInt:&iv]); I("int42v", iv);
    B("intNeg", [s scanInt:&iv]); I("intNegv", iv);
    B("intPlus", [s scanInt:&iv]); I("intPlusv", iv);
    unsigned hv = 0;
    B("hex", [s scanHexInt:&hv]); U("hexv", hv);
    double dv = 0;
    B("dbl", [s scanDouble:&dv]); D("dblv", dv);
    I("locAfter", (long long)[s scanLocation]);
    NSString *str = @"(nil)";
    B("strFoo", [s scanString:@"foo" intoString:&str]); S("strFooV", str);
    B("strBar", [s scanString:@"bar" intoString:&str]); S("strBarV", str);
    B("upToDigits", [s scanUpToCharactersFromSet:[NSCharacterSet decimalDigitCharacterSet] intoString:&str]); S("upToDigitsV", str);
    B("digits", [s scanCharactersFromSet:[NSCharacterSet decimalDigitCharacterSet] intoString:&str]); S("digitsV", str);
    B("atEnd", [s isAtEnd]);

    NSScanner *h = [NSScanner scannerWithString:@"0x10 0xFFFFFFFF 0x1ffffffff"];
    unsigned x1 = 0; unsigned long long x2 = 0;
    B("h1", [h scanHexInt:&x1]); U("h1v", x1);
    B("h2", [h scanHexInt:&x1]); U("h2v", x1);
    B("h3", [h scanHexLongLong:&x2]); U("h3v", x2);

    NSScanner *f = [NSScanner scannerWithString:@"1.5 -0.25 inf nan 1e999"];
    float fv = 0;
    B("f1", [f scanFloat:&fv]); D("f1v", fv);
    B("f2", [f scanFloat:&fv]); D("f2v", fv);
    B("f3", [f scanFloat:&fv]); D("f3v", fv);
    B("f4", [f scanFloat:&fv]); D("f4v", fv);
    B("f5", [f scanDouble:&dv]); D("f5v", dv);

    NSScanner *cs = [NSScanner scannerWithString:@"AbC"];
    [cs setCaseSensitive:NO];
    B("ci", [cs scanString:@"abc" intoString:NULL]);
    [cs setCaseSensitive:YES];
    B("cs", [cs scanString:@"abc" intoString:NULL]);

    NSScanner *sk = [NSScanner scannerWithString:@"a b"];
    [sk setCharactersToBeSkipped:nil];
    B("noSkipA", [sk scanString:@"a" intoString:NULL]);
    B("noSkipSp", [sk scanUpToString:@"b" intoString:&str]); S("noSkipSpV", str);
    B("noSkipB", [sk scanString:@"b" intoString:NULL]);

    NSScanner *loc = [NSScanner scannerWithString:@"hello"];
    [loc setScanLocation:2];
    B("locScan", [loc scanString:@"llo" intoString:NULL]);
    XC("locOver", ^{ [loc setScanLocation:99]; });

    NSScanner *dec = [NSScanner scannerWithString:@"-12.345e2"];
    NSDecimal nd;
    B("dec", [dec scanDecimal:&nd]);
    S("decStr", [[NSDecimalNumber decimalNumberWithDecimal:nd] stringValue]);

    NSScanner *empty = [NSScanner scannerWithString:@""];
    B("emptyEnd", [empty isAtEnd]);
    B("emptyInt", [empty scanInt:&iv]);

    NSScanner *oll = [NSScanner scannerWithString:@"99999999999999999999 -99999999999999999999"];
    long long ll = 0;
    B("llOver", [oll scanLongLong:&ll]); I("llOverV", ll);
    B("llNeg", [oll scanLongLong:&ll]); I("llNegV", ll);

    NSScanner *loc2 = [NSScanner localizedScannerWithString:@"1.5"];
    B("locScanD", [loc2 scanDouble:&dv]); D("locScanDV", dv);
    S("scanStringProp", [s string]);
}

/* ---------- NSRegularExpression edges ---------- */
static void reMatches(const char *label, NSString *pattern, NSString *str, NSRegularExpressionOptions opts,
                      NSMatchingOptions mopts, NSRange range) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:pattern options:opts error:&e];
    if (!re) { printf("%s=REERR %s/%ld\n", label, C([e domain]), (long)[e code]); return; }
    if (range.location == NSUIntegerMax) range = NSMakeRange(0, [str length]);
    NSArray *ms = [re matchesInString:str options:mopts range:range];
    printf("%s n=%lu cg=%lu", label, (unsigned long)[ms count], (unsigned long)[re numberOfCaptureGroups]);
    for (NSTextCheckingResult *m in ms) {
        printf(" [");
        for (NSUInteger i = 0; i <= [re numberOfCaptureGroups]; i++) {
            NSRange r = [m rangeAtIndex:i];
            printf("%s%lu:%lu", i ? "," : "", (unsigned long)r.location, (unsigned long)r.length);
        }
        printf("]");
    }
    printf("\n");
}
static void c_regex2(void) {
    reMatches("simple", @"a(b+)c", @"xxabbc ac", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("ci", @"ABC", @"abc ABC", NSRegularExpressionCaseInsensitive, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("dot", @"a.b", @"a\nb aXb", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("dotNL", @"a.b", @"a\nb aXb", NSRegularExpressionDotMatchesLineSeparators, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("anchors", @"^b$", @"a\nb\nc", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("anchorsML", @"^b$", @"a\nb\nc", NSRegularExpressionAnchorsMatchLines, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("comments", @"a b # comment", @"ab", NSRegularExpressionAllowCommentsAndWhitespace, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("range", @"[0-9]+", @"a12b345", 0, 0, NSMakeRange(1, 4));
    reMatches("anchoredOpt", @"[0-9]+", @"12 345", 0, NSMatchingAnchored, NSMakeRange(NSUIntegerMax, 0));
    reMatches("noTransparency", @"\\d+", @"a12b345", 0, NSMatchingWithTransparentBounds, NSMakeRange(2, 3));
    reMatches("groups", @"(a)?(b)(c*)", @"bcc ac", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("empty", @"", @"ab", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("unicode", @"é+", @"eéé x", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("wordB", @"\\bfoo\\b", @"foo food foo", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("bad", @"(", @"x", 0, 0, NSMakeRange(NSUIntegerMax, 0));
    reMatches("named", @"(?<name>a)", @"a", 0, 0, NSMakeRange(NSUIntegerMax, 0));

    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"(a)(b)?" options:0 error:NULL];
    S("rep1", [re stringByReplacingMatchesInString:@"a ab" options:0 range:NSMakeRange(0, 4) withTemplate:@"<$1:$2>"]);
    S("rep0", [re stringByReplacingMatchesInString:@"a ab" options:0 range:NSMakeRange(0, 4) withTemplate:@"[$0]"]);
    S("repEsc", [re stringByReplacingMatchesInString:@"a" options:0 range:NSMakeRange(0, 1) withTemplate:@"\\$1"]);
    S("escPat", [NSRegularExpression escapedPatternForString:@"a.b*c"]);
    S("escTpl", [NSRegularExpression escapedTemplateForString:@"a$b\\c"]);
    NSMutableString *ms = [NSMutableString stringWithString:@"a ab"];
    [re replaceMatchesInString:ms options:0 range:NSMakeRange(0, 4) withTemplate:@"X"];
    S("repMut", ms);
    NSTextCheckingResult *fm = [re firstMatchInString:@"xa" options:0 range:NSMakeRange(0, 2)];
    R("firstRange", [fm range]);
    R("firstG1", [fm rangeAtIndex:1]);
    R("firstG2", [fm rangeAtIndex:2]);
    R("firstMiss", [[re firstMatchInString:@"zzz" options:0 range:NSMakeRange(0, 3)] range]);
    R("rangeOfFirst", [re rangeOfFirstMatchInString:@"zz a" options:0 range:NSMakeRange(0, 4)]);
    U("numMatches", [re numberOfMatchesInString:@"a ab" options:0 range:NSMakeRange(0, 4)]);
    __block NSMutableString *log = [NSMutableString string];
    [re enumerateMatchesInString:@"a ab" options:0 range:NSMakeRange(0, 4) usingBlock:^(NSTextCheckingResult *r, NSMatchingFlags flags, BOOL *stop) {
        [log appendFormat:@"%lu-%lu;", (unsigned long)[r range].location, (unsigned long)flags];
        if ([r range].location > 1) *stop = YES;
    }];
    S("enum", log);
    NSError *err = nil;
    NSRegularExpression *bad = [NSRegularExpression regularExpressionWithPattern:@"[" options:0 error:&err];
    B("badNil", bad == nil);
    errLine("badErr", err);
    S("pattern", [re pattern]);
    U("options", (unsigned long)[re options]);
}

/* ---------- NSData / NSMutableData edges ---------- */
static void c_data2(void) {
    g_tmp = tmpDir(@"F167-data");
    NSData *d = [@"Hello" dataUsingEncoding:NSUTF8StringEncoding];
    U("len", [d length]);
    S("descS", [d description]);
    NSMutableData *m = [NSMutableData dataWithData:d];
    [m appendBytes:"!" length:1];
    Hx("append", m);
    [m increaseLengthBy:3];
    Hx("grow", m);
    [m setLength:2];
    Hx("shrink", m);
    [m setLength:4];
    Hx("regrow", m);
    [m replaceBytesInRange:NSMakeRange(0, 2) withBytes:"AB"];
    Hx("replace", m);
    [m replaceBytesInRange:NSMakeRange(0, 1) withBytes:"xyz" length:3];
    Hx("replaceLonger", m);
    [m resetBytesInRange:NSMakeRange(1, 2)];
    Hx("reset", m);
    [m setData:d];
    Hx("setData", m);
    XC("replaceOver", ^{ [m replaceBytesInRange:NSMakeRange(0, 99) withBytes:"q"]; });
    XC("subOver", ^{ [d subdataWithRange:NSMakeRange(0, 99)]; });
    Hx("sub0", [d subdataWithRange:NSMakeRange(2, 0)]);
    Hx("subTail", [d subdataWithRange:NSMakeRange(2, 3)]);
    B("eqMut", [d isEqualToData:m]);
    B("eqOther", [d isEqualToData:[@"Hello" dataUsingEncoding:NSUTF8StringEncoding]]);
    B("eqNo", [d isEqualToData:[@"hell" dataUsingEncoding:NSUTF8StringEncoding]]);
    B("hashEq", [d hash] == [[@"Hello" dataUsingEncoding:NSUTF8StringEncoding] hash]);
    unsigned char buf[8] = {0};
    [d getBytes:buf length:3];
    printf("getBytes=%02x,%02x,%02x,%02x\n", buf[0], buf[1], buf[2], buf[3]);
    unsigned char buf2[8] = {0};
    [d getBytes:buf2 range:NSMakeRange(1, 2)];
    printf("getBytesR=%02x,%02x,%02x\n", buf2[0], buf2[1], buf2[2]);
    R("rangeData", [d rangeOfData:[@"ll" dataUsingEncoding:NSUTF8StringEncoding] options:0 range:NSMakeRange(0, 5)]);
    R("rangeDataBack", [d rangeOfData:[@"l" dataUsingEncoding:NSUTF8StringEncoding] options:NSDataSearchBackwards range:NSMakeRange(0, 5)]);
    R("rangeDataAnch", [d rangeOfData:[@"He" dataUsingEncoding:NSUTF8StringEncoding] options:NSDataSearchAnchored range:NSMakeRange(1, 4)]);
    R("rangeDataMiss", [d rangeOfData:[@"zz" dataUsingEncoding:NSUTF8StringEncoding] options:0 range:NSMakeRange(0, 5)]);

    NSString *p = [g_tmp stringByAppendingPathComponent:@"d.bin"];
    NSString *p2 = [g_tmp stringByAppendingPathComponent:@"d2.bin"];
    B("writeFile", [d writeToFile:p atomically:YES]);
    S("readFile", [NSString stringWithContentsOfFile:p encoding:NSUTF8StringEncoding error:NULL]);
    B("writeURL", [d writeToURL:[NSURL fileURLWithPath:p2] atomically:NO]);
    B("readURL", [[NSData dataWithContentsOfURL:[NSURL fileURLWithPath:p2]] isEqualToData:d]);
    B("readMissing", [NSData dataWithContentsOfFile:[g_tmp stringByAppendingPathComponent:@"nope"]] == nil);

    char *raw = malloc(4); memcpy(raw, "abcd", 4);
    Hx("noCopy", [NSData dataWithBytesNoCopy:raw length:4]);
    char *raw2 = malloc(3); memcpy(raw2, "xyz", 3);
    Hx("noCopyFree", [NSData dataWithBytesNoCopy:raw2 length:3 freeWhenDone:YES]);

    NSData *b = [@"Hello" dataUsingEncoding:NSUTF8StringEncoding];
    S("b64", [b base64EncodedStringWithOptions:0]);
    S("b64NoWrap", [b base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength]);
    S("b64CRLF", [b base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength|NSDataBase64EncodingEndLineWithCarriageReturn]);
    S("b64LF", [b base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength|NSDataBase64EncodingEndLineWithLineFeed]);
    S("b64-76", [b base64EncodedStringWithOptions:NSDataBase64Encoding76CharacterLineLength]);
    Hx("b64Back", [[[NSData alloc] initWithBase64EncodedString:@"SGVsbG8=" options:0] autorelease]);
    Hx("b64BackIgnore", [[[NSData alloc] initWithBase64EncodedString:@"SGVs bG8=" options:NSDataBase64DecodingIgnoreUnknownCharacters] autorelease]);
    B("b64BackBad", [[[NSData alloc] initWithBase64EncodedString:@"!!!" options:0] autorelease] == nil);
    S("b64Empty", [[NSData data] base64EncodedStringWithOptions:0]);
    Hx("b64EmptyBack", [[[NSData alloc] initWithBase64EncodedString:@"" options:0] autorelease]);
    NSMutableData *longD = [NSMutableData data];
    for (int i = 0; i < 100; i++) { unsigned char ch = (unsigned char)('A' + i % 26); [longD appendBytes:&ch length:1]; }
    S("b64Long", [longD base64EncodedStringWithOptions:0]);
    S("b64Long64", [longD base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength]);
    S("b64Long76CR", [longD base64EncodedStringWithOptions:NSDataBase64Encoding76CharacterLineLength|NSDataBase64EncodingEndLineWithCarriageReturn]);
    S("b64Long76LF", [longD base64EncodedStringWithOptions:NSDataBase64Encoding76CharacterLineLength|NSDataBase64EncodingEndLineWithLineFeed]);
}

/* ---------- NSPointerArray / NSHashTable / NSMapTable ---------- */
static void c_ptr1(void) {
    NSPointerArray *pa = [NSPointerArray pointerArrayWithOptions:NSPointerFunctionsStrongMemory|NSPointerFunctionsObjectPointerPersonality];
    U("pa0", [pa count]);
    NSString *a = [NSString stringWithFormat:@"a%d", 1];
    NSString *b = [NSString stringWithFormat:@"b%d", 2];
    [pa addPointer:a]; [pa addPointer:b];
    U("pa2", [pa count]);
    B("paA", [pa pointerAtIndex:0] == a);
    A("paAll", [pa allObjects]);
    [pa insertPointer:@"ins" atIndex:1];
    A("paIns", [pa allObjects]);
    [pa replacePointerAtIndex:0 withPointer:@"rep"];
    A("paRep", [pa allObjects]);
    [pa removePointerAtIndex:1];
    A("paRem", [pa allObjects]);
    [pa setCount:5];
    U("pa5", [pa count]);
    printf("paNull=%d,%d\n", [pa pointerAtIndex:3] == NULL, [pa pointerAtIndex:4] == NULL);
    [pa compact];
    U("paCompact", [pa count]);
    A("paAfterCompact", [pa allObjects]);

    NSHashTable *ht = [NSHashTable hashTableWithOptions:NSPointerFunctionsStrongMemory|NSPointerFunctionsObjectPointerPersonality];
    [ht addObject:@"x"]; [ht addObject:@"y"]; [ht addObject:@"x"];
    U("htCount", [ht count]);
    B("htHasX", [ht containsObject:@"x"]);
    B("htMemberX", [ht member:@"x"] != nil);
    B("htMiss", [ht member:@"z"] == nil);
    A("htAll", [[ht allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [ht removeObject:@"x"];
    A("htAfter", [[ht allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    B("htAny", [ht anyObject] != nil);
    NSHashTable *ht2 = [NSHashTable hashTableWithOptions:NSPointerFunctionsStrongMemory];
    [ht2 addObject:@"y"]; [ht2 addObject:@"z"];
    [ht intersectHashTable:ht2];
    A("htInter", [[ht allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [ht unionHashTable:ht2];
    A("htUnion", [[ht allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [ht minusHashTable:ht2];
    A("htMinus", [[ht allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [ht removeAllObjects];
    U("htEmpty", [ht count]);

    NSMapTable *mt = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsStrongMemory valueOptions:NSPointerFunctionsStrongMemory];
    [mt setObject:@"v1" forKey:@"k1"];
    [mt setObject:@"v2" forKey:@"k2"];
    S("mtGet", [mt objectForKey:@"k1"]);
    B("mtMiss", [mt objectForKey:@"zz"] == nil);
    U("mtCount", [mt count]);
    [mt removeObjectForKey:@"k1"];
    U("mtCount2", [mt count]);
    NSMutableArray *keys = [NSMutableArray array];
    NSEnumerator *ke = [mt keyEnumerator];
    id k;
    while ((k = [ke nextObject])) [keys addObject:k];
    A("mtKeys", [keys sortedArrayUsingSelector:@selector(compare:)]);
    [mt setObject:@"v3" forKey:@"k3"];
    NSDictionary *rep = [mt dictionaryRepresentation];
    A("mtRepKeys", [[rep allKeys] sortedArrayUsingSelector:@selector(compare:)]);
    [mt removeAllObjects];
    U("mtEmpty", [mt count]);

    NSMutableString *ms = [NSMutableString stringWithString:@"orig"];
    NSHashTable *copyHt = [NSHashTable hashTableWithOptions:NSPointerFunctionsStrongMemory|NSPointerFunctionsCopyIn];
    [copyHt addObject:ms];
    [ms appendString:@"-mut"];
    A("copyHt", [[copyHt allObjects] sortedArrayUsingSelector:@selector(compare:)]);
}

/* ---------- NSValue / NSNumber edges ---------- */
static void numLine(const char *label, NSNumber *n) {
    printf("%s type=%s desc=%s str=%s ll=%lld ull=%llu d=%.17g bool=%d cmp0=%ld eq0=%d\n", label,
        [n objCType], C([n description]), C([n stringValue]), [n longLongValue], [n unsignedLongLongValue],
        [n doubleValue], [n boolValue], (long)[n compare:@0], [n isEqual:@0] ? 1 : 0);
}
static void c_num7(void) {
    /* Explicit constructors for values where clang folds @() into its own
       constant NSNumber classes (NSConstantIntegerNumber/NSConstantFloatNumber):
       those classes are compiler runtime, not Foundation, and the folded
       float-ness of NAN/INFINITY depends on the SDK's math.h. */
    NSNumber *ullMax = [NSNumber numberWithUnsignedLongLong:ULLONG_MAX];
    NSNumber *nan = [NSNumber numberWithDouble:NAN];
    numLine("intMax", @(INT_MAX));
    numLine("intMin", @(INT_MIN));
    numLine("llMin", @(LLONG_MIN));
    numLine("ullMax", ullMax);
    numLine("nan", nan);
    numLine("inf", [NSNumber numberWithDouble:INFINITY]);
    numLine("negZero", @(-0.0));
    numLine("dbMin", @(DBL_MIN));
    numLine("subnormal", @(DBL_TRUE_MIN));
    numLine("fltMax", @(FLT_MAX));
    numLine("yes", @YES);
    numLine("no", @NO);
    numLine("charFF", @((char)0xff));
    numLine("ucharFF", @((unsigned char)0xff));
    numLine("shortMin", @(SHRT_MIN));
    numLine("floatHalf", @(0.5f));
    B("nanNe", [nan isEqual:nan] == NO);
    B("nanCmp", [nan compare:nan] == NSOrderedSame);
    B("negZeroEq", [@(-0.0) isEqual:@0]);
    B("negZeroHash", [@(-0.0) hash] == [@0 hash]);
    B("intDoubleEq", [@1 isEqual:@1.0]);
    B("intDoubleHash", [@1 hash] == [@1.0 hash]);
    B("ullVsLL", [ullMax isEqual:@(-1)]);
    B("boolVsInt", [@YES isEqual:@1]);
    Ty("yesType", @YES);
    Ty("charType", @((char)1));
    Ty("intType", @1);
    Ty("uintType", @((unsigned)1));
    Ty("llType", @((long long)1));
    Ty("floatType", @(1.0f));
    Ty("doubleType", @(1.0));
    S("descLocale", [@1234.5 descriptionWithLocale:@{NSLocaleDecimalSeparator: @","}]);
    NSDecimal dec = [[NSDecimalNumber decimalNumberWithString:@"1.25"] decimalValue];
    S("decStr", [[NSDecimalNumber decimalNumberWithDecimal:dec] stringValue]);
    S("decNumStr", [[NSDecimalNumber decimalNumberWithString:@"2.5"] stringValue]);
    B("decEq", [[NSDecimalNumber decimalNumberWithString:@"2.5"] isEqual:[NSNumber numberWithDouble:2.5]]);
    NSValue *vr = [NSValue valueWithRange:NSMakeRange(3, 4)];
    R("vRange", [vr rangeValue]);
    Ty("vRangeType", vr);
    S("vRangeDesc", [vr description]);
    NSValue *vp = [NSValue valueWithPointer:(void *)0x1234];
    B("vPtr", [vp pointerValue] == (void *)0x1234);
    NSValue *vnr = [NSValue valueWithNonretainedObject:@"obj"];
    B("vNonret", [vnr nonretainedObjectValue] == @"obj");
    NSPoint pt = NSMakePoint(1.5, -2.5);
    NSValue *vpt = [NSValue valueWithPoint:pt];
    NSPoint p2 = [vpt pointValue];
    D("vPointX", p2.x); D("vPointY", p2.y);
    Ty("vPointType", vpt);
    S("vPointDesc", [vpt description]);
    NSRect rc = NSMakeRect(1, 2, 3, 4);
    NSValue *vrc = [NSValue valueWithRect:rc];
    NSRect r2 = [vrc rectValue];
    printf("vRect=%.1f,%.1f,%.1f,%.1f\n", r2.origin.x, r2.origin.y, r2.size.width, r2.size.height);
    B("vEq", [vrc isEqual:[NSValue valueWithRect:NSMakeRect(1, 2, 3, 4)]]);
    B("vNe", [vrc isEqual:vpt]);
    struct { int a; double b; } cs = {7, 2.5};
    NSValue *vcs = [NSValue valueWithBytes:&cs objCType:@encode(typeof(cs))];
    Ty("vCustomType", vcs);
    struct { int a; double b; } csOut;
    [vcs getValue:&csOut];
    printf("vCustom=%d,%.1f\n", csOut.a, csOut.b);
    B("vHashEq", [vrc hash] == [[NSValue valueWithRect:NSMakeRect(1, 2, 3, 4)] hash]);
    B("nullEq", [[NSNull null] isEqual:[NSNull null]]);
    S("nullStr", [[NSNull null] description]);
    B("nullHash", [[NSNull null] hash] == [[NSNull null] hash]);
}

/* ---------- KVO / KVC corners ---------- */
@interface KvoTarget : NSObject {
    NSString *_name;
    int _count;
    NSArray *_items;
}
@property (retain) NSString *name;
@property int count;
@property (retain) NSArray *items;
@property (readonly) NSString *label;
@end
@implementation KvoTarget
@synthesize name = _name, count = _count, items = _items;
- (NSString *)label { return [NSString stringWithFormat:@"%@-%d", _name, _count]; }
+ (NSSet *)keyPathsForValuesAffectingLabel { return [NSSet setWithObjects:@"name", @"count", nil]; }
- (void)dealloc { [_name release]; [_items release]; [super dealloc]; }
@end

@interface KvoObs : NSObject {
@public
    NSMutableArray *log;
}
@end
@implementation KvoObs
- (void)observeValueForKeyPath:(NSString *)kp ofObject:(id)obj change:(NSDictionary *)ch context:(void *)ctx {
    [log addObject:[NSString stringWithFormat:@"%@ kind=%@ new=%@ old=%@ prior=%@ ctx=%d", kp,
        [ch objectForKey:NSKeyValueChangeKindKey], [ch objectForKey:NSKeyValueChangeNewKey],
        [ch objectForKey:NSKeyValueChangeOldKey], [ch objectForKey:NSKeyValueChangeNotificationIsPriorKey],
        ctx == (void *)0xF167 ? 1 : 0]];
}
@end

static void c_kvo1(void) {
    KvoTarget *t = [[[KvoTarget alloc] init] autorelease];
    [t setName:@"n1"]; [t setCount:1];
    KvoObs *o = [[[KvoObs alloc] init] autorelease];
    o->log = [NSMutableArray array];
    [t addObserver:o forKeyPath:@"name" options:NSKeyValueObservingOptionNew|NSKeyValueObservingOptionOld context:(void *)0xF167];
    [t setName:@"n2"];
    A("nameLog", o->log);
    [o->log removeAllObjects];
    [t addObserver:o forKeyPath:@"count" options:NSKeyValueObservingOptionNew context:(void *)0xF167];
    [t setCount:5];
    A("countLog", o->log);
    [o->log removeAllObjects];
    [t addObserver:o forKeyPath:@"label" options:NSKeyValueObservingOptionNew context:(void *)0xF167];
    [t setCount:6];
    A("depLog", o->log);
    [o->log removeAllObjects];
    [t removeObserver:o forKeyPath:@"label"];
    [t setCount:7];
    A("afterRemoveLog", o->log);
    [t removeObserver:o forKeyPath:@"name"];
    [t removeObserver:o forKeyPath:@"count"];
    [o->log removeAllObjects];
    [t addObserver:o forKeyPath:@"name" options:NSKeyValueObservingOptionInitial|NSKeyValueObservingOptionNew context:(void *)0xF167];
    A("initialLog", o->log);
    [t removeObserver:o forKeyPath:@"name"];
    XC("removeTwice", ^{ [t removeObserver:o forKeyPath:@"name"]; });
    XC("observeMissing", ^{ [t addObserver:o forKeyPath:@"nope" options:0 context:NULL]; });
    [t addObserver:o forKeyPath:@"items" options:NSKeyValueObservingOptionNew context:(void *)0xF167];
    [o->log removeAllObjects];
    [t setValue:[NSArray arrayWithObjects:@"a", nil] forKey:@"items"];
    A("itemsLog", o->log);
    [t removeObserver:o forKeyPath:@"items"];
    [t addObserver:o forKeyPath:@"items" options:NSKeyValueObservingOptionNew context:(void *)0xF167];
    [o->log removeAllObjects];
    NSMutableArray *ma = [t mutableArrayValueForKey:@"items"];
    [ma addObject:@"c"];
    A("mutableLog", o->log);
    [t removeObserver:o forKeyPath:@"items"];

    S("kvcName", [t valueForKey:@"name"]);
    [t setValue:@"set1" forKey:@"name"];
    S("kvcName2", [t valueForKey:@"name"]);
    XC("kvcUndef", ^{ [t valueForKey:@"nope"]; });
    XC("kvcSetUndef", ^{ [t setValue:@"x" forKey:@"nope"]; });
    XC("kvcNilScalar", ^{ [t setValue:nil forKey:@"count"]; });
    [t setValue:nil forKey:@"name"];
    B("kvcNilObject", [t valueForKey:@"name"] == nil);
    NSDictionary *vals = [t dictionaryWithValuesForKeys:@[@"name", @"count"]];
    A("kvcValsKeys", [[vals allKeys] sortedArrayUsingSelector:@selector(compare:)]);
    [t setValuesForKeysWithDictionary:@{@"name": @"d", @"count": @9}];
    S("kvcSetName", [t valueForKey:@"name"]);
    I("kvcSetCount", [[t valueForKey:@"count"] intValue]);
    [t setItems:@[@1, @2, @3]];
    I("kvcCountOp", [[t valueForKeyPath:@"items.@count"] intValue]);
    I("kvcSumOp", [[t valueForKeyPath:@"items.@sum"] intValue]);
}

/* ---------- Blocks / exceptions / NSError edges ---------- */
static void thrower(int depth) {
    if (depth == 0) [NSException raise:@"F167Deep" format:@"boom %d", 42];
    thrower(depth - 1);
}
static void c_exc1(void) {
    NSException *e = [NSException exceptionWithName:@"F167Name" reason:@"why" userInfo:@{@"k": @"v"}];
    S("eName", [e name]);
    S("eReason", [e reason]);
    P("eInfo", [e userInfo]);
    S("eDesc", [e description]);
    B("eIsException", [e isKindOfClass:[NSException class]]);
    @try { @throw e; }
    @catch (NSException *c) { S("caughtName", [c name]); }
    @finally { B("finally1", YES); }
    __block int order = 0;
    @try { order = order * 10 + 1; @throw e; }
    @catch (NSException *c) { order = order * 10 + 2; }
    @finally { order = order * 10 + 3; }
    I("order", order);
    @try {
        @try { thrower(3); }
        @finally { order = order * 10 + 4; }
    } @catch (NSException *c) { S("deepName", [c name]); order = order * 10 + 5; }
    I("order2", order);
    @try { [[NSArray array] objectAtIndex:0]; }
    @catch (NSException *c) { S("arrayExc", [c name]); }
    @try { [(NSArray *)@[@1] objectAtIndex:5]; }
    @catch (NSException *c) { S("idxExc", [c name]); }
    @try { [(NSString *)@"x" substringFromIndex:5]; }
    @catch (NSException *c) { S("strExc", [c name]); }
    __block int bc = 0;
    int (^counter)(void) = ^{ return ++bc; };
    I("b1", counter()); I("b2", counter());
    NSMutableString *ms = [NSMutableString string];
    void (^appender)(NSString *) = ^(NSString *str) { [ms appendString:str]; };
    appender(@"a"); appender(@"b");
    S("b9", ms);
    @try { void (^throwerB)(void) = ^{ [NSException raise:@"F167Block" format:@"x"]; }; throwerB(); }
    @catch (NSException *c) { S("blockExc", [c name]); }
    NSError *err = [NSError errorWithDomain:@"F167Domain" code:7 userInfo:@{@"k": @"v"}];
    S("erDomain", [err domain]);
    I("erCode", (long long)[err code]);
    P("erInfo", [err userInfo]);
    S("erDesc", [err description]);
    B("erLocalizedNonEmpty", [[err localizedDescription] length] > 0);
    S("erLocalized", [err localizedDescription]);
    __block int poolDealloc = 0;
    @autoreleasepool { @autoreleasepool { poolDealloc = 1; } }
    I("pool", poolDealloc);
}

/* ---------- NSDateFormatter matrix ---------- */
static void c_dfmt2(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSinceReferenceDate:746000000.123];
    NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
    [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
    const char *patterns[] = { "yyyy-MM-dd HH:mm:ss", "yy/MM/dd", "EEE MMM d yyyy", "hh:mm a", "HH:mm:ss.SSS",
        "ZZZ", "ZZZZZ", "z", "G y", "w D", "u", "Q", "YYYY-'W'ww", "'literal' yyyy", "ss.SSSSSS", NULL };
    for (int i = 0; patterns[i]; i++) {
        [f setDateFormat:[NSString stringWithUTF8String:patterns[i]]];
        char label[32]; snprintf(label, sizeof label, "p%d", i);
        S(label, [f stringFromDate:d]);
    }
    /* Localized GMT format with a real offset: the zero-offset rendering is
       ICU-version data (host ICU says GMT, ICU 78 says GMT+00:00), so pin it
       where both agree. */
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"America/New_York"]];
    [f setDateFormat:@"ZZZZ"]; S("lzgmtNy", [f stringFromDate:d]);
    [f setDateFormat:@"z"]; S("zNy", [f stringFromDate:d]);
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
    [f setDateFormat:@"yyyy-MM-dd'T'HH:mm:ssZZZ"];
    NSString *s = [f stringFromDate:d];
    S("isoish", s);
    D("parseBack", [[f dateFromString:s] timeIntervalSinceReferenceDate]);
    [f setDateFormat:@"yyyy-MM-dd"];
    B("parseExact", [f dateFromString:@"2024-02-29"] != nil);
    B("parseBadDay", [f dateFromString:@"2024-02-30"] == nil);
    [f setLenient:YES];
    B("parseLenient", [f dateFromString:@"2024-02-30"] != nil);
    [f setLenient:NO];
    B("parseGarbage", [f dateFromString:@"garbage"] == nil);
    B("parseNil", [f dateFromString:nil] == nil);
    [f setDateFormat:@"yyyy-MM-dd"];
    B("parsePartial", [f dateFromString:@"2024-02"] == nil);
    [f setDefaultDate:[NSDate dateWithTimeIntervalSinceReferenceDate:0]];
    [f setDateFormat:@"HH:mm"];
    D("defaultDate", [[f dateFromString:@"12:30"] timeIntervalSinceReferenceDate]);
    [f setDateFormat:@"dd/MM/yy"];
    [f setTwoDigitStartDate:[NSDate dateWithTimeIntervalSinceReferenceDate:0]];
    D("twoDigit", [[f dateFromString:@"01/02/70"] timeIntervalSinceReferenceDate]);
    S("styleShort", [NSDateFormatter localizedStringFromDate:d dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterNoStyle]);
    S("styleMed", [NSDateFormatter localizedStringFromDate:d dateStyle:NSDateFormatterMediumStyle timeStyle:NSDateFormatterMediumStyle]);
    NSString *tmpl = [NSDateFormatter dateFormatFromTemplate:@"yMMMd" options:0 locale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease]];
    S("template", tmpl);
    NSISO8601DateFormatter *iso = [[[NSISO8601DateFormatter alloc] init] autorelease];
    S("isoDef", [iso stringFromDate:d]);
    D("isoDefBack", [[iso dateFromString:[iso stringFromDate:d]] timeIntervalSinceReferenceDate]);
    [iso setFormatOptions:NSISO8601DateFormatWithFullDate|NSISO8601DateFormatWithFullTime|NSISO8601DateFormatWithFractionalSeconds];
    S("isoFrac", [iso stringFromDate:d]);
    [iso setTimeZone:[NSTimeZone timeZoneWithName:@"America/New_York"]];
    S("isoNY", [iso stringFromDate:d]);
    B("isoBad", [iso dateFromString:@"nope"] == nil);
}

const Case cases[] = {
    {"fh2", c_fh2}, {"coord1", c_coord1}, {"fmt1", c_fmt1}, {"cal5", c_cal5},
    {"tz2", c_tz2}, {"locale6", c_locale6}, {"karch2", c_karch2}, {"scan2", c_scan2},
    {"regex2", c_regex2}, {"data2", c_data2}, {"ptr1", c_ptr1}, {"num7", c_num7},
    {"kvo1", c_kvo1}, {"exc1", c_exc1}, {"dfmt2", c_dfmt2},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    const char *caseName = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--case") == 0 && i + 1 < argc) caseName = argv[++i];
        else if (strcmp(argv[i], "-AppleLocale") == 0 && i + 1 < argc) g_locale = argv[++i];
    }
    setenv("TZ", "GMT", 1);
    tzset();
    setvbuf(stdout, NULL, _IONBF, 0);
    if (caseName) { case_body(caseName); return 0; }
    for (int i = 0; cases[i].name; i++) run_case(argv[0], cases[i].name);
    return 0;
}
