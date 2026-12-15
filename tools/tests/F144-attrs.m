/* SPDX-License-Identifier: MPL-2.0 */
/* F144 differential probe: attributed-string enumeration
   (enumerateAttributesInRange:options:usingBlock: and
   enumerateAttribute:inRange:options:usingBlock:).
   Fork per case; host and guest outputs must match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F144AttrsCase;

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

static NSMutableAttributedString *mk(NSString *s) {
    return [[[NSMutableAttributedString alloc] initWithString:s] autorelease];
}

static void dump_attrs(NSDictionary *d, NSRange r) {
    printf("%lu-%lu k=%lu", (unsigned long)r.location, (unsigned long)r.length,
           (unsigned long)[d count]);
    if ([d count]) {
        NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
        for (NSString *k in keys)
            printf(" %s=%s", [k UTF8String], [[[d objectForKey:k] description] UTF8String]);
    }
    printf(";");
}

static void c_enum_basic(void) {
    NSMutableAttributedString *m = mk(@"hello");
    [m addAttribute:@"k1" value:@"v1" range:NSMakeRange(0, 2)];
    [m addAttribute:@"k2" value:@"v2" range:NSMakeRange(1, 3)];
    [m addAttribute:@"k1" value:@"v3" range:NSMakeRange(4, 1)];
    [m enumerateAttributesInRange:NSMakeRange(0, 5) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\n");
}

static void c_enum_reverse(void) {
    NSMutableAttributedString *m = mk(@"abcde");
    [m addAttribute:@"a" value:@"1" range:NSMakeRange(0, 1)];
    [m addAttribute:@"b" value:@"2" range:NSMakeRange(1, 2)];
    [m addAttribute:@"c" value:@"3" range:NSMakeRange(3, 2)];
    [m enumerateAttributesInRange:NSMakeRange(0, 5)
        options:NSAttributedStringEnumerationReverse
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\n");
}

static void c_enum_clip(void) {
    NSMutableAttributedString *m = mk(@"abcdefgh");
    [m addAttribute:@"x" value:@"X" range:NSMakeRange(1, 6)];
    [m addAttribute:@"y" value:@"Y" range:NSMakeRange(4, 2)];
    printf("plain:");
    [m enumerateAttributesInRange:NSMakeRange(2, 4) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\nnoLongest:");
    [m enumerateAttributesInRange:NSMakeRange(2, 4)
        options:NSAttributedStringEnumerationLongestEffectiveRangeNotRequired
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\nrevClip:");
    [m enumerateAttributesInRange:NSMakeRange(2, 4)
        options:NSAttributedStringEnumerationReverse
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\n");
}

static void c_enum_stop(void) {
    NSMutableAttributedString *m = mk(@"abcdef");
    [m addAttribute:@"a" value:@"1" range:NSMakeRange(0, 2)];
    [m addAttribute:@"b" value:@"2" range:NSMakeRange(2, 2)];
    [m addAttribute:@"c" value:@"3" range:NSMakeRange(4, 2)];
    __block int n = 0;
    [m enumerateAttributesInRange:NSMakeRange(0, 6) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            n++;
            printf("%d:%lu-%lu;", n, (unsigned long)r.location, (unsigned long)r.length);
            if (n == 2) *stop = YES;
        }];
    printf(" n=%d\n", n);
}

static void c_enum_attr(void) {
    NSMutableAttributedString *m = mk(@"abcdef");
    [m addAttribute:@"k" value:@"A" range:NSMakeRange(0, 2)];
    [m addAttribute:@"other" value:@"z" range:NSMakeRange(2, 2)];
    [m addAttribute:@"k" value:@"B" range:NSMakeRange(4, 2)];
    [m enumerateAttribute:@"k" inRange:NSMakeRange(0, 6) options:0
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu v=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "(nil)");
        }];
    printf("\nrev:");
    [m enumerateAttribute:@"k" inRange:NSMakeRange(0, 6)
        options:NSAttributedStringEnumerationReverse
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu v=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "(nil)");
        }];
    printf("\nsub:");
    [m enumerateAttribute:@"k" inRange:NSMakeRange(3, 3) options:0
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu v=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "(nil)");
        }];
    printf("\n");
}

static void c_enum_edge(void) {
    NSMutableAttributedString *e = mk(@"");
    printf("empty:");
    [e enumerateAttributesInRange:NSMakeRange(0, 0) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            printf("%lu-%lu;", (unsigned long)r.location, (unsigned long)r.length);
        }];
    [e enumerateAttribute:@"k" inRange:NSMakeRange(0, 0) options:0
        usingBlock:^(id v, NSRange r, BOOL *stop) {
            printf("%lu-%lu;", (unsigned long)r.location, (unsigned long)r.length);
        }];
    printf("\n");
    NSMutableAttributedString *m = mk(@"abc");
    [m addAttribute:@"k" value:@"v" range:NSMakeRange(0, 2)];
    printf("zero:");
    [m enumerateAttributesInRange:NSMakeRange(1, 0) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            printf("%lu-%lu;", (unsigned long)r.location, (unsigned long)r.length);
        }];
    printf("\natEnd:");
    [m enumerateAttributesInRange:NSMakeRange(3, 0) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            printf("%lu-%lu;", (unsigned long)r.location, (unsigned long)r.length);
        }];
    printf("\npast:");
    [m enumerateAttributesInRange:NSMakeRange(5, 0) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) {
            printf("%lu-%lu;", (unsigned long)r.location, (unsigned long)r.length);
        }];
    printf("\n");
}

static void c_enum_attr_absent(void) {
    NSMutableAttributedString *m = mk(@"abcd");
    [m addAttribute:@"k" value:@"v" range:NSMakeRange(1, 2)];
    [m enumerateAttribute:@"zz" inRange:NSMakeRange(0, 4) options:0
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu v=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? "yes" : "(nil)");
        }];
    printf("\n");
}

static void c_enum_merge(void) {
    NSMutableAttributedString *m = mk(@"abcd");
    [m addAttribute:@"k" value:@"v" range:NSMakeRange(0, 2)];
    [m addAttribute:@"k" value:@"v" range:NSMakeRange(2, 2)];
    printf("plain:");
    [m enumerateAttributesInRange:NSMakeRange(0, 4) options:0
        usingBlock:^(NSDictionary *attrs, NSRange r, BOOL *stop) { dump_attrs(attrs, r); }];
    printf("\n");
}

static void c_enum_attr_merge(void) {
    NSMutableAttributedString *m = mk(@"abcd");
    [m addAttribute:@"k" value:@"A" range:NSMakeRange(0, 2)];
    [m addAttribute:@"other" value:@"z" range:NSMakeRange(0, 2)];
    [m addAttribute:@"k" value:@"A" range:NSMakeRange(2, 2)];
    [m addAttribute:@"other" value:@"w" range:NSMakeRange(2, 2)];
    printf("k:");
    [m enumerateAttribute:@"k" inRange:NSMakeRange(0, 4) options:0
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "nil");
        }];
    printf("\nkNoLongest:");
    [m enumerateAttribute:@"k" inRange:NSMakeRange(0, 4)
        options:NSAttributedStringEnumerationLongestEffectiveRangeNotRequired
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "nil");
        }];
    NSMutableAttributedString *n = mk(@"abcd");
    [n addAttribute:@"x" value:@"1" range:NSMakeRange(0, 2)];
    [n addAttribute:@"y" value:@"2" range:NSMakeRange(2, 2)];
    printf("\nnil:");
    [n enumerateAttribute:@"k" inRange:NSMakeRange(0, 4) options:0
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "nil");
        }];
    printf("\nnilNoLongest:");
    [n enumerateAttribute:@"k" inRange:NSMakeRange(0, 4)
        options:NSAttributedStringEnumerationLongestEffectiveRangeNotRequired
        usingBlock:^(id value, NSRange r, BOOL *stop) {
            printf("%lu-%lu=%s;", (unsigned long)r.location, (unsigned long)r.length,
                   value ? [[value description] UTF8String] : "nil");
        }];
    printf("\n");
}

static F144AttrsCase cases[] = {
    {"enum-basic", c_enum_basic},
    {"enum-merge", c_enum_merge},
    {"enum-attr-merge", c_enum_attr_merge},
    {"enum-reverse", c_enum_reverse},
    {"enum-clip", c_enum_clip},
    {"enum-stop", c_enum_stop},
    {"enum-attr", c_enum_attr},
    {"enum-attr-absent", c_enum_attr_absent},
    {"enum-edge", c_enum_edge},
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
