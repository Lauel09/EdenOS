/* SPDX-License-Identifier: MPL-2.0 */
/* F145 differential probe: KVC/KVO/invocation crash isolation. Every case
   runs in a forked child, so a crash is reported instead of killing the run.
   Run on the host Mac and against the lane-built Foundation; outputs must
   match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <math.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F145Case;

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
        extern const F145Case f145_cases[];
        for (int i = 0; f145_cases[i].name; i++) {
            if (strcmp(f145_cases[i].name, name) == 0) {
                @autoreleasepool {
                    @try { f145_cases[i].fn(); }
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

/* ---------- KVC ---------- */
static void kvc_path(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObject:
        [NSDictionary dictionaryWithObject:@3 forKey:@"b"] forKey:@"a"];
    printf("path=%s\n", [[[d valueForKeyPath:@"a.b"] description] UTF8String]);
}
static void kvc_length(void) {
    printf("length=%s\n", [[[@"abc" valueForKey:@"length"] description] UTF8String]);
}
static void kvc_missing(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObject:@1 forKey:@"a"];
    printf("missing=%s\n", [[d valueForKey:@"zz"] description] ? "?" : "nil");
}
static void kvc_operator_count(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("count=%s\n", [[[a valueForKeyPath:@"@count"] description] UTF8String]);
}
static void kvc_operator_sum(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("sum=%s\n", [[[a valueForKeyPath:@"@sum.self"] description] UTF8String]);
}
static void kvc_operator_avg(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("avg=%s\n", [[[a valueForKeyPath:@"@avg.self"] description] UTF8String]);
}
static void kvc_operator_max(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("max=%s\n", [[[a valueForKeyPath:@"@max.self"] description] UTF8String]);
}
static void kvc_operator_min(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, @4, nil];
    printf("min=%s\n", [[[a valueForKeyPath:@"@min.self"] description] UTF8String]);
}
static void kvc_operator_distinct(void) {
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @1, @3, nil];
    NSArray *d = [a valueForKeyPath:@"@distinctUnionOfObjects.self"];
    NSArray *sorted = [d sortedArrayUsingSelector:@selector(compare:)];
    printf("distinct=%s\n", [[sorted description] UTF8String]);
}
static void kvc_distinct_more(void) {
    NSArray *a = [NSArray arrayWithObjects:@"b", @"a", @"b", @"c", nil];
    NSArray *d = [a valueForKeyPath:@"@distinctUnionOfObjects.self"];
    NSArray *sorted = [d sortedArrayUsingSelector:@selector(compare:)];
    printf("n=%lu sorted=%s\n", (unsigned long)[d count], [[sorted description] UTF8String]);
}
static void pred_quote_more(void) {
    const char *strs[] = {"O'Brien", "a\"b", "a\\b", "plain", "a b", "\n\t", ""};
    int i;
    for (i = 0; i < 7; i++) {
        NSPredicate *q = [NSPredicate predicateWithFormat:@"SELF == %@",
            [NSString stringWithUTF8String:strs[i]]];
        printf("q[%d]=[%s]\n", i, [[q predicateFormat] UTF8String]);
    }
    NSPredicate *n = [NSPredicate predicateWithFormat:@"SELF IN %@",
        [NSArray arrayWithObjects:@"a", @"b c", nil]];
    printf("arr=[%s]\n", [[n predicateFormat] UTF8String]);
}
static void pred_block_more(void) {
    NSPredicate *p = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [o intValue] > 1;
    }];
    NSArray *a = [NSArray arrayWithObjects:@1, @2, @3, nil];
    NSArray *filtered = [a filteredArrayUsingPredicate:p];
    NSUInteger i;
    printf("filter=%lu:", (unsigned long)[filtered count]);
    for (i = 0; i < [filtered count]; i++)
        printf("%s,", [[[filtered objectAtIndex:i] description] UTF8String]);
    printf("\n");
    printf("ev=%d,%d\n", (int)[p evaluateWithObject:@1], (int)[p evaluateWithObject:@2]);
    NSPredicate *ps = [p predicateWithSubstitutionVariables:
        [NSDictionary dictionaryWithObject:@7 forKey:@"x"]];
    printf("sub=%d\n", (int)[ps evaluateWithObject:@5]);
    NSPredicate *c = [[p copy] autorelease];
    printf("copy=%d eval=%d\n", (int)(c != p), (int)[c evaluateWithObject:@9]);
    NSPredicate *compound = [NSCompoundPredicate andPredicateWithSubpredicates:
        [NSArray arrayWithObjects:p, [NSPredicate predicateWithFormat:@"SELF < 3"], nil]];
    printf("and=%d,%d\n", (int)[compound evaluateWithObject:@2],
           (int)[compound evaluateWithObject:@4]);
}

/* ---------- KVO ---------- */
@interface F145Subject : NSObject {
    int _value;
    NSMutableArray *_items;
}
- (int)value;
- (void)setValue:(int)v;
- (NSMutableArray *)items;
@end
@implementation F145Subject
- (id)init { if ((self = [super init])) _items = [[NSMutableArray alloc] init]; return self; }
- (int)value { return _value; }
- (void)setValue:(int)v { _value = v; }
- (NSMutableArray *)items { return _items; }
- (void)dealloc { [_items release]; [super dealloc]; }
@end

@interface F145Observer : NSObject {
@public
    NSMutableString *_log;
    int _ctxHits;
}
- (void)observeValueForKeyPath:(NSString *)kp ofObject:(id)o change:(NSDictionary *)ch context:(void *)ctx;
@end
@implementation F145Observer
- (id)init { if ((self = [super init])) _log = [[NSMutableString alloc] init]; return self; }
- (void)observeValueForKeyPath:(NSString *)kp ofObject:(id)o change:(NSDictionary *)ch context:(void *)ctx {
    if (ctx == (void *)0x1234) _ctxHits++;
    [_log appendFormat:@"%@:%@:%@:%@;", kp, [ch objectForKey:NSKeyValueChangeKindKey],
        [ch objectForKey:NSKeyValueChangeOldKey], [ch objectForKey:NSKeyValueChangeNewKey]];
}
- (void)dealloc { [_log release]; [super dealloc]; }
@end

static void kvo_add(void) {
    F145Subject *s = [[[F145Subject alloc] init] autorelease];
    F145Observer *o = [[[F145Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"value"
           options:NSKeyValueObservingOptionOld | NSKeyValueObservingOptionNew
           context:(void *)0x1234];
    printf("added\n");
    [s removeObserver:o forKeyPath:@"value"];
}
static void kvo_set_direct(void) {
    F145Subject *s = [[[F145Subject alloc] init] autorelease];
    F145Observer *o = [[[F145Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"value"
           options:NSKeyValueObservingOptionOld | NSKeyValueObservingOptionNew
           context:(void *)0x1234];
    [s setValue:5];
    printf("log=%s ctx=%d\n", [o->_log UTF8String], o->_ctxHits);
    [s removeObserver:o forKeyPath:@"value"];
}
static void kvo_set_kvc(void) {
    F145Subject *s = [[[F145Subject alloc] init] autorelease];
    F145Observer *o = [[[F145Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"value"
           options:NSKeyValueObservingOptionOld | NSKeyValueObservingOptionNew
           context:(void *)0x1234];
    [s setValue:[NSNumber numberWithInt:9] forKey:@"value"];
    printf("log=%s ctx=%d\n", [o->_log UTF8String], o->_ctxHits);
    [s removeObserver:o forKeyPath:@"value"];
}
static void kvo_items(void) {
    F145Subject *s = [[[F145Subject alloc] init] autorelease];
    F145Observer *o = [[[F145Observer alloc] init] autorelease];
    [s addObserver:o forKeyPath:@"items" options:NSKeyValueObservingOptionNew context:NULL];
    [[s mutableArrayValueForKey:@"items"] addObject:@"x"];
    printf("items=%s\n", [o->_log UTF8String]);
    [s removeObserver:o forKeyPath:@"items"];
}

/* ---------- NSInvocation ---------- */
@interface F145Adder : NSObject
- (int)addOne:(int)x;
@end
@implementation F145Adder
- (int)addOne:(int)x { return x + 1; }
@end

static void inv_sig(void) {
    F145Adder *a = [[[F145Adder alloc] init] autorelease];
    NSMethodSignature *sig = [a methodSignatureForSelector:@selector(addOne:)];
    printf("args=%lu ret=%s\n", (unsigned long)[sig numberOfArguments], [sig methodReturnType]);
}
static void inv_create(void) {
    F145Adder *a = [[[F145Adder alloc] init] autorelease];
    NSMethodSignature *sig = [a methodSignatureForSelector:@selector(addOne:)];
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    printf("created=%d sig=%d\n", (int)(inv != nil), (int)([inv methodSignature] == sig));
}
static void inv_set(void) {
    F145Adder *a = [[[F145Adder alloc] init] autorelease];
    NSMethodSignature *sig = [a methodSignatureForSelector:@selector(addOne:)];
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    [inv setTarget:a];
    [inv setSelector:@selector(addOne:)];
    int arg = 41;
    [inv setArgument:&arg atIndex:2];
    printf("target=%d sel=%d\n", (int)([inv target] == a),
           (int)([inv selector] == @selector(addOne:)));
    int back = 0;
    [inv getArgument:&back atIndex:2];
    printf("arg=%d\n", back);
}
static void inv_invoke(void) {
    F145Adder *a = [[[F145Adder alloc] init] autorelease];
    NSMethodSignature *sig = [a methodSignatureForSelector:@selector(addOne:)];
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    [inv setTarget:a];
    [inv setSelector:@selector(addOne:)];
    int arg = 41, ret = 0;
    [inv setArgument:&arg atIndex:2];
    [inv invoke];
    [inv getReturnValue:&ret];
    printf("ret=%d\n", ret);
}

/* ---------- format / decimal / encoding ---------- */
static void fmt_nil(void) {
    printf("obj=[%s] null=[%s] str=[%s]\n",
        [[NSString stringWithFormat:@"%@", nil] UTF8String],
        [[NSString stringWithFormat:@"%@", [NSNull null]] UTF8String],
        [[NSString stringWithFormat:@"%@", @"x"] UTF8String]);
    printf("pad=[%s] left=[%s]\n",
        [[NSString stringWithFormat:@"%10@", nil] UTF8String],
        [[NSString stringWithFormat:@"%-10@", nil] UTF8String]);
    printf("padstr=[%s] leftstr=[%s]\n",
        [[NSString stringWithFormat:@"%10@", @"x"] UTF8String],
        [[NSString stringWithFormat:@"%-10@", @"x"] UTF8String]);
}
static void decimal_more(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.1"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.2"];
    NSDecimalNumber *neg = [NSDecimalNumber decimalNumberWithString:@"-2.2"];
    NSDecimalNumber *nan = [NSDecimalNumber notANumber];
    printf("mul=%s neg=%s zero=%s\n",
        [[[a decimalNumberByMultiplyingBy:b] stringValue] UTF8String],
        [[[a decimalNumberByMultiplyingBy:neg] stringValue] UTF8String],
        [[[a decimalNumberByMultiplyingBy:[NSDecimalNumber zero]] stringValue] UTF8String]);
    printf("nanstr=%s nandbl=%d naneq=%d naneqone=%d nancmp=%ld\n",
        [[nan stringValue] UTF8String], (int)isnan([nan doubleValue]),
        (int)[nan isEqualToNumber:nan], (int)[nan isEqualToNumber:[NSDecimalNumber one]],
        (long)[nan compare:[NSDecimalNumber one]]);
    @try {
        printf("nanmul=%s\n", [[[nan decimalNumberByMultiplyingBy:a] stringValue] UTF8String]);
    } @catch (NSException *e) {
        printf("nanmul=EXC %s\n", [[e name] UTF8String]);
    }
    @try {
        printf("nanadd=%s\n", [[[nan decimalNumberByAdding:a] stringValue] UTF8String]);
    } @catch (NSException *e) {
        printf("nanadd=EXC %s\n", [[e name] UTF8String]);
    }
}
static void fmt_locale(void) {
    NSLocale *us = [[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease];
    NSNumberFormatter *nf = [[[NSNumberFormatter alloc] init] autorelease];
    [nf setLocale:us];
    [nf setNumberStyle:NSNumberFormatterDecimalStyle];
    printf("dec=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:1234567.89]] UTF8String]);
    printf("parse=%s\n", [[[nf numberFromString:@"1,234.5"] description] UTF8String]);
    [nf setMaximumFractionDigits:2];
    [nf setMinimumFractionDigits:1];
    printf("frac=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:3.14159]] UTF8String]);
    [nf setNumberStyle:NSNumberFormatterCurrencyStyle];
    [nf setCurrencyCode:@"USD"];
    printf("cur=%s\n", [[nf stringFromNumber:[NSNumber numberWithDouble:12.5]] UTF8String]);
}
static void str_enc_lossy(void) {
    NSData *a = [@"héllo" dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:YES];
    const unsigned char *p = [a bytes];
    NSUInteger i;
    printf("len=%lu", (unsigned long)[a length]);
    for (i = 0; i < [a length]; i++) printf(" %02x", p[i]);
    printf("\n");
    printf("strict=%d\n", (int)([@"abc" dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO] != nil));
}

/* ---------- descriptions ---------- */
static void printAddressNormalized(const char *label, NSString *desc) {
    const char *s = [desc UTF8String];
    const char *p = strstr(s, "0x");
    printf("%s=", label);
    if (p == NULL) { printf("%s\n", s); return; }
    fwrite(s, 1, (size_t)(p - s), stdout);
    printf("0xP");
    p += 2;
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F'))
        p++;
    printf("%s\n", p);
}
static void data_desc(void) {
    unsigned char buf[30];
    int i;
    for (i = 0; i < 30; i++) buf[i] = (unsigned char)(0x10 + i);
    printf("d0=%s\n", [[[NSData data] description] UTF8String]);
    printf("d5=%s\n", [[[NSData dataWithBytes:buf length:5] description] UTF8String]);
    printf("d24=%s\n", [[[NSData dataWithBytes:buf length:24] description] UTF8String]);
    printf("d25=%s\n", [[[NSData dataWithBytes:buf length:25] description] UTF8String]);
}
static void value_desc(void) {
    int iv = 7;
    printf("pt=%s\n", [[[NSValue valueWithPoint:NSMakePoint(1.5, -2.25)] description] UTF8String]);
    printf("sz=%s\n", [[[NSValue valueWithSize:NSMakeSize(3, 4)] description] UTF8String]);
    printf("rc=%s\n", [[[NSValue valueWithRect:NSMakeRect(0.5, -1.5, 2.25, 3.125)] description] UTF8String]);
    printf("rg=%s\n", [[[NSValue valueWithRange:NSMakeRange(1234567890, 987654321)] description] UTF8String]);
    printf("int=%s\n", [[[NSValue valueWithBytes:&iv objCType:@encode(int)] description] UTF8String]);
}
static void indexpath_desc(void) {
    NSIndexPath *a = [[NSIndexPath indexPathWithIndex:1] indexPathByAddingIndex:4];
    NSIndexPath *b = [NSIndexPath indexPathWithIndexes:(NSUInteger[]){1, 4, 2} length:3];
    NSIndexPath *z = [NSIndexPath indexPathWithIndex:0];
    printf("cmp=%ld,%ld,%ld,%ld\n", (long)[a compare:b], (long)[b compare:a],
        (long)[a compare:a], (long)[a compare:z]);
    printAddressNormalized("desc", [a description]);
}
static void notif_desc(void) {
    NSNotification *n1 = [NSNotification notificationWithName:@"N" object:nil];
    NSNotification *n2 = [NSNotification notificationWithName:@"N" object:@"o" userInfo:nil];
    NSNotification *n3 = [NSNotification notificationWithName:@"N"
        object:[NSArray arrayWithObjects:@1, @2, nil]
        userInfo:[NSDictionary dictionaryWithObject:@"v" forKey:@"k"]];
    printAddressNormalized("n1", [n1 description]);
    printAddressNormalized("n2", [n2 description]);
    printAddressNormalized("n3", [n3 description]);
}
static void decimal_div0(void) {
    @try {
        [[NSDecimalNumber one] decimalNumberByDividingBy:[NSDecimalNumber zero]];
    } @catch (NSException *e) {
        printf("exc=%s reason=%s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
}

const F145Case f145_cases[] = {
    {"kvc-path", kvc_path}, {"kvc-length", kvc_length}, {"kvc-missing", kvc_missing},
    {"kvc-count", kvc_operator_count}, {"kvc-sum", kvc_operator_sum},
    {"kvc-avg", kvc_operator_avg}, {"kvc-max", kvc_operator_max},
    {"kvc-min", kvc_operator_min}, {"kvc-distinct", kvc_operator_distinct},
    {"kvc-distinct-more", kvc_distinct_more},
    {"pred-quote-more", pred_quote_more}, {"pred-block-more", pred_block_more},
    {"kvo-add", kvo_add}, {"kvo-set-direct", kvo_set_direct},
    {"kvo-set-kvc", kvo_set_kvc}, {"kvo-items", kvo_items},
    {"inv-sig", inv_sig}, {"inv-create", inv_create}, {"inv-set", inv_set},
    {"inv-invoke", inv_invoke},
    {"fmt-nil", fmt_nil}, {"fmt-locale", fmt_locale}, {"decimal-more", decimal_more},
    {"str-enc-lossy", str_enc_lossy},
    {"data-desc", data_desc}, {"value-desc", value_desc},
    {"indexpath-desc", indexpath_desc}, {"notif-desc", notif_desc},
    {"decimal-div0", decimal_div0},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc == 3 && strcmp(argv[1], "--case") == 0) {
        for (int i = 0; f145_cases[i].name; i++) {
            if (strcmp(f145_cases[i].name, argv[2]) == 0) {
                @autoreleasepool {
                    @try { f145_cases[i].fn(); }
                    @catch (NSException *e) {
                        printf("EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                    }
                }
            }
        }
        return 0;
    }
    for (int i = 0; f145_cases[i].name; i++)
        run_case(argv[0], f145_cases[i].name);
    return 0;
}
