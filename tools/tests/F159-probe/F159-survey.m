/* SPDX-License-Identifier: MPL-2.0 */
/* F159 survey: Foundation breadth-30 differential probe (fork per case).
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
    if ([obj isKindOfClass:[NSNumber class]]) return [obj description];
    return [obj description];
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
    char path[] = "/tmp/F159-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(15);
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

/* ---------- NSString remaining ---------- */
static void c_str5(void) {
    NSString *s = @"The quick brown fox jumps over the lazy dog";
    printf("cmpNum=%ld cmpNumRev=%ld\n", (long)[@"a2" compare:@"a10" options:NSNumericSearch],
           (long)[@"a10" compare:@"a2" options:NSNumericSearch]);
    printf("cmpCase=%ld cmpLit=%ld cmpRange=%ld\n",
           (long)[@"ABC" compare:@"abc" options:NSCaseInsensitiveSearch],
           (long)[@"ABC" compare:@"abc" options:NSLiteralSearch],
           (long)[@"xxAbcxx" compare:@"abc" options:NSCaseInsensitiveSearch range:NSMakeRange(2, 3)]);
    R("ros", [s rangeOfString:@"o"]);
    R("rosBack", [s rangeOfString:@"o" options:NSBackwardsSearch]);
    R("rosAnch", [s rangeOfString:@"The" options:NSAnchoredSearch]);
    R("rosAnchMiss", [s rangeOfString:@"quick" options:NSAnchoredSearch]);
    R("rosCase", [s rangeOfString:@"QUICK" options:NSCaseInsensitiveSearch]);
    R("rosRange", [s rangeOfString:@"o" options:0 range:NSMakeRange(0, 20)]);
    R("rosMiss", [s rangeOfString:@"zebra"]);
    S("common", [@"FooBar" commonPrefixWithString:@"foobaz" options:NSCaseInsensitiveSearch]);
    S("commonLit", [@"FooBar" commonPrefixWithString:@"foobaz" options:0]);
    S("pad", [@"ab" stringByPaddingToLength:7 withString:@"xy" startingAtIndex:1]);
    S("fold", [@"ÄÖÜ" stringByFoldingWithOptions:NSCaseInsensitiveSearch locale:nil]);
    R("composedSeq", [@"e\u0301x" rangeOfComposedCharacterSequenceAtIndex:0]);
    R("composedSeq1", [@"e\u0301x" rangeOfComposedCharacterSequencesForRange:NSMakeRange(1, 1)]);
    NSUInteger ls = 0, le = 0, lce = 0;
    [@"ab\ncd\nef" getLineStart:&ls end:&le contentsEnd:&lce forRange:NSMakeRange(4, 1)];
    printf("lineStart=%lu end=%lu contentsEnd=%lu\n", (unsigned long)ls, (unsigned long)le, (unsigned long)lce);
    R("lineRange", [@"ab\ncd\nef" lineRangeForRange:NSMakeRange(4, 1)]);
    R("paraRange", [@"a\nb\n\nc" paragraphRangeForRange:NSMakeRange(3, 1)]);
    NSMutableString *lines = [NSMutableString string];
    [@"a\nb\r\nc" enumerateLinesUsingBlock:^(NSString *line, BOOL *stop) {
        [lines appendFormat:@"<%s>", [line UTF8String]];
    }];
    S("lines", lines);
    S("compSep", [[@"a,b;;c" componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@",;"]] componentsJoinedByString:@"|"]);
    S("replRange", [@"ababab" stringByReplacingOccurrencesOfString:@"ab" withString:@"X" options:0 range:NSMakeRange(0, 3)]);
    printf("maxBytesUTF8=%lu lenBytesUTF16=%lu lenBytesASCII=%lu\n",
           (unsigned long)[@"héllo" maximumLengthOfBytesUsingEncoding:NSUTF8StringEncoding],
           (unsigned long)[@"héllo" lengthOfBytesUsingEncoding:NSUTF16StringEncoding],
           (unsigned long)[@"héllo" lengthOfBytesUsingEncoding:NSASCIIStringEncoding]);
    char buf[16]; memset(buf, 0, sizeof buf);
    BOOL ok = [@"hé" getCString:buf maxLength:sizeof buf encoding:NSUTF8StringEncoding];
    printf("getCString ok=%d [%s]\n", ok, buf);
    S("pctAdd", [@"a b/c?d" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet URLQueryAllowedCharacterSet]]);
    S("pctRound", [[@"a b/c?d" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet URLQueryAllowedCharacterSet]] stringByRemovingPercentEncoding]);
    S("pctBad", [@"a%zz" stringByRemovingPercentEncoding]);
    printf("precomposed len=%lu decomposed len=%lu\n",
           (unsigned long)[[@"e\u0301" precomposedStringWithCanonicalMapping] length],
           (unsigned long)[[@"é" decomposedStringWithCanonicalMapping] length]);
    S("capital", [@"hELLO wORLD" capitalizedString]);
    S("substr", [s substringWithRange:NSMakeRange(4, 5)]);
    @try {
        [s substringWithRange:NSMakeRange(100, 2)];
        printf("rangeExc no-throw\n");
    } @catch (id e) {
        printf("rangeExc raised\n");
    }
}

/* ---------- NSPredicate remaining ---------- */
static NSDate *fixedDate(void) { return [NSDate dateWithTimeIntervalSinceReferenceDate:700000000]; }
static void predEval(const char *label, NSPredicate *p, id obj) {
    printf("%s fmt=[%s] eval=%d\n", label, [[p predicateFormat] UTF8String], [p evaluateWithObject:obj]);
}
static void c_pred5(void) {
    NSDictionary *obj = @{@"name": @"Alice", @"age": @20, @"tags": @[@"red", @"blue"],
                          @"height": @1.75, @"date": fixedDate()};
    predEval("eq", [NSPredicate predicateWithFormat:@"name == %@", @"Alice"], obj);
    predEval("gtInt", [NSPredicate predicateWithFormat:@"age > %d", 18], obj);
    predEval("keyPath", [NSPredicate predicateWithFormat:@"%K == %@", @"name", @"Bob"], obj);
    predEval("float", [NSPredicate predicateWithFormat:@"height > %f", 1.5], obj);
    predEval("cstr", [NSPredicate predicateWithFormat:@"name == %s", "Alice"], obj);
    predEval("selfStr", [NSPredicate predicateWithFormat:@"SELF == %@", @"hi"], @"hi");
    predEval("contains", [NSPredicate predicateWithFormat:@"tags CONTAINS %@", @"red"], obj);
    predEval("containsCI", [NSPredicate predicateWithFormat:@"name CONTAINS[c] %@", @"ALI"], obj);
    predEval("inArr", [NSPredicate predicateWithFormat:@"age IN %@", @[@18, @20]], obj);
    predEval("dateGt", [NSPredicate predicateWithFormat:@"date > %@", [NSDate dateWithTimeIntervalSinceReferenceDate:600000000]], obj);
    predEval("beginsCD", [NSPredicate predicateWithFormat:@"name BEGINSWITH[cd] %@", @"ALI"], obj);
    predEval("like", [NSPredicate predicateWithFormat:@"name LIKE %@", @"A*e"], obj);
    predEval("matches", [NSPredicate predicateWithFormat:@"name MATCHES %@", @"A.*e"], obj);
    NSPredicate *block = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) {
        return [[o objectForKey:@"age"] intValue] > 19;
    }];
    printf("block fmt=[%s] eval=%d\n", [[block predicateFormat] UTF8String], [block evaluateWithObject:obj]);
    printf("valYes=%d valNo=%d\n",
           [[NSPredicate predicateWithValue:YES] evaluateWithObject:obj],
           [[NSPredicate predicateWithValue:NO] evaluateWithObject:obj]);
    NSPredicate *andp = [NSCompoundPredicate andPredicateWithSubpredicates:
        @[[NSPredicate predicateWithFormat:@"age > 18"], [NSPredicate predicateWithFormat:@"name == \"Alice\""]]];
    printf("and fmt=[%s] eval=%d type=%d\n", [[andp predicateFormat] UTF8String],
           [andp evaluateWithObject:obj], (int)[(NSCompoundPredicate *)andp compoundPredicateType]);
    NSPredicate *orp = [NSCompoundPredicate orPredicateWithSubpredicates:
        @[[NSPredicate predicateWithFormat:@"age < 10"], [NSPredicate predicateWithFormat:@"name == \"Alice\""]]];
    printf("or fmt=[%s] eval=%d\n", [[orp predicateFormat] UTF8String], [orp evaluateWithObject:obj]);
    NSPredicate *notp = [NSCompoundPredicate notPredicateWithSubpredicate:[NSPredicate predicateWithFormat:@"age < 10"]];
    printf("not fmt=[%s] eval=%d\n", [[notp predicateFormat] UTF8String], [notp evaluateWithObject:obj]);
    NSPredicate *varp = [NSPredicate predicateWithFormat:@"age > $min"];
    printf("var fmt=[%s] eval25=%d eval10=%d\n", [[varp predicateFormat] UTF8String],
           [varp evaluateWithObject:obj substitutionVariables:@{@"min": @25}],
           [varp evaluateWithObject:obj substitutionVariables:@{@"min": @10}]);
    NSPredicate *cmp = [NSPredicate predicateWithFormat:@"age == 20"];
    NSComparisonPredicate *cp = (NSComparisonPredicate *)cmp;
    printf("cmp left=[%s] right=[%s] modifier=%d type=%d options=%lu\n",
           [[[cp leftExpression] description] UTF8String],
           [[[cp rightExpression] description] UTF8String],
           (int)[cp comparisonPredicateModifier], (int)[cp predicateOperatorType],
           (unsigned long)[cp options]);
    NSPredicate *nilp = [NSPredicate predicateWithFormat:@"missing == nil"];
    printf("nilPred fmt=[%s] eval=%d\n", [[nilp predicateFormat] UTF8String], [nilp evaluateWithObject:obj]);
    @try {
        [NSPredicate predicateWithFormat:@"age >"];
        printf("malformed no-throw\n");
    } @catch (NSException *e) {
        printf("malformed EXC %s\n", [[e name] UTF8String]);
    }
}

/* ---------- KVC remaining ---------- */
@interface F159KVCPerson : NSObject
{
    NSString *_name;
    int _age;
    NSString *_nick;
}
@property (retain) NSString *name;
@property int age;
- (NSString *)getNick;
- (NSString *)nick;
- (NSString *)isNick;
@end
@implementation F159KVCPerson
@synthesize name = _name;
@synthesize age = _age;
- (NSString *)getNick { return @"getNick"; }
- (NSString *)nick { return @"nick"; }
- (NSString *)isNick { return @"isNick"; }
@end

@interface F159KVCIsFoo : NSObject { NSString *_foo; }
- (NSString *)isFoo;
@end
@implementation F159KVCIsFoo
- (id)init { if ((self = [super init])) _foo = @"ivarFoo"; return self; }
- (NSString *)isFoo { return @"isFoo"; }
@end

@interface F159KVCDependent : NSObject
{
    NSString *_first;
    NSString *_last;
}
@property (retain) NSString *first;
@property (retain) NSString *last;
- (NSString *)fullName;
@end
@implementation F159KVCDependent
@synthesize first = _first, last = _last;
- (NSString *)fullName { return [NSString stringWithFormat:@"%@ %@", _first, _last]; }
+ (NSSet *)keyPathsForValuesAffectingFullName { return [NSSet setWithObjects:@"first", @"last", nil]; }
@end

@interface F159KVCArrayHolder : NSObject { NSMutableArray *_items; }
- (NSMutableArray *)items;
@end
@implementation F159KVCArrayHolder
- (id)init { if ((self = [super init])) _items = [[NSMutableArray alloc] init]; return self; }
- (NSMutableArray *)items { return _items; }
@end

@interface F159KVCValidated : NSObject { NSNumber *_score; }
@end
@implementation F159KVCValidated
- (BOOL)validateScore:(id *)ioValue error:(NSError **)outError {
    if ([*ioValue intValue] < 0) {
        if (outError) *outError = [NSError errorWithDomain:@"F159" code:7
            userInfo:@{NSLocalizedDescriptionKey: @"negative"}];
        return NO;
    }
    return YES;
}
@end

static void c_kvc5(void) {
    NSArray *people = @[ @{@"name": @"A", @"age": @20, @"tags": @[@"x", @"y"]},
                        @{@"name": @"B", @"age": @30, @"tags": @[@"y", @"z"]},
                        @{@"name": @"A", @"age": @25, @"tags": @[@"x"]} ];
    P("avg", [people valueForKeyPath:@"@avg.age"]);
    P("sum", [people valueForKeyPath:@"@sum.age"]);
    P("max", [people valueForKeyPath:@"@max.age"]);
    P("min", [people valueForKeyPath:@"@min.age"]);
    P("count", [people valueForKeyPath:@"@count"]);
    S("distinct", [[[people valueForKeyPath:@"@distinctUnionOfObjects.name"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
    S("unionArr", [[people valueForKeyPath:@"@unionOfArrays.tags"] componentsJoinedByString:@","]);
    S("distinctArr", [[[people valueForKeyPath:@"@distinctUnionOfArrays.tags"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
    NSArray *sets = @[ [NSSet setWithObjects:@"a", @"b", nil], [NSSet setWithObjects:@"b", @"c", nil] ];
    S("unionSets", [[[sets valueForKeyPath:@"@unionOfSets.self"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
    S("distinctSets", [[[sets valueForKeyPath:@"@distinctUnionOfSets.self"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
    S("mapArr", [[people valueForKey:@"name"] componentsJoinedByString:@","]);
    P("dictCount", [@{@"a": @1, @"b": @2} valueForKey:@"@count"]);
    P("nested", [@{@"a": @{@"b": @{@"c": @"deep"}}} valueForKeyPath:@"a.b.c"]);
    NSMutableDictionary *md = [NSMutableDictionary dictionaryWithDictionary:
        @{@"a": [NSMutableDictionary dictionaryWithDictionary:@{@"b": @"old"}]}];
    [md setValue:@"new" forKeyPath:@"a.b"];
    S("setPath", sortedDesc(md));
    P("affecting", [[[F159KVCDependent keyPathsForValuesAffectingValueForKey:@"fullName"] allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    F159KVCPerson *p = [[F159KVCPerson alloc] init];
    P("nickOrder", [p valueForKey:@"nick"]);
    P("isFooOrder", [[[F159KVCIsFoo alloc] init] valueForKey:@"foo"]);
    F159KVCArrayHolder *h = [[F159KVCArrayHolder alloc] init];
    NSMutableArray *proxy = [h mutableArrayValueForKey:@"items"];
    [proxy addObject:@"x"];
    [proxy insertObject:@"y" atIndex:0];
    P("mutArrProxyCount", @([proxy count]));
    S("mutArrProxy", [[h valueForKey:@"items"] componentsJoinedByString:@","]);
    F159KVCValidated *vv = [[F159KVCValidated alloc] init];
    id neg = @-1, pos = @5;
    NSError *e1 = nil;
    BOOL ok1 = [vv validateValue:&neg forKey:@"score" error:&e1];
    printf("valNeg ok=%d code=%ld desc=%s\n", ok1, e1 ? (long)[e1 code] : -1L,
           e1 ? [[e1 localizedDescription] UTF8String] : "(nil)");
    NSError *e2 = nil;
    BOOL ok2 = [vv validateValue:&pos forKey:@"score" error:&e2];
    printf("valPos ok=%d err=%s\n", ok2, e2 ? [[e2 description] UTF8String] : "(nil)");
    @try {
        [p valueForKey:@"doesNotExist"];
        printf("undef no-throw\n");
    } @catch (NSException *e) {
        printf("undef EXC %s\n", [[e name] UTF8String]);
    }
}

/* ---------- NSSet / NSOrderedSet / NSCountedSet remaining ---------- */
static void c_set5(void) {
    NSMutableSet *s = [NSMutableSet setWithObjects:@"a", @"b", @"c", nil];
    [s addObject:@"b"];
    printf("count=%lu\n", (unsigned long)[s count]);
    P("addObj", [[[s setByAddingObject:@"d"] allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    P("addSet", [[[s setByAddingObjectsFromSet:[NSSet setWithObjects:@"c", @"d", nil]] allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    P("addArr", [[[s setByAddingObjectsFromArray:@[@"e", @"a"]] allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    NSMutableSet *m = [NSMutableSet setWithObjects:@1, @2, @3, nil];
    [m unionSet:[NSSet setWithObjects:@3, @4, nil]];
    P("union", [[m allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [m intersectSet:[NSSet setWithObjects:@2, @3, @5, nil]];
    P("intersect", [[m allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [m minusSet:[NSSet setWithObjects:@3, nil]];
    P("minus", [[m allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    [m setSet:[NSSet setWithObjects:@9, nil]];
    P("setSet", [[m allObjects] sortedArrayUsingSelector:@selector(compare:)]);
    printf("subset=%d subsetNo=%d intersects=%d intersectsNo=%d equal=%d equalNo=%d\n",
        [[NSSet setWithObjects:@1, nil] isSubsetOfSet:[NSSet setWithObjects:@1, @2, nil]],
        [[NSSet setWithObjects:@1, @3, nil] isSubsetOfSet:[NSSet setWithObjects:@1, @2, nil]],
        [[NSSet setWithObjects:@1, @5, nil] intersectsSet:[NSSet setWithObjects:@1, @2, nil]],
        [[NSSet setWithObjects:@4, @5, nil] intersectsSet:[NSSet setWithObjects:@1, @2, nil]],
        [[NSSet setWithObjects:@1, @2, nil] isEqualToSet:[NSSet setWithObjects:@2, @1, nil]],
        [[NSSet setWithObjects:@1, @2, nil] isEqualToSet:[NSSet setWithObjects:@1, @3, nil]]);
    P("passTest", [[[[NSSet setWithObjects:@1, @2, @3, @4, @5, @6, nil]
        objectsPassingTest:^BOOL(id o, BOOL *stop) { return [o intValue] % 2 == 0; }] allObjects]
        sortedArrayUsingSelector:@selector(compare:)]);
    __block int sum = 0;
    [[NSSet setWithObjects:@1, @2, @3, nil] enumerateObjectsUsingBlock:^(id o, BOOL *stop) { sum += [o intValue]; }];
    printf("enumSum=%d\n", sum);
    P("sortedDesc", [[NSSet setWithObjects:@3, @1, @2, nil] sortedArrayUsingDescriptors:
        @[[NSSortDescriptor sortDescriptorWithKey:@"self" ascending:NO]]]);
    id mem = [[NSSet setWithObjects:@"x", nil] member:@"x"];
    id memNo = [[NSSet set] member:@"x"];
    printf("member=%s memberNo=%s\n", mem ? [mem UTF8String] : "(nil)", memNo ? "yes" : "(nil)");
    NSCountedSet *cs = [NSCountedSet set];
    [cs addObject:@1]; [cs addObject:@1]; [cs addObject:@"x"];
    printf("counted1=%lu countedX=%lu counted2=%lu\n", (unsigned long)[cs countForObject:@1],
           (unsigned long)[cs countForObject:@"x"], (unsigned long)[cs countForObject:@2]);
    [cs removeObject:@1];
    printf("afterRemove=%lu\n", (unsigned long)[cs countForObject:@1]);
    NSOrderedSet *os = [NSOrderedSet orderedSetWithObjects:@"c", @"a", @"b", nil];
    printf("os idx=%lu obj=%s contains=%d\n", (unsigned long)[os indexOfObject:@"a"],
           [[os objectAtIndex:2] UTF8String], [os containsObject:@"b"]);
    P("osArray", [os array]);
    P("osRev", [[os reversedOrderedSet] array]);
    NSMutableOrderedSet *mos = [os mutableCopy];
    [mos intersectOrderedSet:[NSOrderedSet orderedSetWithObjects:@"b", @"a", @"z", nil]];
    P("osIsect", [mos array]);
    mos = [os mutableCopy];
    [mos minusOrderedSet:[NSOrderedSet orderedSetWithObjects:@"a", nil]];
    P("osMinus", [mos array]);
    mos = [os mutableCopy];
    [mos unionOrderedSet:[NSOrderedSet orderedSetWithObjects:@"z", @"a", nil]];
    P("osUnion", [mos array]);
    NSSet *mixed = [NSSet setWithObjects:@1, @1.0, @YES, [NSNumber numberWithInt:1], nil];
    printf("mixedCount=%lu eqNum=%d hashEq=%d\n", (unsigned long)[mixed count],
           [@1 isEqual:@1.0], [@1 hash] == [@1.0 hash]);
}

/* ---------- NSNumber remaining ---------- */
static void numLine5(const char *label, NSNumber *n) {
    printf("%s type=%s desc=%s str=%s ll=%lld ull=%llu bool=%d\n", label, [n objCType],
           [[n description] UTF8String], [[n stringValue] UTF8String],
           [n longLongValue], [n unsignedLongLongValue], [n boolValue]);
}
static void c_number5(void) {
    numLine5("char", [NSNumber numberWithChar:'a']);
    numLine5("uchar", [NSNumber numberWithUnsignedChar:200]);
    numLine5("short", [NSNumber numberWithShort:-2]);
    numLine5("ushort", [NSNumber numberWithUnsignedShort:65000]);
    numLine5("int", [NSNumber numberWithInt:-123456]);
    numLine5("uint", [NSNumber numberWithUnsignedInt:4000000000u]);
    numLine5("llongMin", [NSNumber numberWithLongLong:(-9223372036854775807LL - 1)]);
    numLine5("ullongMax", [NSNumber numberWithUnsignedLongLong:18446744073709551615ULL]);
    numLine5("float01", [NSNumber numberWithFloat:0.1f]);
    numLine5("double01", [NSNumber numberWithDouble:0.1]);
    numLine5("boolYes", [NSNumber numberWithBool:YES]);
    printf("eq int/double=%d eq int/bool=%d eq char/int=%d eq float/double=%d\n",
           [@1 isEqualToNumber:@1.0], [@1 isEqualToNumber:@YES],
           [@((char)'a') isEqualToNumber:@97], [@1.5f isEqualToNumber:@1.5]);
    printf("hash int/double=%d hash float/double=%d\n",
           [@1 hash] == [@1.0 hash], [@1.5f hash] == [@1.5 hash]);
    printf("cmp int/double=%ld cmp neg/uint=%ld cmp nan=%ld cmp negZero=%ld\n",
           (long)[@1 compare:@1.0], (long)[@(-1) compare:@(4294967295u)],
           (long)[[NSNumber numberWithDouble:NAN] compare:@1],
           (long)[[NSNumber numberWithDouble:-0.0] compare:@0.0]);
    NSNumber *ull = [NSNumber numberWithUnsignedLongLong:18446744073709551615ULL];
    printf("ull str=%s dv=%.17g\n", [[ull stringValue] UTF8String], [ull doubleValue]);
    printf("bool 0/1/2/half=%d%d%d%d\n", [@0 boolValue], [@1 boolValue], [@2 boolValue], [@0.5 boolValue]);
    printf("charVal=%d intValOfChar=%d\n", [@200 charValue], [@((char)'a') intValue]);
    printf("strYes=%s strNegZero=%s descFloat=%s descDouble=%s\n",
           [[@YES stringValue] UTF8String], [[[NSNumber numberWithDouble:-0.0] stringValue] UTF8String],
           [[[NSNumber numberWithFloat:0.1f] description] UTF8String], [[[NSNumber numberWithDouble:0.1] description] UTF8String]);
}

/* ---------- NSDate / NSCalendar / NSDateInterval remaining ---------- */
static NSDate *dateFrom(NSCalendar *cal, NSInteger y, NSInteger mo, NSInteger d, NSInteger h) {
    NSDateComponents *c = [[NSDateComponents alloc] init];
    [c setYear:y]; [c setMonth:mo]; [c setDay:d]; [c setHour:h];
    return [cal dateFromComponents:c];
}
static void c_date5(void) {
    NSTimeZone *tz = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    [cal setTimeZone:tz];
    NSDate *a = dateFrom(cal, 2024, 2, 28, 10);
    NSDate *b = dateFrom(cal, 2024, 3, 5, 23);
    P("aDesc", a);
    P("earlier", [a earlierDate:b]);
    P("later", [a laterDate:b]);
    printf("eq=%d cmp=%ld since=%g\n", [a isEqualToDate:b], (long)[a compare:b], [b timeIntervalSinceDate:a]);
    NSDate *rt = [NSDate dateWithTimeIntervalSinceReferenceDate:700000000];
    printf("rt=%g desc=%s\n", [rt timeIntervalSinceReferenceDate], [[rt description] UTF8String]);
    NSDateComponents *c = [cal components:NSCalendarUnitDay | NSCalendarUnitHour fromDate:a toDate:b options:0];
    printf("compDiff d=%ld h=%ld\n", (long)[c day], (long)[c hour]);
    NSDateComponents *cw = [cal components:NSCalendarUnitMonth | NSCalendarUnitDay fromDate:a toDate:b options:NSCalendarWrapComponents];
    printf("compWrap m=%ld d=%ld\n", (long)[cw month], (long)[cw day]);
    P("add35", [cal dateByAddingUnit:NSCalendarUnitDay value:35 toDate:a options:0]);
    P("add13moWrap", [cal dateByAddingUnit:NSCalendarUnitMonth value:13 toDate:a options:NSCalendarWrapComponents]);
    P("add25hWrap", [cal dateByAddingUnit:NSCalendarUnitHour value:25 toDate:a options:NSCalendarWrapComponents]);
    P("add13mo", [cal dateByAddingUnit:NSCalendarUnitMonth value:13 toDate:a options:0]);
    printf("ord day/month=%lu\n", (unsigned long)[cal ordinalityOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:a]);
    NSRange rFeb = [cal rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:a];
    NSRange rWeek = [cal rangeOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitMonth forDate:a];
    NSDate *dec = dateFrom(cal, 2024, 12, 15, 10);
    NSRange rWeekDec = [cal rangeOfUnit:NSCalendarUnitWeekOfYear inUnit:NSCalendarUnitMonth forDate:dec];
    printf("range day/feb24=%lu,%lu week/feb24=%lu,%lu week/dec24=%lu,%lu\n",
           (unsigned long)rFeb.location, (unsigned long)rFeb.length,
           (unsigned long)rWeek.location, (unsigned long)rWeek.length,
           (unsigned long)rWeekDec.location, (unsigned long)rWeekDec.length);
    P("nextHour0", [cal nextDateAfterDate:b matchingUnit:NSCalendarUnitHour value:0 options:0]);
    NSDateComponents *wk = [[NSDateComponents alloc] init];
    [wk setYearForWeekOfYear:2025]; [wk setWeekOfYear:5]; [wk setWeekday:3];
    P("weekDate", [cal dateFromComponents:wk]);
    NSDateInterval *i1 = [[NSDateInterval alloc] initWithStartDate:a duration:10 * 24 * 3600];
    NSDateInterval *i2 = [[NSDateInterval alloc] initWithStartDate:b duration:5 * 24 * 3600];
    printf("i1 dur=%g ends=%s\n", [i1 duration], [[[i1 endDate] description] UTF8String]);
    NSDateInterval *isect = [i1 intersectionWithDateInterval:i2];
    printf("isect start=%s dur=%g end=%s\n", [[[isect startDate] description] UTF8String],
           [isect duration], [[[isect endDate] description] UTF8String]);
    printf("contains=%d containsNo=%d cmp=%ld intersects=%d\n",
           [i1 containsDate:b], [i1 containsDate:[a dateByAddingTimeInterval:-1]],
           (long)[i1 compare:i2], [i1 intersectsDateInterval:i2]);
    NSDateInterval *i3 = [[NSDateInterval alloc] initWithStartDate:[a dateByAddingTimeInterval:-100] duration:1];
    id noIsect = [i2 intersectionWithDateInterval:i3];
    printf("noIsect=%s\n", noIsect ? "yes" : "(nil)");
    printf("intervalEq=%d durationInit=%d\n",
           [i1 isEqualToDateInterval:[[NSDateInterval alloc] initWithStartDate:a duration:10 * 24 * 3600]],
           (int)[i3 duration]);
}

/* ---------- NSLocale remaining ---------- */
static void locKeys(const char *label, NSLocale *loc, NSArray *keys) {
    for (NSString *k in keys) {
        id v = [loc objectForKey:k];
        if ([v isKindOfClass:[NSCalendar class]]) v = [v calendarIdentifier];
        printf("%s %s=%s\n", label, [k UTF8String], v ? [[v description] UTF8String] : "(nil)");
    }
}
static void c_locale5(void) {
    NSLocale *en = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    NSLocale *de = [NSLocale localeWithLocaleIdentifier:@"de_DE"];
    NSArray *keys = @[NSLocaleLanguageCode, NSLocaleCountryCode, NSLocaleScriptCode, NSLocaleVariantCode,
        NSLocaleIdentifier, NSLocaleCalendar, NSLocaleCurrencyCode, NSLocaleCurrencySymbol,
        NSLocaleDecimalSeparator, NSLocaleGroupingSeparator, NSLocaleMeasurementSystem,
        NSLocaleUsesMetricSystem, NSLocaleCollationIdentifier];
    printf("en id=%s\n", [[en localeIdentifier] UTF8String]);
    locKeys("en", en, keys);
    locKeys("de", de, keys);
    printf("canonLang=%s canonLoc=%s canonLoc2=%s\n",
           [[NSLocale canonicalLanguageIdentifierFromString:@"en_US"] UTF8String],
           [[NSLocale canonicalLocaleIdentifierFromString:@"EN_us"] UTF8String],
           [[NSLocale canonicalLocaleIdentifierFromString:@"de-de"] UTF8String]);
    P("fromComp", [NSLocale localeIdentifierFromComponents:[NSLocale componentsFromLocaleIdentifier:@"en_US@currency=EUR"]]);
    printf("hasEn=%d localeCountPos=%d hasUS=%d hasLangEn=%d\n",
           [[NSLocale availableLocaleIdentifiers] containsObject:@"en_US"],
           (int)([[NSLocale availableLocaleIdentifiers] count] > 0),
           [[NSLocale ISOCountryCodes] containsObject:@"US"],
           [[NSLocale ISOLanguageCodes] containsObject:@"en"]);
}

/* ---------- NSDecimalNumber remaining ---------- */
static void decLine(const char *label, NSDecimalNumber *d) {
    printf("%s=%s\n", label, [[d description] UTF8String]);
}
static void c_decimal5(void) {
    NSDecimalNumber *v = [NSDecimalNumber decimalNumberWithString:@"1.005"];
    NSDecimalNumber *neg = [NSDecimalNumber decimalNumberWithString:@"-1.005"];
    NSDecimalNumber *two5 = [NSDecimalNumber decimalNumberWithString:@"2.5"];
    NSDecimalNumber *ntwo5 = [NSDecimalNumber decimalNumberWithString:@"-2.5"];
    for (NSRoundingMode mode = NSRoundPlain; mode <= NSRoundBankers; mode++) {
        NSDecimalNumberHandler *h = [NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:mode scale:2
            raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:NO];
        printf("mode%ld pos=%s neg=%s 2.5=%s -2.5=%s\n", (long)mode,
            [[v decimalNumberByRoundingAccordingToBehavior:h] description].UTF8String,
            [[neg decimalNumberByRoundingAccordingToBehavior:h] description].UTF8String,
            [[two5 decimalNumberByRoundingAccordingToBehavior:h] description].UTF8String,
            [[ntwo5 decimalNumberByRoundingAccordingToBehavior:h] description].UTF8String);
    }
    NSDecimalNumberHandler *h = [NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundPlain scale:3
        raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:NO];
    decLine("mulPow10", [[NSDecimalNumber decimalNumberWithString:@"1.23"] decimalNumberByMultiplyingByPowerOf10:3 withBehavior:h]);
    decLine("divPow10", [[NSDecimalNumber decimalNumberWithString:@"1.23"] decimalNumberByMultiplyingByPowerOf10:-2 withBehavior:h]);
    decLine("pow2", [[NSDecimalNumber decimalNumberWithString:@"1.5"] decimalNumberByRaisingToPower:2]);
    @try {
        decLine("divZero", [[NSDecimalNumber one] decimalNumberByDividingBy:[NSDecimalNumber zero]]);
    } @catch (NSException *e) {
        printf("divZero EXC %s\n", [[e name] UTF8String]);
    }
    decLine("max", [NSDecimalNumber maximumDecimalNumber]);
    decLine("min", [NSDecimalNumber minimumDecimalNumber]);
    NSDecimalNumber *nan = [NSDecimalNumber notANumber];
    printf("nanCmp=%ld nanEq=%d\n", (long)[nan compare:[NSDecimalNumber one]], [nan isEqualToNumber:[NSDecimalNumber one]]);
    printf("eqNum=%d hashEq=%d\n",
           [[NSDecimalNumber decimalNumberWithString:@"1"] isEqualToNumber:@1],
           [[NSDecimalNumber decimalNumberWithString:@"1"] hash] == [@1 hash]);
    decLine("fromDouble", [NSDecimalNumber decimalNumberWithDecimal:[[NSNumber numberWithDouble:0.1] decimalValue]]);
    decLine("fromStr", [NSDecimalNumber decimalNumberWithString:@"0.1"]);
    printf("fromDoubleEqStr=%d\n",
           [[NSDecimalNumber decimalNumberWithDecimal:[[NSNumber numberWithDouble:0.1] decimalValue]] isEqualToNumber:[NSDecimalNumber decimalNumberWithString:@"0.1"]]);
    decLine("add", [[NSDecimalNumber decimalNumberWithString:@"0.1"] decimalNumberByAdding:[NSDecimalNumber decimalNumberWithString:@"0.2"]]);
    decLine("sub", [[NSDecimalNumber decimalNumberWithString:@"1"] decimalNumberBySubtracting:[NSDecimalNumber decimalNumberWithString:@"0.9"]]);
    decLine("mul", [[NSDecimalNumber decimalNumberWithString:@"1.1"] decimalNumberByMultiplyingBy:[NSDecimalNumber decimalNumberWithString:@"1.1"]]);
    decLine("div", [[NSDecimalNumber one] decimalNumberByDividingBy:[NSDecimalNumber decimalNumberWithString:@"3"]]);
    @try {
        NSDecimalNumberHandler *hr = [NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundPlain scale:2
            raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:YES];
        decLine("divZeroRaise", [[NSDecimalNumber one] decimalNumberByDividingBy:[NSDecimalNumber zero] withBehavior:hr]);
    } @catch (NSException *e) {
        printf("divZeroRaise EXC %s\n", [[e name] UTF8String]);
    }
}

const Case cases[] = {
    {"str5", c_str5}, {"pred5", c_pred5}, {"kvc5", c_kvc5}, {"set5", c_set5},
    {"number5", c_number5}, {"date5", c_date5}, {"locale5", c_locale5}, {"decimal5", c_decimal5},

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
