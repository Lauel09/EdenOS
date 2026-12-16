/* SPDX-License-Identifier: MPL-2.0 */
/* F142 survey: broad Foundation differential probe. Every case runs in a
   forked child, so a crash or hang is reported instead of killing the run.
   Run on the host Mac and against the lane-built Foundation; outputs must
   match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F142Case;

@interface F148BadClass : NSObject
@end
@implementation F148BadClass
@end


static void run_case(const char *self, const char *name);

static void case_body(const char *name) {
    extern const F142Case f138_cases[];
    for (int i = 0; f138_cases[i].name; i++) {
        if (strcmp(f138_cases[i].name, name) == 0) {
            @autoreleasepool {
                @try { f138_cases[i].fn(); }
                @catch (NSException *e) {
                    printf("EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                }
                @catch (id e) { printf("EXC other\n"); }
            }
            return;
        }
    }
}

static const char *g_locale = NULL;

static void run_case(const char *self, const char *name) {
    char path[] = "/tmp/F148-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1);
        close(fd);
        alarm(10);
        if (g_locale)
            execl(self, self, "-AppleLocale", g_locale, "--case", name, (char *)NULL);
        else
            execl(self, self, "--case", name, (char *)NULL);
        _exit(127);
    }
    close(fd);
    int status = 0;
    waitpid(pid, &status, 0);
    static char buf[131072];
    size_t total = 0;
    FILE *f = fopen(path, "r");
    if (f) {
        total = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
    }
    unlink(path);
    buf[total] = 0;
    for (size_t i = 0; i + 2 < total; i++) {
        if (buf[i] == '0' && buf[i + 1] == 'x') {
            size_t j = i + 2;
            while (j < total && ((buf[j] >= '0' && buf[j] <= '9') ||
                   (buf[j] >= 'a' && buf[j] <= 'f') || (buf[j] >= 'A' && buf[j] <= 'F'))) j++;
            if (j > i + 2) {
                buf[i + 2] = 'P';
                memmove(buf + i + 3, buf + j, total - j);
                total -= j - (i + 3);
                i += 2;
            }
        }
    }
    buf[total] = 0;
    printf("== %s\n", name);
    if (total) fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name,
               WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static NSString *joined(NSArray *a, NSString *sep) { return [a componentsJoinedByString:sep]; }
static NSString *sortedJoined(NSSet *s) {
    return joined([[s allObjects] sortedArrayUsingSelector:@selector(compare:)], @",");
}

/* ---------- NSString ---------- */
static void c_str_format(void) {
    NSString *s = [NSString stringWithFormat:@"%@|%d|%05d|%.2f|%C|%s|%%|%ld",
                   @"x", -42, 42, 3.14159, (unichar)0x00e9, "ab", (long)-7];
    printf("fmt=[%s]\n", [s UTF8String]);
}
static void c_str_range(void) {
    NSString *s = @"Hello World hello";
    NSRange r = [s rangeOfString:@"hello" options:NSCaseInsensitiveSearch];
    printf("ci=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfString:@"l" options:NSBackwardsSearch];
    printf("bw=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfString:@"hello" options:0 range:NSMakeRange(0, 5)];
    printf("miss=%d\n", r.location == NSNotFound);
    r = [s rangeOfString:@""];
    printf("empty=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
}
static void c_str_sub(void) {
    NSString *s = @"abcdef";
    printf("sub=[%s][%s][%s] ch=%C\n", [[s substringWithRange:NSMakeRange(1, 3)] UTF8String],
           [[s substringFromIndex:4] UTF8String], [[s substringToIndex:2] UTF8String],
           [s characterAtIndex:5]);
}
static void c_str_components(void) {
    NSArray *a = [@"a,,b," componentsSeparatedByString:@","];
    printf("n=%lu [%s] join=[%s]\n", (unsigned long)[a count], [joined(a, @"|") UTF8String],
           [joined(a, @"+") UTF8String]);
    a = [@"x" componentsSeparatedByString:@","];
    printf("n=%lu first=[%s]\n", (unsigned long)[a count], [[a objectAtIndex:0] UTF8String]);
}
static void c_str_replace(void) {
    NSString *s = @"abcabc";
    printf("rep=[%s]\n", [[s stringByReplacingOccurrencesOfString:@"b" withString:@"XY"] UTF8String]);
    printf("repopt=[%s]\n", [[s stringByReplacingOccurrencesOfString:@"B" withString:@"z"
        options:NSCaseInsensitiveSearch range:NSMakeRange(0, 3)] UTF8String]);
    printf("trim=[%s]\n", [[@"  \t hi \n " stringByTrimmingCharactersInSet:
        [NSCharacterSet whitespaceAndNewlineCharacterSet]] UTF8String]);
}
static void c_str_compare(void) {
    NSArray *a = [NSArray arrayWithObjects:@"a10", @"a2", @"A2", @"a1", nil];
    printf("sort=[%s]\n", [joined([a sortedArrayUsingSelector:@selector(compare:)], @",") UTF8String]);
    printf("ci=[%s]\n", [joined([a sortedArrayUsingSelector:@selector(caseInsensitiveCompare:)], @",") UTF8String]);
    printf("num=%ld\n", (long)[@"a10" compare:@"a2" options:NSNumericSearch]);
    printf("lit=%ld\n", (long)[@"a10" compare:@"a2"]);
}
static void c_str_unicode(void) {
    NSString *e = @"\u00e9";
    NSString *d = @"e\u0301";
    printf("e len=%lu u8=%lu ch=%04x\n", (unsigned long)[e length],
           (unsigned long)[[e dataUsingEncoding:NSUTF8StringEncoding] length],
           (unsigned)[e characterAtIndex:0]);
    printf("d len=%lu eq=%d\n", (unsigned long)[d length], (int)[e isEqualToString:d]);
    NSString *emoji = @"\U0001F600";
    printf("emoji len=%lu u8=%lu\n", (unsigned long)[emoji length],
           (unsigned long)[[emoji dataUsingEncoding:NSUTF8StringEncoding] length]);
    NSData *u8 = [@"h\u00e9" dataUsingEncoding:NSUTF8StringEncoding];
    NSString *back = [[NSString alloc] initWithData:u8 encoding:NSUTF8StringEncoding];
    printf("round=[%s] %d\n", [back UTF8String], (int)[back isEqualToString:@"h\u00e9"]);
    printf("bad=%d\n", [[[NSString alloc] initWithData:[NSData dataWithBytes:"\xff\xfe" length:2]
        encoding:NSUTF8StringEncoding] autorelease] == nil);
}
static void c_str_paths(void) {
    NSString *p = @"/a/b/c.txt";
    printf("last=[%s] ext=[%s] del=[%s] delext=[%s]\n", [[p lastPathComponent] UTF8String],
           [[p pathExtension] UTF8String], [[p stringByDeletingLastPathComponent] UTF8String],
           [[p stringByDeletingPathExtension] UTF8String]);
    printf("app=[%s]\n", [[@"/a" stringByAppendingPathComponent:@"b/../c"] UTF8String]);
    printf("std=[%s]\n", [[@"/a/./b//c/../d" stringByStandardizingPath] UTF8String]);
    printf("abs=%d,%d\n", (int)[p isAbsolutePath], (int)[@"rel/x" isAbsolutePath]);
}
static void c_str_values(void) {
    printf("int=%d dbl=%g bool=%d,%d,%d ll=%lld\n", [@"  -42x" intValue], [@"3.5e2" doubleValue],
           [@"YES" boolValue], [@"true" boolValue], [@"2" boolValue],
           [@"9223372036854775807" longLongValue]);
}
static void c_str_case(void) {
    printf("cap=[%s] low=[%s] up=[%s]\n", [[@"hello wORLD" capitalizedString] UTF8String],
           [[@"École X" lowercaseString] UTF8String], [[@"école x" uppercaseString] UTF8String]);
}

/* ---------- NSArray / NSDictionary / NSSet ---------- */
static void c_arr_basic(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, nil];
    printf("n=%lu f=%s l=%s has=%d idx=%lu miss=%d\n", (unsigned long)[a count],
           [[a firstObject] description] ? [[[a firstObject] description] UTF8String] : "-",
           [[[a lastObject] description] UTF8String], (int)[a containsObject:@2],
           (unsigned long)[a indexOfObject:@3], (int)([a indexOfObject:@9] == NSNotFound));
    NSMutableArray *m = [NSMutableArray arrayWithArray:a];
    [m addObject:@4];
    [m insertObject:@0 atIndex:0];
    [m removeObjectAtIndex:2];
    [m replaceObjectAtIndex:1 withObject:@9];
    [m exchangeObjectAtIndex:0 withObjectAtIndex:3];
    [m removeLastObject];
    printf("m=[%s]\n", [joined(m, @",") UTF8String]);
}
static void c_arr_sort(void) {
    NSArray *a = [NSArray arrayWithObjects:@"bb", @"a", @"ccc", @"dd", nil];
    printf("sel=[%s]\n", [joined([a sortedArrayUsingSelector:@selector(compare:)], @",") UTF8String]);
    NSArray *c = [a sortedArrayUsingComparator:^NSComparisonResult(id x, id y) {
        NSUInteger lx = [x length], ly = [y length];
        if (lx != ly) return lx < ly ? NSOrderedAscending : NSOrderedDescending;
        return [x compare:y];
    }];
    printf("cmp=[%s]\n", [joined(c, @",") UTF8String]);
    NSArray *dicts = [NSArray arrayWithObjects:
        [NSDictionary dictionaryWithObjectsAndKeys:@"b", @"name", @2, @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"a", @"name", @2, @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"c", @"name", @1, @"age", nil], nil];
    NSArray *ds = [NSArray arrayWithObjects:
        [NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES],
        [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:NO], nil];
    NSMutableArray *names = [NSMutableArray array];
    for (NSDictionary *d in [dicts sortedArrayUsingDescriptors:ds])
        [names addObject:[d objectForKey:@"name"]];
    printf("desc=[%s]\n", [joined(names, @",") UTF8String]);
}
static void c_arr_filter(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, @5, nil];
    NSIndexSet *ix = [a indexesOfObjectsPassingTest:^BOOL(id o, NSUInteger i, BOOL *stop) {
        return ([o intValue] % 2) == 0;
    }];
    printf("ix=%lu,%lu n=%lu\n", (unsigned long)[ix firstIndex],
           (unsigned long)[ix lastIndex], (unsigned long)[ix count]);
    NSArray *f = [a filteredArrayUsingPredicate:
        [NSPredicate predicateWithFormat:@"self > 2"]];
    printf("f=[%s]\n", [joined(f, @",") UTF8String]);
    NSArray *rev = [[a reverseObjectEnumerator] allObjects];
    printf("rev=[%s]\n", [joined(rev, @",") UTF8String]);
}
static void c_arr_desc(void) {
    NSArray *a = [NSArray arrayWithObjects:@"a", @2, [NSNull null], nil];
    printf("desc=%s\n", [[a description] UTF8String]);
    printf("single=%s\n", [[[NSArray arrayWithObject:@7] description] UTF8String]);
    printf("empty=%s\n", [[[NSArray array] description] UTF8String]);
}
static void c_dict_basic(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"v1", @"k1", @"v2", @"k2", @"v3", @"k3", nil];
    printf("n=%lu v=%s miss=%d\n", (unsigned long)[d count],
           [[d objectForKey:@"k2"] UTF8String], (int)([d objectForKey:@"zz"] == nil));
    printf("keys=[%s]\n", [joined([[d allKeys] sortedArrayUsingSelector:@selector(compare:)], @",") UTF8String]);
    printf("byval=[%s]\n", [joined([d keysSortedByValueUsingSelector:@selector(compare:)], @",") UTF8String]);
}
static void c_dict_mut(void) {
    NSMutableDictionary *m = [NSMutableDictionary dictionary];
    [m setObject:@"a" forKey:@"x"];
    [m setValue:@"b" forKey:@"y"];
    [m addEntriesFromDictionary:[NSDictionary dictionaryWithObject:@"c" forKey:@"z"]];
    printf("n=%lu x=%s y=%s\n", (unsigned long)[m count], [[m objectForKey:@"x"] UTF8String],
           [[m valueForKey:@"y"] UTF8String]);
    [m removeObjectForKey:@"x"];
    [m removeObjectsForKeys:[NSArray arrayWithObject:@"z"]];
    printf("n=%lu keys=[%s]\n", (unsigned long)[m count],
           [joined([[m allKeys] sortedArrayUsingSelector:@selector(compare:)], @",") UTF8String]);
}
static void c_dict_dup(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"first", @"k", @"second", @"k", nil];
    printf("dup=%s n=%lu\n", [[d objectForKey:@"k"] UTF8String], (unsigned long)[d count]);
    id keys[3] = { @"a", @"b", @"a" };
    id vals[3] = { @1, @2, @3 };
    NSDictionary *d2 = [NSDictionary dictionaryWithObjects:vals forKeys:keys count:3];
    NSString *dup2 = [[d2 objectForKey:@"a"] description];
    printf("dup2=%s n=%lu\n", dup2 ? [dup2 UTF8String] : "-", (unsigned long)[d2 count]);
}
static void c_dict_block(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"1", @"a", @"2", @"b", @"3", @"c", nil];
    NSMutableString *s = [NSMutableString string];
    [d enumerateKeysAndObjectsUsingBlock:^(id k, id v, BOOL *stop) {
        [s appendFormat:@"%@=%@;", k, v];
    }];
    NSArray *parts = [[s substringToIndex:[s length] - 1] componentsSeparatedByString:@";"];
    printf("enum=[%s]\n", [joined([parts sortedArrayUsingSelector:@selector(compare:)], @",") UTF8String]);
}
static void c_set_basic(void) {
    NSSet *s = [NSSet setWithObjects:@1, @2, @2, @3, nil];
    printf("n=%lu member=%s has=%d\n", (unsigned long)[s count], [[[s member:@2] description] UTF8String],
           (int)[s containsObject:@9]);
    printf("all=[%s]\n", [sortedJoined(s) UTF8String]);
    NSMutableSet *m = [NSMutableSet setWithSet:s];
    [m addObject:@4];
    [m unionSet:[NSSet setWithObject:@5]];
    [m intersectSet:[NSSet setWithObjects:@2, @4, @5, nil]];
    printf("m=[%s]\n", [sortedJoined(m) UTF8String]);
    [m minusSet:[NSSet setWithObject:@4]];
    printf("sub=%d eq=%d n=%lu\n", (int)[m isSubsetOfSet:s], (int)[m isEqualToSet:[NSSet setWithObjects:@2, @5, nil]],
           (unsigned long)[m count]);
}
static void c_counted_set(void) {
    NSCountedSet *c = [NSCountedSet set];
    [c addObject:@1]; [c addObject:@1]; [c addObject:@1]; [c addObject:@2];
    printf("c1=%lu c2=%lu n=%lu all=[%s]\n", (unsigned long)[c countForObject:@1],
           (unsigned long)[c countForObject:@2], (unsigned long)[c count],
           [sortedJoined(c) UTF8String]);
    [c removeObject:@1];
    printf("after c1=%lu\n", (unsigned long)[c countForObject:@1]);
}
static void c_ordered_set(void) {
    NSOrderedSet *o = [NSOrderedSet orderedSetWithArray:
        [NSArray arrayWithObjects:@"a", @"b", @"a", @"c", nil]];
    printf("n=%lu arr=[%s] idx=%lu last=%lu set=[%s]\n", (unsigned long)[o count],
           [joined([o array], @",") UTF8String], (unsigned long)[o indexOfObject:@"b"],
           (unsigned long)[o indexOfObject:@"c"], [sortedJoined([o set]) UTF8String]);
    printf("first=%s last=%s\n", [[[o firstObject] description] UTF8String], [[[o lastObject] description] UTF8String]);
}

/* ---------- NSNumber / NSData ---------- */
static void c_num_basic(void) {
    NSNumber *n = [NSNumber numberWithInt:42];
    printf("i=%d s=%s desc=%s\n", [n intValue], [[n stringValue] UTF8String],
           [[n description] UTF8String]);
    printf("neg=%u dbl=%g bool=%d ch=%d\n", [[NSNumber numberWithInt:-7] unsignedIntValue],
           [[NSNumber numberWithDouble:3.5] doubleValue], [[NSNumber numberWithBool:YES] boolValue],
           (int)[[NSNumber numberWithChar:200] charValue]);
    printf("bools=%s,%s\n", [[[NSNumber numberWithBool:YES] stringValue] UTF8String],
           [[[NSNumber numberWithBool:NO] description] UTF8String]);
}
static void c_num_equal(void) {
    printf("eq=%d,%d cmp=%ld\n", (int)[@1 isEqual:@1.0], (int)[@YES isEqual:@1],
           (long)[@2.5 compare:@2]);
    printf("same=%d\n", (int)[@2.5 isEqualToNumber:[NSNumber numberWithDouble:2.5]]);
    printf("edge=%d,%d\n", (int)[@0 isEqual:@NO], (int)[@1 isEqual:@YES]);
}
static void c_data_basic(void) {
    NSData *d = [NSData dataWithBytes:"hello world" length:11];
    printf("n=%lu eq=%d\n", (unsigned long)[d length],
           (int)[d isEqualToData:[NSData dataWithBytes:"hello world" length:11]]);
    NSData *sub = [d subdataWithRange:NSMakeRange(6, 5)];
    printf("sub=[%s]\n", [[[NSString alloc] initWithData:sub encoding:NSUTF8StringEncoding] UTF8String]);
    unsigned char b[4] = {0};
    [[d subdataWithRange:NSMakeRange(1, 4)] getBytes:b length:4];
    printf("bytes=%02x%02x%02x%02x\n", b[0], b[1], b[2], b[3]);
}
static void c_data_mut(void) {
    NSMutableData *m = [NSMutableData dataWithBytes:"abc" length:3];
    [m appendBytes:"de" length:2];
    [m replaceBytesInRange:NSMakeRange(1, 2) withBytes:"XY"];
    printf("[%s] n=%lu\n", (const char *)[m bytes], (unsigned long)[m length]);
    [m setLength:2];
    printf("trim=[%s]\n", (const char *)[m bytes]);
}
static void c_data_b64(void) {
    NSArray *in = [NSArray arrayWithObjects:@"", @"a", @"ab", @"abc", @"hello", nil];
    NSMutableString *s = [NSMutableString string];
    for (NSString *x in in) {
        NSData *d = [x dataUsingEncoding:NSUTF8StringEncoding];
        [s appendFormat:@"%s,", [[d base64EncodedStringWithOptions:0] UTF8String]];
    }
    printf("enc=%s\n", [s UTF8String]);
    NSData *d = [@"hello" dataUsingEncoding:NSUTF8StringEncoding];
    NSString *b64 = [d base64EncodedStringWithOptions:0];
    NSData *back = [[[NSData alloc] initWithBase64EncodedString:b64 options:0] autorelease];
    printf("rt=%s %d\n", [[[NSString alloc] initWithData:back encoding:NSUTF8StringEncoding] UTF8String],
           (int)[back isEqualToData:d]);
    printf("bad=%d\n", [[[NSData alloc] initWithBase64EncodedString:@"!!!!" options:0] autorelease] == nil);
}

/* ---------- NSDate / NSCalendar ---------- */
static void c_date_basic(void) {
    setenv("TZ", "UTC", 1);
    tzset();
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1000000000];
    printf("ti=%.0f ref=%.0f\n", [d timeIntervalSince1970],
           [d timeIntervalSinceReferenceDate]);
    printf("desc=%s\n", [[d description] UTF8String]);
    printf("now=%d\n", (int)([[NSDate date] timeIntervalSince1970] > 0));
}
static void c_date_compare(void) {
    NSDate *a = [NSDate dateWithTimeIntervalSince1970:100];
    NSDate *b = [NSDate dateWithTimeIntervalSince1970:200];
    printf("cmp=%ld earlier=%d later=%d eq=%d delta=%.0f\n", (long)[a compare:b],
           (int)([a earlierDate:b] == a), (int)([a laterDate:b] == b),
           (int)[a isEqualToDate:[NSDate dateWithTimeIntervalSince1970:100]],
           [b timeIntervalSinceDate:a]);
}
static void c_calendar(void) {
    setenv("TZ", "UTC", 1);
    tzset();
    NSCalendar *cal = [[[NSCalendar alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1000000000];
    NSDateComponents *c = [cal components:NSYearCalendarUnit | NSMonthCalendarUnit |
        NSDayCalendarUnit | NSHourCalendarUnit | NSMinuteCalendarUnit | NSWeekdayCalendarUnit
        fromDate:d];
    printf("y=%ld m=%ld d=%ld h=%ld mi=%ld wd=%ld\n", (long)[c year], (long)[c month],
           (long)[c day], (long)[c hour], (long)[c minute], (long)[c weekday]);
    NSDate *back = [cal dateFromComponents:c];
    printf("back=%.0f\n", [back timeIntervalSince1970]);
}

/* ---------- NSURL ---------- */
static void c_url_basic(void) {
    NSURL *u = [NSURL URLWithString:@"https://user@example.com:8080/a/b%20c?q=1#frag"];
    printf("abs=%s scheme=%s host=%s port=%d\n", [[u absoluteString] UTF8String],
           [[u scheme] UTF8String], [[u host] UTF8String], [[u port] intValue]);
    printf("path=%s q=%s f=%s last=%s ext=%s\n", [[u path] UTF8String],
           [[u query] UTF8String], [[u fragment] UTF8String],
           [[u lastPathComponent] UTF8String], [[u pathExtension] UTF8String]);
    printf("user=%s\n", [[u user] UTF8String]);
}
static void c_url_file(void) {
    NSURL *u = [NSURL fileURLWithPath:@"/tmp/a b/c.txt"];
    printf("file=%d path=%s abs=%s\n", (int)[u isFileURL], [[u path] UTF8String],
           [[u absoluteString] UTF8String]);
    NSURL *a = [u URLByAppendingPathComponent:@"d e"];
    printf("app=%s last=%s\n", [[a path] UTF8String], [[a lastPathComponent] UTF8String]);
    printf("del=%s\n", [[[a URLByDeletingLastPathComponent] path] UTF8String]);
}
static void c_url_bad(void) {
    printf("space=%d empty=%d pct=%s\n", (int)([NSURL URLWithString:@"not a url"] == nil),
           (int)([NSURL URLWithString:@""] == nil),
           [[[NSURL URLWithString:@"http://x/%zz"] absoluteString] UTF8String]);
}

/* ---------- files ---------- */
static void c_file_basic(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *root = @"/tmp/f138probe";
    NSError *e = nil;
    [fm removeItemAtPath:root error:NULL];
    BOOL ok = [fm createDirectoryAtPath:[root stringByAppendingPathComponent:@"sub"]
           withIntermediateDirectories:YES attributes:nil error:&e];
    printf("mkdir=%d\n", (int)ok);
    ok = [[@"hello" dataUsingEncoding:NSUTF8StringEncoding]
          writeToFile:[root stringByAppendingPathComponent:@"a.txt"] atomically:NO];
    printf("write=%d\n", (int)ok);
    NSArray *names = [[fm contentsOfDirectoryAtPath:root error:&e]
                      sortedArrayUsingSelector:@selector(compare:)];
    printf("names=[%s]\n", [joined(names, @",") UTF8String]);
    NSDictionary *attrs = [fm attributesOfItemAtPath:[root stringByAppendingPathComponent:@"a.txt"] error:&e];
    printf("size=%lld type=%s\n", [[attrs objectForKey:NSFileSize] longLongValue],
           [[attrs objectForKey:NSFileType] UTF8String]);
    BOOL isDir = NO;
    printf("exists=%d dir=%d\n", (int)[fm fileExistsAtPath:root isDirectory:&isDir], (int)isDir);
    NSString *copy = [root stringByAppendingPathComponent:@"b.txt"];
    printf("copy=%d move=%d\n", (int)[fm copyItemAtPath:[root stringByAppendingPathComponent:@"a.txt"]
        toPath:copy error:&e], (int)[fm moveItemAtPath:copy
        toPath:[root stringByAppendingPathComponent:@"c.txt"] error:&e]);
    NSData *back = [NSData dataWithContentsOfFile:[root stringByAppendingPathComponent:@"c.txt"]];
    printf("read=[%s]\n", [[[NSString alloc] initWithData:back encoding:NSUTF8StringEncoding] UTF8String]);
    printf("rm=%d\n", (int)[fm removeItemAtPath:root error:&e]);
    printf("gone=%d\n", (int)![fm fileExistsAtPath:root]);
}
static void c_file_handle(void) {
    NSString *p = @"/tmp/f138handle.txt";
    NSError *e = nil;
    [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
    [[NSFileManager defaultManager] createFileAtPath:p contents:[NSData data] attributes:nil];
    NSFileHandle *w = [NSFileHandle fileHandleForWritingAtPath:p];
    [w writeData:[@"abcdef" dataUsingEncoding:NSUTF8StringEncoding]];
    [w seekToFileOffset:2];
    [w writeData:[@"XY" dataUsingEncoding:NSUTF8StringEncoding]];
    [w closeFile];
    NSFileHandle *r = [NSFileHandle fileHandleForReadingAtPath:p];
    printf("all=[%s]\n", [[[NSString alloc] initWithData:[r readDataToEndOfFile]
        encoding:NSUTF8StringEncoding] UTF8String]);
    [r closeFile];
    r = [NSFileHandle fileHandleForReadingAtPath:p];
    [r seekToFileOffset:1];
    printf("part=[%s]\n", [[[NSString alloc] initWithData:[r readDataOfLength:3]
        encoding:NSUTF8StringEncoding] UTF8String]);
    [r closeFile];
    [[NSFileManager defaultManager] removeItemAtPath:p error:&e];
}
static void c_pipe(void) {
    NSPipe *p = [NSPipe pipe];
    [[p fileHandleForWriting] writeData:[@"ping" dataUsingEncoding:NSUTF8StringEncoding]];
    NSData *d = [[p fileHandleForReading] readDataOfLength:4];
    printf("pipe=[%s]\n", [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] UTF8String]);
}

/* ---------- JSON / plist ---------- */
static void c_json_parse(void) {
    NSData *d = [@"{\"a\":[1,2.5,true,null,\"x\\ny\"],\"b\":{}}" dataUsingEncoding:NSUTF8StringEncoding];
    NSError *e = nil;
    NSDictionary *o = [NSJSONSerialization JSONObjectWithData:d options:0 error:&e];
    printf("e=%d n=%lu b=%lu\n", (int)(e == nil), (unsigned long)[o count],
           (unsigned long)[[o objectForKey:@"b"] count]);
    NSArray *a = [o objectForKey:@"a"];
    printf("types=%s,%s,%s,%s,%s\n",
           [[[a objectAtIndex:0] description] UTF8String],
           [[[a objectAtIndex:1] description] UTF8String],
           [[[a objectAtIndex:2] description] UTF8String],
           [[[a objectAtIndex:3] description] UTF8String],
           [[[a objectAtIndex:4] description] UTF8String]);
    printf("cls=%d,%d,%d\n", (int)[[a objectAtIndex:2] isKindOfClass:[NSNumber class]],
           (int)([a objectAtIndex:3] == [NSNull null]),
           (int)[[a objectAtIndex:4] isKindOfClass:[NSString class]]);
    id m = [NSJSONSerialization JSONObjectWithData:d options:NSJSONReadingMutableContainers error:NULL];
    printf("mut=%d,%d\n", (int)[m isKindOfClass:[NSMutableDictionary class]],
           (int)[[m objectForKey:@"a"] isKindOfClass:[NSMutableArray class]]);
}
static void c_json_invalid(void) {
    NSArray *bad = [NSArray arrayWithObjects:@"{\"a\":}", @"[1,]", @"", @"tru", nil];
    for (NSString *s in bad) {
        NSError *e = nil;
        id o = [NSJSONSerialization JSONObjectWithData:[s dataUsingEncoding:NSUTF8StringEncoding]
                 options:0 error:&e];
        printf("bad=[%s] o=%d dom=%s code=%ld\n", [s UTF8String], (int)(o == nil),
               [[e domain] UTF8String], (long)[e code]);
    }
    NSError *e = nil;
    id frag = [NSJSONSerialization JSONObjectWithData:[@"123" dataUsingEncoding:NSUTF8StringEncoding]
                options:0 error:&e];
    printf("frag0=%d code=%ld\n", (int)(frag == nil), (long)[e code]);
    frag = [NSJSONSerialization JSONObjectWithData:[@"123" dataUsingEncoding:NSUTF8StringEncoding]
            options:NSJSONReadingFragmentsAllowed error:&e];
    printf("frag1=%s e=%d\n", [[frag description] UTF8String], (int)(e == nil));
}
static void c_json_write(void) {
    NSDictionary *o = [NSDictionary dictionaryWithObject:
        [NSArray arrayWithObjects:@"v", @1, [NSNull null], nil] forKey:@"k"];
    NSError *e = nil;
    NSData *d = [NSJSONSerialization dataWithJSONObject:o
                 options:NSJSONWritingSortedKeys error:&e];
    printf("sorted=%s\n", [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] UTF8String]);
    d = [NSJSONSerialization dataWithJSONObject:[NSArray arrayWithObjects:@1, @"x", nil]
        options:NSJSONWritingPrettyPrinted error:&e];
    printf("pretty=%s\n", [[[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding]
        stringByReplacingOccurrencesOfString:@"\n" withString:@"\\n"] UTF8String]);
    d = [NSJSONSerialization dataWithJSONObject:[NSDictionary dictionaryWithObject:
        [[[F148BadClass alloc] init] autorelease]
        forKey:@"d"] options:0 error:&e];
    printf("badobj=%d dom=%s code=%ld\n", (int)(d == nil), [[e domain] UTF8String], (long)[e code]);
}
static void c_json_roundtrip(void) {
    NSString *src = @"{\"z\":1,\"a\":[true,false,null],\"m\":\"q\\\"w\"}";
    NSData *d = [src dataUsingEncoding:NSUTF8StringEncoding];
    id o = [NSJSONSerialization JSONObjectWithData:d options:0 error:NULL];
    NSData *w = [NSJSONSerialization dataWithJSONObject:o options:NSJSONWritingSortedKeys error:NULL];
    printf("rt=%s\n", [[[NSString alloc] initWithData:w encoding:NSUTF8StringEncoding] UTF8String]);
}
static void c_plist_xml(void) {
    NSString *xml = @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<plist version=\"1.0\"><dict><key>a</key><string>x</string>"
        "<key>b</key><integer>42</integer><key>c</key><array><true/><real>2.5</real></array>"
        "</dict></plist>";
    NSData *d = [xml dataUsingEncoding:NSUTF8StringEncoding];
    NSError *e = nil;
    NSPropertyListFormat fmt = 0;
    id pl = [NSPropertyListSerialization propertyListWithData:d options:0 format:&fmt error:&e];
    printf("fmt=%d e=%d a=%s b=%ld c=%lu\n", (int)fmt, (int)(e == nil),
           [[[pl objectForKey:@"a"] description] UTF8String],
           (long)[[pl objectForKey:@"b"] longValue],
           (unsigned long)[[pl objectForKey:@"c"] count]);
    printf("true=%d real=%.1f\n", (int)[[[pl objectForKey:@"c"] objectAtIndex:0] boolValue],
           [[[pl objectForKey:@"c"] objectAtIndex:1] doubleValue]);
}
static void c_plist_write(void) {
    NSDictionary *o = [NSDictionary dictionaryWithObjectsAndKeys:
        @"x", @"s", [NSNumber numberWithInt:7], @"n",
        [NSArray arrayWithObjects:[NSNumber numberWithBool:YES], [NSNumber numberWithDouble:1.5], nil], @"a", nil];
    NSError *e = nil;
    NSData *d = [NSPropertyListSerialization dataWithPropertyList:o
                 format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    printf("xml=%d e=%d head=%s\n", (int)(d != nil), (int)(e == nil),
           [[[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding]
              substringToIndex:38] UTF8String]);
    NSPropertyListFormat fmt = 0;
    id back = [NSPropertyListSerialization propertyListWithData:d options:0 format:&fmt error:&e];
    printf("back=%d fmt=%d eq=%d\n", (int)(back != nil), (int)fmt,
           (int)[back isEqualToDictionary:o]);
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:o
                   format:NSPropertyListBinaryFormat_v1_0 options:0 error:&e];
    id bb = [NSPropertyListSerialization propertyListWithData:bin options:0 format:&fmt error:&e];
    printf("bin=%d fmt=%d eq=%d magic=%c%c\n", (int)(bin != nil), (int)fmt,
           (int)[bb isEqualToDictionary:o], ((const char *)[bin bytes])[0],
           ((const char *)[bin bytes])[1]);
}
static void c_plist_invalid(void) {
    NSString *bad = @"<plist><dict><key>a</key></dict></plist>";
    NSError *e = nil;
    NSPropertyListFormat fmt = 0;
    id pl = [NSPropertyListSerialization propertyListWithData:
        [bad dataUsingEncoding:NSUTF8StringEncoding] options:0 format:&fmt error:&e];
    printf("bad=%d dom=%s code=%ld\n", (int)(pl == nil), [[e domain] UTF8String], (long)[e code]);
}

/* ---------- predicates / regex / descriptors ---------- */
static void c_pred_basic(void) {
    NSPredicate *p = [NSPredicate predicateWithFormat:@"age > 30 AND name BEGINSWITH 'A'"];
    NSDictionary *a = [NSDictionary dictionaryWithObjectsAndKeys:@35, @"age", @"Ann", @"name", nil];
    NSDictionary *b = [NSDictionary dictionaryWithObjectsAndKeys:@35, @"age", @"Bob", @"name", nil];
    NSDictionary *c = [NSDictionary dictionaryWithObjectsAndKeys:@20, @"age", @"Ann", @"name", nil];
    printf("%d%d%d fmt=%s\n", (int)[p evaluateWithObject:a], (int)[p evaluateWithObject:b],
           (int)[p evaluateWithObject:c], [[p predicateFormat] UTF8String]);
}
static void c_pred_ops(void) {
    NSArray *words = [NSArray arrayWithObjects:@"Apple", @"apricot", @"Banana", @"Cherry", nil];
    NSArray *fmts = [NSArray arrayWithObjects:
        @"SELF CONTAINS[cd] 'ap'", @"SELF BEGINSWITH 'A'", @"SELF IN {'Banana','Cherry'}",
        @"SELF LIKE '*an*'", @"SELF MATCHES 'A.*'", @"NOT (SELF CONTAINS 'a')",
        @"SELF == %@", nil];
    for (NSString *f in fmts) {
        NSPredicate *p = [f isEqualToString:@"SELF == %@"]
            ? [NSPredicate predicateWithFormat:f, @"Banana"] : [NSPredicate predicateWithFormat:f];
        printf("f=[%s] -> [%s]\n", [f UTF8String],
               [joined([words filteredArrayUsingPredicate:p], @",") UTF8String]);
    }
}
static void c_pred_block(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [o length] > 2;
    }];
    NSArray *a = [NSArray arrayWithObjects:@"ab", @"abc", @"abcd", nil];
    printf("block=[%s]\n", [joined([a filteredArrayUsingPredicate:p], @",") UTF8String]);
    printf("and=%d or=%d not=%d\n",
           (int)[[NSPredicate predicateWithFormat:@"SELF > 1 AND SELF < 4"] evaluateWithObject:@2],
           (int)[[NSPredicate predicateWithFormat:@"SELF > 5 OR SELF == 2"] evaluateWithObject:@2],
           (int)[[NSPredicate predicateWithFormat:@"NOT SELF == 2"] evaluateWithObject:@3]);
}
static void c_regex_basic(void) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"(a+)(b)?"
        options:0 error:&e];
    NSString *s = @"aab aa";
    NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
    printf("n=%lu e=%d\n", (unsigned long)[ms count], (int)(e == nil));
    NSTextCheckingResult *m = [ms objectAtIndex:0];
    printf("all=%lu,%lu g1=%lu,%lu g2=%d\n",
           (unsigned long)[m range].location, (unsigned long)[m range].length,
           (unsigned long)[m rangeAtIndex:1].location, (unsigned long)[m rangeAtIndex:1].length,
           (int)([m rangeAtIndex:2].location == NSNotFound));
    NSString *rep = [re replacementStringForResult:m inString:s offset:0 template:@"[$1]"];
    printf("rep=%s\n", [rep UTF8String]);
    printf("num=%lu\n", (unsigned long)[re numberOfMatchesInString:s options:0
        range:NSMakeRange(0, [s length])]);
    printf("first=%lu\n", (unsigned long)[[re firstMatchInString:s options:0
        range:NSMakeRange(0, [s length])] range].location);
}
static void c_regex_opts(void) {
    NSString *s = @"Ab\naB";
    NSRegularExpression *ci = [NSRegularExpression regularExpressionWithPattern:@"ab"
        options:NSRegularExpressionCaseInsensitive error:NULL];
    printf("ci=%lu\n", (unsigned long)[ci numberOfMatchesInString:s options:0
        range:NSMakeRange(0, [s length])]);
    NSRegularExpression *anch = [NSRegularExpression regularExpressionWithPattern:@"^a"
        options:NSRegularExpressionAnchorsMatchLines | NSRegularExpressionCaseInsensitive error:NULL];
    printf("anch=%lu\n", (unsigned long)[anch numberOfMatchesInString:s options:0
        range:NSMakeRange(0, [s length])]);
    NSRegularExpression *dot = [NSRegularExpression regularExpressionWithPattern:@"b.a"
        options:NSRegularExpressionDotMatchesLineSeparators | NSRegularExpressionCaseInsensitive error:NULL];
    printf("dot=%lu\n", (unsigned long)[dot numberOfMatchesInString:s options:0
        range:NSMakeRange(0, [s length])]);
    NSError *e = nil;
    NSRegularExpression *bad = [NSRegularExpression regularExpressionWithPattern:@"(" options:0 error:&e];
    printf("bad=%d dom=%s code=%ld\n", (int)(bad == nil), [[e domain] UTF8String], (long)[e code]);
}
static void c_sortdesc(void) {
    NSArray *people = [NSArray arrayWithObjects:
        [NSDictionary dictionaryWithObjectsAndKeys:@"Ann", @"name", @30, @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"Bob", @"name", @20, @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"Cid", @"name", @30, @"age", nil], nil];
    NSSortDescriptor *byAge = [[[NSSortDescriptor alloc] initWithKey:@"age" ascending:YES] autorelease];
    NSSortDescriptor *byName = [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:NO];
    NSMutableString *s = [NSMutableString string];
    for (NSDictionary *d in [people sortedArrayUsingDescriptors:
            [NSArray arrayWithObjects:byAge, byName, nil]])
        [s appendFormat:@"%@%d,", [d objectForKey:@"name"], [[d objectForKey:@"age"] intValue]];
    printf("sorted=%s\n", [s UTF8String]);
}

/* ---------- index sets / paths / values / scanners ---------- */
static void c_indexset(void) {
    NSMutableIndexSet *s = [NSMutableIndexSet indexSet];
    [s addIndex:3];
    [s addIndexesInRange:NSMakeRange(5, 3)];
    [s addIndex:6];
    printf("n=%lu first=%lu last=%lu has6=%d gt3=%lu\n", (unsigned long)[s count],
           (unsigned long)[s firstIndex], (unsigned long)[s lastIndex],
           (int)[s containsIndex:6], (unsigned long)[s indexGreaterThanIndex:3]);
    NSMutableString *e = [NSMutableString string];
    [s enumerateIndexesUsingBlock:^(NSUInteger i, BOOL *stop) { [e appendFormat:@"%lu,", (unsigned long)i]; }];
    printf("enum=%s\n", [e UTF8String]);
    printf("passtest=%lu\n", (unsigned long)[[s indexesInRange:NSMakeRange(0, 10) options:0
        passingTest:^BOOL(NSUInteger i, BOOL *stop) { return i % 2 == 1; }] count]);
    [s removeIndex:5];
    NSMutableIndexSet *t = [NSMutableIndexSet indexSet];
    [t addIndex:3];
    [t addIndexesInRange:NSMakeRange(6, 2)];
    printf("eq=%d has6=%d\n", (int)[s isEqualToIndexSet:t], (int)[s containsIndex:6]);
}
static void c_indexpath(void) {
    NSIndexPath *p = [NSIndexPath indexPathWithIndex:2];
    p = [p indexPathByAddingIndex:5];
    printf("len=%lu i0=%lu i1=%lu remove=%ld\n", (unsigned long)[p length],
           (unsigned long)[p indexAtPosition:0], (unsigned long)[p indexAtPosition:1],
           (long)[[p indexPathByRemovingLastIndex] indexAtPosition:0]);
}
static void c_value(void) {
    NSRange r = NSMakeRange(2, 3);
    NSValue *v = [NSValue valueWithRange:r];
    NSRange back = [v rangeValue];
    printf("range=%lu,%lu eq=%d typ=%s\n", (unsigned long)back.location,
           (unsigned long)back.length, (int)[v isEqualToValue:[NSValue valueWithRange:r]],
           [v objCType]);
    NSPoint pt = NSMakePoint(1.5, 2.5);
    NSValue *pv = [NSValue valueWithPoint:pt];
    NSPoint pb = [pv pointValue];
    printf("point=%.1f,%.1f\n", pb.x, pb.y);
    NSRect rect = NSMakeRect(1, 2, 3, 4);
    NSValue *rv = [NSValue valueWithRect:rect];
    NSRect rb;
    [rv getValue:&rb];
    printf("rect=%.0f,%.0f,%.0f,%.0f\n", rb.origin.x, rb.origin.y, rb.size.width, rb.size.height);
}
static void c_scanner(void) {
    NSScanner *sc = [NSScanner scannerWithString:@"42 3.5 0x1f rest tail"];
    int i = 0;
    double d = 0;
    unsigned h = 0;
    NSString *up = nil;
    printf("i=%d,%d d=%d,%g h=%d,%u\n", (int)[sc scanInt:&i], i, (int)[sc scanDouble:&d], d,
           (int)[sc scanHexInt:&h], h);
    printf("up=%d,[%s] ", (int)[sc scanUpToString:@"rest" intoString:&up], [up UTF8String]);
    printf("str=%d end=%d\n", (int)[sc scanString:@"rest" intoString:NULL], (int)[sc isAtEnd]);
    NSScanner *sc2 = [NSScanner scannerWithString:@"abc123def"];
    NSCharacterSet *letters = [NSCharacterSet letterCharacterSet];
    NSString *w = nil;
    [sc2 scanCharactersFromSet:letters intoString:&w];
    int n = 0;
    [sc2 scanInt:&n];
    printf("w=%s n=%d loc=%lu\n", [w UTF8String], n, (unsigned long)[sc2 scanLocation]);
}
static void c_charset(void) {
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    printf("ws=%d,%d,%d\n", (int)[ws characterIsMember:' '], (int)[ws characterIsMember:'\t'],
           (int)[ws characterIsMember:'x']);
    NSCharacterSet *l = [NSCharacterSet letterCharacterSet];
    printf("letter=%d,%d alnum=%d\n", (int)[l characterIsMember:'A'],
           (int)[l longCharacterIsMember:0x00e9],
           (int)[[NSCharacterSet alphanumericCharacterSet] characterIsMember:'7']);
    NSRange r = [@"  x" rangeOfCharacterFromSet:ws];
    printf("range=%lu,%lu inv=%d\n", (unsigned long)r.location, (unsigned long)r.length,
           (int)[[ws invertedSet] characterIsMember:'x']);
}

/* ---------- notifications / KVC / KVO ---------- */
static void c_notif_basic(void) {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    NSNotification *n = [NSNotification notificationWithName:@"X" object:@"o"
        userInfo:[NSDictionary dictionaryWithObject:@"b" forKey:@"a"]];
    printf("name=%s obj=%s a=%s desc=%s\n", [[n name] UTF8String], [[n object] UTF8String],
           [[[n userInfo] objectForKey:@"a"] UTF8String], [[n description] UTF8String]);
    __block int hits = 0;
    id obs = [nc addObserverForName:@"F142N" object:nil queue:nil usingBlock:^(NSNotification *nn) {
        hits++;
        printf("blk user=%s\n", [[[nn userInfo] objectForKey:@"k"] UTF8String]);
    }];
    [nc postNotificationName:@"F142N" object:@"obj"
        userInfo:[NSDictionary dictionaryWithObject:@"v" forKey:@"k"]];
    [nc removeObserver:obs];
    [nc postNotificationName:@"F142N" object:nil];
    printf("hits=%d\n", hits);
}
static void c_kvc_basic(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObject:
        [NSDictionary dictionaryWithObject:@3 forKey:@"b"] forKey:@"a"];
    printf("path=%s length=%s missing=%s\n", [[[d valueForKeyPath:@"a.b"] description] UTF8String],
           [[[@"abc" valueForKey:@"length"] description] UTF8String],
           [[d valueForKey:@"zz"] description] ? "?" : "nil");
    NSArray *nums = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("count=%s sum=%s avg=%s max=%s min=%s\n",
           [[[nums valueForKeyPath:@"@count"] description] UTF8String],
           [[[nums valueForKeyPath:@"@sum.self"] description] UTF8String],
           [[[nums valueForKeyPath:@"@avg.self"] description] UTF8String],
           [[[nums valueForKeyPath:@"@max.self"] description] UTF8String],
           [[[nums valueForKeyPath:@"@min.self"] description] UTF8String]);
    printf("distinct=%s\n", [[[[NSArray arrayWithObjects:@1, @2, @1, @3, nil]
        valueForKeyPath:@"@distinctUnionOfObjects.self"] sortedArrayUsingSelector:@selector(compare:)] description].UTF8String);
}
static void c_kvc_union(void) {
    NSArray *arrs = [NSArray arrayWithObjects:
        [NSArray arrayWithObjects:@1, @2, nil],
        [NSArray arrayWithObjects:@2, @3, nil], nil];
    printf("uobj=%s\n", [[[NSArray arrayWithObjects:@1, @2, @1, @3, nil]
        valueForKeyPath:@"@unionOfObjects.self"] description].UTF8String);
    printf("uarr=%s\n", [[arrs valueForKeyPath:@"@unionOfArrays.self"] description].UTF8String);
    printf("darr=%s\n", [[[arrs valueForKeyPath:@"@distinctUnionOfArrays.self"]
        sortedArrayUsingSelector:@selector(compare:)] description].UTF8String);
    printf("uempty=%s dempty=%s\n",
        [[[NSArray array] valueForKeyPath:@"@unionOfObjects.self"] description].UTF8String,
        [[[NSArray array] valueForKeyPath:@"@distinctUnionOfArrays.self"] description].UTF8String);
}
static void c_kvc_set(void) {
    NSMutableDictionary *m = [NSMutableDictionary dictionary];
    [m setValue:@"x" forKey:@"k"];
    [m setValuesForKeysWithDictionary:
        [NSDictionary dictionaryWithObjectsAndKeys:@1, @"a", @2, @"b", nil]];
    printf("k=%s a=%s b=%s\n", [[[m valueForKey:@"k"] description] UTF8String],
           [[[m valueForKey:@"a"] description] UTF8String],
           [[[m valueForKey:@"b"] description] UTF8String]);
}

@interface F142Subject : NSObject {
    int _value;
    NSMutableArray *_items;
}
- (int)value;
- (void)setValue:(int)v;
- (NSMutableArray *)items;
@end
@implementation F142Subject
- (id)init { if ((self = [super init])) _items = [[NSMutableArray alloc] init]; return self; }
- (int)value { return _value; }
- (void)setValue:(int)v { _value = v; }
- (NSMutableArray *)items { return _items; }
- (void)dealloc { [_items release]; [super dealloc]; }
@end

@interface F142Observer : NSObject {
@public
    NSMutableString *_log;
    int _ctxHits;
}
- (void)observeValueForKeyPath:(NSString *)kp ofObject:(id)o change:(NSDictionary *)ch context:(void *)ctx;
@end
@implementation F142Observer
- (id)init { if ((self = [super init])) _log = [[NSMutableString alloc] init]; return self; }
- (void)observeValueForKeyPath:(NSString *)kp ofObject:(id)o change:(NSDictionary *)ch context:(void *)ctx {
    if (ctx == (void *)0x1234) _ctxHits++;
    [_log appendFormat:@"%@:%@:%@:%@;", kp, [ch objectForKey:NSKeyValueChangeKindKey],
        [ch objectForKey:NSKeyValueChangeOldKey], [ch objectForKey:NSKeyValueChangeNewKey]];
}
- (void)dealloc { [_log release]; [super dealloc]; }
@end

static void c_kvo_basic(void) {
    F142Subject *s = [[[F142Subject alloc] init] autorelease];
    F142Observer *o = [[[F142Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"value" options:NSKeyValueObservingOptionOld | NSKeyValueObservingOptionNew
        context:(void *)0x1234];
    [s setValue:5];
    [s setValue:[NSNumber numberWithInt:9] forKey:@"value"];
    printf("log=%s ctx=%d\n", [o->_log UTF8String], o->_ctxHits);
    [s removeObserver:o forKeyPath:@"value"];
    [s setValue:11];
    printf("after=%s\n", [o->_log UTF8String]);
    [s addObserver:o forKeyPath:@"items" options:NSKeyValueObservingOptionNew context:NULL];
    [[s mutableArrayValueForKey:@"items"] addObject:@"x"];
    printf("items=%s\n", [o->_log UTF8String]);
    [s removeObserver:o forKeyPath:@"items"];
}
static void c_kvo_remove_bad(void) {
    F142Subject *s = [[[F142Subject alloc] init] autorelease];
    F142Observer *o = [[[F142Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"value" options:0 context:(void *)1];
    @try {
        [s removeObserver:o forKeyPath:@"value" context:(void *)2];
        printf("no-raise\n");
    } @catch (NSException *e) {
        printf("raise %s\n", [[e name] UTF8String]);
    }
    [s removeObserver:o forKeyPath:@"value" context:(void *)1];
}

/* ---------- invocation / operations / locks / threads ---------- */
@interface F142Adder : NSObject
- (int)addOne:(int)x;
@end
@implementation F142Adder
- (int)addOne:(int)x { return x + 1; }
@end

static void c_invocation(void) {
    F142Adder *a = [[[F142Adder alloc] init] autorelease];
    SEL sel = @selector(addOne:);
    NSMethodSignature *sig = [a methodSignatureForSelector:sel];
    printf("args=%lu ret=%s\n", (unsigned long)[sig numberOfArguments], [sig methodReturnType]);
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    [inv setTarget:a];
    [inv setSelector:sel];
    int arg = 41, ret = 0;
    [inv setArgument:&arg atIndex:2];
    [inv invoke];
    [inv getReturnValue:&ret];
    printf("ret=%d\n", ret);
}
static void c_operation(void) {
    NSOperationQueue *q = [[[NSOperationQueue alloc] init] autorelease];
    [q setMaxConcurrentOperationCount:1];
    NSMutableString *order = [NSMutableString string];
    NSBlockOperation *op1 = [NSBlockOperation blockOperationWithBlock:^{ [order appendString:@"1"]; }];
    NSBlockOperation *op2 = [NSBlockOperation blockOperationWithBlock:^{ [order appendString:@"2"]; }];
    [op2 addDependency:op1];
    [q addOperation:op1];
    [q addOperation:op2];
    [q waitUntilAllOperationsAreFinished];
    printf("order=%s deps=%lu\n", [order UTF8String], (unsigned long)[[op2 dependencies] count]);
}
static void c_lock(void) {
    NSLock *l = [[[NSLock alloc] init] autorelease];
    printf("try=%d,%d ", (int)[l tryLock], (int)[l tryLock]);
    [l unlock];
    printf("after=%d ", (int)[l tryLock]);
    [l unlock];
    [l setName:@"L"];
    printf("name=%s\n", [[l name] UTF8String]);
    NSRecursiveLock *r = [[[NSRecursiveLock alloc] init] autorelease];
    [r lock]; [r lock];
    printf("rec=%d ", (int)[r tryLock]);
    [r unlock]; [r unlock]; [r unlock];
    printf("unlocked=%d\n", (int)[r tryLock]);
    [r unlock];
}
static void c_thread(void) {
    printf("main=%d,%d null=%d\n", (int)[NSThread isMainThread],
           (int)([NSThread currentThread] == [NSThread mainThread]),
           (int)([NSThread currentThread] != nil));
    NSMutableDictionary *d = [[NSThread currentThread] threadDictionary];
    [d setObject:@"v" forKey:@"k"];
    printf("td=%s\n", [[d objectForKey:@"k"] UTF8String]);
    printf("name=%d\n", (int)([[NSThread currentThread] name] == nil));
}

/* ---------- attributed strings / formatters / decimal / exception ---------- */
static void c_attrs(void) {
    NSMutableAttributedString *m = [[[NSMutableAttributedString alloc]
        initWithString:@"hello"] autorelease];
    [m addAttribute:@"k1" value:@"v1" range:NSMakeRange(0, 2)];
    [m addAttribute:@"k2" value:@"v2" range:NSMakeRange(1, 3)];
    NSRange eff = NSMakeRange(0, 0);
    id v = [m attribute:@"k1" atIndex:1 effectiveRange:&eff];
    printf("attr=%s eff=%lu,%lu\n", [v UTF8String], (unsigned long)eff.location,
           (unsigned long)eff.length);
    printf("none=%d\n", (int)([m attribute:@"zz" atIndex:1 effectiveRange:NULL] == nil));
    NSMutableString *log = [NSMutableString string];
    [m enumerateAttributesInRange:NSMakeRange(0, 5) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            [log appendFormat:@"%lu-%lu:%lu;", (unsigned long)r.location,
                (unsigned long)r.length, (unsigned long)[attrs count]];
        }];
    printf("enum=%s\n", [log UTF8String]);
    [m replaceCharactersInRange:NSMakeRange(0, 1) withString:@"H"];
    printf("str=%s len=%lu\n", [[m string] UTF8String], (unsigned long)[m length]);
    NSAttributedString *plain = [[[NSAttributedString alloc] initWithString:@"a"] autorelease];
    printf("plain=%d\n", (int)[[plain string] isEqual:@"a"]);
}
static void c_fmt_number(void) {
    NSNumberFormatter *nf = [[[NSNumberFormatter alloc] init] autorelease];
    [nf setNumberStyle:NSNumberFormatterDecimalStyle];
    printf("dec=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:1234567.89]] UTF8String]);
    printf("parse=%s\n", [[[nf numberFromString:@"1,234.5"] description] UTF8String]);
    [nf setMaximumFractionDigits:2];
    [nf setMinimumFractionDigits:1];
    printf("frac=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:3.14159]] UTF8String]);
    NSNumberFormatter *cur = [[[NSNumberFormatter alloc] init] autorelease];
    [cur setNumberStyle:NSNumberFormatterCurrencyStyle];
    [cur setCurrencyCode:@"USD"];
    printf("cur=%s\n", [[cur stringFromNumber:[NSNumber numberWithDouble:12.5]] UTF8String]);
}
static void c_fmt_date(void) {
    setenv("TZ", "UTC", 1);
    tzset();
    NSDateFormatter *df = [[[NSDateFormatter alloc] init] autorelease];
    [df setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1000000000];
    printf("str=%s\n", [[df stringFromDate:d] UTF8String]);
    printf("parse=%.0f\n", [[df dateFromString:@"2001-09-09 01:46:40"] timeIntervalSince1970]);
}
static void c_decimal(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.1"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.2"];
    printf("sum=%s cmp=%ld\n", [[[a decimalNumberByAdding:b] stringValue] UTF8String],
           (long)[a compare:b]);
    printf("mul=%s nan=%d\n", [[[a decimalNumberByMultiplyingBy:b] stringValue] UTF8String],
           (int)[[NSDecimalNumber notANumber] isEqualToNumber:[NSDecimalNumber notANumber]]);
    NSDecimal d = [a decimalValue];
    printf("dec=%s\n", [[[NSDecimalNumber decimalNumberWithDecimal:d] stringValue] UTF8String]);
}
static void c_exception(void) {
    @try {
        [NSException raise:@"F142Ex" format:@"bad %d", 7];
    } @catch (NSException *e) {
        printf("caught %s: %s info=%lu\n", [[e name] UTF8String],
               [[e reason] UTF8String], (unsigned long)[[e userInfo] count]);
    } @finally {
        printf("finally\n");
    }
    NSException *e = [NSException exceptionWithName:@"N" reason:@"R"
        userInfo:[NSDictionary dictionaryWithObject:@"v" forKey:@"k"]];
    printf("made %s %s %s\n", [[e name] UTF8String], [[e reason] UTF8String],
           [[[e userInfo] objectForKey:@"k"] UTF8String]);
}
static void c_uuid(void) {
    NSUUID *u = [[[NSUUID alloc] initWithUUIDString:@"E621E1F8-C36C-495A-93FC-0C247A3E6E5F"] autorelease];
    printf("str=%s\n", [[u UUIDString] UTF8String]);
    printf("eq=%d\n", (int)[u isEqual:[[[NSUUID alloc] initWithUUIDString:
        @"e621e1f8-c36c-495a-93fc-0c247a3e6e5f"] autorelease]]);
    NSUUID *r = [NSUUID UUID];
    printf("random=%d\n", (int)([[r UUIDString] length] == 36));
}

/* ---------- F142 breadth: strings ---------- */
static void c_str_values_more(void) {
    const char *vals[] = {"12abc", " 42", "-7x", "0x1f", "3.9", "-2.5e3",
                          "true", "YES", "2", "", "  ", "9223372036854775808"};
    for (int i = 0; i < 12; i++) {
        NSString *s = [NSString stringWithUTF8String:vals[i]];
        printf("[%s] i=%d f=%g d=%g ll=%lld b=%d\n", vals[i], [s intValue],
               [s floatValue], [s doubleValue], [s longLongValue], [s boolValue]);
    }
}
static void c_str_case_more(void) {
    printf("up=[%s] low=[%s] cap=[%s]\n", [[@"straße" uppercaseString] UTF8String],
           [[@"STRASSE İ" lowercaseString] UTF8String],
           [[@"hello wORLD foo" capitalizedString] UTF8String]);
    printf("ci=%ld cs=%ld eq=%d\n", (long)[@"abc" caseInsensitiveCompare:@"ABC"],
           (long)[@"abc" compare:@"ABC"], (int)[@"abc" isEqualToString:@"ABC"]);
}
static void c_str_enc(void) {
    NSString *s = @"héllo";
    NSData *u = [s dataUsingEncoding:NSUTF8StringEncoding];
    NSData *a = [s dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
    NSData *a2 = [s dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:YES];
    printf("u=%lu a=%d a2=%lu\n", (unsigned long)[u length], (int)(a != nil),
           (unsigned long)[a2 length]);
    NSString *back = [[[NSString alloc] initWithData:u encoding:NSUTF8StringEncoding] autorelease];
    printf("back=%d len=%lu\n", (int)[back isEqual:s], (unsigned long)[back length]);
    printf("u16=%lu\n", (unsigned long)[[s dataUsingEncoding:NSUnicodeStringEncoding] length]);
}

/* ---------- F142 breadth: collections ---------- */
static void c_arr_more(void) {
    NSMutableArray *a = [NSMutableArray arrayWithObjects:@3, @1, @2, nil];
    [a sortUsingSelector:@selector(compare:)];
    printf("sorted=%s\n", [joined(a, @",") UTF8String]);
    [a replaceObjectAtIndex:0 withObject:@9];
    printf("repl=%s sub=%s\n", [joined(a, @",") UTF8String],
           [joined([a subarrayWithRange:NSMakeRange(1, 2)], @"-") UTF8String]);
    NSArray *sorted = [a sortedArrayUsingComparator:^NSComparisonResult(id x, id y) {
        return [y compare:x];
    }];
    printf("cmp=%s\n", [joined(sorted, @",") UTF8String]);
    NSMutableString *log = [NSMutableString string];
    [a enumerateObjectsUsingBlock:^(id o, NSUInteger i, BOOL *stop) {
        [log appendFormat:@"%lu:%@;", (unsigned long)i, o];
        if (i == 1) *stop = YES;
    }];
    printf("enum=%s\n", [log UTF8String]);
}
static void c_set_more(void) {
    NSMutableSet *a = [NSMutableSet setWithObjects:@1, @2, @3, nil];
    NSSet *b = [NSSet setWithObjects:@3, @4, nil];
    [a unionSet:b];
    printf("union=%s\n", [sortedJoined(a) UTF8String]);
    [a intersectSet:b];
    printf("inter=%s\n", [sortedJoined(a) UTF8String]);
    [a minusSet:b];
    printf("minus=%lu\n", (unsigned long)[a count]);
    printf("add=%lu\n", (unsigned long)[[b setByAddingObject:@9] count]);
}
static void c_num_more(void) {
    NSNumber *b = [NSNumber numberWithBool:YES];
    NSNumber *one = [NSNumber numberWithInt:1];
    printf("eq=%d desc=%s,%s,%s\n", (int)[b isEqual:one], [[b description] UTF8String],
           [[[NSNumber numberWithChar:'A'] description] UTF8String],
           [[[NSNumber numberWithDouble:1.5] description] UTF8String]);
    printf("cmp=%ld hashEq=%d\n", (long)[b compare:[NSNumber numberWithInt:2]],
           (int)([b hash] == [one hash]));
}
static void c_data_more(void) {
    NSMutableData *d = [NSMutableData data];
    const char bytes[5] = {'a', 'b', 0, 'c', 'd'};
    [d appendBytes:bytes length:5];
    printf("len=%lu desc=%s\n", (unsigned long)[d length], [[d description] UTF8String]);
    [d setLength:2];
    printf("short=%lu\n", (unsigned long)[d length]);
}
static void c_indexset_more(void) {
    NSMutableIndexSet *s = [NSMutableIndexSet indexSetWithIndexesInRange:NSMakeRange(3, 4)];
    [s addIndex:10];
    printf("n=%lu f=%lu l=%lu has=%d,%d\n", (unsigned long)[s count],
           (unsigned long)[s firstIndex], (unsigned long)[s lastIndex],
           (int)[s containsIndex:5], (int)[s containsIndex:7]);
    [s removeIndex:4];
    printf("after=%lu gt=%lu\n", (unsigned long)[s count],
           (unsigned long)[s indexGreaterThanIndex:3]);
}
static void c_indexpath_more(void) {
    NSUInteger idx[2] = {4, 2};
    NSIndexPath *p = [NSIndexPath indexPathWithIndexes:idx length:2];
    printf("len=%lu a=%lu b=%lu\n", (unsigned long)[p length],
           (unsigned long)[p indexAtPosition:0], (unsigned long)[p indexAtPosition:1]);
    NSIndexPath *add = [p indexPathByAddingIndex:9];
    printf("add=%lu rm=%lu cmp=%ld\n", (unsigned long)[add length],
           (unsigned long)[[add indexPathByRemovingLastIndex] length], (long)[p compare:add]);
}
static void c_value_more(void) {
    NSPoint pt = NSMakePoint(1.5, -2.5);
    NSValue *v = [NSValue valueWithPoint:pt];
    NSPoint back;
    [v getValue:&back];
    printf("pt=%.1f,%.1f type=%s\n", back.x, back.y, [v objCType]);
    NSRange r = NSMakeRange(2, 5);
    NSValue *rv = [NSValue valueWithRange:r];
    NSRange rb;
    [rv getValue:&rb];
    printf("range=%lu,%lu eq=%d\n", (unsigned long)rb.location, (unsigned long)rb.length,
           (int)[rv isEqualToValue:[NSValue valueWithRange:r]]);
    printf("rect=[%s]\n", [[[NSValue valueWithRect:NSMakeRect(1, 2, 3, 4)] description] UTF8String]);
}
static void c_dict_first(void) {
    NSMutableDictionary *d = [NSMutableDictionary dictionary];
    [d setObject:@"a" forKey:@"k"];
    [d setObject:@"b" forKey:@"k"];
    printf("set=%s n=%lu\n", [[d objectForKey:@"k"] UTF8String], (unsigned long)[d count]);
    NSDictionary *lit = [NSDictionary dictionaryWithObjectsAndKeys:@"x", @"k", @"y", @"j", nil];
    printf("keys=%s\n", [joined([[lit allKeys] sortedArrayUsingSelector:@selector(compare:)],
                                @",") UTF8String]);
}

/* ---------- F142 breadth: KVC / notifications ---------- */
static void c_kvc_more(void) {
    NSArray *people = [NSArray arrayWithObjects:
        [NSDictionary dictionaryWithObjectsAndKeys:@"a", @"n", @1, @"v", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"b", @"n", @2, @"v", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"a", @"n", @1, @"v", nil], nil];
    printf("distinct=%s\n",
           [[[people valueForKeyPath:@"@distinctUnionOfObjects.n"] description] UTF8String]);
    printf("sum=%s count=%s\n", [[[people valueForKeyPath:@"@sum.v"] description] UTF8String],
           [[[people valueForKeyPath:@"@count"] description] UTF8String]);
    NSDictionary *d = [NSDictionary dictionaryWithObject:@"x" forKey:@"k"];
    printf("dict=%s missing=%d\n", [[[d valueForKey:@"k"] description] UTF8String],
           (int)([d valueForKey:@"zz"] == nil));
}
static void c_notif_desc(void) {
    NSNotification *n = [NSNotification notificationWithName:@"N" object:nil userInfo:nil];
    printf("d=[%s]\n", [[n description] UTF8String]);
    NSNotification *m = [NSNotification notificationWithName:@"N"
        object:[NSArray arrayWithObjects:@1, @2, nil]
        userInfo:[NSDictionary dictionaryWithObject:@"v" forKey:@"k"]];
    printf("d2=[%s]\n", [[m description] UTF8String]);
}

/* ---------- F142 breadth: dates / calendar / URLs / scanners ---------- */
static void c_date_more(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1000000000];
    printf("add=%.0f earlier=%.0f eq=%d\n",
           [[d dateByAddingTimeInterval:3600] timeIntervalSince1970],
           [[d earlierDate:[NSDate dateWithTimeIntervalSince1970:0]] timeIntervalSince1970],
           (int)[d isEqualToDate:[NSDate dateWithTimeIntervalSince1970:1000000000]]);
    NSDateComponents *dc = [[[NSDateComponents alloc] init] autorelease];
    [dc setYear:2001];
    [dc setMonth:9];
    [dc setDay:9];
    printf("comp=%ld-%ld-%ld\n", (long)[dc year], (long)[dc month], (long)[dc day]);
}
static void c_calendar_more(void) {
    setenv("TZ", "UTC", 1);
    tzset();
    NSCalendar *cal = [[[NSCalendar alloc] initWithCalendarIdentifier:NSGregorianCalendar] autorelease];
    printf("fw=%lu md=%lu\n", (unsigned long)[cal firstWeekday],
           (unsigned long)[cal minimumDaysInFirstWeek]);
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1000000000];
    NSDateComponents *c = [cal components:NSWeekdayCalendarUnit | NSYearCalendarUnit fromDate:d];
    printf("wd=%ld y=%ld\n", (long)[c weekday], (long)[c year]);
    NSRange wd = [cal rangeOfUnit:NSWeekdayCalendarUnit inUnit:NSYearCalendarUnit forDate:d];
    printf("wdRange=%lu,%lu\n", (unsigned long)wd.location, (unsigned long)wd.length);
    NSDateComponents *n = [[[NSDateComponents alloc] init] autorelease];
    [n setYear:1970];
    [n setMonth:1];
    [n setDay:1];
    printf("epoch=%.0f\n", [[cal dateFromComponents:n] timeIntervalSince1970]);
}
static void c_url_pct(void) {
    printf("rm=[%s] bad=[%s] inv=[%s]\n",
           [[@"a%20b%2Fc" stringByRemovingPercentEncoding] UTF8String],
           [[@"%zz" stringByRemovingPercentEncoding] UTF8String],
           [[@"%41%42" stringByRemovingPercentEncoding] UTF8String]);
    NSURL *u = [NSURL URLWithString:@"https://x/a%20b/c%2Fd?q=a%20b"];
    printf("p=[%s] q=[%s] abs=[%s]\n", [[u path] UTF8String], [[u query] UTF8String],
           [[u absoluteString] UTF8String]);
}
static void c_scanner_more(void) {
    NSScanner *sc = [NSScanner scannerWithString:@"  key=value 7 tail"];
    [sc setCharactersToBeSkipped:[NSCharacterSet whitespaceCharacterSet]];
    NSString *k = nil, *v = nil;
    printf("k=%d[%s] ", (int)[sc scanUpToString:@"=" intoString:&k], [k UTF8String]);
    printf("eq=%d ", (int)[sc scanString:@"=" intoString:NULL]);
    printf("v=%d[%s] ", (int)[sc scanUpToString:@" " intoString:&v], [v UTF8String]);
    int n = 0;
    printf("n=%d,%d loc=%lu end=%d\n", (int)[sc scanInt:&n], n,
           (unsigned long)[sc scanLocation], (int)[sc isAtEnd]);
    NSScanner *empty = [NSScanner scannerWithString:@""];
    int x = 9;
    printf("empty=%d,%d\n", (int)[empty scanInt:&x], x);
}
static void c_charset_range(void) {
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *s = @"ab \n cd";
    NSRange r = [s rangeOfCharacterFromSet:ws];
    printf("first=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfCharacterFromSet:ws options:NSBackwardsSearch];
    printf("last=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfCharacterFromSet:ws options:0 range:NSMakeRange(0, 2)];
    printf("miss=%d\n", (int)(r.location == NSNotFound));
    printf("inv=%d bm=%lu\n", (int)[[ws invertedSet] characterIsMember:'a'],
           (unsigned long)[[ws bitmapRepresentation] length]);
}

/* ---------- F142 breadth: JSON / predicates / regex / files / decimal / thread ---------- */
static void c_json_write_more(void) {
    NSError *e = nil;
    NSData *d = [NSJSONSerialization dataWithJSONObject:
        [NSDictionary dictionaryWithObject:[[[F148BadClass alloc] init] autorelease] forKey:@"d"]
        options:0 error:&e];
    printf("bad=%d dom=%s code=%ld desc=[%s]\n", (int)(d == nil), [[e domain] UTF8String],
           (long)[e code], [[e localizedDescription] UTF8String]);
    d = [NSJSONSerialization dataWithJSONObject:
        [NSArray arrayWithObjects:[NSNumber numberWithBool:YES], [NSNumber numberWithChar:'a'],
         [NSNumber numberWithDouble:1.5], [NSDecimalNumber notANumber], nil]
        options:0 error:&e];
    printf("nums=%d [%s]\n", (int)(d != nil), d ?
           [[[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] UTF8String] : "-");
}
static void c_pred_quote(void) {
    NSPredicate *p = [NSPredicate predicateWithFormat:@"name == %@", @"O'Brien"];
    printf("fmt=%s\n", [[p predicateFormat] UTF8String]);
    printf("q=%s\n",
           [[[NSPredicate predicateWithFormat:@"SELF CONTAINS 'a b'"] predicateFormat] UTF8String]);
    printf("e=%d\n", (int)[p evaluateWithObject:
        [NSDictionary dictionaryWithObject:@"O'Brien" forKey:@"name"]]);
}
static void c_regex_more(void) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"(a+)(b+)"
        options:0 error:&e];
    NSString *s = @"xaabbb yaaab";
    NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
    printf("n=%lu e=%d\n", (unsigned long)[ms count], (int)(e == nil));
    for (NSUInteger i = 0; i < [ms count]; i++) {
        NSTextCheckingResult *m = [ms objectAtIndex:i];
        NSRange g1 = [m rangeAtIndex:1], g2 = [m rangeAtIndex:2];
        printf("m=%lu,%lu g1=%lu,%lu g2=%lu,%lu\n", (unsigned long)[m range].location,
               (unsigned long)[m range].length, (unsigned long)g1.location,
               (unsigned long)g1.length, (unsigned long)g2.location, (unsigned long)g2.length);
    }
    if ([ms count])
        printf("tpl=%s\n", [[re replacementStringForResult:[ms objectAtIndex:0]
            inString:s offset:0 template:@"[$1|$2]"] UTF8String]);
    printf("esc=%s\n", [[NSRegularExpression escapedTemplateForString:@"$1 \\ x"] UTF8String]);
}
static void c_file_more(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *dir = @"/tmp/f142probe";
    [fm removeItemAtPath:dir error:NULL];
    printf("mk=%d\n", (int)[fm createDirectoryAtPath:dir
        withIntermediateDirectories:YES attributes:nil error:NULL]);
    NSString *f = [dir stringByAppendingPathComponent:@"a.txt"];
    printf("wr=%d\n", (int)[[@"hi" dataUsingEncoding:NSUTF8StringEncoding]
        writeToFile:f atomically:NO]);
    printf("exists=%d,%d\n", (int)[fm fileExistsAtPath:f],
           (int)[fm fileExistsAtPath:[dir stringByAppendingPathComponent:@"no"]]);
    NSArray *items = [[fm contentsOfDirectoryAtPath:dir error:NULL]
        sortedArrayUsingSelector:@selector(compare:)];
    printf("items=%s\n", [joined(items, @",") UTF8String]);
    NSDictionary *at = [fm attributesOfItemAtPath:f error:NULL];
    printf("size=%lu type=%s\n", (unsigned long)[[at objectForKey:NSFileSize] unsignedLongValue],
           [[at objectForKey:NSFileType] UTF8String]);
    printf("rm=%d\n", (int)[fm removeItemAtPath:dir error:NULL]);
}
static void c_decimal_more(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.1"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.2"];
    NSDecimalNumber *n = [NSDecimalNumber notANumber];
    printf("mul=%s\n", [[[a decimalNumberByMultiplyingBy:b] stringValue] UTF8String]);
    printf("nan=%d str=%s dbl=%g eq=%d cmp=%ld\n",
           (int)[n isEqualToNumber:n], [[n stringValue] UTF8String], [n doubleValue],
           (int)[n isEqual:[NSDecimalNumber notANumber]],
           (long)[n compare:[NSDecimalNumber one]]);
    printf("div0=%d\n",
           (int)[[a decimalNumberByDividingBy:[NSDecimalNumber zero]] isEqualToNumber:n]);
    printf("big=%s\n",
           [[[NSDecimalNumber decimalNumberWithString:@"12345678901234567890"] stringValue] UTF8String]);
}
static void c_thread_more(void) {
    NSThread *t = [NSThread currentThread];
    NSString *nm = [t name], *mn = [[NSThread mainThread] name];
    printf("main=%d eq=%d name=[%s] mn=[%s]\n", (int)[NSThread isMainThread],
           (int)(t == [NSThread mainThread]), nm ? [nm UTF8String] : "-",
           mn ? [mn UTF8String] : "-");
    [t setName:@"F142"];
    printf("set=[%s] mainName=[%s]\n", [[t name] UTF8String],
           [[[NSThread mainThread] name] UTF8String]);
}

/* ---------- F148: locale, decoding, JSON error surface ---------- */

static void c_locale_current(void) {
    NSLocale *l = [NSLocale currentLocale];
    printf("id=%s dec=%s grp=%s cur=%s metric=%d\n",
        [[l localeIdentifier] UTF8String],
        [[l objectForKey:NSLocaleDecimalSeparator] UTF8String],
        [[l objectForKey:NSLocaleGroupingSeparator] UTF8String],
        [[l objectForKey:NSLocaleCurrencySymbol] UTF8String],
        (int)[[l objectForKey:NSLocaleUsesMetricSystem] boolValue]);
    printf("lang=%s country=%s\n",
        [[l objectForKey:NSLocaleLanguageCode] UTF8String],
        [[l objectForKey:NSLocaleCountryCode] UTF8String]);
}
static void c_locale_format(void) {
    NSNumberFormatter *nf = [[[NSNumberFormatter alloc] init] autorelease];
    [nf setNumberStyle:NSNumberFormatterDecimalStyle];
    printf("dec=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:1234567.89]] UTF8String]);
    [nf setNumberStyle:NSNumberFormatterCurrencyStyle];
    printf("cur=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:12.5]] UTF8String]);
}
static void c_str_decode(void) {
    static const unsigned char valid[] = "h\xc3\xa9\xf0\x9f\x98\x80";
    static const unsigned char overlong[] = {0xc0, 0xaf};
    static const unsigned char surrogate[] = {0xed, 0xa0, 0x80};
    static const unsigned char trunced[] = {0xe2, 0x82};
    static const unsigned char big[] = {0xf4, 0x90, 0x80, 0x80};
    static const unsigned char lone[] = {0x80};
    static const unsigned char bom[] = {0xef, 0xbb, 0xbf, 'a'};
    static const unsigned char nul[] = {'a', 0, 'b'};
    static const unsigned char latin[] = {0x41, 0xe9, 0xff};
    static const unsigned char u16le[] = {0x41, 0x00, 0xe9, 0x00};
    struct { const char *name; const unsigned char *b; unsigned len; NSStringEncoding enc; } cases[] = {
        {"valid", valid, sizeof valid - 1, NSUTF8StringEncoding},
        {"overlong", overlong, sizeof overlong, NSUTF8StringEncoding},
        {"surrogate", surrogate, sizeof surrogate, NSUTF8StringEncoding},
        {"trunced", trunced, sizeof trunced, NSUTF8StringEncoding},
        {"big", big, sizeof big, NSUTF8StringEncoding},
        {"lone", lone, sizeof lone, NSUTF8StringEncoding},
        {"bom", bom, sizeof bom, NSUTF8StringEncoding},
        {"nul", nul, sizeof nul, NSUTF8StringEncoding},
        {"ascii-hi", latin, sizeof latin, NSASCIIStringEncoding},
        {"latin1", latin, sizeof latin, NSISOLatin1StringEncoding},
        {"u16le", u16le, sizeof u16le, NSUnicodeStringEncoding},
        {"u16be", u16le, sizeof u16le, NSUTF16BigEndianStringEncoding},
        {"u16le2", u16le, sizeof u16le, NSUTF16LittleEndianStringEncoding},
        {"u32", (const unsigned char *)"\x00\x00\x00\x41\x00\x00\x00\xe9", 8, NSUTF32BigEndianStringEncoding},
        {"empty", (const unsigned char *)"", 0, NSUTF8StringEncoding},
    };
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        NSString *r = [[NSString alloc] initWithBytes:cases[i].b length:cases[i].len encoding:cases[i].enc];
        printf("%s: ", cases[i].name);
        if (!r) { printf("nil\n"); continue; }
        printf("len=%lu [", (unsigned long)[r length]);
        for (NSUInteger k = 0; k < [r length]; k++)
            printf("%s%04x", k ? " " : "", (unsigned)[r characterAtIndex:k]);
        printf("]\n");
        [r release];
    }
}
static void c_json_errors(void) {
    const char *bad[] = {"", " ", "[", "{\"a\":}", "tru", "1 2", "{}x", "\"a", "nul", "true", "123", "[1] x", "{}{}"};
    for (unsigned i = 0; i < sizeof(bad)/sizeof(bad[0]); i++) {
        NSData *d = [NSData dataWithBytes:bad[i] length:strlen(bad[i])];
        NSError *e = nil;
        id o = [NSJSONSerialization JSONObjectWithData:d options:0 error:&e];
        printf("parse[%s] o=%d dom=%s code=%ld desc=%s\n", bad[i], o != nil,
            [[e domain] UTF8String], (long)[e code],
            [[[e userInfo] objectForKey:@"NSDebugDescription"] UTF8String]);
    }
    NSError *e = nil;
    NSData *d = [NSJSONSerialization dataWithJSONObject:
        [NSArray arrayWithObject:[[[F148BadClass alloc] init] autorelease]]
        options:0 error:&e];
    printf("write d=%d dom=%s code=%ld\n", d != nil, [[e domain] UTF8String], (long)[e code]);
}

const F142Case f138_cases[] = {
    {"str-format", c_str_format}, {"str-range", c_str_range}, {"str-sub", c_str_sub},
    {"str-components", c_str_components}, {"str-replace", c_str_replace},
    {"str-compare", c_str_compare}, {"str-unicode", c_str_unicode},
    {"str-paths", c_str_paths}, {"str-values", c_str_values}, {"str-case", c_str_case},
    {"arr-basic", c_arr_basic}, {"arr-sort", c_arr_sort}, {"arr-filter", c_arr_filter},
    {"arr-desc", c_arr_desc},
    {"dict-basic", c_dict_basic}, {"dict-mut", c_dict_mut}, {"dict-dup", c_dict_dup},
    {"dict-block", c_dict_block},
    {"set-basic", c_set_basic}, {"counted-set", c_counted_set}, {"ordered-set", c_ordered_set},
    {"num-basic", c_num_basic}, {"num-equal", c_num_equal},
    {"data-basic", c_data_basic}, {"data-mut", c_data_mut}, {"data-b64", c_data_b64},
    {"date-basic", c_date_basic}, {"date-compare", c_date_compare}, {"calendar", c_calendar},
    {"url-basic", c_url_basic}, {"url-file", c_url_file}, {"url-bad", c_url_bad},
    {"file-basic", c_file_basic}, {"file-handle", c_file_handle}, {"pipe", c_pipe},
    {"json-parse", c_json_parse}, {"json-invalid", c_json_invalid},
    {"json-write", c_json_write}, {"json-roundtrip", c_json_roundtrip},
    {"plist-xml", c_plist_xml}, {"plist-write", c_plist_write},
    {"plist-invalid", c_plist_invalid},
    {"pred-basic", c_pred_basic}, {"pred-ops", c_pred_ops}, {"pred-block", c_pred_block},
    {"regex-basic", c_regex_basic}, {"regex-opts", c_regex_opts}, {"sortdesc", c_sortdesc},
    {"indexset", c_indexset}, {"indexpath", c_indexpath}, {"value", c_value},
    {"scanner", c_scanner}, {"charset", c_charset},
    {"notif-basic", c_notif_basic}, {"kvc-basic", c_kvc_basic}, {"kvc-set", c_kvc_set},
    {"kvo-basic", c_kvo_basic}, {"kvo-remove-bad", c_kvo_remove_bad},
    {"invocation", c_invocation}, {"operation", c_operation}, {"lock", c_lock},
    {"thread", c_thread}, {"attrs", c_attrs}, {"fmt-number", c_fmt_number},
    {"fmt-date", c_fmt_date}, {"decimal", c_decimal}, {"exception", c_exception},
    {"uuid", c_uuid},
    {"str-values-more", c_str_values_more}, {"str-case-more", c_str_case_more},
    {"str-enc", c_str_enc},
    {"arr-more", c_arr_more}, {"set-more", c_set_more}, {"num-more", c_num_more},
    {"data-more", c_data_more}, {"indexset-more", c_indexset_more},
    {"indexpath-more", c_indexpath_more}, {"value-more", c_value_more},
    {"dict-first", c_dict_first},
    {"kvc-more", c_kvc_more}, {"kvc-union", c_kvc_union}, {"notif-desc", c_notif_desc},
    {"date-more", c_date_more}, {"calendar-more", c_calendar_more},
    {"url-pct", c_url_pct}, {"scanner-more", c_scanner_more},
    {"charset-range", c_charset_range},
    {"json-write-more", c_json_write_more}, {"pred-quote", c_pred_quote},
    {"regex-more", c_regex_more}, {"file-more", c_file_more},
    {"decimal-more", c_decimal_more}, {"thread-more", c_thread_more},
    {"locale-current", c_locale_current}, {"locale-format", c_locale_format},
    {"str-decode", c_str_decode}, {"json-errors", c_json_errors},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    const char *caseName = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--case") == 0 && i + 1 < argc)
            caseName = argv[++i];
        else if (strcmp(argv[i], "-AppleLocale") == 0 && i + 1 < argc)
            g_locale = argv[++i];
    }
    if (caseName) {
        case_body(caseName);
        return 0;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; f138_cases[i].name; i++)
        run_case(argv[0], f138_cases[i].name);
    return 0;
}
