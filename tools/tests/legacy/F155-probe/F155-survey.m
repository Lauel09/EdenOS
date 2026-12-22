/* SPDX-License-Identifier: MPL-2.0 */
/* F155 survey: Foundation breadth-28 differential probe (fork per case).
   Host golden = two identical host runs, -AppleLocale en_US pinned. */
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
static void Perr(const char *label, NSError *e) {
    if (!e) { printf("%s=(nil)\n", label); return; }
    printf("%s domain=%s code=%ld desc=[%s]\n", label,
           [[e domain] UTF8String], (long)[e code],
           [[[e localizedDescription] description] UTF8String]);
}
static NSString *numDesc(id v) {
    if (!v) return @"nil";
    if ([v isKindOfClass:[NSNumber class]])
        return [NSString stringWithFormat:@"%@(t=%s)", v, [(NSNumber *)v objCType]];
    if ([v isKindOfClass:[NSArray class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"["];
        for (id x in [[v sortedArrayUsingSelector:@selector(compare:)] isKindOfClass:[NSArray class]] ? v : v)
            [ms appendFormat:@"%@;", numDesc(x)];
        return [ms stringByAppendingString:@"]"];
    }
    return [v description];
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
    if ([obj isKindOfClass:[NSData class]])
        return [NSString stringWithFormat:@"<data:%lu>", (unsigned long)[obj length]];
    if ([obj isKindOfClass:[NSDate class]])
        return [NSString stringWithFormat:@"<date:%.0f>", [obj timeIntervalSince1970]];
    return [obj description];
}
static const char *kindOf(id v) {
    if (!v) return "nil";
    if ([v isKindOfClass:[NSDictionary class]]) return "dict";
    if ([v isKindOfClass:[NSArray class]]) return "array";
    if ([v isKindOfClass:[NSString class]]) return "string";
    if ([v isKindOfClass:[NSNumber class]]) return "number";
    if ([v isKindOfClass:[NSDate class]]) return "date";
    if ([v isKindOfClass:[NSData class]]) return "data";
    if ([v isKindOfClass:[NSNull class]]) return "null";
    return "other";
}
static void run_case(const char *self, const char *name);

static void case_body(const char *name) {
    extern const Case cases[];
    for (int i = 0; cases[i].name; i++) {
        if (strcmp(cases[i].name, name) == 0) {
            @autoreleasepool {
                @try { cases[i].fn(); }
                @catch (NSException *e) {
                    printf("EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                }
                @catch (id e) { printf("EXC other\n"); }
            }
            return;
        }
    }
}
static void run_case(const char *self, const char *name) {
    char path[] = "/tmp/F155-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(15);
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

/* ---------- JSON remaining options ---------- */
static void jsonReadLine(NSString *s, NSJSONReadingOptions opt, const char *label) {
    NSError *e = nil;
    id v = [NSJSONSerialization JSONObjectWithData:[s dataUsingEncoding:NSUTF8StringEncoding]
                                           options:opt error:&e];
    printf("%s in=[%s] -> ", label, [s UTF8String]);
    if (!v) { printf("nil "); Perr("err", e); return; }
    printf("ok %s kind=%s\n", [sortedDesc(v) UTF8String], kindOf(v));
}
static void c_json3_tld(void) {
    NSJSONReadingOptions tld = NSJSONReadingTopLevelDictionaryAssumed;
    jsonReadLine(@"{\"a\":1}", tld, "tldNormal");
    jsonReadLine(@"\"a\":1", tld, "tldBarePair");
    jsonReadLine(@"\"a\":1,\"b\":2", tld, "tldTwoPairs");
    jsonReadLine(@"\"a\":1", 0, "barePairNoOpt");
    jsonReadLine(@"[1,2]", tld, "tldArray");
    jsonReadLine(@"123", tld, "tldNumber");
    jsonReadLine(@"\"hi\"", tld, "tldString");
    jsonReadLine(@"{}", tld, "tldEmptyDict");
    jsonReadLine(@"", tld, "tldEmpty");
    jsonReadLine(@"{", tld, "tldOpenBrace");
    jsonReadLine(@"\"a\":[1,{\"x\":true}]", tld, "tldNested");
    jsonReadLine(@"\"a\":1", tld | NSJSONReadingMutableContainers, "tldMut");
    jsonReadLine(@"123", NSJSONReadingFragmentsAllowed, "fragNum");
    jsonReadLine(@"\"s\"", NSJSONReadingFragmentsAllowed, "fragStr");
    jsonReadLine(@"true", NSJSONReadingFragmentsAllowed, "fragBool");
    jsonReadLine(@"null", NSJSONReadingFragmentsAllowed, "fragNull");
    jsonReadLine(@"  [1]  ", NSJSONReadingFragmentsAllowed, "fragArrWs");
}
static void c_json3_stream(void) {
    NSError *e = nil;
    printf("validDict=%d validArr=%d validStr=%d validNan=%d validDate=%d validBadKey=%d validNullLeaf=%d\n",
           [NSJSONSerialization isValidJSONObject:@{@"a": @1}],
           [NSJSONSerialization isValidJSONObject:@[@1, @"x"]],
           [NSJSONSerialization isValidJSONObject:@"justastring"],
           [NSJSONSerialization isValidJSONObject:@[@(0.0/0.0)]],
           [NSJSONSerialization isValidJSONObject:[NSDictionary dictionaryWithObject:@1 forKey:[NSDate dateWithTimeIntervalSince1970:0]]],
           [NSJSONSerialization isValidJSONObject:[NSDictionary dictionaryWithObject:@2 forKey:@[@1]]],
           [NSJSONSerialization isValidJSONObject:@{@"a": [NSNull null]}]);
    NSData *inData = [@"{\"s\":[1,2]}" dataUsingEncoding:NSUTF8StringEncoding];
    NSInputStream *is = [NSInputStream inputStreamWithData:inData];
    [is open];
    id v = [NSJSONSerialization JSONObjectWithStream:is options:0 error:&e];
    printf("streamRead=%s errNil=%d\n", [sortedDesc(v) UTF8String], e == nil);
    [is close];
    NSMutableData *outData = [NSMutableData data];
    NSOutputStream *os = [NSOutputStream outputStreamToMemory];
    [os open];
    NSInteger n = [NSJSONSerialization writeJSONObject:@{@"b": @2, @"a": @1} toStream:os options:0 error:&e];
    NSData *written = [os propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    printf("streamWrite n=%ld data=[%s] errNil=%d\n", (long)n,
           [[[NSString alloc] initWithData:written encoding:NSUTF8StringEncoding] UTF8String], e == nil);
    [os close];
    (void)outData;
    @try { id x = [NSJSONSerialization JSONObjectWithStream:nil options:0 error:&e]; printf("nilStreamRead=%s\n", [sortedDesc(x) UTF8String]); }
    @catch (NSException *ex) { printf("nilStreamRead EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { NSInteger m = [NSJSONSerialization writeJSONObject:@{} toStream:nil options:0 error:&e]; printf("nilStreamWrite=%ld\n", (long)m); }
    @catch (NSException *ex) { printf("nilStreamWrite EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* lone surrogate string write */
    unichar bad[2] = {0xD800, 'x'};
    NSString *badStr = [NSString stringWithCharacters:bad length:2];
    e = nil;
    @try {
        NSData *d = [NSJSONSerialization dataWithJSONObject:@{@"s": badStr} options:0 error:&e];
        printf("surrogateWrite=[%s]\n", d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] UTF8String] : "(nil)");
    } @catch (NSException *ex) { printf("surrogateWrite EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    Perr("surrogateErr", e);
    NSArray *nums = @[@(1e20), @(1e-7), @(0.0001), @(-0.0), @(123456789.123456789),
                      [NSNumber numberWithUnsignedLongLong:18446744073709551615ULL],
                      [NSNumber numberWithFloat:1.5f], @YES, @NO];
    e = nil;
    NSData *nd = [NSJSONSerialization dataWithJSONObject:nums options:0 error:&e];
    printf("numWrite=[%s]\n", [[[NSString alloc] initWithData:nd encoding:NSUTF8StringEncoding] UTF8String]);
    Perr("numErr", e);
    /* stream read of fragment without option */
    NSInputStream *is2 = [NSInputStream inputStreamWithData:[@"42" dataUsingEncoding:NSUTF8StringEncoding]];
    [is2 open];
    e = nil;
    id fv = [NSJSONSerialization JSONObjectWithStream:is2 options:NSJSONReadingFragmentsAllowed error:&e];
    printf("streamFrag=%s kind=%s\n", [sortedDesc(fv) UTF8String], kindOf(fv));
    [is2 close];
}

/* ---------- NSExpression functions (remaining predefined) ---------- */
static NSExpression *cexpr(id v) { return [NSExpression expressionForConstantValue:v]; }
static void fnLine(NSString *fn, NSArray *args, id obj) {
    @try {
        NSExpression *e = [NSExpression expressionForFunction:fn arguments:args];
        id v = [e expressionValueWithObject:obj context:nil];
        printf("fn [%s] -> %s desc=[%s]\n", [fn UTF8String], [numDesc(v) UTF8String], [[e description] UTF8String]);
    } @catch (NSException *ex) {
        printf("fn [%s] EXC %s: %s\n", [fn UTF8String], [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}
static void c_pred3_fns(void) {
    fnLine(@"sum:", @[cexpr(@[@1, @2, @3])], nil);
    fnLine(@"average:", @[cexpr(@[@1.0, @2.0, @3.0])], nil);
    fnLine(@"average:", @[cexpr(@[])], nil);
    fnLine(@"count:", @[cexpr(@[@"a", @"b", @"c"])], nil);
    fnLine(@"count:", @[cexpr(@42)], nil);
    fnLine(@"min:", @[cexpr(@[@3, @1, @2])], nil);
    fnLine(@"max:", @[cexpr(@[@3, @1, @2])], nil);
    fnLine(@"min:", @[cexpr(@[])], nil);
    fnLine(@"median:", @[cexpr(@[@3, @1, @2])], nil);
    fnLine(@"median:", @[cexpr(@[@4, @1, @3, @2])], nil);
    fnLine(@"median:", @[cexpr(@[])], nil);
    fnLine(@"mode:", @[cexpr(@[@1, @2, @2, @3, @3, @3])], nil);
    fnLine(@"stddev:", @[cexpr(@[@1, @2, @3, @4, @5])], nil);
    fnLine(@"abs:", @[cexpr(@-3.5)], nil);
    fnLine(@"sqrt:", @[cexpr(@16)], nil);
    fnLine(@"log:", @[cexpr(@1000)], nil);
    fnLine(@"ln:", @[cexpr(@2.718281828459045)], nil);
    fnLine(@"exp:", @[cexpr(@0)], nil);
    fnLine(@"floor:", @[cexpr(@-1.5)], nil);
    fnLine(@"ceiling:", @[cexpr(@-1.5)], nil);
    fnLine(@"trunc:", @[cexpr(@-1.5)], nil);
    fnLine(@"raise:toPower:", @[cexpr(@2), cexpr(@10)], nil);
    fnLine(@"add:to:", @[cexpr(@2), cexpr(@3)], nil);
    fnLine(@"from:subtract:", @[cexpr(@10), cexpr(@3)], nil);
    fnLine(@"multiply:by:", @[cexpr(@4), cexpr(@2.5)], nil);
    fnLine(@"divide:by:", @[cexpr(@1), cexpr(@3)], nil);
    fnLine(@"divide:by:", @[cexpr(@1), cexpr(@0)], nil);
    fnLine(@"modulus:by:", @[cexpr(@10), cexpr(@3)], nil);
    fnLine(@"modulus:by:", @[cexpr(@-10), cexpr(@3)], nil);
    fnLine(@"bitwiseAnd:with:", @[cexpr(@12), cexpr(@10)], nil);
    fnLine(@"bitwiseOr:with:", @[cexpr(@12), cexpr(@10)], nil);
    fnLine(@"bitwiseXor:with:", @[cexpr(@12), cexpr(@10)], nil);
    fnLine(@"leftshift:by:", @[cexpr(@1), cexpr(@5)], nil);
    fnLine(@"rightshift:by:", @[cexpr(@256), cexpr(@2)], nil);
    fnLine(@"onesComplement:", @[cexpr(@5)], nil);
    fnLine(@"uppercase:", @[cexpr(@"aBc")], nil);
    fnLine(@"lowercase:", @[cexpr(@"aBc")], nil);
    fnLine(@"canonical:", @[cexpr(@"Caf\u00e9")], nil);
    fnLine(@"canonical:", @[cexpr(@"Cafe\u0301")], nil);
    fnLine(@"length:", @[cexpr(@"hello")], nil);
    fnLine(@"noindex:", @[cexpr(@7)], nil);
    fnLine(@"nosuchfn:", @[cexpr(@1)], nil);
    fnLine(@"sum", @[cexpr(@[@1])], nil);
    fnLine(@"count:", @[[NSExpression expressionForKeyPath:@"tags"]], @{@"tags": @[@"x", @"y"]});
    fnLine(@"sum:", @[[NSExpression expressionForKeyPath:@"vals"]], @{@"vals": @[@1.5, @2.5]});
}

/* ---------- NSExpression remaining factories ---------- */
static NSExpression *fmtExprHelper(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSExpression *e = [NSExpression expressionWithFormat:fmt arguments:ap];
    va_end(ap);
    return e;
}
static void c_pred3_expr2(void) {
    NSDictionary *o = @{@"age": @20, @"name": @"Alice",
                        @"tags": @[@"red", @"blue"], @"setA": [NSSet setWithObjects:@1, @2, @3, nil],
                        @"setB": [NSSet setWithObjects:@2, @4, nil]};
    @try {
        NSExpression *agg = [NSExpression expressionForAggregate:@[cexpr(@1), [NSExpression expressionForKeyPath:@"age"], cexpr(@"z")]];
        id v = [agg expressionValueWithObject:o context:nil];
        printf("agg type=%lu val=%s desc=[%s]\n", (unsigned long)[agg expressionType],
               [sortedDesc(v) UTF8String], [[agg description] UTF8String]);
    } @catch (NSException *ex) { printf("agg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *u = [NSExpression expressionForUnionSet:[NSExpression expressionForKeyPath:@"setA"] with:[NSExpression expressionForKeyPath:@"setB"]];
        id v = [u expressionValueWithObject:o context:nil];
        NSString *s = [[[(NSSet *)v allObjects] sortedArrayUsingSelector:@selector(compare:)] description];
        printf("union type=%lu val=%s desc=[%s]\n", (unsigned long)[u expressionType], [s UTF8String], [[u description] UTF8String]);
    } @catch (NSException *ex) { printf("union EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *i = [NSExpression expressionForIntersectSet:[NSExpression expressionForKeyPath:@"setA"] with:[NSExpression expressionForKeyPath:@"setB"]];
        id v = [i expressionValueWithObject:o context:nil];
        NSString *s = [[[(NSSet *)v allObjects] sortedArrayUsingSelector:@selector(compare:)] description];
        printf("intersect type=%lu val=%s\n", (unsigned long)[i expressionType], [s UTF8String]);
    } @catch (NSException *ex) { printf("intersect EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *m = [NSExpression expressionForMinusSet:[NSExpression expressionForKeyPath:@"setA"] with:[NSExpression expressionForKeyPath:@"setB"]];
        id v = [m expressionValueWithObject:o context:nil];
        NSString *s = [[[(NSSet *)v allObjects] sortedArrayUsingSelector:@selector(compare:)] description];
        printf("minus type=%lu val=%s\n", (unsigned long)[m expressionType], [s UTF8String]);
    } @catch (NSException *ex) { printf("minus EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *ak = [NSExpression expressionForAnyKey];
        id v = [ak expressionValueWithObject:o context:nil];
        printf("anyKey type=%lu valClassIsStr=%d desc=[%s]\n", (unsigned long)[ak expressionType],
               [v isKindOfClass:[NSString class]], [[ak description] UTF8String]);
    } @catch (NSException *ex) { printf("anyKey EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *cond = [NSExpression expressionForConditional:[NSPredicate predicateWithFormat:@"age > 18"]
                                                   trueExpression:cexpr(@"adult") falseExpression:cexpr(@"minor")];
        printf("cond type=%lu adult=%s minor=%s desc=[%s]\n", (unsigned long)[cond expressionType],
               [[[cond expressionValueWithObject:o context:nil] description] UTF8String],
               [[[cond expressionValueWithObject:@{@"age": @3} context:nil] description] UTF8String],
               [[cond description] UTF8String]);
    } @catch (NSException *ex) { printf("cond EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *blk = [NSExpression expressionForBlock:^id(id obj, NSArray *exprs, NSMutableDictionary *ctx) {
            (void)obj; (void)ctx;
            return exprs[0];
        } arguments:@[[NSExpression expressionForKeyPath:@"age"]]];
        printf("block type=%lu val=%s args=%lu\n", (unsigned long)[blk expressionType],
               [[[blk expressionValueWithObject:o context:nil] description] UTF8String],
               (unsigned long)[[blk arguments] count]);
    } @catch (NSException *ex) { printf("block EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *tf = [NSExpression expressionForFunction:[NSExpression expressionForKeyPath:@"name"]
                                                selectorName:@"uppercaseString" arguments:nil];
        printf("targetFn type=%lu val=%s operandDesc=[%s] desc=[%s]\n", (unsigned long)[tf expressionType],
               [[[tf expressionValueWithObject:o context:nil] description] UTF8String],
               [[[tf operand] description] UTF8String], [[tf description] UTF8String]);
    } @catch (NSException *ex) { printf("targetFn EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *tf2 = [NSExpression expressionForFunction:[NSExpression expressionForEvaluatedObject]
                                                 selectorName:@"stringByAppendingString:" arguments:@[cexpr(@"!")]];
        printf("targetFn2 val=%s\n", [[[tf2 expressionValueWithObject:@"hi" context:nil] description] UTF8String]);
    } @catch (NSException *ex) { printf("targetFn2 EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *e1 = [NSExpression expressionWithFormat:@"age + 1"];
        printf("fmtExpr1 type=%lu val=%s desc=[%s]\n", (unsigned long)[e1 expressionType],
               [[[e1 expressionValueWithObject:o context:nil] description] UTF8String], [[e1 description] UTF8String]);
    } @catch (NSException *ex) { printf("fmtExpr1 EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSExpression *e2 = [NSExpression expressionWithFormat:@"$x + 1", nil];
        NSMutableDictionary *ctx = [NSMutableDictionary dictionaryWithDictionary:@{@"x": @41}];
        printf("fmtExpr2 val=%s\n", [[[e2 expressionValueWithObject:o context:ctx] description] UTF8String]);
    } @catch (NSException *ex) { printf("fmtExpr2 EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        /* Via a C-varargs helper + expressionWithFormat:arguments: (same
           output on the host). Eden clang mis-compiles variadic ObjC
           message sends cross-dylib (args in registers instead of the
           darwin stack va_list), so the direct variadic form cannot be
           exercised by an Eden-compiled caller; see Docs/compat/F155.md. */
        NSExpression *e3 = fmtExprHelper(@"%@", @42);
        printf("fmtExpr3 val=%s type=%lu const=%s\n", [[[e3 expressionValueWithObject:o context:nil] description] UTF8String],
               (unsigned long)[e3 expressionType], [[[e3 constantValue] description] UTF8String]);
    } @catch (NSException *ex) { printf("fmtExpr3 EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSPredicate *bp = [NSPredicate predicateWithBlock:^BOOL(id obj, NSDictionary *bindings) {
            (void)bindings; return [obj[@"age"] intValue] > 18;
        }];
        printf("predBlock eval=%d desc=[%s]\n", [bp evaluateWithObject:o], [[bp description] UTF8String]);
    } @catch (NSException *ex) { printf("predBlock EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    printf("valTrue fmt=[%s] eval=%d\n", [[[NSPredicate predicateWithValue:YES] predicateFormat] UTF8String],
           [[NSPredicate predicateWithValue:YES] evaluateWithObject:o]);
    printf("valFalse fmt=[%s] eval=%d\n", [[[NSPredicate predicateWithValue:NO] predicateFormat] UTF8String],
           [[NSPredicate predicateWithValue:NO] evaluateWithObject:o]);
}

/* ---------- KVC accessor search order ---------- */
@interface KVCChild : NSObject { @private NSString *_name; }
- (void)setName:(NSString *)n;
- (NSString *)name;
@end
@implementation KVCChild
- (void)setName:(NSString *)n { [_name autorelease]; _name = [n copy]; }
- (NSString *)name { return _name; }
@end

@interface KVCProbe : NSObject {
    @private int _secret;
    int plain;
    NSString *_name;
    NSNumber *_score;
    NSMutableArray *_items;
    NSMutableSet *_bag;
    NSMutableOrderedSet *_oset;
    KVCChild *_child;
}
- (id)init;
- (NSString *)getName;
- (void)setName:(NSString *)n;
- (BOOL)isActive;
- (NSNumber *)score;
- (void)setScore:(NSNumber *)s;
- (id)items;
- (id)bag;
- (id)orderedSet;
- (id)child;
- (int)secretVal;
- (int)plainVal;
- (void)setPlainDirect:(int)v;
@end
@implementation KVCProbe
- (id)init {
    self = [super init];
    if (self) {
        _secret = 42; plain = 7; _name = @"direct-ivar";
        _score = @5;
        _items = [[NSMutableArray alloc] initWithObjects:@"a", @"b", nil];
        _bag = [[NSMutableSet alloc] initWithObjects:@1, @2, nil];
        _oset = [[NSMutableOrderedSet alloc] initWithObjects:@"x", @"y", nil];
        _child = [[KVCChild alloc] init];
        [_child setName:@"kid"];
    }
    return self;
}
- (NSString *)getName { return @"via-getter"; }
- (void)setName:(NSString *)n { [_name autorelease]; _name = [n copy]; }
- (BOOL)isActive { return YES; }
- (NSNumber *)score { return _score; }
- (void)setScore:(NSNumber *)s { [_score autorelease]; _score = [s retain]; }
- (id)items { return _items; }
- (id)bag { return _bag; }
- (id)orderedSet { return _oset; }
- (id)child { return _child; }
- (int)secretVal { return _secret; }
- (int)plainVal { return plain; }
- (void)setPlainDirect:(int)v { plain = v; }
- (BOOL)validateScore:(id *)ioValue error:(NSError **)outError {
    if ([*ioValue intValue] < 0) {
        if (outError) *outError = [NSError errorWithDomain:@"KVCTestDomain" code:77 userInfo:@{NSLocalizedDescriptionKey: @"score negative"}];
        return NO;
    }
    return YES;
}
@end

@interface KVCVault : KVCProbe { NSMutableDictionary *_vault; }
@end
@implementation KVCVault
- (id)init { self = [super init]; if (self) _vault = [[NSMutableDictionary alloc] init]; return self; }
- (id)valueForUndefinedKey:(NSString *)key { return [NSString stringWithFormat:@"vault:%@", key]; }
- (void)setValue:(id)value forUndefinedKey:(NSString *)key { _vault[key] = value ? value : [NSNull null]; }
- (id)vaultGet:(NSString *)key { return _vault[key]; }
@end

@interface KVCNil : KVCProbe { BOOL _nilCalled; }
- (BOOL)nilCalled;
@end
@implementation KVCNil
- (void)setNilValueForKey:(NSString *)key { _nilCalled = YES; [self setPlainDirect:0]; }
- (BOOL)nilCalled { return _nilCalled; }
@end

static void kvLine(NSString *label, NSString *key, id obj) {
    @try { id v = [obj valueForKey:key]; printf("%s key=[%s] -> %s\n", [label UTF8String], [key UTF8String], v ? [[v description] UTF8String] : "(nil)"); }
    @catch (NSException *ex) { printf("%s key=[%s] EXC %s: %s\n", [label UTF8String], [key UTF8String], [[ex name] UTF8String], [[ex reason] UTF8String]); }
}
static void c_kvc3(void) {
    KVCProbe *p = [[KVCProbe alloc] init];
    kvLine(@"getName", @"name", p);
    kvLine(@"isActive", @"active", p);
    kvLine(@"secretIvar", @"secret", p);
    kvLine(@"plainIvar", @"plain", p);
    kvLine(@"selfKey", @"self", p);
    kvLine(@"classKey", @"class", p);
    printf("plainValBefore=%d secretBefore=%d\n", [p plainVal], [p secretVal]);
    @try { [p setValue:@99 forKey:@"secret"]; printf("setSecret ok secretVal=%d\n", [p secretVal]); }
    @catch (NSException *ex) { printf("setSecret EXC %s: %s secretVal=%d\n", [[ex name] UTF8String], [[ex reason] UTF8String], [p secretVal]); }
    @try { [p setValue:@8 forKey:@"plain"]; printf("setPlain ok plainVal=%d\n", [p plainVal]); }
    @catch (NSException *ex) { printf("setPlain EXC %s: %s plainVal=%d\n", [[ex name] UTF8String], [[ex reason] UTF8String], [p plainVal]); }
    @try { [p setValue:@"renamed" forKey:@"name"]; printf("setName ok nameKey=%s\n", [[[p valueForKey:@"name"] description] UTF8String]); }
    @catch (NSException *ex) { printf("setName EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { [p setValue:nil forKey:@"plain"]; printf("setNilPlain ok plainVal=%d\n", [p plainVal]); }
    @catch (NSException *ex) { printf("setNilPlain EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    kvLine(@"undefined", @"nosuch", p);
    @try { [p setValue:@1 forKey:@"nosuch"]; printf("setUndefined ok\n"); }
    @catch (NSException *ex) { printf("setUndefined EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* validate */
    @try {
        NSError *ve = nil; id vv = @-3;
        BOOL ok = [p validateValue:&vv forKey:@"score" error:&ve];
        printf("validateNeg ok=%d ", ok); Perr("verr", ve);
    } @catch (NSException *ex) { printf("validateNeg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        NSError *ve = nil; id vv = @3;
        BOOL ok = [p validateValue:&vv forKey:@"score" error:&ve];
        printf("validatePos ok=%d verrNil=%d\n", ok, ve == nil);
    } @catch (NSException *ex) { printf("validatePos EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { [p setValue:@-9 forKey:@"score"]; printf("setNegScore ok score=%s\n", [[[p score] description] UTF8String]); }
    @catch (NSException *ex) { printf("setNegScore EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* nested keypath set */
    @try { [p setValue:@"kid2" forKeyPath:@"child.name"]; printf("setKeyPathChild -> %s\n", [[[[p child] name] description] UTF8String]); }
    @catch (NSException *ex) { printf("setKeyPathChild EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* vault overrides */
    KVCVault *v = [[KVCVault alloc] init];
    kvLine(@"vaultGet", @"anything", v);
    @try { [v setValue:@55 forKey:@"stored"]; printf("vaultSet stored=%s\n", [[[v vaultGet:@"stored"] description] UTF8String]); }
    @catch (NSException *ex) { printf("vaultSet EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* nil override */
    KVCNil *np = [[KVCNil alloc] init];
    @try { [np setValue:nil forKey:@"plain"]; printf("nilOverride called=%d plainVal=%d\n", [np nilCalled], [np plainVal]); }
    @catch (NSException *ex) { printf("nilOverride EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* mutable proxies */
    @try {
        id proxy = [p mutableArrayValueForKey:@"items"];
        [proxy addObject:@"c"];
        [proxy removeObjectAtIndex:0];
        printf("mutArr items=%s count=%lu\n", [[[p items] description] UTF8String], (unsigned long)[[p items] count]);
    } @catch (NSException *ex) { printf("mutArr EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        id proxy = [p mutableSetValueForKey:@"bag"];
        [proxy addObject:@3];
        printf("mutSet bagCount=%lu has3=%d\n", (unsigned long)[[p bag] count], [[p bag] containsObject:@3]);
    } @catch (NSException *ex) { printf("mutSet EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try {
        id proxy = [p mutableOrderedSetValueForKey:@"orderedSet"];
        [proxy addObject:@"z"];
        printf("mutOSet count=%lu items=%s\n", (unsigned long)[[p orderedSet] count], [[[p orderedSet] description] UTF8String]);
    } @catch (NSException *ex) { printf("mutOSet EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { id c = [p valueForKeyPath:@"items.@count"]; printf("itemsCount=%s\n", [[c description] UTF8String]); }
    @catch (NSException *ex) { printf("itemsCount EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
}

/* ---------- NSDecimalNumberHandler / behavior ---------- */
static NSDecimalNumberHandler *mkHandler(NSRoundingMode mode, short scale, BOOL ex, BOOL ov, BOOL un, BOOL dz) {
    return [NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:mode scale:scale
                                                        raiseOnExactness:ex raiseOnOverflow:ov
                                                         raiseOnUnderflow:un raiseOnDivideByZero:dz];
}
static void behLine(NSString *label, NSDecimalNumber *a, NSString *op, id arg, id <NSDecimalNumberBehaviors> h) {
    @try {
        NSDecimalNumber *r = nil;
        if ([op isEqualToString:@"round"]) r = [a decimalNumberByRoundingAccordingToBehavior:h];
        else if ([op isEqualToString:@"div"]) r = [a decimalNumberByDividingBy:arg withBehavior:h];
        else if ([op isEqualToString:@"mul"]) r = [a decimalNumberByMultiplyingBy:arg withBehavior:h];
        else if ([op isEqualToString:@"add"]) r = [a decimalNumberByAdding:arg withBehavior:h];
        printf("%s -> %s isNan=%d\n", [label UTF8String], [[r description] UTF8String], r == [NSDecimalNumber notANumber]);
    } @catch (NSException *ex) {
        printf("%s EXC %s: %s\n", [label UTF8String], [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}
static void c_decimal3(void) {
    NSDecimalNumberHandler *def = [NSDecimalNumberHandler defaultDecimalNumberHandler];
    printf("defaultHandler classIsHandler=%d sameInstance=%d\n", [def isKindOfClass:[NSDecimalNumberHandler class]],
           def == [NSDecimalNumberHandler defaultDecimalNumberHandler]);
    NSDecimalNumber *one = [NSDecimalNumber one], *zero = [NSDecimalNumber zero];
    NSDecimalNumber *ten = [NSDecimalNumber decimalNumberWithString:@"10"];
    NSDecimalNumber *three = [NSDecimalNumber decimalNumberWithString:@"3"];
    id <NSDecimalNumberBehaviors> plain2 = mkHandler(NSRoundPlain, 2, NO, YES, YES, YES);
    id <NSDecimalNumberBehaviors> down2 = mkHandler(NSRoundDown, 2, NO, YES, YES, YES);
    id <NSDecimalNumberBehaviors> up2 = mkHandler(NSRoundUp, 2, NO, YES, YES, YES);
    id <NSDecimalNumberBehaviors> bankers0 = mkHandler(NSRoundBankers, 0, NO, YES, YES, YES);
    id <NSDecimalNumberBehaviors> down0 = mkHandler(NSRoundDown, 0, NO, YES, YES, YES);
    behLine(@"roundPlain1005", [NSDecimalNumber decimalNumberWithString:@"1.005"], @"round", nil, plain2);
    behLine(@"roundDown1239", [NSDecimalNumber decimalNumberWithString:@"1.239"], @"round", nil, down2);
    behLine(@"roundUp1231", [NSDecimalNumber decimalNumberWithString:@"1.231"], @"round", nil, up2);
    behLine(@"roundBankers25", [NSDecimalNumber decimalNumberWithString:@"2.5"], @"round", nil, bankers0);
    behLine(@"roundBankers35", [NSDecimalNumber decimalNumberWithString:@"3.5"], @"round", nil, bankers0);
    behLine(@"roundDown25s0", [NSDecimalNumber decimalNumberWithString:@"2.5"], @"round", nil, down0);
    behLine(@"div10by3plain2", ten, @"div", three, plain2);
    behLine(@"div1by3exactScale2", one, @"div", three, mkHandler(NSRoundPlain, 2, YES, YES, YES, YES));
    behLine(@"divByZeroRaise", one, @"div", zero, mkHandler(NSRoundPlain, 2, NO, YES, YES, YES));
    behLine(@"divByZeroNoRaise", one, @"div", zero, mkHandler(NSRoundPlain, 2, NO, YES, YES, NO));
    behLine(@"mulOverflowRaise", [NSDecimalNumber decimalNumberWithString:@"1e100"], @"mul",
            [NSDecimalNumber decimalNumberWithString:@"1e100"], mkHandler(NSRoundPlain, 2, NO, YES, YES, YES));
    behLine(@"mulOverflowNoRaise", [NSDecimalNumber decimalNumberWithString:@"1e100"], @"mul",
            [NSDecimalNumber decimalNumberWithString:@"1e100"], mkHandler(NSRoundPlain, 2, NO, NO, YES, YES));
    behLine(@"defaultDiv10by3", ten, @"div", three, def);
    behLine(@"nilBehDiv10by3", ten, @"div", three, nil);
    /* defaultBehavior affects plain ops */
    id savedDef = [NSDecimalNumber defaultBehavior];
    printf("savedDefaultClassIsHandler=%d\n", [savedDef isKindOfClass:[NSDecimalNumberHandler class]]);
    [NSDecimalNumber setDefaultBehavior:plain2];
    @try { printf("plainDivWithDefault=%s\n", [[[ten decimalNumberByDividingBy:three] description] UTF8String]); }
    @catch (NSException *ex) { printf("plainDivWithDefault EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    [NSDecimalNumber setDefaultBehavior:(id <NSDecimalNumberBehaviors>)savedDef];
    @try { printf("plainDivRestoredPrefix=%c\n", [[[ten decimalNumberByDividingBy:three] description] characterAtIndex:0]); }
    @catch (NSException *ex) { printf("plainDivRestored EXC %s\n", [[ex name] UTF8String]); }
    /* locale stringValue / parsing */
    NSDecimalNumber *big = [NSDecimalNumber decimalNumberWithString:@"1234567.89"];
    NSDictionary *usDict = @{NSLocaleDecimalSeparator: @".", NSLocaleGroupingSeparator: @","};
    printf("descLocaleUS=%s\n", [[big descriptionWithLocale:usDict] UTF8String]);
    NSDictionary *commaLoc = @{NSLocaleDecimalSeparator: @",", NSLocaleGroupingSeparator: @"."};
    P("parseComma", [NSDecimalNumber decimalNumberWithString:@"12.345,67" locale:commaLoc]);
    P("parseCommaNoGroup", [NSDecimalNumber decimalNumberWithString:@"42,5" locale:commaLoc]);
    P("descCommaLoc", [[NSDecimalNumber decimalNumberWithString:@"1234.5"] descriptionWithLocale:commaLoc]);
    NSDictionary *usLoc = @{NSLocaleDecimalSeparator: @".", NSLocaleGroupingSeparator: @","};
    P("parseUSGroup", [NSDecimalNumber decimalNumberWithString:@"1,234.5" locale:usLoc]);
    P("parsePlainComma", [NSDecimalNumber decimalNumberWithString:@"1,234.5"]);
}

/* ---------- ISO8601 week calendar + NSDateInterval ---------- */
static void isoLine(NSCalendar *cal, double t, const char *label) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:t];
    NSDateComponents *c = [cal components:(NSCalendarUnitYear | NSCalendarUnitYearForWeekOfYear |
                                          NSCalendarUnitWeekOfYear | NSCalendarUnitWeekday |
                                          NSCalendarUnitWeekdayOrdinal | NSCalendarUnitEra) fromDate:d];
    printf("%s era=%ld y=%ld yfw=%ld woy=%ld wd=%ld wdo=%ld ordWoy=%lu rangeWoy=%lu,%lu minRangeWoy=%lu,%lu\n",
           label, (long)c.era, (long)c.year, (long)c.yearForWeekOfYear, (long)c.weekOfYear, (long)c.weekday,
           (long)c.weekdayOrdinal,
           (unsigned long)[cal ordinalityOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitYear forDate:d],
           (unsigned long)[cal rangeOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitYear forDate:d].location,
           (unsigned long)[cal rangeOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitYear forDate:d].length,
           (unsigned long)[cal minimumRangeOfUnit:NSCalendarUnitWeekOfYear].location,
           (unsigned long)[cal minimumRangeOfUnit:NSCalendarUnitWeekOfYear].length);
}
static void c_cal3(void) {
    NSCalendar *iso = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierISO8601];
    iso.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    printf("isoId=%s firstWeekday=%lu minDays=%lu\n", [[[iso calendarIdentifier] description] UTF8String],
           (unsigned long)iso.firstWeekday, (unsigned long)iso.minimumDaysInFirstWeek);
    isoLine(iso, 1577577600, "iso2019-12-29"); /* 2019-12-29 Sun ISO 2019-W52-7 */
    isoLine(iso, 1577664000, "iso2019-12-30"); /* 2019-12-30 Mon ISO 2020-W01-1 */
    isoLine(iso, 1577836800, "iso2020-01-01"); /* 2020-W01-3 */
    isoLine(iso, 1609459200, "iso2021-01-01"); /* 2020-W53-5 */
    isoLine(iso, 1451606400, "iso2016-01-01"); /* 2015-W53-5 */
    NSDateComponents *wc = [[NSDateComponents alloc] init];
    wc.yearForWeekOfYear = 2020; wc.weekOfYear = 53; wc.weekday = 5;
    NSDate *wd = [iso dateFromComponents:wc];
    printf("isoFromComp 2020W53-5 = %.0f\n", [wd timeIntervalSince1970]);
    /* gregorian weekOfYear boundary */
    NSCalendar *greg = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    greg.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    isoLine(greg, 1609459200, "greg2021-01-01");
    isoLine(greg, 1577836800, "greg2020-01-01");
    /* NSDateComponents calendar/timeZone props */
    NSDateComponents *cc = [greg components:NSCalendarUnitYear fromDate:[NSDate dateWithTimeIntervalSince1970:1609459200]];
    printf("compCalendarSet=%d compTZSet=%d\n", cc.calendar != nil, cc.timeZone != nil);
    NSDateComponents *manual = [[NSDateComponents alloc] init];
    manual.calendar = greg; manual.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:3600];
    manual.year = 2021; manual.month = 1; manual.day = 1; manual.hour = 1;
    NSDate *md = [greg dateFromComponents:manual];
    printf("manualTZDate=%.0f\n", [md timeIntervalSince1970]);
    /* NSDateInterval */
    NSDate *s1 = [NSDate dateWithTimeIntervalSince1970:1000];
    NSDateInterval *iv = [[NSDateInterval alloc] initWithStartDate:s1 duration:500];
    printf("ivStart=%.0f ivEnd=%.0f ivDur=%.0f\n", [iv.startDate timeIntervalSince1970],
           [iv.endDate timeIntervalSince1970], iv.duration);
    printf("ivContainsMid=%d ivContainsEnd=%d ivContainsBefore=%d\n",
           [iv containsDate:[NSDate dateWithTimeIntervalSince1970:1200]],
           [iv containsDate:[NSDate dateWithTimeIntervalSince1970:1500]],
           [iv containsDate:[NSDate dateWithTimeIntervalSince1970:999]]);
    NSDateInterval *iv2 = [[NSDateInterval alloc] initWithStartDate:[NSDate dateWithTimeIntervalSince1970:1200] duration:800];
    NSDateInterval *inter = [iv intersectionWithDateInterval:iv2];
    printf("ivInter start=%.0f dur=%.0f\n", [inter.startDate timeIntervalSince1970], inter.duration);
    NSDateInterval *iv3 = [[NSDateInterval alloc] initWithStartDate:[NSDate dateWithTimeIntervalSince1970:5000] duration:10];
    printf("ivDisjointNil=%d\n", [iv intersectionWithDateInterval:iv3] == nil);
    NSDateInterval *ivSame = [[NSDateInterval alloc] initWithStartDate:s1 duration:500];
    printf("ivEqual=%d ivDesc=[%s]\n", [iv isEqualToDateInterval:ivSame], [[iv description] UTF8String]);
    @try {
        NSDateInterval *bad = [[NSDateInterval alloc] initWithStartDate:s1 endDate:[NSDate dateWithTimeIntervalSince1970:500]];
        printf("ivBadRange start=%.0f dur=%.0f\n", [bad.startDate timeIntervalSince1970], bad.duration);
    } @catch (NSException *ex) { printf("ivBadRange EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
}

/* ---------- NSLocale remaining ---------- */
static NSString *locVal(id v) { return v ? [v description] : @"(nil)"; }
static void c_locale3(void) {
    NSLocale *us = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    printf("us.calendarId=%s\n", [locVal([[us objectForKey:NSLocaleCalendar] calendarIdentifier]) UTF8String]);
    printf("us.lang=%s script=%s country=%s variant=%s currencyCode=%s currencySymbol=%s\n",
           [locVal([us objectForKey:NSLocaleLanguageCode]) UTF8String],
           [locVal([us objectForKey:NSLocaleScriptCode]) UTF8String],
           [locVal([us objectForKey:NSLocaleCountryCode]) UTF8String],
           [locVal([us objectForKey:NSLocaleVariantCode]) UTF8String],
           [locVal([us objectForKey:NSLocaleCurrencyCode]) UTF8String],
           [locVal([us objectForKey:NSLocaleCurrencySymbol]) UTF8String]);
    printf("us.decSep=%s grpSep=%s collation=%s metric=%s measureSys=%s\n",
           [locVal([us objectForKey:NSLocaleDecimalSeparator]) UTF8String],
           [locVal([us objectForKey:NSLocaleGroupingSeparator]) UTF8String],
           [locVal([us objectForKey:NSLocaleCollationIdentifier]) UTF8String],
           [locVal([us objectForKey:NSLocaleUsesMetricSystem]) UTF8String],
           [locVal([us objectForKey:NSLocaleMeasurementSystem]) UTF8String]);
    printf("us.id=%s autoId=%s currentId=%s\n",
           [locVal([us localeIdentifier]) UTF8String],
           [locVal([[NSLocale autoupdatingCurrentLocale] localeIdentifier]) UTF8String],
           [locVal([[NSLocale currentLocale] localeIdentifier]) UTF8String]);
    printf("dispLang en=%s de=%s xx=%s\n",
           [locVal([us displayNameForKey:NSLocaleLanguageCode value:@"en"]) UTF8String],
           [locVal([us displayNameForKey:NSLocaleLanguageCode value:@"de"]) UTF8String],
           [locVal([us displayNameForKey:NSLocaleLanguageCode value:@"xx"]) UTF8String]);
    printf("dispScript Hans=%s Latn=%s\n",
           [locVal([us displayNameForKey:NSLocaleScriptCode value:@"Hans"]) UTF8String],
           [locVal([us displayNameForKey:NSLocaleScriptCode value:@"Latn"]) UTF8String]);
    printf("dispCal gregorian=%s bogus=%s\n",
           [locVal([us displayNameForKey:NSLocaleCalendar value:@"gregorian"]) UTF8String],
           [locVal([us displayNameForKey:NSLocaleCalendar value:@"nosuchcal"]) UTF8String]);
    printf("dispCurr USD=%s EUR=%s\n",
           [locVal([us displayNameForKey:NSLocaleCurrencyCode value:@"USD"]) UTF8String],
           [locVal([us displayNameForKey:NSLocaleCurrencyCode value:@"EUR"]) UTF8String]);
    for (NSString *lid in @[@"en_US_POSIX", @"zh_Hans_CN@collation=pinyin", @"de_DE@currency=EUR", @"en", @"fr_FR"]) {
        NSDictionary *comp = [NSLocale componentsFromLocaleIdentifier:lid];
        printf("compFrom [%s]=%s\n", [lid UTF8String], [sortedDesc(comp) UTF8String]);
    }
    printf("canonPOSIX=%s\n", [locVal([NSLocale canonicalLocaleIdentifierFromString:@"en_US_POSIX"]) UTF8String]);
    printf("canonColl=%s\n", [locVal([NSLocale canonicalLocaleIdentifierFromString:@"zh_hans_cn@collation=pinyin"]) UTF8String]);
    NSLocale *de = [NSLocale localeWithLocaleIdentifier:@"de_DE"];
    printf("de lang=%s country=%s id=%s\n",
           [locVal([de objectForKey:NSLocaleLanguageCode]) UTF8String],
           [locVal([de objectForKey:NSLocaleCountryCode]) UTF8String],
           [locVal([de localeIdentifier]) UTF8String]);
    NSLocale *posix = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    printf("posix id=%s currency=%s decSep=%s\n",
           [locVal([posix localeIdentifier]) UTF8String],
           [locVal([posix objectForKey:NSLocaleCurrencyCode]) UTF8String],
           [locVal([posix objectForKey:NSLocaleDecimalSeparator]) UTF8String]);
}

/* ---------- NSNumber remaining ---------- */
static void numLine(const char *label, NSNumber *n) {
    printf("%s type=%s str=%s dv=%.17g\n", label, [n objCType], [[n stringValue] UTF8String], [n doubleValue]);
}
static void c_number3(void) {
    numLine("char", [NSNumber numberWithChar:'a']);
    numLine("uchar", [NSNumber numberWithUnsignedChar:200]);
    numLine("short", [NSNumber numberWithShort:-2]);
    numLine("ushort", [NSNumber numberWithUnsignedShort:65000]);
    numLine("int", [NSNumber numberWithInt:-123456]);
    numLine("uint", [NSNumber numberWithUnsignedInt:4000000000u]);
    numLine("long", [NSNumber numberWithLong:-123456789L]);
    numLine("ulong", [NSNumber numberWithUnsignedLong:123456789UL]);
    numLine("llongMin", [NSNumber numberWithLongLong:(-9223372036854775807LL - 1)]);
    numLine("ullongMax", [NSNumber numberWithUnsignedLongLong:18446744073709551615ULL]);
    numLine("float", [NSNumber numberWithFloat:1.5f]);
    numLine("doubleNegZero", [NSNumber numberWithDouble:-0.0]);
    numLine("double1e20", [NSNumber numberWithDouble:1e20]);
    numLine("double1e-7", [NSNumber numberWithDouble:1e-7]);
    numLine("double123", [NSNumber numberWithDouble:123456789.123456789]);
    numLine("boolYes", [NSNumber numberWithBool:YES]);
    NSNumber *nanNum = [NSNumber numberWithDouble:0.0/0.0];
    NSNumber *infNum = [NSNumber numberWithDouble:1.0/0.0];
    printf("cmpNanVs1=%ld cmpInfVs1=%ld cmpNegZeroVsZero=%ld\n",
           (long)[nanNum compare:@1], (long)[infNum compare:@1],
           (long)[[NSNumber numberWithDouble:-0.0] compare:[NSNumber numberWithDouble:0.0]]);
    printf("eqIntDouble=%d hashEqIntDouble=%d eqNegZero=%d nanEqSelf=%d\n",
           [@1 isEqualToNumber:@1.0], [@1 hash] == [@1.0 hash],
           [[NSNumber numberWithDouble:-0.0] isEqualToNumber:@0.0], [nanNum isEqualToNumber:nanNum]);
    printf("decVal01Desc=%s\n", [[NSDecimalNumber decimalNumberWithDecimal:[[NSNumber numberWithDouble:0.1] decimalValue]] description].UTF8String);
}

const Case cases[] = {
    {"json3-tld", c_json3_tld}, {"json3-stream", c_json3_stream},
    {"pred3-fns", c_pred3_fns}, {"pred3-expr2", c_pred3_expr2},
    {"kvc3", c_kvc3}, {"decimal3", c_decimal3},
    {"cal3", c_cal3}, {"locale3", c_locale3}, {"number3", c_number3},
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
