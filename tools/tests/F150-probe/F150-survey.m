/* SPDX-License-Identifier: MPL-2.0 */
/* F150 survey: Foundation breadth-26 differential probe (fork per case).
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
    char path[] = "/tmp/F150-survey.XXXXXX";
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
static void c_kvc_ops1(void) {
    NSArray *a = emps();
    P("sum", [a valueForKeyPath:@"@sum.salary"]);
    { id av0 = [a valueForKeyPath:@"@avg.salary"]; printf("avgD2=%.17g avgIsDec=%d\n", [av0 doubleValue], [av0 isKindOfClass:[NSDecimalNumber class]]); }
    P("min", [a valueForKeyPath:@"@min.salary"]);
    P("max", [a valueForKeyPath:@"@max.salary"]);
    P("count", [a valueForKey:@"@count"]);
    P("minName", [a valueForKeyPath:@"@min.name"]);
    P("maxName", [a valueForKeyPath:@"@max.name"]);
    P("sumDeptBudget", [a valueForKeyPath:@"@sum.dept.budget"]);
    P("avgBudget", [a valueForKeyPath:@"@avg.dept.budget"]);
    id s = [a valueForKeyPath:@"@sum.salary"];
    printf("sumClass=%s type=%s\n", object_getClassName(s), [s objCType]);
    id av = [a valueForKeyPath:@"@avg.salary"];
    Pd("avgD", [av doubleValue]);
}
static void c_kvc_ops2(void) {
    NSArray *n = @[@1, @2, @3, @6];
    P("nsumSelf", [n valueForKeyPath:@"@sum.self"]);
    P("navgSelf", [n valueForKeyPath:@"@avg.self"]);
    P("ncountSelf", [n valueForKeyPath:@"@count.self"]);
    P("nminSelf", [n valueForKeyPath:@"@min.self"]);
    P("nmaxSelf", [n valueForKeyPath:@"@max.self"]);
    NSArray *e = @[];
    P("esum", [e valueForKeyPath:@"@sum.self"]);
    P("eavg", [e valueForKeyPath:@"@avg.self"]);
    P("emin", [e valueForKeyPath:@"@min.self"]);
    P("emax", [e valueForKeyPath:@"@max.self"]);
    P("ecount", [e valueForKey:@"@count"]);
    NSArray *mixed = @[@1, @"2", @3];
    @try { P("mixedSum", [mixed valueForKeyPath:@"@sum.self"]); }
    @catch (NSException *ex) { printf("mixedSum EXC %s\n", [[ex reason] UTF8String]); }
    NSArray *withNull = @[@10, [NSNull null], @20];
    @try { P("nullSum", [withNull valueForKeyPath:@"@sum.self"]); }
    @catch (NSException *ex) { printf("nullSum EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("nullMin", [withNull valueForKeyPath:@"@min.self"]); }
    @catch (NSException *ex) { printf("nullMin EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("unknownOp", [n valueForKeyPath:@"@bogus.self"]); }
    @catch (NSException *ex) { printf("unknownOp EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("countArg", [n valueForKeyPath:@"@count.self.x"]); }
    @catch (NSException *ex) { printf("countArg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("vkAvg", [n valueForKey:@"@avg.self"]); }
    @catch (NSException *ex) { printf("vkAvg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("selfOp", [n valueForKeyPath:@"@self"]); }
    @catch (NSException *ex) { printf("selfOp EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
}
static void c_kvc_dict(void) {
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithObjectsAndKeys:
        @1, @"a", @{@"b": @2}, @"nest", nil];
    P("a", [d valueForKey:@"a"]);
    P("path", [d valueForKeyPath:@"nest.b"]);
    @try { P("missing", [d valueForKey:@"zzz"]); }
    @catch (NSException *ex) { printf("missing EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { P("missingPath", [d valueForKeyPath:@"nest.zzz"]); }
    @catch (NSException *ex) { printf("missingPath EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    [d setValue:nil forKey:@"a"];
    Pb("removed", [d objectForKey:@"a"] == nil);
    Pb("hasNil", [d objectForKey:@"a"] != nil);
    printf("solid=%s\n", [[d objectForKey:@"a"] description].UTF8String ?: "(nil)");
    NSMutableDictionary *d2 = [NSMutableDictionary dictionary];
    [d2 setValue:@5 forKeyPath:@"x.y"];
    P("setPath", d2);
}

/* ---------- JSON write ---------- */
static void c_json_write1(void) {
    NSError *e = nil;
    NSArray *vals = @[@0, @-0.0, @1, @-1, @3.14, @1e20, @1e-7, @123456789012345678LL,
                      @YES, @NO, [NSNull null], @"", @"a/b", @"a\\b\"c"];
    for (id v in vals) {
        e = nil; P("w", jstr(v, NSJSONWritingFragmentsAllowed, &e));
        if (e) Perr("werr", e);
    }
    NSDictionary *d = @{@"b": @2, @"a": @1};
    P("sorted", jstr(d, NSJSONWritingSortedKeys, &e));
    P("pretty", jstr(d, NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys, &e));
    NSDictionary *nested = @{@"arr": @[@1, @{@"x": @YES}], @"n": [NSNull null]};
    P("prettyN", jstr(nested, NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys, &e));
    @try { e = nil; P("noFragNum", jstr(@42, 0, &e)); Perr("noFragErr", e); }
    @catch (NSException *ex) { printf("noFragNum EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { e = nil; P("noFragStr", jstr(@"hi", 0, &e)); Perr("noFragStrErr", e); }
    @catch (NSException *ex) { printf("noFragStr EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    /* control chars + DEL + unicode */
    unichar uc[] = {0x01, 0x1f, 0x7f, 0x2028, 0xe9, 0};
    NSString *ctl = [NSString stringWithCharacters:uc length:5];
    P("ctl", jstr(@[ctl], 0, &e));
    NSArray *dbl = @[@0.1, @2.5, @100.0, @(1.0/3.0), @1e15, @1e16, @123.456e-9];
    for (id v in dbl) P("dbl", jstr(@[v], 0, &e));
    @try { e = nil; P("inf", jstr(@[@(INFINITY)], 0, &e)); Perr("infErr", e); }
    @catch (NSException *ex) { printf("inf EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { e = nil; P("nan", jstr(@[@(NAN)], 0, &e)); Perr("nanErr", e); }
    @catch (NSException *ex) { printf("nan EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
}
@interface F150Bad : NSObject @end
@implementation F150Bad @end
static void c_json_write2(void) {
    NSError *e = nil;
    @try { P("badObj", jstr(@[@[[F150Bad new]]], 0, &e)); Perr("badErr", e); }
    @catch (NSException *ex) { printf("badObj EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { e = nil; P("badTop", jstr([F150Bad new], NSJSONWritingFragmentsAllowed, &e)); Perr("badTopErr", e); }
    @catch (NSException *ex) { printf("badTop EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { e = nil; P("dataObj", jstr(@[[@"xy" dataUsingEncoding:NSUTF8StringEncoding]], 0, &e)); Perr("dataErr", e); }
    @catch (NSException *ex) { NSString *r = [ex reason]; NSRange par = [r rangeOfString:@" ("]; if (par.location != NSNotFound) r = [r substringToIndex:par.location]; printf("dataObj EXC %s: %s\n", [[ex name] UTF8String], [r UTF8String]); }
    @try { e = nil; P("intKey", jstr(@{@1: @"v"}, 0, &e)); Perr("intKeyErr", e); }
    @catch (NSException *ex) { printf("intKey EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    e = nil; (void)jparse(@"[]", 0, &e); Perr("okErr", e);
}

/* ---------- JSON read ---------- */
static void numInfo(NSString *s) {
    NSError *e = nil; id v = jparse(s, NSJSONReadingFragmentsAllowed, &e);
    if (!v) { printf("num %s ERR ", [s UTF8String]); Perr("numerr", e); return; }
    if (![v isKindOfClass:[NSNumber class]]) {
        printf("num %s nonnum=%s\n", [s UTF8String], [[v description] UTF8String]);
        return;
    }
    NSNumber *n = v;
    BOOL isFloatType = strcmp([n objCType], @encode(double)) == 0 || strcmp([n objCType], @encode(float)) == 0;
    printf("num %s dec=%d isNum=%d ll=%s ull=%s d=%.17g type=%s bool=%d\n",
           [s UTF8String], [v isKindOfClass:[NSDecimalNumber class]],
           [v isKindOfClass:[NSNumber class]],
           isFloatType ? "-" : [[NSNumber numberWithLongLong:[n longLongValue]] stringValue].UTF8String,
           isFloatType ? "-" : [[NSNumber numberWithUnsignedLongLong:[n unsignedLongLongValue]] stringValue].UTF8String,
           [n doubleValue], [n objCType],
           [v isKindOfClass:[NSNumber class]] && strcmp([n objCType], @encode(BOOL)) == 0);
}
static void c_json_read1(void) {
    for (NSString *s in @[@"0", @"-0", @"123", @"-9223372036854775808", @"9223372036854775807",
            @"18446744073709551615", @"18446744073709551616", @"1e3", @"1.5e-3", @"1E+3",
            @"0.1", @"9007199254740993", @"1e400", @"-1e400", @"123456789012345678901234567890",
            @"true", @"false", @"null"])
        numInfo(s);
    NSError *e = nil;
    P("dup", sortedDesc(jparse(@"{ \"a\":1, \"a\":2 }", 0, &e)));
    P("esc", jparse(@"[\"\\u0041\\u00e9\\ud83d\\ude00\"]", 0, &e));
    P("escErrObj", jparse(@"[\"\\ud83dX\"]", 0, &e)); Perr("escErr", e);
    e = nil; P("badEsc", jparse(@"[\"\\x\"]", 0, &e)); Perr("badEscErr", e);
    e = nil; P("badHex", jparse(@"[\"\\u00zz\"]", 0, &e)); Perr("badHexErr", e);
    e = nil; P("ctrlRaw", jparse(@"[\"a\x01" "b\"]", 0, &e)); Perr("ctrlRawErr", e);
    e = nil; P("trailComma", jparse(@"[1,]", 0, &e)); Perr("trailCommaErr", e);
    e = nil; P("trailGarbage", jparse(@"[1] xyz", 0, &e)); Perr("trailGarbageErr", e);
    e = nil; P("twoDocs", jparse(@"[1][2]", 0, &e)); Perr("twoDocsErr", e);
    e = nil; P("leadZero", jparse(@"[01]", 0, &e)); Perr("leadZeroErr", e);
    e = nil; P("plusNum", jparse(@"[+1]", 0, &e)); Perr("plusNumErr", e);
    e = nil; P("dotNum", jparse(@"[.5]", 0, &e)); Perr("dotNumErr", e);
    e = nil; P("expNoDigits", jparse(@"[1e]", 0, &e)); Perr("expErr", e);
    e = nil; P("singleQ", jparse(@"['a']", 0, &e)); Perr("singleQErr", e);
    e = nil; P("unquotedKey", jparse(@"{a:1}", 0, &e)); Perr("unquotedErr", e);
    e = nil; P("slashEsc", jparse(@"[\"a\\/b\"]", 0, &e));
    e = nil; P("emptyStr", jparse(@"[\"\"]", 0, &e));
}
static void c_json_read2(void) {
    NSError *e = nil;
    /* BOM */
    NSMutableData *bom = [NSMutableData dataWithBytes:"\xEF\xBB\xBF[1]" length:6];
    P("bom", [NSJSONSerialization JSONObjectWithData:bom options:0 error:&e]); Perr("bomErr", e);
    /* invalid UTF-8 byte 0xFF inside string */
    unsigned char bytes[] = {'[', '"', 0xFF, '"', ']'};
    e = nil; P("badUtf8", [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:bytes length:5] options:0 error:&e]); Perr("badUtf8Err", e);
    /* deep nesting */
    NSMutableString *deep = [NSMutableString string];
    for (int i = 0; i < 600; i++) [deep appendString:@"["];
    for (int i = 0; i < 600; i++) [deep appendString:@"]"];
    e = nil; id v = jparse(deep, 0, &e);
    printf("deep600=%s\n", v ? "ok" : "nil"); Perr("deepErr", e);
    NSMutableString *deep2 = [NSMutableString string];
    for (int i = 0; i < 100; i++) [deep2 appendString:@"["];
    for (int i = 0; i < 100; i++) [deep2 appendString:@"]"];
    e = nil; v = jparse(deep2, 0, &e);
    printf("deep100=%s len0=%lu\n", v ? "ok" : "nil", v ? (unsigned long)[v[0] count] : 0UL);
    for (int dn = 510; dn <= 515; dn++) {
        NSMutableString *ds = [NSMutableString string];
        for (int i = 0; i < dn; i++) [ds appendString:@"["];
        for (int i = 0; i < dn; i++) [ds appendString:@"]"];
        e = nil; id dv = jparse(ds, 0, &e);
        printf("deep%d=%s\n", dn, dv ? "ok" : "nil");
    }
    e = nil; P("arrFragNoOpt", jparse(@"[1,2]", 0, &e));
    e = nil; P("numNoFrag", jparse(@"42", 0, &e)); Perr("numNoFragErr", e);
    e = nil; P("strFrag", jparse(@"\"hi\"", NSJSONReadingFragmentsAllowed, &e));
    e = nil; P("nullFrag", jparse(@"null", NSJSONReadingFragmentsAllowed, &e));
    e = nil; P("boolFrag", jparse(@"true", NSJSONReadingFragmentsAllowed, &e));
    e = nil; P("wsOnly", jparse(@"  \n\t ", NSJSONReadingFragmentsAllowed, &e)); Perr("wsErr", e);
    e = nil; P("loneClose", jparse(@"]", NSJSONReadingFragmentsAllowed, &e)); Perr("loneCloseErr", e);
    e = nil; P("unterminated", jparse(@"[1,2", 0, &e)); Perr("untermErr", e);
    e = nil; P("unterminatedStr", jparse(@"[\"abc", 0, &e)); Perr("untermStrErr", e);
    e = nil; P("mutableArr", jparse(@"[1]", NSJSONReadingMutableContainers, &e));
    printf("mutableArr=%d\n", [jparse(@"[1]", NSJSONReadingMutableContainers, &e) isKindOfClass:[NSMutableArray class]]);
}

/* ---------- Plist ---------- */
static const char *xmlPlist =
 "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
 "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
 "<plist version=\"1.0\"><dict><key>name</key><string>amy</string><key>n</key><integer>42</integer>"
 "<key>f</key><real>3.5</real><key>b</key><true/><key>arr</key><array><string>x</string><data>aGk=</data>"
 "<date>2020-01-02T03:04:05Z</date></array></dict></plist>";
static void c_plist1(void) {
    NSError *e = nil;
    id v = [NSPropertyListSerialization propertyListWithData:[[NSString stringWithUTF8String:xmlPlist] dataUsingEncoding:NSUTF8StringEncoding] options:0 format:NULL error:&e];
    P("xml", sortedDesc(v)); Perr("xmlErr", e);
    NSDictionary *d = @{@"z": @1, @"a": @[@"x", @YES, [@"hi" dataUsingEncoding:NSUTF8StringEncoding],
                                          [NSDate dateWithTimeIntervalSince1970:0], @2.5]};
    e = nil;
    NSData *xml = [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    P("xmlWrite", xml ? [[NSString alloc] initWithData:xml encoding:NSUTF8StringEncoding] : nil);
    Perr("xmlWriteErr", e);
    e = nil;
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListBinaryFormat_v1_0 options:0 error:&e];
    printf("binLen=%lu magic=%c%c%c%c%c%c\n", (unsigned long)[bin length],
           ((char *)[bin bytes])[0], ((char *)[bin bytes])[1], ((char *)[bin bytes])[2],
           ((char *)[bin bytes])[3], ((char *)[bin bytes])[4], ((char *)[bin bytes])[5]);
    e = nil; P("binRound", sortedDesc([NSPropertyListSerialization propertyListWithData:bin options:0 format:NULL error:&e]));
    /* vintage OpenStep */
    NSString *open = @"{ a = 1; b = (x, y); c = \"hi there\"; }";
    e = nil; P("openstep", sortedDesc([NSPropertyListSerialization propertyListWithData:[open dataUsingEncoding:NSUTF8StringEncoding] options:0 format:NULL error:&e]));
    Perr("openErr", e);
    /* vintage write: host NSLog's (timestamped) - excluded from golden */
}
static void c_plist2(void) {
    NSError *e = nil;
    NSString *garbage = @"not a plist at all {{{";
    P("garbage", [NSPropertyListSerialization propertyListWithData:[garbage dataUsingEncoding:NSUTF8StringEncoding] options:0 format:NULL error:&e]);
    Perr("garbageErr", e);
    e = nil; P("empty", [NSPropertyListSerialization propertyListWithData:[NSData data] options:0 format:NULL error:&e]); Perr("emptyErr", e);
    e = nil; P("badXml", [NSPropertyListSerialization propertyListWithData:[@"<plist><dict>" dataUsingEncoding:NSUTF8StringEncoding] options:0 format:NULL error:&e]); Perr("badXmlErr", e);
    e = nil;
    NSData *frag = [NSPropertyListSerialization dataWithPropertyList:@42 format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    P("fragInt", frag ? [[NSString alloc] initWithData:frag encoding:NSUTF8StringEncoding] : nil); Perr("fragErr", e);
    e = nil;
    NSData *bad = [NSPropertyListSerialization dataWithPropertyList:@[[F150Bad new]] format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    printf("badWrite=%s\n", bad ? "ok" : "nil"); Perr("badWriteErr", e);
    e = nil;
    NSData *badKey = [NSPropertyListSerialization dataWithPropertyList:@{@1: @"v"} format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    printf("badKeyWrite=%s\n", badKey ? "ok" : "nil"); Perr("badKeyErr", e);
    /* mutable containers option */
    e = nil; id m = [NSPropertyListSerialization propertyListWithData:[[NSString stringWithUTF8String:xmlPlist] dataUsingEncoding:NSUTF8StringEncoding] options:NSPropertyListMutableContainers format:NULL error:&e];
    printf("plistMut=%d plistImmutMut=%d\n", [m isKindOfClass:[NSMutableDictionary class]],
           [[NSPropertyListSerialization propertyListWithData:[[NSString stringWithUTF8String:xmlPlist] dataUsingEncoding:NSUTF8StringEncoding] options:0 format:NULL error:&e] isKindOfClass:[NSMutableDictionary class]]);
}

/* ---------- Collections ---------- */
static void c_coll1(void) {
    NSOrderedSet *os = [NSOrderedSet orderedSetWithArray:@[@"b", @"a", @"b", @"c"]];
    Pn("osCount", [os count]); P("osArr", [os array]);
    Pb("osContainsA", [os containsObject:@"a"]);
    Pn("osIdxA", [os indexOfObject:@"a"]);
    NSOrderedSet *os2 = [NSOrderedSet orderedSetWithArray:@[@"c", @"d"]];
    NSMutableOrderedSet *osu = [os mutableCopy]; [osu unionOrderedSet:os2];
    P("osUnion", [osu array]);
    NSMutableOrderedSet *osi = [os mutableCopy]; [osi intersectOrderedSet:os2];
    P("osInter", [osi array]);
    NSMutableOrderedSet *mos = [os mutableCopy];
    [mos addObject:@"e"];
    @try { [mos moveObjectAtIndex:0 toIndex:2]; P("mosMoved", [mos array]); }
    @catch (NSException *ex) { printf("mosMove EXC %s\n", [[ex name] UTF8String]); }
    P("mos", [mos array]);
    NSCountedSet *cs = [NSCountedSet setWithArray:@[@"a", @"b", @"a", @"a", @"c"]];
    Pn("csA", [cs countForObject:@"a"]); Pn("csZ", [cs countForObject:@"z"]);
    [cs addObject:@"b"]; Pn("csB2", [cs countForObject:@"b"]);
    [cs removeObject:@"a"]; Pn("csA3", [cs countForObject:@"a"]);
    NSArray *sorted = [[cs allObjects] sortedArrayUsingSelector:@selector(compare:)];
    P("csKeys", sorted);
    NSMutableIndexSet *is = [NSMutableIndexSet indexSet];
    [is addRange:NSMakeRange(2, 3)]; [is addIndex:10]; [is addIndex:3];
    Pn("isCount", [is count]);
    P("isArr", [[[is copy] indexes] description]);
    printf("isFirst=%lu isLast=%lu contains3=%d contains4=%d\n",
           (unsigned long)[is firstIndex], (unsigned long)[is lastIndex],
           [is containsIndex:3], [is containsIndex:4]);
    [is shiftIndexesStartingAtIndex:3 by:5];
    printf("shifted first=%lu last=%lu count=%lu\n", (unsigned long)[is firstIndex],
           (unsigned long)[is lastIndex], (unsigned long)[is count]);
    NSIndexSet *a = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, 5)];
    NSIndexSet *b = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(3, 5)];
    printf("interersects=%d aDesc=%s bDesc=%s\n", [a intersectsIndexesInRange:NSMakeRange(3, 2)],
           [[a description] UTF8String], [[b description] UTF8String]);
}
static void c_coll2(void) {
    NSArray *words = @[@"banana", @"Apple", @"cherry", @"apple"];
    NSSortDescriptor *sd = [NSSortDescriptor sortDescriptorWithKey:nil ascending:YES selector:@selector(compare:)];
    P("sortCmp", [words sortedArrayUsingDescriptors:@[sd]]);
    NSSortDescriptor *sdCi = [NSSortDescriptor sortDescriptorWithKey:nil ascending:YES selector:@selector(caseInsensitiveCompare:)];
    P("sortCi", [words sortedArrayUsingDescriptors:@[sdCi]]);
    NSArray *people = emps();
    NSSortDescriptor *salDesc = [NSSortDescriptor sortDescriptorWithKey:@"salary" ascending:NO];
    P("sortSalDesc", [[people sortedArrayUsingDescriptors:@[salDesc]] valueForKey:@"name"]);
    NSSortDescriptor *deptAsc = [NSSortDescriptor sortDescriptorWithKey:@"dept.budget" ascending:YES];
    P("sortDept", [[people sortedArrayUsingDescriptors:@[deptAsc]] valueForKey:@"name"]);
    NSArray *nums = @[@5, @2, @8, @2];
    printf("idxRange=%ld\n", (long)[nums indexOfObject:@2 inRange:NSMakeRange(2, 2)]);
    printf("idxSorted=%ld\n", (long)[@[@1, @3, @5] indexOfObject:@3 inSortedRange:NSMakeRange(0, 3) options:NSBinarySearchingInsertionIndex usingComparator:^NSComparisonResult(id a_, id b_) { return [a_ compare:b_]; }]);
    P("joined", [@[@"a", @"b", @"c"] componentsJoinedByString:@"--"]);
    P("objectsAt", [@[@0, @1, @2, @3] objectsAtIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(1, 2)]]);
    NSMutableArray *ma = [@[@1, @2, @3] mutableCopy];
    [ma insertObjects:@[@9, @8] atIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(1, 2)]];
    P("insertAt", ma);
    [ma exchangeObjectAtIndex:0 withObjectAtIndex:4];
    P("exchanged", ma);
    [ma sortUsingComparator:^NSComparisonResult(id a_, id b_) { return [b_ compare:a_]; }];
    P("sortBlockDesc", ma);
    printf("firstLast=%@/%@\n", [ma firstObject], [ma lastObject]);
    printf("emptyFirst=%s\n", [[@[] firstObject] description].UTF8String ?: "(nil)");
}

/* ---------- Formatters ---------- */
static NSNumberFormatter *nf(NSNumberFormatterStyle st) {
    NSNumberFormatter *f = [[NSNumberFormatter alloc] init];
    f.numberStyle = st;
    f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
    return f;
}
static void c_fmt1(void) {
    NSNumberFormatter *dec = nf(NSNumberFormatterDecimalStyle);
    for (NSNumber *n in @[@0, @1234567, @-1234.5, @0.0001, @(1e20)])
        printf("dec %s -> [%s]\n", [[n description] UTF8String], [[dec stringFromNumber:n] UTF8String]);
    printf("decGroup=%d minFrac=%lu maxFrac=%lu\n", dec.usesGroupingSeparator,
           (unsigned long)dec.minimumFractionDigits, (unsigned long)dec.maximumFractionDigits);
    NSNumberFormatter *cur = nf(NSNumberFormatterCurrencyStyle);
    for (NSNumber *n in @[@0, @1234.56, @-1234.56])
        printf("cur %s -> [%s]\n", [[n description] UTF8String], [[cur stringFromNumber:n] UTF8String]);
    NSNumberFormatter *pct = nf(NSNumberFormatterPercentStyle);
    for (NSNumber *n in @[@0, @0.25, @1, @-0.5])
        printf("pct %s -> [%s]\n", [[n description] UTF8String], [[pct stringFromNumber:n] UTF8String]);
    NSNumberFormatter *sci = nf(NSNumberFormatterScientificStyle);
    for (NSNumber *n in @[@0, @12345, @0.00123, @-9.9e7])
        printf("sci %s -> [%s]\n", [[n description] UTF8String], [[sci stringFromNumber:n] UTF8String]);
    NSNumberFormatter *spell = nf(NSNumberFormatterSpellOutStyle);
    printf("spell42=[%s] spellNeg=[%s]\n", [[spell stringFromNumber:@42] UTF8String],
           [[spell stringFromNumber:@-7] UTF8String]);
    NSNumberFormatter *none = nf(NSNumberFormatterNoStyle);
    printf("noStyle=[%s]\n", [[none stringFromNumber:@3.140] UTF8String]);
}
static void c_fmt2(void) {
    NSNumberFormatter *r = nf(NSNumberFormatterDecimalStyle);
    r.maximumFractionDigits = 2; r.minimumFractionDigits = 2;
    NSNumberFormatterRoundingMode modes[] = {NSNumberFormatterRoundHalfUp, NSNumberFormatterRoundHalfDown,
        NSNumberFormatterRoundHalfEven, NSNumberFormatterRoundCeiling, NSNumberFormatterRoundFloor,
        NSNumberFormatterRoundDown, NSNumberFormatterRoundUp};
    for (unsigned mi = 0; mi < sizeof(modes)/sizeof(modes[0]); mi++) {
        NSNumberFormatterRoundingMode m = modes[mi];
        r.roundingMode = m;
        printf("round%u 2.345=[%s] 2.335=[%s] -2.345=[%s] 2.5int=[%s]\n", mi,
               [[r stringFromNumber:@2.345] UTF8String], [[r stringFromNumber:@2.335] UTF8String],
               [[r stringFromNumber:@-2.345] UTF8String], [[r stringFromNumber:@2.5] UTF8String]);
    }
    r.maximumFractionDigits = 0; r.minimumFractionDigits = 0; r.roundingMode = NSNumberFormatterRoundHalfUp;
    printf("halfUpInt 2.5=[%s] 3.5=[%s] -2.5=[%s]\n", [[r stringFromNumber:@2.5] UTF8String],
           [[r stringFromNumber:@3.5] UTF8String], [[r stringFromNumber:@-2.5] UTF8String]);
    NSNumberFormatter *p = nf(NSNumberFormatterDecimalStyle);
    for (NSString *s in @[@"1,234.56", @"-42", @"abc", @"", @"1.2.3", @"  7 ", @"$1,000", @"12%"])
        printf("parse [%s] -> %s\n", [s UTF8String],
               [[[p numberFromString:s] description] UTF8String]);
    NSNumberFormatter *pc = nf(NSNumberFormatterPercentStyle);
    printf("parsePct 25%% -> %s\n", [[[pc numberFromString:@"25%"] description] UTF8String]);
    NSNumberFormatter *cc = nf(NSNumberFormatterCurrencyStyle);
    printf("parseCur $1,234.56 -> %s -$5 -> %s\n",
           [[[cc numberFromString:@"$1,234.56"] description] UTF8String],
           [[[cc numberFromString:@"-$5.00"] description] UTF8String]);
    NSNumberFormatter *g = nf(NSNumberFormatterDecimalStyle);
    g.usesGroupingSeparator = NO;
    printf("noGroup=[%s]\n", [[g stringFromNumber:@1234567] UTF8String]);
    g.groupingSeparator = @"_"; g.usesGroupingSeparator = YES;
    printf("customGroup=[%s]\n", [[g stringFromNumber:@1234567] UTF8String]);
    g.percentSymbol = @"*"; (void)g;
    NSNumberFormatter *z = nf(NSNumberFormatterDecimalStyle);
    z.zeroSymbol = @"ZERO"; z.positiveInfinitySymbol = @"INF"; z.negativeInfinitySymbol = @"NINF";
    z.notANumberSymbol = @"NAN!";
    z.maximumFractionDigits = 2;
    printf("zero=[%s] inf=[%s] ninf=[%s] nan=[%s]\n",
           [[z stringFromNumber:@0] UTF8String], [[z stringFromNumber:@(INFINITY)] UTF8String],
           [[z stringFromNumber:@(-INFINITY)] UTF8String], [[z stringFromNumber:@(NAN)] UTF8String]);
}
static void c_fmt3(void) {
    NSByteCountFormatter *bc = [[NSByteCountFormatter alloc] init];
    for (NSNumber *v in @[@0LL, @999LL, @1000LL, @1024LL, @1536LL, @1048576LL, @123456789LL]) {
        long long x = [v longLongValue];
        printf("byte file %lld=[%s] dec=[%s]\n", x,
               [[NSByteCountFormatter stringFromByteCount:x countStyle:NSByteCountFormatterCountStyleFile] UTF8String],
               [[NSByteCountFormatter stringFromByteCount:x countStyle:NSByteCountFormatterCountStyleDecimal] UTF8String]);
    }
    bc.countStyle = NSByteCountFormatterCountStyleMemory;
    @try { printf("mem1024=[%s]\n", [[bc stringFromNumber:@1024] UTF8String]); }
    @catch (NSException *ex) { printf("mem1024 EXC %s\n", [[ex name] UTF8String]); }
    bc.includesUnit = YES; bc.adaptive = YES;
    printf("adapt=[%s]\n", [[bc stringFromNumber:@1048576] UTF8String]);
    NSDateComponentsFormatter *dc = [[NSDateComponentsFormatter alloc] init];
    /* locale via currentLocale pin */
    dc.unitsStyle = NSDateComponentsFormatterUnitsStyleFull;
    dc.allowedUnits = NSDayCalendarUnit | NSHourCalendarUnit | NSMinuteCalendarUnit | NSSecondCalendarUnit;
    printf("dcFull=[%s]\n", [[dc stringFromDate:[NSDate dateWithTimeIntervalSince1970:0]
                                        toDate:[NSDate dateWithTimeIntervalSince1970:90061]] UTF8String]);
    dc.unitsStyle = NSDateComponentsFormatterUnitsStyleAbbreviated;
    printf("dcAbbr=[%s]\n", [[dc stringFromDate:[NSDate dateWithTimeIntervalSince1970:0]
                                        toDate:[NSDate dateWithTimeIntervalSince1970:3661]] UTF8String]);
    dc.unitsStyle = NSDateComponentsFormatterUnitsStyleShort;
    printf("dcShort=[%s]\n", [[dc stringFromTimeInterval:125] UTF8String] ?: "(nil)");
}

/* ---------- Data / strings ---------- */
static void c_data1(void) {
    for (NSUInteger len = 0; len <= 50; len += 10) {
        NSMutableData *d = [NSMutableData dataWithCapacity:len];
        for (NSUInteger i = 0; i < len; i++) { unsigned char b = (unsigned char)i; [d appendBytes:&b length:1]; }
        NSString *b64 = [d base64EncodedStringWithOptions:0];
        printf("b64 len=%lu [%s] match=%d\n", (unsigned long)len, [b64 UTF8String],
               [[NSData alloc] initWithBase64EncodedString:b64 options:0] == nil ? 0 : 1);
    }
    NSMutableData *d60 = [NSMutableData dataWithCapacity:60];
    for (int i = 0; i < 60; i++) { unsigned char b = (unsigned char)(i * 7); [d60 appendBytes:&b length:1]; }
    printf("b64wrap=[%s]\n", [[d60 base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength] UTF8String]);
    printf("b64wrapEnd=[%s]\n", [[d60 base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength | NSDataBase64EncodingEndLineWithCarriageReturn] UTF8String]);
    @try {
        NSData *g = [[NSData alloc] initWithBase64EncodedString:@"aGVs!bG8=" options:0];
        printf("b64bad char -> %s\n", g ? [[[[NSString alloc] initWithData:g encoding:NSUTF8StringEncoding] description] UTF8String] : "(nil)");
    } @catch (id e) { printf("b64bad EXC\n"); }
    NSData *g2 = [[NSData alloc] initWithBase64EncodedString:@"aGVs bG8=\n" options:0];
    printf("b64space -> %s\n", g2 ? [[[NSString alloc] initWithData:g2 encoding:NSUTF8StringEncoding] UTF8String] : "(nil)");
    NSData *g3 = [[NSData alloc] initWithBase64EncodedString:@"aGVsbG8" options:0];
    printf("b64nopad -> %s\n", g3 ? [[[NSString alloc] initWithData:g3 encoding:NSUTF8StringEncoding] UTF8String] : "(nil)");
    NSData *g4 = [[NSData alloc] initWithBase64EncodedString:@"####" options:0];
    printf("b64hash -> %s\n", g4 ? "non-nil" : "(nil)");
    NSData *g5 = [[NSData alloc] initWithBase64EncodedString:@"aGVsbG8=" options:NSDataBase64DecodingIgnoreUnknownCharacters];
    printf("b64ign -> %s\n", g5 ? [[[NSString alloc] initWithData:g5 encoding:NSUTF8StringEncoding] UTF8String] : "(nil)");
    printf("datadesc=[%s]\n", [[[NSData dataWithBytes:"\x00\xffhello" length:7] description] UTF8String]);
}
static void c_str1(void) {
    NSString *s = @"  Hello, World  ";
    P("trim", [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]]);
    P("upper", [@"abc" uppercaseString]); P("lower", [@"AbC" lowercaseString]);
    P("cap", [@"hello world" capitalizedString]);
    P("split", [@"a,b,,c," componentsSeparatedByString:@","]);
    P("splitSet", [@"a1b2c" componentsSeparatedByCharactersInSet:[NSCharacterSet decimalDigitCharacterSet]]);
    P("replace", [@"aaa" stringByReplacingOccurrencesOfString:@"a" withString:@"bb"]);
    P("replaceRange", [@"hello" stringByReplacingOccurrencesOfString:@"l" withString:@"L" options:NSLiteralSearch range:NSMakeRange(0, 3)]);
    P("padL", [@"42" stringByPaddingToLength:5 withString:@"0" startingAtIndex:0]);
    P("padR", [@"42" stringByPaddingToLength:5 withString:@"-" startingAtIndex:0]);
    printf("pathExt=%s pathDir=%s lastComp=%s delExt=%s\n",
           [[@"/a/b/file.txt" pathExtension] UTF8String],
           [[@"/a/b/file.txt" stringByDeletingLastPathComponent] UTF8String],
           [[@"/a/b/file.txt" lastPathComponent] UTF8String],
           [[@"/a/b/file.txt" stringByDeletingPathExtension] UTF8String]);
    { NSString *exp = [@"~/x" stringByExpandingTildeInPath];
      printf("tilde=%s\n", [[exp stringByReplacingOccurrencesOfString:[exp stringByDeletingLastPathComponent] withString:@"~"] UTF8String]); }
    printf("decomp=%s precomp=%s\n",
           [[NSString stringWithString:@"e\u0301"] decomposedStringWithCompatibilityMapping].length ? "ok" : "no",
           [[@"e\u0301" precomposedStringWithCanonicalMapping] UTF8String]);
    printf("fold=%s\n", [[@"CAF\u00c9" stringByFoldingWithOptions:NSCaseInsensitiveSearch locale:nil] UTF8String]);
    NSCharacterSet *cs = [NSCharacterSet characterSetWithCharactersInString:@"abc"];
    printf("csContains=%d %d\n", [cs characterIsMember:'b'], [cs characterIsMember:'z']);
    printf("decimalCS=%d wsCS=%d\n", [[NSCharacterSet decimalDigitCharacterSet] characterIsMember:'5'],
           [[NSCharacterSet whitespaceAndNewlineCharacterSet] characterIsMember:'\n']);
    printf("strLen=%lu containsStr=%d\n", (unsigned long)[@"hello" length],
           [@"hello" containsString:@"ell"]);
    printf("hasPrefix=%d hasSuffix=%d\n", [@"hello" hasPrefix:@"he"], [@"hello" hasSuffix:@"lo"]);
    P("pctEncode", [[@"a b&c=d" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet URLQueryAllowedCharacterSet]] description]);
    P("pctDecode", [@"a%20b%26c" stringByRemovingPercentEncoding]);
    P("pctDecodeBad", [@"%zz%" stringByRemovingPercentEncoding]);
}

/* ---------- Predicate ---------- */
static BOOL evalP(NSString *fmt, id obj) {
    NSPredicate *p = [NSPredicate predicateWithFormat:fmt];
    return [p evaluateWithObject:obj];
}
static void c_pred1(void) {
    NSDictionary *o = @{@"name": @"amy", @"age": @30, @"score": @9.5, @"tag": [NSNull null]};
    NSDictionary *o2 = @{@"name": @"BOB", @"age": @17};
    struct { NSString *f; NSDictionary *o; } tests[] = {
        {@"name == 'amy'", o}, {@"name == 'Amy'", o}, {@"name ==[c] 'AMY'", o},
        {@"age > 18", o}, {@"age >= 30", o}, {@"age < 18", o2}, {@"age != 30", o},
        {@"name BEGINSWITH 'a'", o}, {@"name BEGINSWITH[c] 'A'", o},
        {@"name ENDSWITH 'y'", o}, {@"name CONTAINS 'm'", o}, {@"name CONTAINS[c] 'M'", o},
        {@"name LIKE 'a*'", o}, {@"name LIKE[c] 'A?Y'", o},
        {@"score > 9", o}, {@"age BETWEEN {18, 40}", o}, {@"age BETWEEN {31, 40}", o},
        {@"name IN {'amy','bob'}", o}, {@"age IN {1,30,99}", o},
        {@"tag == nil", o}, {@"missing == nil", o}, {@"missing != nil", o},
        {@"NOT (age < 18)", o}, {@"age > 18 AND name == 'amy'", o},
        {@"age < 18 OR name == 'amy'", o}, {@"name MATCHES 'a.*'", o},
        {@"name MATCHES[c] 'A.*'", o},
    };
    for (unsigned i = 0; i < sizeof(tests)/sizeof(tests[0]); i++)
        printf("pred [%s] -> %d\n", [tests[i].f UTF8String], evalP(tests[i].f, tests[i].o));
}
static void c_pred2(void) {
    NSArray *people = @[@{@"name": @"amy", @"age": @30},
                        @{@"name": @"bob", @"age": @17},
                        @{@"name": @"cid", @"age": @44}];
    NSPredicate *adult = [NSPredicate predicateWithFormat:@"age >= 18"];
    P("filtered", [[people filteredArrayUsingPredicate:adult] valueForKey:@"name"]);
    NSPredicate *byKey = [NSPredicate predicateWithFormat:@"%K > %@", @"age", @20];
    P("pctK", [[people filteredArrayUsingPredicate:byKey] valueForKey:@"name"]);
    NSPredicate *nested = [NSPredicate predicateWithFormat:@"dept.budget > 3"];
    NSDictionary *o = @{@"dept": @{@"budget": @5}};
    Pb("nestedEval", [nested evaluateWithObject:o]);
    @try { (void)[NSPredicate predicateWithFormat:@"age >>>"]; printf("badPred no-throw\n"); }
    @catch (NSException *ex) { printf("badPred EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { (void)[NSPredicate predicateWithFormat:@""]; printf("emptyPred no-throw\n"); }
    @catch (NSException *ex) { printf("emptyPred EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { (void)[NSPredicate predicateWithFormat:@"noSuchOp == 1 == 2"]; printf("chainPred no-throw\n"); }
    @catch (NSException *ex) { printf("chainPred EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    NSPredicate *comp = [NSCompoundPredicate andPredicateWithSubpredicates:
        @[[NSPredicate predicateWithFormat:@"age > 10"], [NSPredicate predicateWithFormat:@"name BEGINSWITH 'a'"]]];
    printf("compound=[%s] eval=%d\n", [[comp predicateFormat] UTF8String], [comp evaluateWithObject:people[0]]);
    NSPredicate *notp = [NSCompoundPredicate notPredicateWithSubpredicate:[NSPredicate predicateWithFormat:@"age > 10"]];
    printf("not=[%s] eval=%d\n", [[notp predicateFormat] UTF8String], [notp evaluateWithObject:people[1]]);
    /* SELF-ish / aggregate via @ */
    @try {
        NSPredicate *agg = [NSPredicate predicateWithFormat:@"@count > 0"];
        printf("aggCount=[%s] eval=%d\n", [[agg predicateFormat] UTF8String],
               [agg evaluateWithObject:@[@1]]);
    } @catch (NSException *ex) { printf("agg EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
}

/* ---------- Regex ---------- */
static void c_regex1(void) {
    NSError *e = nil;
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"([a-z]+)([0-9]+)" options:0 error:&e];
    Perr("reErr", e);
    NSString *s = @"abc123 def45";
    NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
    Pn("nMatches", [ms count]);
    for (NSTextCheckingResult *m in ms)
        printf("match n=%lu full=%lu,%lu g1=%lu,%lu g2=%lu,%lu\n", (unsigned long)[m numberOfRanges],
               (unsigned long)m.range.location, (unsigned long)m.range.length,
               (unsigned long)[m rangeAtIndex:1].location, (unsigned long)[m rangeAtIndex:1].length,
               (unsigned long)[m rangeAtIndex:2].location, (unsigned long)[m rangeAtIndex:2].length);
    printf("first=%d\n", [re firstMatchInString:s options:0 range:NSMakeRange(0, [s length])] != nil);
    NSError *e2 = nil;
    NSRegularExpression *ci = [NSRegularExpression regularExpressionWithPattern:@"HELLO" options:NSRegularExpressionCaseInsensitive error:&e2];
    Pn("ciMatches", [ci numberOfMatchesInString:@"say hello HELLO" options:0 range:NSMakeRange(0, 15)]);
    NSString *rep = [re stringByReplacingMatchesInString:s options:0 range:NSMakeRange(0, [s length]) withTemplate:@"$2-$1"];
    P("repl", rep);
    NSRegularExpression *bad = [NSRegularExpression regularExpressionWithPattern:@"([" options:0 error:&e];
    printf("badRe=%s\n", bad ? "ok" : "nil"); Perr("badReErr", e);
    NSRegularExpression *dot = [NSRegularExpression regularExpressionWithPattern:@"a.c" options:NSRegularExpressionDotMatchesLineSeparators error:&e];
    Pn("dotNL", [dot numberOfMatchesInString:@"a\nc" options:0 range:NSMakeRange(0, 3)]);
    NSRegularExpression *word = [NSRegularExpression regularExpressionWithPattern:@"\\b\\w+\\b" options:0 error:&e];
    Pn("words", [word numberOfMatchesInString:@"hi, there you" options:0 range:NSMakeRange(0, 13)]);
}

/* ---------- URL ---------- */
static void c_url1(void) {
    NSURLComponents *c = [[NSURLComponents alloc] init];
    c.scheme = @"https"; c.host = @"example.com"; c.port = @8080; c.path = @"/a b/c";
    printf("urlStr=[%s]\n", [[[c URL] absoluteString] UTF8String]);
    printf("compStr=[%s]\n", [[[c string] description] UTF8String]);
    NSURLComponents *q = [[NSURLComponents alloc] init];
    q.scheme = @"https"; q.host = @"h.test"; q.path = @"/p";
    q.queryItems = @[[NSURLQueryItem queryItemWithName:@"q" value:@"a b&c"],
                      [NSURLQueryItem queryItemWithName:@"empty" value:nil],
                      [NSURLQueryItem queryItemWithName:@"n" value:@"10"]];
    printf("qurl=[%s]\n", [[[q URL] absoluteString] UTF8String]);
    NSURL *u = [NSURL URLWithString:@"https://h.test/p?q=a%20b&empty&n=10"];
    NSURLComponents *pc = [NSURLComponents componentsWithURL:u resolvingAgainstBaseURL:NO];
    P("qitems", [[pc queryItems] valueForKeyPath:@"@unionOfObjects.name"]);
    printf("qvals=%s\n", [[[[pc queryItems] valueForKey:@"value"] description] UTF8String]);
    NSURL *base = [NSURL URLWithString:@"https://a.b/dir/file.html"];
    NSURL *rel = [NSURL URLWithString:@"../other?x=1" relativeToURL:base];
    printf("rel=[%s]\n", [[[rel absoluteURL] absoluteString] UTF8String]);
    NSURL *h = [NSURL URLWithString:@"HTTP://EXAMPLE.COM/Path"];
    printf("hostNorm scheme=%s host=%s path=%s str=%s\n", [[h scheme] UTF8String], [[h host] UTF8String],
           [[h path] UTF8String], [[h absoluteString] UTF8String]);
    printf("pathComps=%s\n", [[[NSURL URLWithString:@"https://h/a/b/../c"] pathComponents] description].UTF8String);
    printf("frag=%s query=%s\n", [[[NSURL URLWithString:@"https://h/p?a=1#sec"] fragment] UTF8String],
           [[[NSURL URLWithString:@"https://h/p?a=1#sec"] query] UTF8String]);
    NSURL *file = [NSURL fileURLWithPath:@"/tmp/a b.txt"];
    printf("fileUrl=[%s] path=%s\n", [[file absoluteString] UTF8String], [[file path] UTF8String]);
    printf("badUrl=%s\n", [NSURL URLWithString:@"http://exa mple.com"] ? "non-nil" : "(nil)");
    printf("badUrl2=%s\n", [NSURL URLWithString:@""] ? [[@"" description] UTF8String] : "(nil)");
    printf("emptyUrlStr=[%s]\n", [[[NSURL URLWithString:@""] absoluteString] UTF8String] ?: "(nil)");
}

/* ---------- Dates / locale ---------- */
static void c_date1(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1582934400]; /* 2020-02-29T00:00Z */
    NSCalendar *cal = [[NSCalendar alloc] initWithCalendarIdentifier:@"gregorian"];
    cal.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    NSDateComponents *comps = [cal components:(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
        NSCalendarUnitHour | NSCalendarUnitWeekday | NSCalendarUnitWeekOfYear)
                                     fromDate:d];
    printf("date y=%ld m=%ld d=%ld wd=%ld woy=%ld\n", (long)comps.year, (long)comps.month,
           (long)comps.day, (long)comps.weekday, (long)comps.weekOfYear);
    NSDate *d2 = [cal dateByAddingUnit:NSCalendarUnitDay value:1 toDate:d options:0];
    printf("plus1=%.0f\n", [d2 timeIntervalSince1970]);
    NSISO8601DateFormatter *iso = [[NSISO8601DateFormatter alloc] init];
    iso.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
    printf("iso=[%s]\n", [[iso stringFromDate:d] UTF8String]);
    iso.formatOptions = NSISO8601DateFormatWithInternetDateTime;
    printf("isoFull=[%s]\n", [[iso stringFromDate:[NSDate dateWithTimeIntervalSince1970:1582934400.5]] UTF8String]);
    NSDate *pd = [iso dateFromString:@"2020-02-29T12:00:00Z"];
    printf("isoParse=%.0f\n", [pd timeIntervalSince1970]);
    NSDate *pd2 = [iso dateFromString:@"2020-02-29"];
    printf("isoParseDateOnly=%s\n", pd2 ? [[[NSNumber numberWithDouble:[pd2 timeIntervalSince1970]] description] UTF8String] : "(nil)");
    NSDateComponents *dc = [[NSDateComponents alloc] init];
    dc.year = 2021; dc.month = 3; dc.day = 1;
    NSDate *dd = [cal dateFromComponents:dc];
    printf("fromComps=%.0f\n", [dd timeIntervalSince1970]);
    printf("isLeap=%d daysInFeb=%ld\n", [cal rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:[NSDate dateWithTimeIntervalSince1970:1582934400]].length > 28 ? 1 : 0,
           (long)[cal rangeOfUnit:NSCalendarUnitDay inUnit:NSCalendarUnitMonth forDate:[NSDate dateWithTimeIntervalSince1970:1582934400]].length);
}
static void c_locale1(void) {
    for (NSString *lid in @[@"en_US", @"de_DE", @"ja_JP", @"fr_FR", @"en_GB"]) {
        NSLocale *loc = [NSLocale localeWithLocaleIdentifier:lid];
        if ([lid isEqualToString:@"en_US"]) {
            /* Only en_US locale data is installed in the guest libc; the other
               identifiers are compared on language/country parsing only. */
            printf("loc %s cur=%s code=%s grp=[%s] dec=[%s] metric=%d lang=%s country=%s\n",
                   [lid UTF8String], [[loc objectForKey:NSLocaleCurrencyCode] UTF8String],
                   [[loc objectForKey:NSLocaleCurrencySymbol] UTF8String],
                   [[[loc objectForKey:NSLocaleGroupingSeparator] description] UTF8String],
                   [[[loc objectForKey:NSLocaleDecimalSeparator] description] UTF8String],
                   [[loc objectForKey:NSLocaleUsesMetricSystem] boolValue],
                   [[loc objectForKey:NSLocaleLanguageCode] UTF8String],
                   [[loc objectForKey:NSLocaleCountryCode] UTF8String]);
        } else {
            printf("loc %s lang=%s country=%s\n", [lid UTF8String],
                   [[loc objectForKey:NSLocaleLanguageCode] UTF8String],
                   [[loc objectForKey:NSLocaleCountryCode] UTF8String]);
        }
    }
    printf("availCountPositive=%d hasDe=%d hasEnUS=%d\n", [[NSLocale availableLocaleIdentifiers] count] > 0,
           [[NSLocale availableLocaleIdentifiers] containsObject:@"de_DE"],
           [[NSLocale availableLocaleIdentifiers] containsObject:@"en_US"]);
}
static void c_decimal1(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.25"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.5"];
    P("add", [a decimalNumberByAdding:b]);
    P("mul", [a decimalNumberByMultiplyingBy:b]);
    { id dv0 = [[NSDecimalNumber decimalNumberWithString:@"1"] decimalNumberByDividingBy:[NSDecimalNumber decimalNumberWithString:@"3"]]; printf("divD=%.17g divIsDec=%d\n", [dv0 doubleValue], [dv0 isKindOfClass:[NSDecimalNumber class]]); }
    P("badStr", [NSDecimalNumber decimalNumberWithString:@"abc"]);
    P("nanDec", [NSDecimalNumber notANumber]);
    printf("isNanBad=%d exp=%ld mantissa=%s\n", [NSDecimalNumber decimalNumberWithString:@"abc"] == [NSDecimalNumber notANumber],
           (long)a.decimalValue._exponent, [[a stringValue] UTF8String]);
    NSDecimal d = [a decimalValue];
    printf("decDigits len=%d sign=%d\n", d._length, (int)d._isNegative);
    /* NSDecimalNumberHandler missing in guest Foundation (link failure): gap. */
}

const Case cases[] = {
    {"kvc-ops1", c_kvc_ops1}, {"kvc-ops2", c_kvc_ops2}, {"kvc-dict", c_kvc_dict},
    {"json-write1", c_json_write1}, {"json-write2", c_json_write2},
    {"json-read1", c_json_read1}, {"json-read2", c_json_read2},
    {"plist1", c_plist1}, {"plist2", c_plist2},
    {"coll1", c_coll1}, {"coll2", c_coll2},
    {"fmt1", c_fmt1}, {"fmt2", c_fmt2}, {"fmt3", c_fmt3},
    {"data1", c_data1}, {"str1", c_str1},
    {"pred1", c_pred1}, {"pred2", c_pred2},
    {"regex1", c_regex1}, {"url1", c_url1},
    {"date1", c_date1}, {"locale1", c_locale1}, {"decimal1", c_decimal1},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    const char *caseName = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--case") == 0 && i + 1 < argc) caseName = argv[++i];
        else if (strcmp(argv[i], "-AppleLocale") == 0 && i + 1 < argc) g_locale = argv[++i];
    }
    if (caseName) { case_body(caseName); return 0; }
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; cases[i].name; i++) run_case(argv[0], cases[i].name);
    return 0;
}
