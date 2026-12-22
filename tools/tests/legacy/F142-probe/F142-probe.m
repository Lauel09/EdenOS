/* SPDX-License-Identifier: MPL-2.0 */
/* F142 focused differential probe: NSPredicate CONTAINS semantics.
   Each case runs in a forked child; run on the host Mac and in the guest,
   outputs must match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F142Case;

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
    printf("== %s\n", name);
    if (total) fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name,
               WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static void pv(const char *tag, NSString *fmt, id obj, ...) {
    va_list ap;
    va_start(ap, obj);
    NSPredicate *p = [NSPredicate predicateWithFormat:fmt arguments:ap];
    va_end(ap);
    BOOL r = NO;
    @try { r = [p evaluateWithObject:obj]; }
    @catch (NSException *e) {
        printf("%s [%s] -> EXC %s\n", tag, [fmt UTF8String], [[e name] UTF8String]);
        return;
    }
    printf("%s [%s] -> %d\n", tag, [fmt UTF8String], (int)r);
}

static void c_enum(void) {
    printf("in=%d contains=%d custom=%d between=%d\n",
           (int)NSInPredicateOperatorType, (int)NSContainsPredicateOperatorType,
           (int)NSCustomSelectorPredicateOperatorType, (int)NSBetweenPredicateOperatorType);
    NSComparisonPredicate *p = [NSComparisonPredicate predicateWithLeftExpression:
            [NSExpression expressionForConstantValue:@"abc"]
        rightExpression:[NSExpression expressionForConstantValue:@"b"]
        modifier:NSDirectPredicateModifier type:NSContainsPredicateOperatorType options:0];
    printf("getter=%d eval=%d\n", (int)[p predicateOperatorType],
           (int)[p evaluateWithObject:nil]);
}
static void c_str_basic(void) {
    pv("a", @"SELF CONTAINS 'ap'", @"Apple");
    pv("b", @"SELF CONTAINS 'Ap'", @"Apple");
    pv("c", @"SELF CONTAINS 'le'", @"Apple");
    pv("d", @"SELF CONTAINS 'Apple'", @"Apple");
    pv("e", @"SELF CONTAINS 'AppleX'", @"Apple");
    pv("f", @"SELF CONTAINS 'zz'", @"Apple");
    pv("g", @"'bc' CONTAINS SELF", @"abc");
}
static void c_str_case(void) {
    pv("a", @"SELF CONTAINS[c] 'ap'", @"Apple");
    pv("b", @"SELF CONTAINS[c] 'AP'", @"Apple");
    pv("c", @"SELF CONTAINS[c] 'B'", @"abc");
    pv("d", @"SELF CONTAINS 'B'", @"abc");
    pv("e", @"SELF CONTAINS[c] 'zz'", @"Apple");
}
static void c_str_diacritic(void) {
    pv("a", @"SELF CONTAINS 'E'", @"\u00c9cole");
    pv("b", @"SELF CONTAINS[d] 'E'", @"\u00c9cole");
    pv("c", @"SELF CONTAINS[c] 'E'", @"\u00c9cole");
    pv("d", @"SELF CONTAINS[cd] 'e'", @"\u00c9cole");
    pv("e", @"SELF CONTAINS[d] 'C'", @"\u00c9cole");
    pv("f", @"SELF CONTAINS[d] 'c'", @"\u00c9cole");
    pv("g", @"SELF CONTAINS 'e'", @"\u00c9cole");
}
static void c_str_unicode(void) {
    NSString *composed = @"\u00e9";
    NSString *decomposed = @"e\u0301";
    pv("a", @"SELF CONTAINS 'e'", composed);
    pv("b", @"SELF CONTAINS[d] 'e'", composed);
    pv("c", @"SELF CONTAINS %@", decomposed, composed);
    pv("d", @"SELF CONTAINS[d] %@", decomposed, composed);
    pv("e", @"SELF CONTAINS %@", decomposed, @"\u0301");
}
static void c_str_empty(void) {
    pv("a", @"SELF CONTAINS ''", @"abc");
    pv("b", @"SELF CONTAINS[c] ''", @"abc");
    pv("c", @"SELF CONTAINS ''", @"");
    pv("d", @"SELF CONTAINS 'a'", @"");
}
static void c_collection(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @"x", [NSNull null], nil];
    pv("a", @"SELF CONTAINS 2", a);
    pv("b", @"SELF CONTAINS 9", a);
    pv("c", @"SELF CONTAINS 'x'", a);
    pv("d", @"SELF CONTAINS '1'", a);
    pv("e", @"SELF CONTAINS[c] 'X'", a);
    pv("f", @"SELF CONTAINS nil", a);
    pv("g", @"SELF CONTAINS 1", [NSArray array]);
    NSSet *s = [NSSet setWithObjects:@1, @2, nil];
    pv("h", @"SELF CONTAINS 2", s);
    pv("i", @"SELF CONTAINS 3", s);
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:@1, @"a", @2, @"b", nil];
    pv("j", @"SELF CONTAINS 'a'", d);
    pv("k", @"SELF CONTAINS 1", d);
}
static void c_null_nil(void) {
    pv("a", @"SELF CONTAINS 'x'", [NSNull null]);
    pv("b", @"SELF CONTAINS 'x'", nil);
    pv("c", @"SELF CONTAINS nil", @"abc");
    pv("d", @"SELF CONTAINS nil", [NSArray arrayWithObject:[NSNull null]]);
    pv("e", @"SELF CONTAINS NIL", [NSArray arrayWithObject:@"x"]);
}
static void c_badtypes(void) {
    pv("a", @"SELF CONTAINS 5", [NSNumber numberWithInt:5]);
    pv("b", @"SELF CONTAINS {'a'}", @"abc");
    pv("c", @"SELF CONTAINS 1", @"abc");
    pv("d", @"SELF CONTAINS SELF", @"abc");
}
static void c_compose(void) {
    pv("a", @"NOT (SELF CONTAINS 'zz')", @"Apple");
    pv("b", @"NOT (SELF CONTAINS 'pp')", @"Apple");
    pv("c", @"SELF CONTAINS 'Ap' AND SELF CONTAINS 'le'", @"Apple");
    pv("d", @"SELF CONTAINS 'zz' OR SELF CONTAINS 'le'", @"Apple");
    NSArray *a = [NSArray arrayWithObjects:@"Apple", @"banana", @"Cherry", nil];
    NSPredicate *p = [NSPredicate predicateWithFormat:@"SELF CONTAINS[c] 'an'"];
    printf("e filtered=[%s]\n", [[[a filteredArrayUsingPredicate:p] componentsJoinedByString:@","] UTF8String]);
}
static void c_in_regression(void) {
    pv("a", @"SELF IN {'a','abc'}", @"abc");
    pv("b", @"2 IN SELF", [NSArray arrayWithObjects:@1, @2, nil]);
    pv("c", @"SELF IN 'abc'", @"b");
    pv("d", @"SELF IN {'x'}", @"abc");
}

static void c_regex_replacement(void) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"(a+)(b)?" options:0 error:&e];
    NSString *s = @"aab aa";
    NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
    printf("n=%lu e=%d\n", (unsigned long)[ms count], (int)(e == nil));
    NSTextCheckingResult *m = [ms objectAtIndex:0];
    printf("match=%lu,%lu g1=%lu,%lu g2=%lu,%lu ng=%lu\n",
           (unsigned long)[m range].location, (unsigned long)[m range].length,
           (unsigned long)[m rangeAtIndex:1].location, (unsigned long)[m rangeAtIndex:1].length,
           (unsigned long)[m rangeAtIndex:2].location, (unsigned long)[m rangeAtIndex:2].length,
           (unsigned long)[re numberOfCaptureGroups]);
    for (NSInteger off = 0; off <= 4; off++)
        printf("off=%ld rep=[%s]\n", (long)off,
               [[re replacementStringForResult:m inString:s offset:off template:@"[$1]"] UTF8String]);
    printf("t0=[%s] t2=[%s] t3=[%s]\n",
           [[re replacementStringForResult:m inString:s offset:0 template:@"<$0>"] UTF8String],
           [[re replacementStringForResult:m inString:s offset:0 template:@"<$2>"] UTF8String],
           [[re replacementStringForResult:m inString:s offset:0 template:@"<$3>"] UTF8String]);
    printf("tesc=[%s]\n",
           [[re replacementStringForResult:m inString:s offset:0 template:@"\\$1 $$ \\\\"] UTF8String]);
    printf("esc=[%s] escall=[%s] escnil=[%s]\n",
           [[NSRegularExpression escapedTemplateForString:@"a$b\\c"] UTF8String],
           [[NSRegularExpression escapedTemplateForString:@"$\\$\\"] UTF8String],
           [[NSRegularExpression escapedTemplateForString:@""] UTF8String]);
    @try {
        [re replacementStringForResult:nil inString:s offset:0 template:@"x"];
        printf("nil=noexc\n");
    }
    @catch (NSException *x) { printf("nil=EXC %s\n", [[x name] UTF8String]); }
}

static void c_lock_try(void) {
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

static F142Case cases[] = {
    {"enum", c_enum},
    {"str-basic", c_str_basic},
    {"str-case", c_str_case},
    {"str-diacritic", c_str_diacritic},
    {"str-unicode", c_str_unicode},
    {"str-empty", c_str_empty},
    {"collection", c_collection},
    {"null-nil", c_null_nil},
    {"badtypes", c_badtypes},
    {"compose", c_compose},
    {"in-regression", c_in_regression},
    {"regex-replacement", c_regex_replacement},
    {"lock-try", c_lock_try},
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
