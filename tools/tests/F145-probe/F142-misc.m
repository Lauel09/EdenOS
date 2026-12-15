/* SPDX-License-Identifier: MPL-2.0 */
/* F142 breadth slice 2 differential probe: string numeric values, capitalized
   strings, charset ranges, scanner up-to-string, dictionary duplicate keys,
   thread names and calendar weekday fields. Fork per case; host and guest
   outputs must match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F142MiscCase;

static void run_case(const char *name, void (*fn)(void)) {
    int fds[2];
    if (pipe(fds) != 0) { printf("== %s PIPE-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        close(fds[1]);
        setvbuf(stdout, NULL, _IONBF, 0);
        alarm(10);
        @try { fn(); }
        @catch (NSException *e) { printf("EXC %s\n", [[e name] UTF8String]); }
        @catch (id e) { printf("EXC other\n"); }
        fflush(stdout);
        _exit(0);
    }
    close(fds[1]);
    static char buf[65536];
    size_t total = 0;
    int status = 0;
    ssize_t n;
    while (total + 1 < sizeof(buf) && (n = read(fds[0], buf + total, sizeof(buf) - 1 - total)) > 0)
        total += (size_t)n;
    close(fds[0]);
    waitpid(pid, &status, 0);
    buf[total] = 0;
    printf("== %s\n", name);
    fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name,
               WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static void c_str_int(void) {
    const char *vals[] = {"  -42x", "9223372036854775808", "-9223372036854775809",
                          "  +7", "  ", "", "12abc", "0x1f", " 42", "3.9", "-2.5e3",
                          "2147483648", "-2147483649", "9223372036854775807"};
    for (int i = 0; i < 14; i++) {
        NSString *s = [NSString stringWithUTF8String:vals[i]];
        printf("[%s] i=%d ll=%lld f=%g d=%g\n", vals[i], [s intValue],
               [s longLongValue], [s floatValue], [s doubleValue]);
    }
}

static void c_str_cap(void) {
    const char *vals[] = {"hello wORLD", "hello wORLD foo", "o'brien x-y",
                          "foo-bar", "  a  b ", "école x", "a1b c2D", "",
                          "3rd place", "x--y"};
    for (int i = 0; i < 10; i++) {
        NSString *s = [NSString stringWithUTF8String:vals[i]];
        printf("[%s] cap=[%s]\n", vals[i], [[s capitalizedString] UTF8String]);
    }
}

static void c_charset_range(void) {
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *s = @"  x";
    NSRange r = [s rangeOfCharacterFromSet:ws];
    printf("s1=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    s = @"ab \n cd";
    r = [s rangeOfCharacterFromSet:ws];
    printf("s2=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfCharacterFromSet:ws options:NSBackwardsSearch];
    printf("back=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [s rangeOfCharacterFromSet:ws options:0 range:NSMakeRange(4, 3)];
    printf("lim=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
    r = [@"xy" rangeOfCharacterFromSet:ws];
    printf("miss=%d\n", (int)(r.location == NSNotFound));
    NSCharacterSet *letters = [NSCharacterSet letterCharacterSet];
    r = [@"12ab34" rangeOfCharacterFromSet:letters];
    printf("let=%lu,%lu\n", (unsigned long)r.location, (unsigned long)r.length);
}

static void c_scanner_up(void) {
    NSScanner *sc = [NSScanner scannerWithString:@"  aa bb  cc"];
    NSString *a = nil, *b = nil, *c = nil;
    printf("a=%d[%s] loc=%lu\n", (int)[sc scanUpToString:@"bb" intoString:&a],
           a ? [a UTF8String] : "(nil)", (unsigned long)[sc scanLocation]);
    printf("b=%d[%s] loc=%lu\n", (int)[sc scanUpToString:@"bb" intoString:&b],
           b ? [b UTF8String] : "(nil)", (unsigned long)[sc scanLocation]);
    [sc scanString:@"bb" intoString:NULL];
    printf("c=%d[%s] loc=%lu end=%d\n", (int)[sc scanUpToString:@"zz" intoString:&c],
           c ? [c UTF8String] : "(nil)", (unsigned long)[sc scanLocation],
           (int)[sc isAtEnd]);
    NSScanner *e = [NSScanner scannerWithString:@"tail"];
    NSString *d = nil;
    printf("d=%d[%s] loc=%lu\n", (int)[e scanUpToString:@"tail" intoString:&d],
           d ? [d UTF8String] : "(nil)", (unsigned long)[e scanLocation]);
    NSScanner *f = [NSScanner scannerWithString:@"   tail"];
    NSString *g = nil;
    printf("g=%d[%s] loc=%lu\n", (int)[f scanUpToString:@"tail" intoString:&g],
           g ? [g UTF8String] : "(nil)", (unsigned long)[f scanLocation]);
}

static void c_dict_dup(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"first", @"k", @"second", @"k", nil];
    printf("dup=%s n=%lu\n", [[d objectForKey:@"k"] UTF8String], (unsigned long)[d count]);
    id keys[3] = { @"a", @"b", @"a" };
    id vals[3] = { @1, @2, @3 };
    NSDictionary *d2 = [NSDictionary dictionaryWithObjects:vals forKeys:keys count:3];
    printf("dup2=%s n=%lu keys=", [[[d2 objectForKey:@"a"] description] UTF8String],
           (unsigned long)[d2 count]);
    NSArray *sorted = [[d2 allKeys] sortedArrayUsingSelector:@selector(compare:)];
    for (id k in sorted)
        printf("%s,", [k UTF8String]);
    printf("\n");
    NSMutableDictionary *m = [NSMutableDictionary dictionary];
    [m setObject:@1 forKey:@"a"];
    [m setObject:@3 forKey:@"a"];
    printf("mut=%s n=%lu\n", [[[m objectForKey:@"a"] description] UTF8String],
           (unsigned long)[m count]);
}

static void c_thread_name(void) {
    NSThread *t = [NSThread currentThread];
    NSThread *m = [NSThread mainThread];
    printf("main=%d eq=%d nameNil=%d len=%lu mnNil=%d mnLen=%lu\n",
           (int)[NSThread isMainThread], (int)(t == m),
           (int)([t name] == nil), (unsigned long)[[t name] length],
           (int)([m name] == nil), (unsigned long)[[m name] length]);
    [t setName:@"F142"];
    printf("set=[%s] main=[%s]\n", [[t name] UTF8String], [[m name] UTF8String]);
}

static void c_calendar(void) {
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
    NSDate *sun = [NSDate dateWithTimeIntervalSince1970:1000003200];
    NSDateComponents *c2 = [cal components:NSWeekdayCalendarUnit fromDate:sun];
    printf("wdSun=%ld\n", (long)[c2 weekday]);
}

static F142MiscCase cases[] = {
    {"str-int", c_str_int},
    {"str-cap", c_str_cap},
    {"charset-range", c_charset_range},
    {"scanner-up", c_scanner_up},
    {"dict-dup", c_dict_dup},
    {"thread-name", c_thread_name},
    {"calendar", c_calendar},
    {NULL, NULL}
};

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        for (int i = 0; cases[i].name; i++)
            run_case(cases[i].name, cases[i].fn);
    }
    return 0;
}
