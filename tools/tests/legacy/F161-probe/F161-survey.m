/* SPDX-License-Identifier: MPL-2.0 */
/* F161 survey: Foundation breadth-31 differential probe (fork per case).
   Host golden = two identical host runs against macOS Foundation, -AppleLocale en_US pinned. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } Case;
static const char *g_locale = NULL;

static void P(const char *label, id v) {
    printf("%s=%s\n", label, v ? [[v description] UTF8String] : "(nil)");
}
static void S(const char *label, NSString *s) {
    printf("%s=[%s]\n", label, s ? [s UTF8String] : "(nil)");
}
static void R(const char *label, NSRange r) {
    printf("%s={%lu,%lu}\n", label, (unsigned long)r.location, (unsigned long)r.length);
}
static NSString *sortedDesc(id obj) {
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"{"];
        for (NSString *k in [[obj allKeys] sortedArrayUsingSelector:@selector(compare:)])
            [ms appendFormat:@"%@=%@;", k, sortedDesc(obj[k])];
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
static void errLine(const char *label, NSError *e) {
    printf("%s=%s/%ld\n", label, e ? [[e domain] UTF8String] : "(nil)", e ? (long)[e code] : 0L);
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
    char path[] = "/tmp/F161-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(20);
        setvbuf(stdout, NULL, _IONBF, 0);
        if (g_locale) execl(self, self, "-AppleLocale", g_locale, "--case", name, (char *)NULL);
        else execl(self, self, "--case", name, (char *)NULL);
        _exit(127);
    }
    close(fd);
    int status = 0; waitpid(pid, &status, 0);
    static char buf[262144]; size_t total = 0;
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

/* ---------- NSFileManager ---------- */
static NSString *g_tmp = nil;
static NSString *norm(NSString *p) {
    if (p == nil) return nil;
    if (g_tmp && [p hasPrefix:g_tmp]) return [@"<TMP>" stringByAppendingString:[p substringFromIndex:[g_tmp length]]];
    return p;
}
static void c_fm1(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSError *e = nil;
    g_tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F161-fm1"];
    [fm removeItemAtPath:g_tmp error:NULL];
    printf("mk1=%d mk2=%d\n",
           [fm createDirectoryAtPath:[g_tmp stringByAppendingPathComponent:@"a/b"] withIntermediateDirectories:YES attributes:nil error:&e],
           [fm createDirectoryAtPath:[g_tmp stringByAppendingPathComponent:@"a/b"] withIntermediateDirectories:NO attributes:nil error:&e]);
    errLine("mkExistsErr", e); e = nil;
    NSString *f = [g_tmp stringByAppendingPathComponent:@"a/b/f.txt"];
    printf("write=%d\n", [fm createFileAtPath:f contents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil]);
    printf("existsF=%d existsD=%d existsN=%d\n", [fm fileExistsAtPath:f],
           [fm fileExistsAtPath:[g_tmp stringByAppendingPathComponent:@"a/b"]],
           [fm fileExistsAtPath:[g_tmp stringByAppendingPathComponent:@"nope"]]);
    BOOL isDir = 99;
    printf("existsDirFlag=%d isDir=%d\n", [fm fileExistsAtPath:[g_tmp stringByAppendingPathComponent:@"a/b"] isDirectory:&isDir], isDir);
    NSDictionary *at = [fm attributesOfItemAtPath:f error:&e];
    printf("attr type=%s size=%llu perm=%llo\n", [[at objectForKey:NSFileType] UTF8String],
           (unsigned long long)[[at objectForKey:NSFileSize] unsignedLongLongValue],
           (unsigned long long)[[at objectForKey:NSFilePosixPermissions] unsignedLongValue] & 0777);
    printf("r=%d w=%d x=%d\n", [fm isReadableFileAtPath:f], [fm isWritableFileAtPath:f], [fm isExecutableFileAtPath:f]);
    NSData *c = [fm contentsAtPath:f];
    S("contents", [[NSString alloc] initWithData:c encoding:NSUTF8StringEncoding]);
    NSString *c2 = [g_tmp stringByAppendingPathComponent:@"c"];
    [fm createDirectoryAtPath:c2 withIntermediateDirectories:NO attributes:nil error:NULL];
    printf("copy=%d\n", [fm copyItemAtPath:f toPath:[c2 stringByAppendingPathComponent:@"g.txt"] error:&e]);
    errLine("copyErr", e); e = nil;
    NSArray *urls = [fm contentsOfDirectoryAtURL:[NSURL fileURLWithPath:c2] includingPropertiesForKeys:nil options:0 error:&e];
    printf("lsURL=%s\n", [[[[urls valueForKey:@"lastPathComponent"] sortedArrayUsingSelector:@selector(compare:)]
                           componentsJoinedByString:@","] UTF8String]);
    errLine("lsURLErr", e); e = nil;
    printf("move=%d\n", [fm moveItemAtPath:[c2 stringByAppendingPathComponent:@"g.txt"] toPath:[c2 stringByAppendingPathComponent:@"h.txt"] error:&e]);
    errLine("moveErr", e); e = nil;
    NSArray *ls = [[fm contentsOfDirectoryAtPath:c2 error:&e] sortedArrayUsingSelector:@selector(compare:)];
    printf("ls=%s\n", [[ls componentsJoinedByString:@","] UTF8String]);
    printf("equal=%d\n", [fm contentsEqualAtPath:[c2 stringByAppendingPathComponent:@"h.txt"] andPath:f]);
    NSString *link = [g_tmp stringByAppendingPathComponent:@"link"];
    printf("sym=%d\n", [fm createSymbolicLinkAtPath:link withDestinationPath:@"a/b/f.txt" error:&e]);
    errLine("symErr", e); e = nil;
    S("linkDest", [fm destinationOfSymbolicLinkAtPath:link error:&e]);
    errLine("linkErr", e); e = nil;
    NSDictionary *la = [fm attributesOfItemAtPath:link error:&e];
    printf("linkType=%s\n", [[la objectForKey:NSFileType] UTF8String]);
    NSMutableArray *names = [NSMutableArray array];
    for (NSString *p in [fm enumeratorAtPath:g_tmp]) [names addObject:p];
    printf("enum=%s\n", [[[names sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);
    NSArray *subs = [[fm subpathsOfDirectoryAtPath:g_tmp error:&e] sortedArrayUsingSelector:@selector(compare:)];
    printf("subs=%s\n", [[subs componentsJoinedByString:@","] UTF8String]);
    printf("rm=%d gone=%d\n", [fm removeItemAtPath:c2 error:&e], ![fm fileExistsAtPath:c2]);
    errLine("rmErr", e); e = nil;
    printf("rmMiss=%d\n", [fm removeItemAtPath:[g_tmp stringByAppendingPathComponent:@"nope"] error:&e]);
    errLine("rmMissErr", e); e = nil;
    printf("copyMiss=%d\n", [fm copyItemAtPath:[g_tmp stringByAppendingPathComponent:@"nope"] toPath:[g_tmp stringByAppendingPathComponent:@"x2"] error:&e]);
    errLine("copyMissErr", e); e = nil;
    NSDictionary *fsat = [fm attributesOfFileSystemForPath:g_tmp error:&e];
    printf("fsKeys=%s\n", [[[[fsat allKeys] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);
    [fm removeItemAtPath:g_tmp error:NULL];
}

/* ---------- NSProcessInfo ---------- */
static void c_proc1(void) {
    NSProcessInfo *pi = [NSProcessInfo processInfo];
    NSArray *args = [pi arguments];
    NSDictionary *env = [pi environment];
    printf("pidPos=%d argc=%lu hasLocale=%d\n", pi.processIdentifier > 0, (unsigned long)[args count],
           [args containsObject:@"-AppleLocale"]);
    printf("env home=%d path=%d countPos=%d\n", [env objectForKey:@"HOME"] != nil,
           [env objectForKey:@"PATH"] != nil, [env count] > 0);
    S("osName", [pi operatingSystemName]);
    NSOperatingSystemVersion v = [pi operatingSystemVersion];
    printf("ver majorPos=%d minorGE0=%d patchGE0=%d strLenPos=%d\n", v.majorVersion > 0,
           v.minorVersion >= 0, v.patchVersion >= 0, [[pi operatingSystemVersionString] length] > 0);
    printf("atLeast000=%d atLeast100=%d\n",
           [pi isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion){0,0,0}],
           [pi isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion){100,0,0}]);
    printf("procs=%d activeProcs=%d activeLE=%d memPos=%d upPos=%d\n",
           [pi processorCount] > 0, [pi activeProcessorCount] > 0,
           [pi activeProcessorCount] <= [pi processorCount], [pi physicalMemory] > 0,
           [pi systemUptime] > 0);
    NSString *g1 = [pi globallyUniqueString], *g2 = [pi globallyUniqueString];
    printf("guid=%d uniquePair=%d\n", [g1 length] > 0, ![g1 isEqualToString:g2]);
    printf("hostNonEmpty=%d userNonEmpty=%d\n", [[pi hostName] length] > 0, [[pi userName] length] > 0);
    printf("procNameMatches=%d\n", [[pi processName] isEqualToString:[args[0] lastPathComponent]]);
}

/* ---------- NSThread / NSRunLoop ---------- */
static int g_timerFired = 0;
@interface F161TimerTarget : NSObject
- (void)tick:(NSTimer *)t;
@end
@implementation F161TimerTarget
- (void)tick:(NSTimer *)t { g_timerFired++; }
@end
static void c_thread1(void) {
    NSThread *t = [NSThread currentThread];
    printf("main=%d exec=%d fin=%d cancel=%d\n", t.isMainThread, t.isExecuting, t.isFinished, t.isCancelled);
    [t setName:@"F161-main"];
    S("name", [t name]);
    NSMutableDictionary *td = [t threadDictionary];
    [td setObject:@"v1" forKey:@"F161key"];
    S("dict", [td objectForKey:@"F161key"]);
    printf("stack=%d priority=%d\n", [[NSThread callStackReturnAddresses] count] > 0, [NSThread threadPriority] >= 0.0);
    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    printf("rl=%d modeNil=%d\n", rl != nil, [rl currentMode] == nil);
    F161TimerTarget *tgt = [[F161TimerTarget alloc] init];
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.01 target:tgt selector:@selector(tick:) userInfo:nil repeats:NO];
    [rl addTimer:timer forMode:NSDefaultRunLoopMode];
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2.0];
    while (!g_timerFired && [deadline timeIntervalSinceNow] > 0)
        [rl runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    printf("timer=%d\n", g_timerFired);
    [tgt release];
}

/* ---------- NSNotificationCenter ---------- */
@interface F161Obs : NSObject
@end
@implementation F161Obs
- (void)note:(NSNotification *)n { printf("sel %s %s %s\n", [[n name] UTF8String],
    n.object ? "obj" : "nilobj", n.userInfo ? "info" : "noinfo"); }
@end
static void c_notif1(void) {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    id tok = [nc addObserverForName:@"F161N1" object:nil queue:nil usingBlock:^(NSNotification *n) {
        printf("blk %s %s %s\n", [[n name] UTF8String], n.object ? [[n object] UTF8String] : "nil",
               [sortedDesc(n.userInfo) UTF8String]);
    }];
    [nc postNotificationName:@"F161N1" object:@"obj1" userInfo:@{@"k": @1, @"b": @[@2]}];
    [nc removeObserver:tok];
    [nc postNotificationName:@"F161N1" object:@"obj2" userInfo:nil];
    F161Obs *obs = [[F161Obs alloc] init];
    [nc addObserver:obs selector:@selector(note:) name:@"F161N2" object:nil];
    [nc postNotificationName:@"F161N2" object:nil userInfo:@{@"x": @"y"}];
    [nc removeObserver:obs name:@"F161N2" object:nil];
    [nc postNotificationName:@"F161N2" object:nil userInfo:nil];
    id anyTok = [nc addObserverForName:nil object:nil queue:nil usingBlock:^(NSNotification *n) {
        printf("any %s\n", [[n name] UTF8String]);
    }];
    [nc postNotificationName:@"F161N3" object:nil];
    [nc removeObserver:anyTok];
    [obs release];
}

/* ---------- NSTimeZone / DST edges ---------- */
static void tzLine(NSTimeZone *tz, const char *label, NSTimeInterval since) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:since];
    NSDate *n = [tz nextDaylightSavingTimeTransitionAfterDate:d];
    printf("%s gmt=%ld dst=%d abb=%s off=%ld next=%lld\n", label, (long)[tz secondsFromGMTForDate:d],
           [tz isDaylightSavingTimeForDate:d], [[tz abbreviationForDate:d] UTF8String],
           (long)[tz daylightSavingTimeOffsetForDate:d], n ? (long long)[n timeIntervalSince1970] : -1LL);
}
static void tzOff(const char *label, NSString *zone, NSTimeInterval since) {
    NSTimeZone *tz = [NSTimeZone timeZoneWithName:zone];
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:since];
    NSDate *n = [tz nextDaylightSavingTimeTransitionAfterDate:d];
    printf("%s gmt=%ld dst=%d off=%ld next=%lld\n", label, (long)[tz secondsFromGMTForDate:d],
           [tz isDaylightSavingTimeForDate:d], (long)[tz daylightSavingTimeOffsetForDate:d],
           n ? (long long)[n timeIntervalSince1970] : -1LL);
}
static void absLine(const char *label, NSInteger secs) {
    NSTimeZone *z = [NSTimeZone timeZoneForSecondsFromGMT:secs];
    printf("%s name=%s abb=%s gmt=%ld\n", label, [[z name] UTF8String], [[z abbreviation] UTF8String],
           (long)[z secondsFromGMT]);
}
static void c_tz1(void) {
    absLine("z0", 0);
    absLine("zh1", 3600);
    absLine("zi", 19800);
    absLine("zn", -12600);
    absLine("zhalf", 1800);
    NSTimeZone *ny = [NSTimeZone timeZoneWithName:@"America/New_York"];
    S("nyName", [ny name]);
    /* 2024 US DST: start 2024-03-10 07:00Z, end 2024-11-03 06:00Z */
    tzLine(ny, "nyJan", 1704067200);
    tzLine(ny, "nyBefore", 1710053999);
    tzLine(ny, "nyAt", 1710054000);
    tzLine(ny, "nyAfter", 1710054001);
    tzLine(ny, "nySummer", 1720000000);
    tzLine(ny, "nyEndBefore", 1730613599);
    tzLine(ny, "nyEndAt", 1730613600);
    tzLine(ny, "nyEndAfter", 1730613601);
    tzOff("kol", @"Asia/Kolkata", 1720000000);
    tzOff("lon", @"Europe/London", 1720000000);
    printf("synNil=%d\n", [NSTimeZone timeZoneWithName:@"F161/NoSuch"] == nil);
    NSArray *known = [NSTimeZone knownTimeZoneNames];
    /* The image ships no tzdata (image pipeline owns it); the request stages
       only the zones used here, so pin presence, not the database size. */
    printf("known countPos=%d ny=%d cal=%d\n", known != nil && [known count] > 0,
           [known containsObject:@"America/New_York"], [known containsObject:@"Asia/Calcutta"]);
    NSTimeZone *ab = [NSTimeZone timeZoneWithAbbreviation:@"GMT"];
    printf("abbGMT=%d name=%s gmt=%ld\n", ab != nil, [[ab name] UTF8String], (long)[ab secondsFromGMT]);
}

/* ---------- URL parsing ---------- */
static void urlLine(const char *label, NSString *s) {
    NSURL *u = [NSURL URLWithString:s];
    if (!u) { printf("%s=(nil)\n", label); return; }
    printf("%s scheme=%s host=%s port=%s path=[%s] last=%s ext=%s q=%s frag=%s user=%s pass=%s abs=[%s]\n",
           label, [[u scheme] UTF8String] ?: "-", [[u host] UTF8String] ?: "-",
           [[u port] description].UTF8String ?: "-", [[u path] UTF8String] ?: "-",
           [[u lastPathComponent] UTF8String] ?: "-", [[u pathExtension] UTF8String] ?: "-",
           [[u query] UTF8String] ?: "-", [[u fragment] UTF8String] ?: "-",
           [[u user] UTF8String] ?: "-", [[u password] UTF8String] ?: "-",
           [[u absoluteString] UTF8String]);
}
static void c_url1(void) {
    urlLine("http", @"http://user:pass@example.com:8080/a/b/../c?x=1&y=two%20words#frag");
    urlLine("mailto", @"mailto:a@b.c");
    urlLine("ftp", @"ftp://host/x");
    urlLine("file", @"file:///tmp/a%20b");
    urlLine("ipv6", @"http://[::1]:80/x");
    urlLine("hostOnly", @"http://example.com");
    urlLine("relative", @"relative/path");
    urlLine("space", @"http://example.com/a b");
    urlLine("badPct", @"http://example.com/%zz");
    urlLine("empty", @"");
    urlLine("queryOnly", @"http://example.com?q");
    NSURL *base = [NSURL URLWithString:@"http://example.com/a/b/c"];
    S("rel", [[NSURL URLWithString:@"../x?q=1" relativeToURL:base] absoluteString]);
    S("std", [[[NSURL URLWithString:@"http://example.com/a/./b/../c"] standardizedURL] absoluteString]);
    S("appComp", [[[NSURL URLWithString:@"http://example.com/a"] URLByAppendingPathComponent:@"b c"] absoluteString]);
    NSURLComponents *uc = [NSURLComponents componentsWithString:@"http://user@example.com:81/p%20q?a=1&b=two%20words&c#f"];
    printf("uc scheme=%s host=%s port=%s path=[%s] q=%s frag=%s\n", [[uc scheme] UTF8String],
           [[uc host] UTF8String], [[uc port] description].UTF8String,
           [[uc path] UTF8String], [[uc query] UTF8String], [[uc fragment] UTF8String]);
    NSArray *qi = [uc queryItems];
    for (NSURLQueryItem *it in qi) printf("qi %s=[%s]\n", [[it name] UTF8String], [[it value] UTF8String] ?: "-");
    NSURLComponents *uc2 = [[NSURLComponents alloc] init];
    [uc2 setScheme:@"https"]; [uc2 setHost:@"h.example"]; [uc2 setPath:@"/x y"];
    [uc2 setQueryItems:@[[NSURLQueryItem queryItemWithName:@"k" value:@"v w"], [NSURLQueryItem queryItemWithName:@"z" value:nil]]];
    S("uc2", [[uc2 URL] absoluteString]);
    S("uc2pe", [uc2 percentEncodedQuery]);
    printf("ucNil=%d\n", [NSURLComponents componentsWithString:@"http://exa mple.com"] == nil);
    NSURL *fu = [NSURL fileURLWithPath:@"/tmp/a b/c.txt"];
    S("fileURL", [fu absoluteString]);
    printf("fileIsFile=%d comps=%s\n", [fu isFileURL],
           [[[fu pathComponents] componentsJoinedByString:@"|"] UTF8String]);
}

/* ---------- NSJSONSerialization ---------- */
static void jsonWrite(const char *label, id obj, NSJSONWritingOptions opt) {
    NSError *e = nil;
    @try {
        NSData *d = [NSJSONSerialization dataWithJSONObject:obj options:opt error:&e];
        if (d) printf("%s=[%s]\n", label, [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] UTF8String]);
        else { printf("%s=(nil) ", label); errLine("err", e); }
    } @catch (NSException *ex) { printf("%s=EXC %s\n", label, [[ex name] UTF8String]); }
}
static void jsonRead(const char *label, NSString *s, NSJSONReadingOptions opt) {
    NSError *e = nil;
    @try {
        id v = [NSJSONSerialization JSONObjectWithData:[s dataUsingEncoding:NSUTF8StringEncoding] options:opt error:&e];
        if (e) { printf("%s=(nil) ", label); errLine("err", e); }
        else printf("%s=%s\n", label, [sortedDesc(v) UTF8String]);
    } @catch (NSException *ex) { printf("%s=EXC %s\n", label, [[ex name] UTF8String]); }
}
static void c_json1(void) {
    jsonWrite("dict", @{@"a": @[@1, @2.5, @"x", [NSNull null], @{@"b": @YES}]}, 0);
    jsonWrite("sorted", @{@"z": @1, @"A": @2, @"é": @3}, NSJSONWritingSortedKeys);
    jsonWrite("num1", @1, NSJSONWritingFragmentsAllowed);
    jsonWrite("numDbl", @1.5, NSJSONWritingFragmentsAllowed);
    jsonWrite("numNegZero", @(-0.0), NSJSONWritingFragmentsAllowed);
    jsonWrite("numBig", @(1e17), NSJSONWritingFragmentsAllowed);
    jsonWrite("numSmall", @(1e-7), NSJSONWritingFragmentsAllowed);
    jsonWrite("numLL", @(1234567890123456789LL), NSJSONWritingFragmentsAllowed);
    jsonWrite("num01", @(0.1 + 0.2), NSJSONWritingFragmentsAllowed);
    jsonWrite("esc", @{@"s": @"q\" b\\ n\n t\t c\x01 é 😀"}, 0);
    jsonWrite("empty", @[], 0);
    jsonWrite("topNumNoFrag", @1, 0);
    jsonRead("fragNum", @"123", NSJSONReadingFragmentsAllowed);
    jsonRead("fragStr", @"\"s\"", NSJSONReadingFragmentsAllowed);
    jsonRead("fragTrue", @"true", NSJSONReadingFragmentsAllowed);
    jsonRead("fragNull", @"null", NSJSONReadingFragmentsAllowed);
    jsonRead("trunc", @"[1,2", 0);
    jsonRead("trail", @"{} x", 0);
    jsonRead("leadZero", @"01", 0);
    jsonRead("bigExp", @"1e400", 0);
    jsonRead("dupKey", @"{\"a\":1,\"a\":2}", 0);
    jsonRead("bom", @"\ufeff{}", 0);
    jsonRead("emptyStr", @"", 0);
    jsonRead("badObj", @"{\"a\":}", 0);
    jsonRead("nan", @"NaN", 0);
    jsonRead("surrogate", @"\"\\ud83d\\ude00\"", 0);
    jsonRead("loneSurrogate", @"\"\\ud800\"", 0);
    jsonRead("escapeBad", @"\"\\q\"", 0);
    id mut = [NSJSONSerialization JSONObjectWithData:[@"{\"a\":[\"s\",1]}" dataUsingEncoding:NSUTF8StringEncoding]
                                            options:NSJSONReadingMutableContainers error:NULL];
    printf("mutCont=%d mutLeafArr=%d\n", [mut isKindOfClass:[NSMutableDictionary class]],
           [[mut objectForKey:@"a"] isKindOfClass:[NSMutableArray class]]);
    id mut2 = [NSJSONSerialization JSONObjectWithData:[@"{\"a\":[\"a long string that is not tagged\",1]}" dataUsingEncoding:NSUTF8StringEncoding]
                                             options:NSJSONReadingMutableLeaves error:NULL];
    printf("mutLeaf=%d\n", [[[mut2 objectForKey:@"a"] objectAtIndex:0] isKindOfClass:[NSMutableString class]]);
    printf("valid=%d invalidNan=%d invalidDate=%d\n", [NSJSONSerialization isValidJSONObject:@{@"a": @1}],
           [NSJSONSerialization isValidJSONObject:@{@"a": @(0.0/0.0)}],
           [NSJSONSerialization isValidJSONObject:@{@"a": [NSDate dateWithTimeIntervalSince1970:0]}] );
}

/* ---------- NSUserDefaults ---------- */
static void c_defaults1(void) {
    NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
    S("argLocale", [ud objectForKey:@"AppleLocale"]);
    [ud registerDefaults:@{@"F161i": @42, @"F161d": @2.5, @"F161b": @"YES",
                           @"F161s": @"hello", @"F161a": @[@1, @2], @"F161nested": @{@"k": @"v"}}];
    printf("i=%ld d=%g b=%d s=%s\n", (long)[ud integerForKey:@"F161i"], [ud doubleForKey:@"F161d"],
           [ud boolForKey:@"F161b"], [[ud stringForKey:@"F161s"] UTF8String]);
    printf("arr=%s arrType=%d dict=%s strArrNil=%d dataNil=%d\n",
           [[[ud arrayForKey:@"F161a"] componentsJoinedByString:@","] UTF8String],
           [[ud arrayForKey:@"F161a"] isKindOfClass:[NSArray class]],
           [[sortedDesc([ud dictionaryForKey:@"F161nested"]) description] UTF8String] ?: "-",
           [ud stringArrayForKey:@"F161a"] == nil, [ud dataForKey:@"F161nested"] == nil);
    printf("missing nil=%d int=%ld bool=%d\n", [ud objectForKey:@"F161-absent"] == nil,
           (long)[ud integerForKey:@"F161-absent"], [ud boolForKey:@"F161-absent"]);
    [ud setVolatileDomain:@{@"v": @1, @"w": @"x"} forName:@"F161Volatile"];
    NSArray *vk = [[[ud volatileDomainForName:@"F161Volatile"] allKeys] sortedArrayUsingSelector:@selector(compare:)];
    printf("volKeys=%s\n", [[vk componentsJoinedByString:@","] UTF8String]);
    NSMutableArray *rk = [NSMutableArray array];
    for (NSString *k in [[ud volatileDomainForName:NSRegistrationDomain] allKeys])
        if ([k hasPrefix:@"F161"]) [rk addObject:k];
    printf("regKeys=%s regI=%s\n", [[[rk sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String],
           [[[[ud volatileDomainForName:NSRegistrationDomain] objectForKey:@"F161i"] description] UTF8String]);
    [ud removeVolatileDomainForName:@"F161Volatile"];
    printf("volGone=%d\n", [ud objectForKey:@"w"] == nil);
}

/* ---------- NSScanner ---------- */
static void c_scan1(void) {
    NSScanner *s = [NSScanner scannerWithString:@"  42 -7 3.5 0x1F hello world 2024-12-16 tail"];
    NSInteger i = 0; int i32 = 0; long long ll = 0; unsigned long long ull = 0; double d = 0; unsigned int hx = 0; NSString *str = nil;
    printf("int1=%d v=%ld loc=%lu\n", [s scanInteger:&i], (long)i, (unsigned long)[s scanLocation]);
    printf("int2=%d v=%ld\n", [s scanInteger:&i], (long)i);
    printf("dbl=%d v=%g\n", [s scanDouble:&d], d);
    printf("hex=%d v=%u\n", [s scanHexInt:&hx], hx);
    printf("str=%d v=%s\n", [s scanString:@"hello" intoString:&str], [str UTF8String]);
    printf("upTo=%d v=[%s]\n", [s scanUpToString:@"2024" intoString:&str], [str UTF8String]);
    printf("str2=%d v=%s\n", [s scanString:@"2024" intoString:&str], [str UTF8String]);
    printf("int3=%d v=%d\n", [s scanInt:&i32], i32);
    printf("rest=%d v=[%s]\n", [s scanUpToString:@"tail" intoString:&str], [str UTF8String]);
    printf("end=%d\n", [s isAtEnd]);
    [s setScanLocation:0];
    NSCharacterSet *digits = [NSCharacterSet decimalDigitCharacterSet];
    printf("chars=%d v=%s\n", [s scanCharactersFromSet:digits intoString:&str], [str UTF8String]);
    printf("upToSet=%d v=[%s]\n", [s scanUpToCharactersFromSet:digits intoString:&str], [str UTF8String]);
    NSScanner *cs = [NSScanner scannerWithString:@"Hello World"];
    [cs setCaseSensitive:NO];
    printf("ci=%d v=%s\n", [cs scanString:@"hello" intoString:&str], [str UTF8String]);
    NSScanner *t = [NSScanner scannerWithString:@"abc123"];
    printf("atEnd0=%d ", [t isAtEnd]);
    [t scanUpToCharactersFromSet:digits intoString:NULL];
    printf("atEnd1=%d\n", [t isAtEnd]);
    NSScanner *u = [NSScanner scannerWithString:@"0x10 -5 999999999999999999999"];
    printf("hxll=%d v=%llx\n", [u scanHexLongLong:&ull], ull);
    printf("llneg=%d v=%lld\n", [u scanLongLong:&ll], ll);
    printf("llOver=%d v=%lld\n", [u scanLongLong:&ll], ll);
}

/* ---------- NSRegularExpression ---------- */
static void c_regex1(void) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"([a-z]+)-(\\d+)" options:0 error:&e];
    NSString *s = @"ab-12 cd-345 xx";
    printf("n=%lu\n", (unsigned long)[re numberOfMatchesInString:s options:0 range:NSMakeRange(0, [s length])]);
    NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
    for (NSTextCheckingResult *m in ms) {
        printf("m {%lu,%lu} g1={%lu,%lu} g2={%lu,%lu}\n",
               (unsigned long)[m range].location, (unsigned long)[m range].length,
               (unsigned long)[m rangeAtIndex:1].location, (unsigned long)[m rangeAtIndex:1].length,
               (unsigned long)[m rangeAtIndex:2].location, (unsigned long)[m rangeAtIndex:2].length);
    }
    R("first", [[re firstMatchInString:s options:0 range:NSMakeRange(0, [s length])] range]);
    R("rangeFirst", [re rangeOfFirstMatchInString:s options:0 range:NSMakeRange(0, [s length])]);
    R("rangeLimited", [re rangeOfFirstMatchInString:s options:0 range:NSMakeRange(7, 6)]);
    S("repl", [re stringByReplacingMatchesInString:s options:0 range:NSMakeRange(0, [s length]) withTemplate:@"$2:$1"]);
    NSRegularExpression *ci = [NSRegularExpression regularExpressionWithPattern:@"HELLO" options:NSRegularExpressionCaseInsensitive error:NULL];
    printf("ci=%lu\n", (unsigned long)[ci numberOfMatchesInString:@"hello Hello" options:0 range:NSMakeRange(0, 11)]);
    NSRegularExpression *dot = [NSRegularExpression regularExpressionWithPattern:@"a.c" options:NSRegularExpressionDotMatchesLineSeparators error:NULL];
    printf("dot=%lu\n", (unsigned long)[dot numberOfMatchesInString:@"a\nc" options:0 range:NSMakeRange(0, 3)]);
    NSRegularExpression *anch = [NSRegularExpression regularExpressionWithPattern:@"b" options:NSRegularExpressionAnchorsMatchLines error:NULL];
    printf("anch=%lu\n", (unsigned long)[anch numberOfMatchesInString:@"a\nb\nb" options:0 range:NSMakeRange(0, 5)]);
    NSRegularExpression *empty = [NSRegularExpression regularExpressionWithPattern:@"" options:0 error:NULL];
    printf("empty=%lu\n", (unsigned long)[empty numberOfMatchesInString:@"abc" options:0 range:NSMakeRange(0, 3)]);
    S("escPat", [NSRegularExpression escapedPatternForString:@"a.b*c?{1}("]);
    S("escTpl", [NSRegularExpression escapedTemplateForString:@"$1 x\\y"]);
    NSRegularExpression *bad = [NSRegularExpression regularExpressionWithPattern:@"([" options:0 error:&e];
    printf("bad=%d ", bad == nil); errLine("badErr", e); e = nil;
    NSRegularExpression *uni = [NSRegularExpression regularExpressionWithPattern:@"\\p{L}+" options:0 error:&e];
    NSArray *um = [uni matchesInString:@"héllo wörld" options:0 range:NSMakeRange(0, 11)];
    printf("uni=%lu first=%s\n", (unsigned long)[um count], [[@"héllo wörld" substringWithRange:[[um objectAtIndex:0] range]] UTF8String]);
    __block int count = 0;
    [re enumerateMatchesInString:s options:0 range:NSMakeRange(0, [s length]) usingBlock:^(NSTextCheckingResult *m, NSUInteger flags, BOOL *stop) {
        count++; if (count == 1) *stop = YES;
    }];
    printf("block=%d\n", count);
}

const Case cases[] = {
    {"fm1", c_fm1}, {"proc1", c_proc1}, {"thread1", c_thread1}, {"notif1", c_notif1},
    {"tz1", c_tz1}, {"url1", c_url1}, {"json1", c_json1}, {"defaults1", c_defaults1},
    {"scan1", c_scan1}, {"regex1", c_regex1},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    const char *caseName = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--case") == 0 && i + 1 < argc) caseName = argv[++i];
        else if (strcmp(argv[i], "-AppleLocale") == 0 && i + 1 < argc) g_locale = argv[++i];
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    if (caseName) { case_body(caseName); return 0; }
    for (int i = 0; cases[i].name; i++) run_case(argv[0], cases[i].name);
    return 0;
}
