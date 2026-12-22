/* SPDX-License-Identifier: MPL-2.0 */
/* F152 survey: Foundation breadth-27 differential probe (fork per case).
   Host golden = two identical host runs. */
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
static void Pn(const char *label, long long v) { printf("%s=%lld\n", label, v); }
static void Pb(const char *label, BOOL v) { printf("%s=%d\n", label, v ? 1 : 0); }
static void Pd(const char *label, double v) { printf("%s=%.17g\n", label, v); }
static void Perr(const char *label, NSError *e) {
    if (!e) { printf("%s=(nil)\n", label); return; }
    printf("%s domain=%s code=%ld desc=[%s]\n", label,
           [[e domain] UTF8String], (long)[e code],
           [[[e localizedDescription] description] UTF8String]);
}
static NSString *jstr(id obj, NSJSONWritingOptions opt, NSError **err) {
    NSData *d = [NSJSONSerialization dataWithJSONObject:obj options:opt error:err];
    return d ? [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] : nil;
}
static id jparse(NSString *s, NSJSONReadingOptions opt, NSError **err) {
    return [NSJSONSerialization JSONObjectWithData:[s dataUsingEncoding:NSUTF8StringEncoding]
                                           options:opt error:err];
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
    char path[] = "/tmp/F152-survey.XXXXXX";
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
    /* Private concrete-array class names differ (host NSConstantArray, guest
       NSArray_concrete); compare the rest of the message. */
    {
        static const char *cnames[] = {"NSConstantArray", "NSArray_concrete"};
        for (size_t c = 0; c < 2; c++) {
            size_t clen = strlen(cnames[c]);
            for (size_t i = 0; i + clen <= total; i++) {
                if (memcmp(buf + i, cnames[c], clen) == 0) {
                    memcpy(buf + i, "NSArray", 7);
                    memmove(buf + i + 7, buf + i + clen, total - (i + clen) + 1);
                    total -= clen - 7;
                    i += 6;
                }
            }
        }
    }
    for (size_t i = 0; i + 2 < total; i++) {
        if (buf[i] == '0' && buf[i + 1] == 'x') {
            size_t j = i + 2;
            while (j < total && ((buf[j] >= '0' && buf[j] <= '9') ||
                   (buf[j] >= 'a' && buf[j] <= 'f') || (buf[j] >= 'A' && buf[j] <= 'F'))) j++;
            if (j > i + 2) { buf[i + 2] = 'P'; memmove(buf + i + 3, buf + j, total - j);
                             total -= j - (i + 3); i += 2; }
        }
    }
    {
        static const char *pairs[][2] = {
            {"NSNumber_int", "__NSCFNumber"}, {"NSNumber_longLong", "__NSCFNumber"},
            {"NSNumber_double_const", "__NSCFNumber"}, {"NSNumber_double", "__NSCFNumber"},
            {"NSDate_timeInterval", "__NSTaggedDate"}, {"NSCFString", "__NSCFString"},
            {"NSMutableDictionary_CF", "__NSDictionaryM"}, {"NSConstantDictionary", "NSDictionary"},
            {"GSImmutableDictionary", "NSDictionary"}, {"GSMutableDictionary", "NSDictionary"},
            {"NSDictionary_mapTable", "NSDictionary"},
            {"__NSCFNumber count", "NSConstantIntegerNumber count"},
        };
        for (size_t pi = 0; pi < sizeof(pairs)/sizeof(pairs[0]); pi++) {
            const char *from = pairs[pi][0]; const char *to = pairs[pi][1];
            size_t fl = strlen(from), tl = strlen(to);
            for (size_t i = 0; i + fl <= total; i++) {
                if (memcmp(buf + i, from, fl) == 0) {
                    if (fl > tl) { memmove(buf + i + tl, buf + i + fl, total - (i + fl) + 1); memcpy(buf + i, to, tl); total -= fl - tl; }
                    else if (tl > fl) { memmove(buf + i + tl, buf + i + fl, total - (i + fl) + 1); memcpy(buf + i, to, tl); total += tl - fl; }
                    else memcpy(buf + i, to, tl);
                    i += tl - 1;
                }
            }
        }
    }
    buf[total] = 0;
    printf("== %s\n", name);
    if (total) fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name, WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

/* ---------- KVC ---------- */
static NSArray *emps(void) {
    return @[@{@"name": @"amy", @"salary": @100, @"dept": @{@"budget": @5}},
             @{@"name": @"bob", @"salary": @250, @"dept": @{@"budget": @9}},
             @{@"name": @"cid", @"salary": @50, @"dept": @{@"budget": @7}}];
}
/* ---------- KVC remaining operators ---------- */
static NSArray *emps2(void) {
    return @[@{@"name": @"amy", @"salary": @100, @"tags": @[@"red", @"blue"],
               @"dept": @{@"budget": @5}},
             @{@"name": @"bob", @"salary": @250, @"tags": @[@"blue", @"green"],
               @"dept": @{@"budget": @9}},
             @{@"name": @"amy", @"salary": @50, @"tags": @[@"red"],
               @"dept": @{@"budget": @7}}];
}
static void c_kvc2_ops(void) {
    NSArray *e = emps2();
    P("distinctUnionName", [[e valueForKeyPath:@"@distinctUnionOfObjects.name"] sortedArrayUsingSelector:@selector(compare:)]);
    P("unionName", [[e valueForKeyPath:@"@unionOfObjects.name"] sortedArrayUsingSelector:@selector(compare:)]);
    Pn("unionNameCount", [[e valueForKeyPath:@"@unionOfObjects.name"] count]);
    P("unionTags", [[e valueForKeyPath:@"@unionOfArrays.tags"] sortedArrayUsingSelector:@selector(compare:)]);
    P("distinctUnionTags", [[e valueForKeyPath:@"@distinctUnionOfArrays.tags"] sortedArrayUsingSelector:@selector(compare:)]);
    Pn("distinctUnionTagsCount", [[e valueForKeyPath:@"@distinctUnionOfArrays.tags"] count]);
    @try { P("unionSets", [e valueForKeyPath:@"@unionOfSets.tags"]); }
    @catch (NSException *ex) { printf("unionSets EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("distinctUnionSets", [e valueForKeyPath:@"@distinctUnionOfSets.tags"]); }
    @catch (NSException *ex) { printf("distinctUnionSets EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    P("minName", [e valueForKeyPath:@"@min.name"]);
    P("maxName", [e valueForKeyPath:@"@max.name"]);
    P("minSalary", [e valueForKeyPath:@"@min.salary"]);
    P("maxDeptBudget", [e valueForKeyPath:@"@max.dept.budget"]);
    P("namesImplicit", [e valueForKey:@"name"]);
    P("budgetsImplicit", [e valueForKeyPath:@"dept.budget"]);
    { id s = [e valueForKeyPath:@"@sum.salary"]; printf("sumClass=%s %.17g\n", object_getClassName(s), [s doubleValue]); }
    { id s = [e valueForKeyPath:@"@avg.salary"]; printf("avgClass=%s %.17g\n", object_getClassName(s), [s doubleValue]); }
    { NSArray *se = [NSArray array];
      const char *a1 = [[se valueForKeyPath:@"@sum.self"] description].UTF8String;
      const char *a2 = [[se valueForKeyPath:@"@avg.self"] description].UTF8String;
      const char *a3 = [[se valueForKeyPath:@"@min.self"] description].UTF8String;
      const char *a4 = [[se valueForKeyPath:@"@max.self"] description].UTF8String;
      const char *a5 = [[se valueForKeyPath:@"@count.self"] description].UTF8String;
      printf("sumEmpty=%s avgEmpty=%s minEmpty=%s maxEmpty=%s countEmpty=%s\n", a1?a1:"(nil)", a2?a2:"(nil)", a3?a3:"(nil)", a4?a4:"(nil)", a5?a5:"(nil)"); }
    @try { id v = [@[@"b", @"a"] valueForKeyPath:@"@sum.self"]; printf("sumStr=%s class=%s\n", [[v description] UTF8String], object_getClassName(v)); }
    @catch (NSException *ex) { printf("sumStr EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { id v = [e valueForKeyPath:@"@sum.name"]; printf("sumName=%s\n", [[v description] UTF8String]); }
    @catch (NSException *ex) { printf("sumName EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    P("distinctSelf", [[@[@2, @1, @2, @3, @1] valueForKeyPath:@"@distinctUnionOfObjects.self"] sortedArrayUsingSelector:@selector(compare:)]);
    printf("countArgVal=%s\n", [[[e valueForKeyPath:@"@count.whatever"] description] UTF8String]);
}
static void c_kvc2_dict(void) {
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithDictionary:@{@"a": @1, @"nested": @{@"x": @2}}];
    [d setValue:@99 forKey:@"a"];
    printf("setKey=%s\n", [[[d objectForKey:@"a"] description] UTF8String]);
    @try { [d setValue:@7 forKeyPath:@"nested.x"]; printf("setKeyPath=%s\n", [[d[@"nested"] description] UTF8String]); }
    @catch (NSException *ex) { printf("setKeyPath EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    NSDictionary *im = @{@"a": @1};
    @try { [im setValue:@2 forKey:@"a"]; printf("immutSet no-throw %s\n", [[im description] UTF8String]); }
    @catch (NSException *ex) { printf("immutSet EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { id v = [im valueForKeyPath:@"zzz.yyy"]; printf("missingPath=%s\n", v ? [[v description] UTF8String] : "(nil)"); }
    @catch (NSException *ex) { printf("missingPath EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    printf("dictSelf=%s\n", [[[im valueForKey:@"self"] description] UTF8String]);
    NSArray *arr = @[@{@"k": @1}, @{@"k": @2}];
    @try { id v = [arr valueForKeyPath:@"k"]; printf("arrKey=%s\n", [[v description] UTF8String]); }
    @catch (NSException *ex) { printf("arrKey EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { [arr setValue:@5 forKey:@"k"]; printf("arrSet no-throw\n"); }
    @catch (NSException *ex) { printf("arrSet EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    printf("nilKeyPathOnDict=%s\n", [[@{@"a": [NSNull null]} valueForKeyPath:@"a.b"] description].UTF8String ?: "(nil)");
}

/* ---------- JSON edges + JSON5 ---------- */
static void jsonReadLine(NSString *s, NSJSONReadingOptions opt, const char *label) {
    NSError *e = nil;
    id v = jparse(s, opt, &e);
    printf("%s in=[%s] -> ", label, [s UTF8String]);
    if (!v) { printf("nil "); Perr("err", e); return; }
    printf("ok %s kind=%s\n", [sortedDesc(v) UTF8String], kindOf(v));
}
static void c_json2_read(void) {
    jsonReadLine(@"", 0, "empty");
    jsonReadLine(@"  ", 0, "blank");
    jsonReadLine(@"[1,]", 0, "trailComma");
    jsonReadLine(@"[1,]", NSJSONReadingJSON5Allowed, "trailComma5");
    jsonReadLine(@"['a']", 0, "singleQ");
    jsonReadLine(@"['a']", NSJSONReadingJSON5Allowed, "singleQ5");
    jsonReadLine(@"{a:1}", 0, "bareKey");
    jsonReadLine(@"{a:1}", NSJSONReadingJSON5Allowed, "bareKey5");
    jsonReadLine(@"[01]", 0, "leadZero");
    jsonReadLine(@"[01]", NSJSONReadingJSON5Allowed, "leadZero5");
    jsonReadLine(@"[+1]", 0, "plus");
    jsonReadLine(@"[+1]", NSJSONReadingJSON5Allowed, "plus5");
    jsonReadLine(@"[.5]", 0, "dot5");
    jsonReadLine(@"[.5]", NSJSONReadingJSON5Allowed, "dot5to5");
    jsonReadLine(@"[1.]", 0, "oneDot");
    jsonReadLine(@"[1.]", NSJSONReadingJSON5Allowed, "oneDot5");
    jsonReadLine(@"[0x10]", 0, "hex");
    jsonReadLine(@"[0x10]", NSJSONReadingJSON5Allowed, "hex5");
    jsonReadLine(@"[NaN]", 0, "nanLit");
    jsonReadLine(@"[NaN]", NSJSONReadingJSON5Allowed, "nanLit5");
    jsonReadLine(@"[Infinity]", NSJSONReadingJSON5Allowed, "infLit5");
    jsonReadLine(@"[-Infinity]", NSJSONReadingJSON5Allowed, "ninfLit5");
    jsonReadLine(@"[1] garbage", 0, "trailing");
    jsonReadLine(@"[1]]", 0, "extraBracket");
    jsonReadLine(@"[//c\n1]", 0, "lineComment");
    jsonReadLine(@"[//c\n1]", NSJSONReadingJSON5Allowed, "lineComment5");
    jsonReadLine(@"[/*c*/1]", NSJSONReadingJSON5Allowed, "blockComment5");
    jsonReadLine(@"[1e-400]", 0, "underflow");
    jsonReadLine(@"[-0]", 0, "negZero");
    jsonReadLine(@"[1E2]", 0, "expUpper");
    jsonReadLine(@"[\"\\uD83D\\uDE00\"]", 0, "surrogate");
    jsonReadLine(@"[\"\\x\"]", 0, "badEscape");
    jsonReadLine(@"[\"a\\/b\"]", 0, "slashEscape");
    jsonReadLine(@"123", 0, "fragNum");
    jsonReadLine(@"123", NSJSONReadingFragmentsAllowed, "fragNumOk");
    jsonReadLine(@"\"hi\"", NSJSONReadingFragmentsAllowed, "fragStrOk");
    jsonReadLine(@"{\"a\" 1}", 0, "missingColon");
    jsonReadLine(@"{\"a\":}", 0, "missingValue");
    jsonReadLine(@"[1 2]", 0, "missingComma");
}
static void c_json2_write(void) {
    NSError *e = nil;
    id obj = @{@"b": @{}, @"a": @[@"x/y", @[@"nested"]], @"\u00e9": @1, @"Z": @2};
    NSString *s = jstr(@{@"only": @"a/b"}, 0, &e); printf("plain1=[%s]\n", [s UTF8String]); Perr("plainErr", e);
    s = jstr(obj, NSJSONWritingSortedKeys, &e); printf("sorted=[%s]\n", [s UTF8String]);
    s = jstr(obj, NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys, &e); printf("prettySorted=[%s]\n", [s UTF8String]);
    s = jstr(@{@"u": @"a/b"}, 0, &e); printf("slashDefault=[%s]\n", [s UTF8String]);
    s = jstr(@{@"u": @"a/b"}, NSJSONWritingWithoutEscapingSlashes, &e); printf("slashNoEsc=[%s]\n", [s UTF8String]);
    e = nil; @try { s = jstr(@{@"d": [NSDate dateWithTimeIntervalSince1970:0]}, 0, &e); printf("dateVal=%s\n", s ? [s UTF8String] : "(nil)"); } @catch (NSException *ex) { printf("dateVal EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); } Perr("dateErr", e);
    e = nil; s = jstr([NSDecimalNumber decimalNumberWithString:@"1.25"], NSJSONWritingFragmentsAllowed, &e);
    printf("decFrag=%s\n", s ? [s UTF8String] : "(nil)"); Perr("decErr", e);
    e = nil; s = jstr(@YES, NSJSONWritingFragmentsAllowed, &e);
    printf("boolFrag=[%s]\n", [s UTF8String]);
    e = nil; s = jstr(@{@"t": @YES, @"i": @1, @"f": @1.0}, NSJSONWritingSortedKeys, &e);
    printf("boolTypes=[%s]\n", [s UTF8String]);
    /* mutable leaves / containers */
    id m = jparse(@"{\"s\":\"a very long string value here\",\"a\":[{\"k\":1}]}", NSJSONReadingMutableContainers | NSJSONReadingMutableLeaves, &e);
    printf("mutLeaves dict=%d arr=%d inner=%d str=%d\n",
           [m isKindOfClass:[NSMutableDictionary class]], [m[@"a"] isKindOfClass:[NSMutableArray class]],
           [m[@"a"][0] isKindOfClass:[NSMutableDictionary class]], [m[@"s"] isKindOfClass:[NSMutableString class]]);
    id m2 = jparse(@"{\"s\":\"a very long string value here\"}", NSJSONReadingMutableContainers, &e);
    printf("mutContOnly dictMut=%d\n", [m2 isKindOfClass:[NSMutableDictionary class]]);
    NSString *esc = jstr(@[@"a\"b\\c\nd\te\001f"], 0, &e);
    printf("escapes=[%s]\n", [esc UTF8String]);
    NSString *html = jstr(@[@"<a>&'"], 0, &e);
    printf("htmlChars=[%s]\n", [html UTF8String]);
}

/* ---------- NSPredicate / NSExpression depth ---------- */
static BOOL evalF(NSString *fmt, id obj) {
    NSPredicate *p = [NSPredicate predicateWithFormat:fmt];
    return [p evaluateWithObject:obj];
}
static BOOL evalFv(NSString *fmt, id obj, NSDictionary *vars) {
    NSPredicate *p = [NSPredicate predicateWithFormat:fmt];
    return [p evaluateWithObject:obj substitutionVariables:vars];
}
static void predLine(NSString *fmt, id obj) {
    @try { printf("P [%s] -> %d\n", [fmt UTF8String], evalF(fmt, obj)); }
    @catch (NSException *ex) { printf("P [%s] EXC %s: %s\n", [fmt UTF8String], [[ex name] UTF8String], [[ex reason] UTF8String]); }
}
static void c_pred2_expr(void) {
    NSDictionary *o = @{@"age": @20, @"name": @"Alice", @"score": @9.5,
                        @"tags": @[@"red", @"blue"], @"dept": @{@"budget": @5},
                        @"when": [NSDate dateWithTimeIntervalSince1970:1000]};
    NSDictionary *o2 = @{@"age": @10, @"name": @"bob", @"score": @1.0,
                         @"tags": @[@"green"], @"dept": @{@"budget": @99},
                         @"when": [NSDate dateWithTimeIntervalSince1970:2000]};
    predLine(@"age + 1 > 20", o); predLine(@"age + 1 > 20", o2);
    predLine(@"age * 2 == 40", o);
    predLine(@"score / 2 > 4", o);
    predLine(@"age - 5 == 15", o);
    predLine(@"age % 3 == 2", o);
    predLine(@"-age < 0", o);
    predLine(@"dept.budget < 10", o); predLine(@"dept.budget < 10", o2);
    predLine(@"name MATCHES 'A.*'", o);
    predLine(@"name LIKE 'A*'", o); predLine(@"name LIKE 'a*'", o);
    predLine(@"name CONTAINS[cd] 'LIC'", o);
    predLine(@"name BEGINSWITH[cd] 'al'", o);
    predLine(@"name ENDSWITH[cd] 'ICE'", o);
    predLine(@"name ==[cd] 'alice'", o);
    predLine(@"name !=[cd] 'alice'", o);
    predLine(@"name ==[d] 'Alic\u00e9'", @{@"name": @"Alice"});
    predLine(@"ANY tags == 'red'", o);
    predLine(@"ALL tags != 'red'", o);
    predLine(@"tags CONTAINS 'blue'", o);
    predLine(@"age BETWEEN {18, 30}", o); predLine(@"age BETWEEN {18, 30}", o2);
    predLine(@"name IN {'Alice', 'Bob'}", o);
    predLine(@"age IN {1, 20, 3}", o); predLine(@"age IN {1, 20, 3}", o2);
    predLine(@"TRUEPREDICATE", o); predLine(@"FALSEPREDICATE", o);
    predLine(@"when < NOW", o);
    predLine(@"age > $min", o);
    @try { printf("subVar=%d\n", evalFv(@"age > $min", o, @{@"min": @18})); } @catch (NSException *ex) { printf("subVar EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { NSPredicate *p = [NSPredicate predicateWithFormat:@"age > %@", @18]; printf("subAtArg fmt=[%s] eval=%d\n", [[p predicateFormat] UTF8String], [p evaluateWithObject:o]); } @catch (NSException *ex) { printf("subAtArg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { NSPredicate *p = [NSPredicate predicateWithFormat:@"%@ > 10", @"age"]; printf("subK fmt=[%s] eval=%d\n", [[p predicateFormat] UTF8String], [p evaluateWithObject:o]); } @catch (NSException *ex) { printf("subK EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { printf("subquery=%d\n", evalF(@"SUBQUERY(tags, $x, $x == 'red').@count > 0", o)); } @catch (NSException *ex) { printf("subquery EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { printf("countExpr=%d\n", evalF(@"tags.@count == 2", o)); } @catch (NSException *ex) { printf("countExpr EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* NSExpression API */
    NSExpression *kp = [NSExpression expressionForKeyPath:@"dept.budget"];
    printf("kpExpr type=%lu operand=%s desc=[%s]\n", (unsigned long)[kp expressionType], [[[kp operand] description] UTF8String], [[kp description] UTF8String]);
    NSExpression *cv = [NSExpression expressionForConstantValue:@42];
    printf("cvExpr type=%lu const=%s\n", (unsigned long)[cv expressionType], [[[cv constantValue] description] UTF8String]);
    NSExpression *selfE = [NSExpression expressionForEvaluatedObject];
    printf("selfExpr type=%lu desc=[%s]\n", (unsigned long)[selfE expressionType], [[selfE description] UTF8String]);
    NSExpression *varE = [NSExpression expressionForVariable:@"min"];
    printf("varExpr type=%lu var=%s\n", (unsigned long)[varE expressionType], [[varE variable] UTF8String]);
    @try { NSExpression *fnE = [NSExpression expressionForFunction:@"sum" arguments:@[[NSExpression expressionForKeyPath:@"age"]]];
    printf("fnExpr type=%lu fn=%s args=%lu\n", (unsigned long)[fnE expressionType], [[fnE function] UTF8String], (unsigned long)[[fnE arguments] count]); } @catch (NSException *ex) { printf("fnExpr EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* programmatic comparison predicate */
    @try {
        NSPredicate *cp = [NSComparisonPredicate predicateWithLeftExpression:[NSExpression expressionForKeyPath:@"age"]
                                                                      rightExpression:[NSExpression expressionForConstantValue:@18]
                                                                             modifier:NSDirectPredicateModifier
                                                                                 type:NSGreaterThanPredicateOperatorType
                                                                              options:0];
        printf("progCmp fmt=[%s] eval=%d\n", [[cp predicateFormat] UTF8String], [cp evaluateWithObject:o]);
    } @catch (NSException *ex) { printf("progCmp EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* arithmetic expression evaluation via predicate with constant left */
    @try { printf("arithFn=%d\n", evalF(@"sum(age) > 10", o)); } @catch (NSException *ex) { printf("arithFn EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { printf("nowFnFmt=[%s]\n", [[[NSPredicate predicateWithFormat:@"when < NOW"] predicateFormat] UTF8String]); } @catch (NSException *ex) { printf("nowFmt EXC %s\n", [[ex name] UTF8String]); }
}

/* ---------- PropertyList writers / readers ---------- */
static void plistWriteLine(id obj, NSPropertyListFormat fmt, const char *label) {
    NSError *e = nil;
    int savedErr = dup(2); int devnull = open("/dev/null", O_WRONLY); if (devnull >= 0) dup2(devnull, 2);
    NSData *d = [NSPropertyListSerialization dataWithPropertyList:obj format:fmt options:0 error:&e];
    if (savedErr >= 0) dup2(savedErr, 2); if (devnull >= 0) close(devnull); if (savedErr >= 0) close(savedErr);
    printf("%s len=%lu ", label, d ? (unsigned long)[d length] : 0UL);
    if (!d) { Perr("err", e); return; }
    if (fmt != NSPropertyListBinaryFormat_v1_0) {
        NSString *s = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
        printf("[%s]\n", [s UTF8String]);
    } else printf("magic=%c%c%c%c%c%c\n", ((char *)[d bytes])[0], ((char *)[d bytes])[1], ((char *)[d bytes])[2],
                  ((char *)[d bytes])[3], ((char *)[d bytes])[4], ((char *)[d bytes])[5]);
}
static void plistReadLine(NSString *s, const char *label) {
    NSError *e = nil;
    id v = [NSPropertyListSerialization propertyListWithData:[s dataUsingEncoding:NSUTF8StringEncoding]
                                                     options:NSPropertyListMutableContainersAndLeaves
                                                      format:NULL error:&e];
    printf("%s -> ", label);
    if (!v) { Perr("err", e); return; }
    printf("ok %s kind=%s mutDict=%d mutArr=%d mutStr=%d\n", [sortedDesc(v) UTF8String], kindOf(v),
           [v isKindOfClass:[NSMutableDictionary class]], [v isKindOfClass:[NSMutableArray class]],
           [v isKindOfClass:[NSMutableString class]]);
}
static void c_plist2(void) {
    NSDate *date = [NSDate dateWithTimeIntervalSince1970:1582934400];
    plistWriteLine(@{@"d": date}, NSPropertyListXMLFormat_v1_0, "xmlDate");
    plistWriteLine(@{@"s": @"a<b>&\"q\""}, NSPropertyListXMLFormat_v1_0, "xmlEscape");
    plistWriteLine(@[@"", @{}, @[]], NSPropertyListXMLFormat_v1_0, "xmlEmpty");
    plistWriteLine(@{@"u": @"caf\u00e9"}, NSPropertyListXMLFormat_v1_0, "xmlUnicode");
    plistWriteLine(@{@"n": @(1.0/0.0)}, NSPropertyListXMLFormat_v1_0, "xmlInf");
    plistWriteLine(@{@"n": @(0.0/0.0)}, NSPropertyListXMLFormat_v1_0, "xmlNaN");
    plistWriteLine(@[@"a b", @"with\"quote", @"back\\slash", @"/path/x"], NSPropertyListOpenStepFormat, "stepStrings");
    plistWriteLine(@{@"only": @1}, NSPropertyListOpenStepFormat, "stepDict1");
    plistWriteLine(@[@"", @1], NSPropertyListOpenStepFormat, "stepEmptyStr");
    /* binary roundtrip */
    id rtObj = @{@"max": [NSNumber numberWithUnsignedLongLong:18446744073709551615ULL],
                 @"negzero": [NSNumber numberWithDouble:-0.0], @"date": date,
                 @"data": [@"hi" dataUsingEncoding:NSUTF8StringEncoding]};
    NSError *e = nil;
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:rtObj format:NSPropertyListBinaryFormat_v1_0 options:0 error:&e];
    id back = bin ? [NSPropertyListSerialization propertyListWithData:bin options:0 format:NULL error:&e] : nil;
    { const char *mx = back[@"max"] ? [[back[@"max"] description] UTF8String] : "(nil)";
      const char *nz = back[@"negzero"] ? [[back[@"negzero"] description] UTF8String] : "(nil)";
      double dv = back[@"date"] ? [back[@"date"] timeIntervalSince1970] : -1;
      printf("binRT max=%s negzero=%s signbit=%d datelen=%lu date=%.0f\n", mx, nz,
             signbit([back[@"negzero"] doubleValue]), (unsigned long)[back[@"data"] length], dv); }
    plistReadLine(@"<plist version=\"1.0\"><string>a&amp;b&#65;&#x42;</string></plist>", "xmlEntities");
    plistReadLine(@"<plist version=\"1.0\"><date>2020-02-29T00:00:00Z</date></plist>", "xmlDateRead");
    plistReadLine(@"<plist version=\"1.0\"><integer>abc</integer></plist>", "xmlBadInt");
    plistReadLine(@"<plist version=\"1.0\"><real>inf</real></plist>", "xmlInfRead");
    plistReadLine(@"<plist version=\"1.0\"><real>-inf</real></plist>", "xmlNinfRead");
    plistReadLine(@"<plist version=\"1.0\"><real>nan</real></plist>", "xmlNaNRead");
    plistReadLine(@"<plist version=\"1.0\"><foo>x</foo></plist>", "xmlUnknownTag");
    plistReadLine(@"<plist version=\"1.0\"><dict><key>a</key></dict></plist>", "xmlOddDict");
    plistReadLine(@"<plist version=\"1.0\"><string>oops</plist>", "xmlMismatched");
    plistReadLine(@"// comment\n{a = 1;}", "stepLineComment");
    plistReadLine(@"/* comment */ [1, 2]", "stepBlockComment");
    plistReadLine(@"\"a\\nb\"", "stepEscapeRead");
    plistReadLine(@"(one, \"two three\", $<deadbeef>)", "stepDataRead");
    plistReadLine(@"12345", "stepTopInt");
    plistReadLine(@"\"justastring\"", "stepTopStr");
    /* mutability of binary leaves */
    id bm = [NSPropertyListSerialization propertyListWithData:bin options:NSPropertyListMutableContainersAndLeaves format:NULL error:&e];
    printf("binMut leafIsNum=%d dictMut=%d\n", [bm[@"negzero"] isKindOfClass:[NSNumber class]], [bm isKindOfClass:[NSMutableDictionary class]]);
}

/* ---------- Locale / calendar / decimal corners ---------- */
static void c_cal2(void) {
    NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    cal.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    cal.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1582934400]; /* 2020-02-29 Sat */
    NSDateComponents *c = [cal components:(NSCalendarUnitEra | NSCalendarUnitQuarter | NSCalendarUnitWeekOfMonth |
                                        NSCalendarUnitWeekdayOrdinal | NSCalendarUnitWeekday) fromDate:d];
    printf("era=%ld quarter=%ld wom=%ld wdo=%ld wd=%ld\n", (long)c.era, (long)c.quarter, (long)c.weekOfMonth, (long)c.weekdayOrdinal, (long)c.weekday);
    printf("ordDayInMonth=%lu ordDayInYear=%lu ordWeekInMonth=%lu\n",
           (unsigned long)[cal ordinalityOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:d],
           (unsigned long)[cal ordinalityOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitYear forDate:d],
           (unsigned long)[cal ordinalityOfUnit:NSCalendarUnitWeekOfMonth inUnit:NSCalendarUnitMonth forDate:d]);
    NSDate *dMar = [NSDate dateWithTimeIntervalSince1970:1583020800];
    printf("sameDay=%d sameMonthGran=%d sameYearGran=%d sameMonthToMar=%d sameDayToMar=%d weekend=%d\n",
           [cal isDate:d inSameDayAsDate:d], [cal isDate:d equalToDate:d toUnitGranularity:NSCalendarUnitMonth],
           [cal isDate:d equalToDate:dMar toUnitGranularity:NSCalendarUnitYear],
           [cal isDate:d equalToDate:dMar toUnitGranularity:NSCalendarUnitMonth],
           [cal isDate:d inSameDayAsDate:dMar], [cal isDateInWeekend:d]);
    printf("maxMonthInYear=%lu,%lu minMonth=%lu,%lu maxDayFebLeap=%lu maxWeekday=%lu,%lu\n",
           (unsigned long)[cal maximumRangeOfUnit:NSCalendarUnitMonth].location, (unsigned long)[cal maximumRangeOfUnit:NSCalendarUnitMonth].length,
           (unsigned long)[cal minimumRangeOfUnit:NSCalendarUnitMonth].location, (unsigned long)[cal minimumRangeOfUnit:NSCalendarUnitMonth].length,
           (unsigned long)[cal maximumRangeOfUnit:NSCalendarUnitDay].length,
           (unsigned long)[cal maximumRangeOfUnit:NSCalendarUnitWeekday].location, (unsigned long)[cal maximumRangeOfUnit:NSCalendarUnitWeekday].length);
    printf("firstWeekday=%lu minDaysFirstWeek=%lu\n", (unsigned long)cal.firstWeekday, (unsigned long)cal.minimumDaysInFirstWeek);
    /* components from-to */
    NSDate *from = [NSDate dateWithTimeIntervalSince1970:1579824000]; /* 2020-01-25 approx */
    NSDate *to = [NSDate dateWithTimeIntervalSince1970:1583107200];   /* 2020-03-02 */
    NSDateComponents *diff = [cal components:(NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour) fromDate:from toDate:to options:0];
    printf("diff m=%ld d=%ld h=%ld\n", (long)diff.month, (long)diff.day, (long)diff.hour);
    NSDateComponents *diffRev = [cal components:(NSCalendarUnitMonth | NSCalendarUnitDay) fromDate:to toDate:from options:0];
    printf("diffRev m=%ld d=%ld\n", (long)diffRev.month, (long)diffRev.day);
    NSDateComponents *diffCD = [cal components:(NSCalendarUnitDay | NSCalendarUnitHour) fromDate:from toDate:to options:NSCalendarMatchNextTime];
    printf("diffCD d=%ld h=%ld\n", (long)diffCD.day, (long)diffCD.hour);
    /* Jan31 + 1 month */
    NSDateComponents *jan31 = [[NSDateComponents alloc] init]; jan31.year = 2021; jan31.month = 1; jan31.day = 31; jan31.hour = 12;
    NSDate *jd = [cal dateFromComponents:jan31];
    NSDateComponents *plus1m = [[NSDateComponents alloc] init]; plus1m.month = 1;
    NSDate *pm = [cal dateByAddingComponents:plus1m toDate:jd options:0];
    NSDateComponents *pmc = [cal components:(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay) fromDate:pm];
    printf("jan31plus1m y=%ld m=%ld d=%ld\n", (long)pmc.year, (long)pmc.month, (long)pmc.day);
    /* startOfDay + dateBySettingUnit */
    NSDate *sod = [cal startOfDayForDate:[NSDate dateWithTimeIntervalSince1970:1582934400 + 50000]];
    printf("startOfDayDelta=%.0f\n", [[NSDate dateWithTimeIntervalSince1970:1582934400 + 50000] timeIntervalSinceDate:sod]);
    NSDate *setH = [cal dateBySettingUnit:NSCalendarUnitHour value:5 ofDate:d options:0];
    printf("setHourDelta=%.0f\n", [setH timeIntervalSinceDate:d]);
    /* nextDateAfter matching hour 12 */
    NSDateComponents *match = [[NSDateComponents alloc] init]; match.hour = 12; match.minute = 0; match.second = 0;
    NSDate *nx = [cal nextDateAfterDate:d matchingUnit:NSCalendarUnitHour value:12 options:0];
    printf("nextHour12=%.0f\n", [nx timeIntervalSinceDate:d]);
    NSDate *nx2 = [cal nextDateAfterDate:d matchingComponents:match options:NSCalendarMatchNextTime];
    printf("nextMatch12=%.0f\n", [nx2 timeIntervalSinceDate:d]);
    /* DST America/New_York */
    NSCalendar *ny = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    ny.timeZone = [NSTimeZone timeZoneWithName:@"America/New_York"];
    ny.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    NSDate *spring = [NSDate dateWithTimeIntervalSince1970:1615703400]; /* 2021-03-14 06:30Z = 01:30 EST */
    NSDateComponents *sc = [ny components:(NSCalendarUnitHour | NSCalendarUnitMinute) fromDate:spring];
    printf("dstBefore h=%ld m=%ld\n", (long)sc.hour, (long)sc.minute);
    NSDate *spring2 = [NSDate dateWithTimeIntervalSince1970:1615707000]; /* 07:30Z = 03:30 EDT */
    sc = [ny components:(NSCalendarUnitHour | NSCalendarUnitMinute) fromDate:spring2];
    printf("dstAfter h=%ld m=%ld\n", (long)sc.hour, (long)sc.minute);
    NSDate *nyNoonMar13 = [ny startOfDayForDate:[NSDate dateWithTimeIntervalSince1970:1615654800]];
    NSDate *plusDay = [ny dateByAddingUnit:NSCalendarUnitDay value:1 toDate:nyNoonMar13 options:0];
    printf("dstDayLen=%.0f\n", [plusDay timeIntervalSinceDate:nyNoonMar13]);
    printf("isoCalId=%s\n", [[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierISO8601] calendarIdentifier].UTF8String);
}
static void c_locale2(void) {
    for (NSString *lid in @[@"en_US_POSIX", @"zh_Hans_CN", @"en", @"EN_us", @"de_DE@currency=EUR", @""]) {
        NSLocale *loc = [NSLocale localeWithLocaleIdentifier:lid];
        { const char *lid2 = loc ? [[[loc localeIdentifier] description] UTF8String] : NULL;
          const char *lg = [[loc objectForKey:NSLocaleLanguageCode] UTF8String];
          const char *sc = [[loc objectForKey:NSLocaleScriptCode] UTF8String];
          const char *cc = [[loc objectForKey:NSLocaleCountryCode] UTF8String];
          printf("locid [%s] -> id=%s lang=%s script=%s country=%s\n", [lid UTF8String], lid2?lid2:"(nil)", lg?lg:"(nil)", sc?sc:"(nil)", cc?cc:"(nil)"); }
    }
    printf("canon1=%s\n", [[NSLocale canonicalLocaleIdentifierFromString:@"EN_us"] UTF8String] ?: "(nil)");
    printf("canon2=%s\n", [[NSLocale canonicalLocaleIdentifierFromString:@"zh_hans_cn"] UTF8String] ?: "(nil)");
    printf("canonLang=%s\n", [[NSLocale canonicalLanguageIdentifierFromString:@"EN_us"] UTF8String] ?: "(nil)");
    NSLocale *us = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    printf("displayName=%s\n", [[[us displayNameForKey:NSLocaleCountryCode value:@"US"] description] UTF8String] ?: "(nil)");
    for (NSString *cc in @[@"GB", @"DE", @"FR", @"JP", @"CN", @"XX", @""]) { id dn = [us displayNameForKey:NSLocaleCountryCode value:cc]; printf("dispCtr [%s]=%s\n", [cc UTF8String], dn ? [[dn description] UTF8String] : "(nil)"); }
    printf("unknownKey=%s\n", [[[us objectForKey:@"bogus_key"] description] UTF8String] ?: "(nil)");
    { id lc = [us objectForKey:NSLocaleCalendar]; printf("locCalendarIsCal=%d\n", [lc isKindOfClass:[NSCalendar class]]); }
    printf("autoupdatingIsCurrentDaylight=%d\n", [[NSLocale currentLocale] objectForKey:NSLocaleUsesMetricSystem] ? 0 : 0);
}
static void c_decimal2(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"2.5"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"0.5"];
    P("sub", [a decimalNumberBySubtracting:b]);
    P("pow3", [a decimalNumberByRaisingToPower:3]);
    P("pow0", [a decimalNumberByRaisingToPower:0]);
    @try { P("powNeg", [a decimalNumberByRaisingToPower:-1]); } @catch (NSException *ex) { printf("powNeg EXC %s\n", [[ex name] UTF8String]); }
    @try { P("square", [a decimalNumberBySquaring]); } @catch (NSException *ex) { printf("square EXC %s\n", [[ex name] UTF8String]); }
    @try { P("maxAB", [a maximum:b]); } @catch (NSException *ex) { printf("maxAB EXC %s\n", [[ex name] UTF8String]); }
    @try { P("minAB", [a minimum:b]); } @catch (NSException *ex) { printf("minAB EXC %s\n", [[ex name] UTF8String]); }
    printf("cmp=%ld eq=%d\n", (long)[a compare:b], [a isEqualToNumber:[NSDecimalNumber decimalNumberWithString:@"2.50"]]);
    @try { id v = [a decimalNumberByDividingBy:[NSDecimalNumber decimalNumberWithString:@"0"]]; printf("div0=%s isNan=%d class=%s\n", [[v description] UTF8String], v == [NSDecimalNumber notANumber], object_getClassName(v)); }
    @catch (NSException *ex) { printf("div0 EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    P("long38", [NSDecimalNumber decimalNumberWithString:@"123456789012345678901234567890123456789.5"]);
    P("exp100", [NSDecimalNumber decimalNumberWithString:@"1e100"]);
    P("expNeg100", [NSDecimalNumber decimalNumberWithString:@"1e-100"]);
    P("smallDec", [NSDecimalNumber decimalNumberWithString:@"0.000000000000000000001"]);
    @try { P("timesHuge", [[NSDecimalNumber decimalNumberWithString:@"1e100"] decimalNumberByMultiplyingBy:[NSDecimalNumber decimalNumberWithString:@"1e100"]]); } @catch (NSException *ex) { printf("timesHuge EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    Pd("dv19", [[NSDecimalNumber decimalNumberWithString:@"1"] decimalNumberByDividingBy:[NSDecimalNumber decimalNumberWithString:@"9"]].doubleValue);
    Pd("dvThird", [NSDecimalNumber decimalNumberWithString:@"0.333333333333333333333"].doubleValue);
    P("roundHalf", [[NSDecimalNumber decimalNumberWithString:@"2.5"] decimalNumberByRoundingAccordingToBehavior:nil]);
    NSDecimal d = [[NSDecimalNumber decimalNumberWithString:@"-12.34"] decimalValue];
    printf("negDec len=%d neg=%d exp=%ld\n", d._length, (int)d._isNegative, (long)d._exponent);
    P("decRoundtrip", [NSDecimalNumber decimalNumberWithDecimal:d]);
    P("zero", [NSDecimalNumber decimalNumberWithString:@"-0.00"]);
    printf("zeroSign=%d str=%s\n", signbit([[NSDecimalNumber decimalNumberWithString:@"-0.00"] doubleValue]),
           [[[NSDecimalNumber decimalNumberWithString:@"-0.00"] description] UTF8String]);
    @try { P("minDec", [NSDecimalNumber minimumDecimalNumber]); } @catch (NSException *ex) { printf("minDec EXC %s\n", [[ex name] UTF8String]); }
    @try { P("maxDec", [NSDecimalNumber maximumDecimalNumber]); } @catch (NSException *ex) { printf("maxDec EXC %s\n", [[ex name] UTF8String]); }
    P("infStr", [NSDecimalNumber decimalNumberWithString:@"inf"]);
    P("overflowStr", [NSDecimalNumber decimalNumberWithString:@"1e10000"]);
}

const Case cases[] = {
    {"kvc2-ops", c_kvc2_ops}, {"kvc2-dict", c_kvc2_dict},
    {"json2-read", c_json2_read}, {"json2-write", c_json2_write},
    {"pred2-expr", c_pred2_expr},
    {"plist2", c_plist2},
    {"cal2", c_cal2}, {"locale2", c_locale2}, {"decimal2", c_decimal2},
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
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; cases[i].name; i++) run_case(argv[0], cases[i].name);
    return 0;
}
