/* SPDX-License-Identifier: MPL-2.0 */
/* F145 differential probe: predicates (block predicates, predicateFormat
   quoting). Every case runs in a forked child; host and lane outputs must
   match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F145PredCase;

static void run_case(const char *self, const char *name) {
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
        extern const F145PredCase f145pred_cases[];
        for (int i = 0; f145pred_cases[i].name; i++) {
            if (strcmp(f145pred_cases[i].name, name) == 0) {
                @autoreleasepool {
                    @try { f145pred_cases[i].fn(); }
                    @catch (NSException *e) {
                        printf("EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                    }
                    @catch (id e) { printf("EXC other\n"); }
                }
            }
        }
        fflush(stdout);
        _exit(0);
    }
    close(fds[1]);
    static char buf[65536];
    size_t total = 0;
    ssize_t n;
    while (total + 1 < sizeof(buf) &&
           (n = read(fds[0], buf + total, sizeof(buf) - 1 - total)) > 0)
        total += (size_t)n;
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    buf[total] = 0;
    printf("== %s\n", name);
    if (total) fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name,
               WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static NSString *joined(NSArray *a, NSString *sep) { return [a componentsJoinedByString:sep]; }

static void block_eval(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [o length] > 2;
    }];
    NSArray *a = [NSArray arrayWithObjects:@"ab", @"abc", @"abcd", nil];
    printf("block=[%s]\n", [joined([a filteredArrayUsingPredicate:p], @",") UTF8String]);
}
static void block_bindings(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [o intValue] > [[b objectForKey:@"limit"] intValue];
    }];
    NSDictionary *vars = [NSDictionary dictionaryWithObject:@4 forKey:@"limit"];
    printf("plain=%d,%d,%d\n", (int)[p evaluateWithObject:@1], (int)[p evaluateWithObject:@5],
           (int)[p evaluateWithObject:@9]);
    printf("bound=%d,%d,%d\n",
           (int)[p evaluateWithObject:@1 substitutionVariables:vars],
           (int)[p evaluateWithObject:@5 substitutionVariables:vars],
           (int)[p evaluateWithObject:@9 substitutionVariables:vars]);
}
static void block_format(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) { return YES; }];
    const char *fmt = [[p predicateFormat] UTF8String];
    const char *desc = [[p description] UTF8String];
    printf("fmt_prefix=%d fmt_addr=%d desc_eq=%d\n",
           (int)(fmt && strncmp(fmt, "BLOCKPREDICATE(", 15) == 0),
           (int)(fmt && strstr(fmt, "0x") != NULL),
           (int)(desc && fmt && strcmp(desc, fmt) == 0));
}
static void block_copy(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [o isEqual:@"x"];
    }];
    NSPredicate *q = [[p copy] autorelease];
    printf("copy=%d eval=%d,%d\n", (int)(q != nil),
           (int)[q evaluateWithObject:@"x"], (int)[q evaluateWithObject:@"y"]);
}
static void quote_basic(void) {
    NSPredicate *p = [NSPredicate predicateWithFormat:@"age > 30 AND name BEGINSWITH 'A'"];
    printf("fmt=%s\n", [[p predicateFormat] UTF8String]);
}
static void quote_embedded(void) {
    NSPredicate *p = [NSPredicate predicateWithFormat:@"name == %@", @"O'Brien"];
    printf("fmt=%s\n", [[p predicateFormat] UTF8String]);
    printf("eval=%d\n", (int)[p evaluateWithObject:
        [NSDictionary dictionaryWithObject:@"O'Brien" forKey:@"name"]]);
    printf("q=%s\n",
           [[[NSPredicate predicateWithFormat:@"SELF CONTAINS 'a b'"] predicateFormat] UTF8String]);
}
static void quote_specials(void) {
    NSArray *vals = [NSArray arrayWithObjects:@"plain", @"a b", @"it's", @"say \"hi\"", @"back\\slash",
                     @"tab\there", @"", nil];
    for (NSString *v in vals) {
        NSPredicate *p = [NSPredicate predicateWithFormat:@"SELF == %@", v];
        printf("[%s] -> %s\n", [v UTF8String], [[p predicateFormat] UTF8String]);
    }
}

const F145PredCase f145pred_cases[] = {
    {"block-eval", block_eval}, {"block-bindings", block_bindings},
    {"block-format", block_format}, {"block-copy", block_copy},
    {"quote-basic", quote_basic}, {"quote-embedded", quote_embedded},
    {"quote-specials", quote_specials},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc == 3 && strcmp(argv[1], "--case") == 0) {
        for (int i = 0; f145pred_cases[i].name; i++) {
            if (strcmp(f145pred_cases[i].name, argv[2]) == 0) {
                @autoreleasepool {
                    @try { f145pred_cases[i].fn(); }
                    @catch (NSException *e) {
                        printf("EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                    }
                }
            }
        }
        return 0;
    }
    for (int i = 0; f145pred_cases[i].name; i++)
        run_case(argv[0], f145pred_cases[i].name);
    return 0;
}
