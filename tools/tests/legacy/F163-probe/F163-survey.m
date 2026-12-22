/* SPDX-License-Identifier: MPL-2.0 */
/* F163 survey: Foundation breadth-32 differential probe (fork per case).
   Host golden = two identical host runs against macOS Foundation, -AppleLocale en_US pinned, TZ=UTC. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } Case;
static const char *g_locale = NULL;
static NSString *g_tmp = nil;

static NSString *esc(NSString *s) {
    if (!s) return nil;
    s = [s stringByReplacingOccurrencesOfString:@"\r" withString:@"\\r"];
    s = [s stringByReplacingOccurrencesOfString:@"\n" withString:@"\\n"];
    s = [s stringByReplacingOccurrencesOfString:@"\t" withString:@"\\t"];
    return s;
}
static void P(const char *label, id v) {
    if ([v isKindOfClass:[NSString class]])
        printf("%s=[%s]\n", label, [(NSString *)v UTF8String]);
    else
        printf("%s=%s\n", label, v ? [[v description] UTF8String] : "(nil)");
}
static void S(const char *label, NSString *s) {
    printf("%s=[%s]\n", label, s ? [esc(s) UTF8String] : "(nil)");
}
static void R(const char *label, NSRange r) {
    printf("%s={%lu,%lu}\n", label, (unsigned long)r.location, (unsigned long)r.length);
}
static void I(const char *label, long long v) { printf("%s=%lld\n", label, v); }
static void U(const char *label, unsigned long long v) { printf("%s=%llu\n", label, v); }
static void B(const char *label, BOOL v) { printf("%s=%d\n", label, v ? 1 : 0); }
static void D(const char *label, double v) { printf("%s=%.17g\n", label, v); }
static void XC(const char *label, void (^blk)(void)) {
    @try { blk(); printf("%s=noexc\n", label); }
    @catch (NSException *e) { printf("%s=EXC:%s\n", label, [[e name] UTF8String]); }
    @catch (id e) { printf("%s=EXC:other\n", label); }
}
static void errLine(const char *label, NSError *e) {
    printf("%s=%s/%ld\n", label, e ? [[e domain] UTF8String] : "(nil)", e ? (long)[e code] : 0L);
}
static NSString *sortedDesc(id obj) {
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"{"];
        for (NSString *k in [[obj allKeys] sortedArrayUsingSelector:@selector(compare:)])
            [ms appendFormat:@"%@=%@;", k, sortedDesc([obj objectForKey:k])];
        return [ms stringByAppendingString:@"}"];
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSMutableString *ms = [NSMutableString stringWithString:@"["];
        for (id v in obj) [ms appendFormat:@"%@;", sortedDesc(v)];
        return [ms stringByAppendingString:@"]"];
    }
    if ([obj isKindOfClass:[NSSet class]])
        return [[[obj allObjects] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","];
    return [obj description];
}
static NSString *norm(NSString *p) {
    if (p == nil) return nil;
    if (g_tmp && [p hasPrefix:g_tmp]) return [@"<TMP>" stringByAppendingString:[p substringFromIndex:[g_tmp length]]];
    return p;
}
static void run_case(const char *self, const char *name);

static void case_body(const char *name) {
    extern const Case cases[];
    for (int i = 0; cases[i].name; i++) {
        if (strcmp(cases[i].name, name) == 0) {
            @autoreleasepool {
                @try { cases[i].fn(); }
                @catch (NSException *e) { printf("EXC %s\n", [[e name] UTF8String]); }
                @catch (id e) { printf("EXC other\n"); }
            }
            return;
        }
    }
}
static void run_case(const char *self, const char *name) {
    char path[] = "/tmp/F163-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(30);
        setvbuf(stdout, NULL, _IONBF, 0);
        if (g_locale) execl(self, self, "-AppleLocale", g_locale, "--case", name, (char *)NULL);
        else execl(self, self, "--case", name, (char *)NULL);
        _exit(127);
    }
    close(fd);
    int status = 0; waitpid(pid, &status, 0);
    static char buf[1048576]; size_t total = 0;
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

static NSString *tmpDir(NSString *name) {
    NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
    [[NSFileManager defaultManager] createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:NULL];
    return p;
}

/* ---------- NSFileHandle / pipes ---------- */
static void c_fh1(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    g_tmp = tmpDir(@"F163-fh1");
    NSString *f = [g_tmp stringByAppendingPathComponent:@"f.bin"];
    B("create", [fm createFileAtPath:f contents:[@"0123456789" dataUsingEncoding:NSASCIIStringEncoding] attributes:nil]);
    NSFileHandle *wh = [NSFileHandle fileHandleForWritingAtPath:f];
    U("wOffset0", [wh offsetInFile]);
    [wh writeData:[@"AB" dataUsingEncoding:NSASCIIStringEncoding]];
    U("wOffset2", [wh offsetInFile]);
    [wh seekToFileOffset:0];
    [wh writeData:[@"ab" dataUsingEncoding:NSASCIIStringEncoding]];
    [wh closeFile];
    NSFileHandle *rh = [NSFileHandle fileHandleForReadingAtPath:f];
    S("read3", [[NSString alloc] initWithData:[rh readDataOfLength:3] encoding:NSASCIIStringEncoding]);
    U("offset3", [rh offsetInFile]);
    S("avail", [[NSString alloc] initWithData:[rh availableData] encoding:NSASCIIStringEncoding]);
    U("offsetEnd", [rh offsetInFile]);
    U("readEndLen", [rh readDataToEndOfFile].length);
    U("seekEnd", [rh seekToEndOfFile]);
    [rh seekToFileOffset:4];
    S("read2", [[NSString alloc] initWithData:[rh readDataOfLength:2] encoding:NSASCIIStringEncoding]);
    B("truncErr", [rh truncateAtOffset:6 error:NULL]);
    [rh seekToFileOffset:0];
    S("afterTrunc", [[NSString alloc] initWithData:[rh readDataToEndOfFile] encoding:NSASCIIStringEncoding]);
    P("fhDesc", rh);
    [rh closeFile];
    B("nilPath", [NSFileHandle fileHandleForReadingAtPath:[g_tmp stringByAppendingPathComponent:@"nope"]] == nil);
    NSFileHandle *wo = [NSFileHandle fileHandleForWritingAtPath:f];
    XC("readOnWriteOnly", ^{ [wo readDataOfLength:1]; });
    [wo closeFile];
    NSFileHandle *uh = [NSFileHandle fileHandleForUpdatingAtPath:f];
    [uh seekToFileOffset:1];
    S("updRead", [[NSString alloc] initWithData:[uh readDataOfLength:2] encoding:NSASCIIStringEncoding]);
    [uh seekToFileOffset:1];
    [uh writeData:[@"XY" dataUsingEncoding:NSASCIIStringEncoding]];
    [uh closeFile];
    S("updFile", [NSString stringWithContentsOfFile:f encoding:NSASCIIStringEncoding error:NULL]);

    NSPipe *p = [NSPipe pipe];
    NSFileHandle *pw = [p fileHandleForWriting], *pr = [p fileHandleForReading];
    [pw writeData:[@"hello" dataUsingEncoding:NSASCIIStringEncoding]];
    [pw closeFile];
    S("pipeAll", [[NSString alloc] initWithData:[pr readDataToEndOfFile] encoding:NSASCIIStringEncoding]);
    U("pipeAgainLen", [pr readDataToEndOfFile].length);
    U("pipeAvailLen", [pr availableData].length);
    [pr closeFile];
    XC("readClosed", ^{ [pr readDataOfLength:1]; });
    NSPipe *p2 = [NSPipe pipe];
    [[p2 fileHandleForWriting] writeData:[@"hi" dataUsingEncoding:NSASCIIStringEncoding]];
    [[p2 fileHandleForWriting] closeFile];
    S("pipeShort", [[NSString alloc] initWithData:[[p2 fileHandleForReading] readDataOfLength:10] encoding:NSASCIIStringEncoding]);
    XC("pipeOffset", ^{ [[p2 fileHandleForReading] offsetInFile]; });
    XC("writeClosed", ^{ [[p2 fileHandleForWriting] writeData:[@"x" dataUsingEncoding:NSASCIIStringEncoding]]; });
    B("fdValid", [[p2 fileHandleForReading] fileDescriptor] > 2);
}

/* ---------- NSData / NSMutableData ---------- */
static void c_data1(void) {
    const char *bytes = "hello world";
    NSData *d = [NSData dataWithBytes:bytes length:11];
    U("len", d.length);
    P("desc", d);
    S("sub", [[NSString alloc] initWithData:[d subdataWithRange:NSMakeRange(6,5)] encoding:NSUTF8StringEncoding]);
    XC("subBad", ^{ [d subdataWithRange:NSMakeRange(6,6)]; });
    NSData *d2 = [NSData dataWithBytes:bytes length:11];
    B("eq", [d isEqualToData:d2]);
    B("neq", [d isEqualToData:[d subdataWithRange:NSMakeRange(0, 10)]]);
    B("eqCopy", [d isEqual:[[d copy] autorelease]]);
    B("hashEq", [d hash] == [d2 hash]);
    B("descEq", [[d description] isEqualToString:[d2 description]]);

    g_tmp = tmpDir(@"F163-data1");
    NSString *f = [g_tmp stringByAppendingPathComponent:@"d.bin"];
    B("writeAtom", [d writeToFile:f atomically:YES]);
    B("readBackEq", [[NSData dataWithContentsOfFile:f] isEqualToData:d]);
    B("writeURL", [d writeToURL:[NSURL fileURLWithPath:f] atomically:NO]);
    B("contentsURL", [[NSData dataWithContentsOfURL:[NSURL fileURLWithPath:f]] isEqualToData:d]);
    B("missingFile", [NSData dataWithContentsOfFile:[g_tmp stringByAppendingPathComponent:@"nope"]] == nil);
    B("writeMissing", [d writeToFile:[g_tmp stringByAppendingPathComponent:@"no/dir/x"] atomically:YES] == NO);

    NSMutableData *m = [NSMutableData data];
    U("m0", m.length);
    [m appendBytes:"abc" length:3];
    [m appendData:d];
    U("mAfter", m.length);
    [m increaseLengthBy:3];
    U("mInc", m.length);
    const unsigned char *mb = [m bytes];
    printf("mTail=%02x%02x%02x\n", mb[m.length-3], mb[m.length-2], mb[m.length-1]);
    [m replaceBytesInRange:NSMakeRange(1,4) withBytes:"XY" length:2];
    U("mRepl", m.length);
    P("mDesc", m);
    [m replaceBytesInRange:NSMakeRange(1,2) withBytes:"Z"];
    P("mDesc2", m);
    [m resetBytesInRange:NSMakeRange(0,3)];
    P("mReset", m);
    [m setLength:4];
    P("mSetLen", m);
    [m setData:d];
    P("mSetData", m);
    [m setLength:0];
    U("mZero", m.length);
    NSMutableData *mc = [d mutableCopy];
    [mc appendBytes:"!" length:1];
    P("mCopy", mc);
    [mc release];

    NSData *h = [@"hello" dataUsingEncoding:NSUTF8StringEncoding];
    S("b64enc", [h base64EncodedStringWithOptions:0]);
    NSData *dec = [[[NSData alloc] initWithBase64EncodedString:@"aGVsbG8=" options:0] autorelease];
    B("b64dec", [dec isEqualToData:h]);
    B("b64spaceNoOpt", [[[NSData alloc] initWithBase64EncodedString:@"aGVs bG8=" options:0] autorelease] == nil);
    B("b64spaceIgnore", [[[[NSData alloc] initWithBase64EncodedString:@"aGVs bG8=" options:NSDataBase64DecodingIgnoreUnknownCharacters] autorelease] isEqualToData:h]);
    NSData *longData = [NSData dataWithBytes:"012345678901234567890123456789012345678901234567890123456789" length:60];
    S("b64wrap", [longData base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength]);
    S("b64wrapLF", [longData base64EncodedStringWithOptions:NSDataBase64Encoding64CharacterLineLength|NSDataBase64EncodingEndLineWithLineFeed]);
    S("b64wrap76", [longData base64EncodedStringWithOptions:NSDataBase64Encoding76CharacterLineLength]);
    B("b64bad", [[[NSData alloc] initWithBase64EncodedString:@"!!!!" options:0] autorelease] == nil);
    B("b64data", [[[[NSData alloc] initWithBase64EncodedData:[@"aGVsbG8=" dataUsingEncoding:NSASCIIStringEncoding] options:0] autorelease] isEqualToData:h]);
    S("b64dataEnc", [[h base64EncodedDataWithOptions:0] description]);
}

/* ---------- NSString folding / ranges ---------- */
static void c_str6(void) {
    NSArray *ss = @[@"Straße", @"İstanbul", @"École", @"e\u0301cole", @"ﬁle", @"ǅungla", @"😀x"];
    for (NSString *s in ss) {
        printf("case [%s] lo=[%s] up=[%s] cap=[%s] len=%lu\n",
               [s UTF8String], [[s lowercaseString] UTF8String], [[s uppercaseString] UTF8String],
               [[s capitalizedString] UTF8String], (unsigned long)[s length]);
    }
    B("ciEq", [@"École" caseInsensitiveCompare:@"école"] == NSOrderedSame);
    B("ciSharpS", [@"Straße" caseInsensitiveCompare:@"STRASSE"] == NSOrderedSame);
    B("diEq", [@"École" compare:@"Ecole" options:NSDiacriticInsensitiveSearch] == NSOrderedSame);
    B("diComb", [@"e\u0301" compare:@"é" options:NSDiacriticInsensitiveSearch] == NSOrderedSame);
    B("litComb", [@"e\u0301" compare:@"é" options:NSLiteralSearch] == NSOrderedSame);
    B("plainComb", [@"e\u0301" isEqualToString:@"é"]);
    S("fold", [@"Straße ﬁle École İ" stringByFoldingWithOptions:NSCaseInsensitiveSearch|NSDiacriticInsensitiveSearch locale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    S("foldWidth", [@"ABC ﬁle" stringByFoldingWithOptions:NSWidthInsensitiveSearch locale:nil]);
    S("canonPre", [@"e\u0301cole" precomposedStringWithCanonicalMapping]);
    S("canonDe", [@"école" decomposedStringWithCanonicalMapping]);
    S("compatPre", [@"ﬁle Ａ" precomposedStringWithCompatibilityMapping]);
    S("compatDe", [@"ﬁle Ａ" decomposedStringWithCompatibilityMapping]);
    NSString *cc = @"e\u0301x😀";
    R("comp0", [cc rangeOfComposedCharacterSequenceAtIndex:0]);
    R("comp1", [cc rangeOfComposedCharacterSequenceAtIndex:1]);
    R("comp2", [cc rangeOfComposedCharacterSequenceAtIndex:2]);
    R("comp3", [cc rangeOfComposedCharacterSequenceAtIndex:3]);
    R("comp4", [cc rangeOfComposedCharacterSequenceAtIndex:4]);
    R("compsFor", [cc rangeOfComposedCharacterSequencesForRange:NSMakeRange(1,1)]);
    B("num", [@"a10" compare:@"a9" options:NSNumericSearch] == NSOrderedDescending);
    B("ci", [@"ABC" compare:@"abc" options:NSCaseInsensitiveSearch] == NSOrderedSame);
    B("lit", [@"a" compare:@"A" options:NSLiteralSearch] == NSOrderedAscending);
    B("rangecmp", [@"abcdef" compare:@"bcd" options:0 range:NSMakeRange(1,3)] == NSOrderedSame);
    R("ros", [@"abcABC" rangeOfString:@"abc" options:NSCaseInsensitiveSearch]);
    R("rosBack", [@"abcABC" rangeOfString:@"ABC" options:NSBackwardsSearch]);
    R("rosAnch", [@"abcabc" rangeOfString:@"abc" options:NSAnchoredSearch|NSBackwardsSearch]);
    R("rosMiss", [@"abc" rangeOfString:@"zz"]);
    R("rosDi", [@"École" rangeOfString:@"ecole" options:NSDiacriticInsensitiveSearch|NSCaseInsensitiveSearch]);
    S("prefix", [@"abcdef" commonPrefixWithString:@"abCx" options:NSCaseInsensitiveSearch]);
    U("utf8E", [@"é" lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    U("utf8Comb", [@"e\u0301" lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    U("utf16Emoji", [@"😀" lengthOfBytesUsingEncoding:NSUTF16StringEncoding]);
    U("maxlen", [@"abc" maximumLengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    unichar ubuf[4];
    [@"😀x" getCharacters:ubuf range:NSMakeRange(0,2)];
    printf("chars=%04x,%04x charAt0=%04x\n", ubuf[0], ubuf[1], [@"😀x" characterAtIndex:0]);
    B("prefixComb", [@"e\u0301cole" hasPrefix:@"é"]);
    B("prefixComb2", [@"école" hasPrefix:@"e\u0301"]);
    S("trim", [@"  hi \t" stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]);
    XC("subRange", ^{ [@"abc" substringWithRange:NSMakeRange(2,2)]; });
}

/* ---------- NSNumber ---------- */
static void c_num6(void) {
    NSNumber *b = [NSNumber numberWithBool:YES];
    NSNumber *one = [NSNumber numberWithInt:1];
    B("boolEqInt", [b isEqualToNumber:one]);
    B("boolHashInt", [b hash] == [one hash]);
    P("boolDesc", b);
    S("boolStr", [b stringValue]);
    const char *types[] = {"c","C","s","S","i","I","l","L","q","Q","f","d","B"};
    NSNumber *vals[] = {
        [NSNumber numberWithChar:-1], [NSNumber numberWithUnsignedChar:255],
        [NSNumber numberWithShort:-2], [NSNumber numberWithUnsignedShort:65535],
        [NSNumber numberWithInt:-3], [NSNumber numberWithUnsignedInt:4294967295U],
        [NSNumber numberWithLong:-4], [NSNumber numberWithUnsignedLong:ULONG_MAX],
        [NSNumber numberWithLongLong:LLONG_MIN], [NSNumber numberWithUnsignedLongLong:ULLONG_MAX],
        [NSNumber numberWithFloat:0.1f], [NSNumber numberWithDouble:0.1],
        [NSNumber numberWithBool:YES]};
    for (int i = 0; i < 13; i++) {
        NSNumber *n = vals[i];
        printf("t%s type=%s desc=%s str=%s ll=%lld ull=%llu d=%.17g\n",
               types[i], [n objCType], [[n description] UTF8String], [[n stringValue] UTF8String],
               [n longLongValue], [n unsignedLongLongValue], [n doubleValue]);
    }
    B("charEqUchar", [[NSNumber numberWithChar:-1] isEqualToNumber:[NSNumber numberWithUnsignedChar:255]]);
    B("charCmpUchar", [[NSNumber numberWithChar:-1] compare:[NSNumber numberWithUnsignedChar:255]] == NSOrderedSame);
    B("floatEqDouble", [[NSNumber numberWithFloat:0.1f] isEqualToNumber:[NSNumber numberWithDouble:0.1]]);
    B("llCmpUll", [[NSNumber numberWithLongLong:LLONG_MAX] compare:[NSNumber numberWithUnsignedLongLong:ULLONG_MAX]] == NSOrderedAscending);
    B("ullCmpNeg", [[NSNumber numberWithUnsignedLongLong:ULLONG_MAX] compare:[NSNumber numberWithInt:-1]] == NSOrderedDescending);
    B("nanCmp", [[NSNumber numberWithDouble:NAN] compare:[NSNumber numberWithDouble:NAN]] == NSOrderedSame);
    B("nanEq", [[NSNumber numberWithDouble:NAN] isEqualToNumber:[NSNumber numberWithDouble:NAN]]);
    B("zeroNegZero", [[NSNumber numberWithDouble:-0.0] isEqualToNumber:[NSNumber numberWithDouble:0.0]]);
    B("hashZeroNegZero", [[NSNumber numberWithDouble:-0.0] hash] == [[NSNumber numberWithDouble:0.0] hash]);
    B("infCmp", [[NSNumber numberWithDouble:INFINITY] compare:[NSNumber numberWithDouble:1e300]] == NSOrderedDescending);
    B("decEq", [[NSNumber numberWithDouble:0.1] isEqualToNumber:[NSDecimalNumber decimalNumberWithString:@"0.1"]]);
    B("intTrunc", [[NSNumber numberWithDouble:2.9] intValue] == 2);
    B("negUint", [[NSNumber numberWithInt:-1] unsignedIntValue] == 4294967295U);
    S("descLocale", [[NSNumber numberWithDouble:1234567.25] descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    P("descInt", [NSNumber numberWithInt:42]);
    P("descFloat", [NSNumber numberWithFloat:1.5f]);
    P("descNegZero", [NSNumber numberWithDouble:-0.0]);
    P("descNan", [NSNumber numberWithDouble:NAN]);
    P("descInf", [NSNumber numberWithDouble:INFINITY]);
    P("descULL", [NSNumber numberWithUnsignedLongLong:ULLONG_MAX]);
}

/* ---------- NSDecimalNumber ---------- */
static void c_dec6(void) {
    NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"123456.789"];
    NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"1.005"];
    NSDecimalNumber *c = [NSDecimalNumber decimalNumberWithString:@"2.5"];
    NSDecimalNumber *d = [NSDecimalNumber decimalNumberWithString:@"0.1"];
    P("a", a); P("b", b); P("c", c); P("d", d);
    S("aStr", [a stringValue]);
    S("dStr", [d stringValue]);
    S("dDbl", [NSString stringWithFormat:@"%.17g", [d doubleValue]]);
    S("aDescLoc", [a descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    S("bigDescLoc", [[NSDecimalNumber decimalNumberWithString:@"1234567.891"] descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    NSDecimal dec = [a decimalValue];
    printf("dec exp=%d len=%d sign=%d mant0=%u\n", dec._exponent, dec._length, dec._isNegative, dec._mantissa[0]);
    NSDecimal db = [b decimalValue];
    printf("decB exp=%d len=%d mant0=%u\n", db._exponent, db._length, db._mantissa[0]);
    NSDecimalNumberHandler *h = [NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundBankers scale:1 raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:NO];
    P("bAdd", [b decimalNumberByAdding:c withBehavior:h]);
    P("bMul", [b decimalNumberByMultiplyingBy:c withBehavior:h]);
    P("dPow10", [d decimalNumberByMultiplyingByPowerOf10:-1 withBehavior:h]);
    P("cPow", [c decimalNumberByRaisingToPower:3]);
    P("cPow0", [c decimalNumberByRaisingToPower:0]);
    P("aDiv", [a decimalNumberByDividingBy:[NSDecimalNumber decimalNumberWithString:@"1000"]]);
    S("max", [[NSDecimalNumber maximumDecimalNumber] stringValue]);
    S("min", [[NSDecimalNumber minimumDecimalNumber] stringValue]);
    NSDecimalNumber *nan = [NSDecimalNumber notANumber];
    P("nan", nan);
    B("nanEq", [nan isEqualToNumber:nan]);
    B("nanNumEq", [nan isEqualToNumber:[NSNumber numberWithDouble:NAN]]);
    I("nanCmp", [nan compare:[NSDecimalNumber decimalNumberWithString:@"1"]]);
    XC("divZeroRaise", ^{ [a decimalNumberByDividingBy:[NSDecimalNumber zero] withBehavior:[NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundPlain scale:2 raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:YES]]; });
    @try { P("divZeroNoRaise", [a decimalNumberByDividingBy:[NSDecimalNumber zero]]); }
    @catch (NSException *e) { printf("divZeroNoRaise=EXC:%s\n", [[e name] UTF8String]); }
    B("numEqDec", [[NSNumber numberWithDouble:123456.789] isEqualToNumber:a]);
    S("defaultClass", NSStringFromClass([[NSDecimalNumber defaultBehavior] class]));
    P("fromExp", [NSDecimalNumber decimalNumberWithString:@"1e3"]);
    P("fromNeg", [NSDecimalNumber decimalNumberWithString:@"-0.000"]);
    P("fromBad", [NSDecimalNumber decimalNumberWithString:@"abc"]);
    P("fromComma", [NSDecimalNumber decimalNumberWithString:@"1,5" locale:@{NSLocaleDecimalSeparator: @","}]);
    P("roundPlain", [[NSDecimalNumber decimalNumberWithString:@"2.5"] decimalNumberByRoundingAccordingToBehavior:[NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundPlain scale:0 raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:NO]]);
    P("roundBank", [[NSDecimalNumber decimalNumberWithString:@"2.5"] decimalNumberByRoundingAccordingToBehavior:[NSDecimalNumberHandler decimalNumberHandlerWithRoundingMode:NSRoundBankers scale:0 raiseOnExactness:NO raiseOnOverflow:NO raiseOnUnderflow:NO raiseOnDivideByZero:NO]]);
    B("zeroOne", [[NSDecimalNumber zero] compare:[NSDecimalNumber one]] == NSOrderedAscending);
}

/* ---------- NSDate ---------- */
static void c_date6(void) {
    NSDate *epoch = [NSDate dateWithTimeIntervalSince1970:0];
    P("epoch", epoch);
    P("epochLocale", [epoch descriptionWithLocale:[NSLocale localeWithLocaleIdentifier:@"en_US"]]);
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1709210096];
    P("d", d);
    D("dInterval", [d timeIntervalSince1970]);
    D("dRef", [d timeIntervalSinceReferenceDate]);
    NSDate *ref = [NSDate dateWithTimeIntervalSinceReferenceDate:0];
    D("refEpoch", [ref timeIntervalSince1970]);
    B("laterIsD", [d laterDate:epoch] == d);
    B("earlierIsEpoch", [d earlierDate:epoch] == epoch);
    B("cmp", [d compare:epoch] == NSOrderedDescending);
    B("eq", [d isEqualToDate:[NSDate dateWithTimeIntervalSince1970:1709210096]]);
    D("d2", [[d dateByAddingTimeInterval:-1.5] timeIntervalSince1970]);
    D("since", [d timeIntervalSinceDate:epoch]);
    NSDate *neg = [NSDate dateWithTimeIntervalSince1970:-1.25];
    D("neg", [neg timeIntervalSince1970]);
    P("negDesc", neg);
    B("negEarlier", [neg earlierDate:epoch] == neg);
    B("epochLater", [neg laterDate:epoch] == epoch);
    P("distantFuture", [NSDate distantFuture]);
    P("distantPast", [NSDate distantPast]);
    B("futureGtNow", [[NSDate distantFuture] compare:d] == NSOrderedDescending);
}

/* ---------- NSDateFormatter ---------- */
static void c_dfmt1(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1709210096];
    NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
    [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
    [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    [f setDateFormat:@"yyyy-MM-dd HH:mm:ss.SSS"];
    S("fmt1", [f stringFromDate:d]);
    NSDate *back = [f dateFromString:@"2024-02-29 12:34:56.000"];
    D("parse1", [back timeIntervalSince1970]);
    [f setDateFormat:@"EEE MMM d"];
    S("fmt2", [f stringFromDate:d]);
    [f setDateFormat:@"yyyy-MM-dd"];
    S("parseRound", [f stringFromDate:[f dateFromString:@"2024-02-29"]]);
    [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:-18000]];
    [f setDateFormat:@"HH:mm Z"];
    S("fmtOffset", [f stringFromDate:d]);
    [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    [f setDateFormat:@"hh a"];
    S("amMid", [f stringFromDate:[NSDate dateWithTimeIntervalSince1970:1709164800]]);
    S("amNoon", [f stringFromDate:[NSDate dateWithTimeIntervalSince1970:1709208000]]);
    S("amPM", [f stringFromDate:d]);
    [f setDateFormat:@"EEEE"];
    S("weekday", [f stringFromDate:d]);
    [f setDateFormat:@"QQQ"];
    S("quarter", [f stringFromDate:d]);
    [f setDateFormat:@"w"];
    S("week", [f stringFromDate:d]);
    [f setDateFormat:@"D"];
    S("dayOfYear", [f stringFromDate:d]);
    [f setDateFormat:@"yy"];
    S("yy", [f stringFromDate:d]);
    [f setDateFormat:@"yyyy-MM-dd"];
    B("parseBad", [f dateFromString:@"2024-02-30"] != nil);
    [f setLenient:YES];
    S("parseLenient", [f stringFromDate:[f dateFromString:@"2024-02-30"]]);
    [f setLenient:NO];
    B("parseGarbage", [f dateFromString:@"garbage"] == nil);
    S("nilDate", [f stringFromDate:nil]);
    NSDateFormatter *g = [[[NSDateFormatter alloc] init] autorelease];
    [g setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease]];
    [g setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    [g setDateStyle:NSDateFormatterMediumStyle];
    [g setTimeStyle:NSDateFormatterShortStyle];
    S("mediumShort", [g stringFromDate:d]);
    [g setDateStyle:NSDateFormatterLongStyle];
    [g setTimeStyle:NSDateFormatterNoStyle];
    S("long", [g stringFromDate:d]);
    [g setDateStyle:NSDateFormatterShortStyle];
    S("short", [g stringFromDate:d]);
    [g setDateStyle:NSDateFormatterFullStyle];
    S("full", [g stringFromDate:d]);
    I("dateStyle", [g dateStyle]);
    I("timeStyle", [g timeStyle]);
    S("formatProp", [f dateFormat]);
}

/* ---------- NSPropertyListSerialization ---------- */
static void c_plist1(void) {
    NSDictionary *pl = @{@"str": @"héllo <&>", @"int": @42, @"dbl": @1.5, @"yes": @YES,
                         @"date": [NSDate dateWithTimeIntervalSince1970:1709210096],
                         @"data": [NSData dataWithBytes:"ab" length:2],
                         @"arr": @[@"a", @2], @"dict": @{@"k": @"v"}};
    NSError *e = nil;
    NSData *xml = [NSPropertyListSerialization dataWithPropertyList:pl format:NSPropertyListXMLFormat_v1_0 options:0 error:&e];
    errLine("xmlErr", e); e = nil;
    B("xmlNonNil", xml != nil);
    S("xmlHead", [[[NSString alloc] initWithData:[xml subdataWithRange:NSMakeRange(0, 5)] encoding:NSUTF8StringEncoding] autorelease]);
    B("xmlValid", [NSPropertyListSerialization propertyList:pl isValidForFormat:NSPropertyListXMLFormat_v1_0]);
    NSPropertyListFormat fmt = 0;
    id back = [NSPropertyListSerialization propertyListWithData:xml options:0 format:&fmt error:&e];
    errLine("xmlReadErr", e); e = nil;
    printf("xmlFmt=%ld xmlEq=%d\n", (long)fmt, [sortedDesc(back) isEqualToString:sortedDesc(pl)]);
    S("xmlDesc", sortedDesc(back));
    id mut = [NSPropertyListSerialization propertyListWithData:xml options:NSPropertyListMutableContainers format:NULL error:NULL];
    B("mutTop", [mut isKindOfClass:[NSMutableDictionary class]]);
    B("mutArr", [[mut objectForKey:@"arr"] isKindOfClass:[NSMutableArray class]]);
    B("mutStr", [[mut objectForKey:@"str"] isKindOfClass:[NSMutableString class]]);
    id mutLeaf = [NSPropertyListSerialization propertyListWithData:xml options:NSPropertyListMutableContainersAndLeaves format:NULL error:NULL];
    B("mutLeafStr", [[mutLeaf objectForKey:@"str"] isKindOfClass:[NSMutableString class]]);
    B("mutLeafData", [[mutLeaf objectForKey:@"data"] isKindOfClass:[NSMutableData class]]);
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:pl format:NSPropertyListBinaryFormat_v1_0 options:0 error:&e];
    errLine("binErr", e); e = nil;
    B("binMagic", [[[[NSString alloc] initWithData:[bin subdataWithRange:NSMakeRange(0,8)] encoding:NSASCIIStringEncoding] autorelease] isEqualToString:@"bplist00"]);
    id bback = [NSPropertyListSerialization propertyListWithData:bin options:0 format:&fmt error:&e];
    errLine("binReadErr", e); e = nil;
    printf("binFmt=%ld binEq=%d\n", (long)fmt, [sortedDesc(bback) isEqualToString:sortedDesc(pl)]);
    NSData *junk = [@"junk" dataUsingEncoding:NSUTF8StringEncoding];
    id bad = [NSPropertyListSerialization propertyListWithData:junk options:0 format:NULL error:&e];
    printf("badNil=%d ", bad == nil); errLine("badErr", e); e = nil;
    B("emptyNil", [NSPropertyListSerialization propertyListWithData:[NSData data] options:0 format:NULL error:&e] == nil);
    errLine("emptyErr", e); e = nil;
    NSData *os = [NSPropertyListSerialization dataWithPropertyList:pl format:NSPropertyListOpenStepFormat options:0 error:&e];
    printf("openStepNil=%d ", os == nil); errLine("osErr", e); e = nil;
    B("nullXML", [NSPropertyListSerialization propertyList:@{@"n": [NSNull null]} isValidForFormat:NSPropertyListXMLFormat_v1_0]);
    B("nullBin", [NSPropertyListSerialization propertyList:@{@"n": [NSNull null]} isValidForFormat:NSPropertyListBinaryFormat_v1_0]);
    NSData *frag = [@"hi" dataUsingEncoding:NSUTF8StringEncoding];
    id fr = [NSPropertyListSerialization propertyListWithData:frag options:0 format:NULL error:&e];
    printf("fragNil=%d ", fr == nil); errLine("fragErr", e); e = nil;
    NSData *bare = [@"<string>hi</string>" dataUsingEncoding:NSUTF8StringEncoding];
    id br = [NSPropertyListSerialization propertyListWithData:bare options:0 format:NULL error:&e];
    printf("bareNil=%d bare=[%s] ", br == nil, br ? [[br description] UTF8String] : ""); errLine("bareErr", e); e = nil;
    B("strValidXML", [NSPropertyListSerialization propertyList:@"s" isValidForFormat:NSPropertyListXMLFormat_v1_0]);
    B("numValidBin", [NSPropertyListSerialization propertyList:@1 isValidForFormat:NSPropertyListBinaryFormat_v1_0]);
    B("objInvalid", [NSPropertyListSerialization propertyList:[[[NSObject alloc] init] autorelease] isValidForFormat:NSPropertyListXMLFormat_v1_0]);
}

/* ---------- NSKeyedArchiver / NSCoder primitives ---------- */
@interface F163Box : NSObject <NSCoding> {
@public
    int _iv;
    double _dv;
    BOOL _bv;
    NSString *_sv;
    NSData *_dat;
    NSArray *_arr;
    F163Box *_other;
}
@end
@implementation F163Box
- (void)encodeWithCoder:(NSCoder *)c {
    [c encodeInt:_iv forKey:@"iv"];
    [c encodeInt32:123456 forKey:@"i32"];
    [c encodeInt64:9007199254740993LL forKey:@"i64"];
    [c encodeInteger:-7 forKey:@"intg"];
    [c encodeDouble:_dv forKey:@"dv"];
    [c encodeFloat:1.25f forKey:@"fv"];
    [c encodeBool:_bv forKey:@"bv"];
    [c encodeObject:_sv forKey:@"sv"];
    [c encodeObject:_dat forKey:@"dat"];
    [c encodeObject:_arr forKey:@"arr"];
    [c encodeObject:_other forKey:@"other"];
    [c encodePoint:NSMakePoint(1.5, -2.5) forKey:@"pt"];
    [c encodeRect:NSMakeRect(1, 2, 3, 4) forKey:@"rc"];
    [c encodeSize:NSMakeSize(5.5, 6.5) forKey:@"sz"];
    static const uint8_t by[3] = {1, 2, 255};
    [c encodeBytes:by length:3 forKey:@"by"];
}
- (id)initWithCoder:(NSCoder *)c {
    if ((self = [super init])) {
        _iv = [c decodeIntForKey:@"iv"];
        int i32 = [c decodeInt32ForKey:@"i32"];
        long long i64 = [c decodeInt64ForKey:@"i64"];
        NSInteger intg = [c decodeIntegerForKey:@"intg"];
        _dv = [c decodeDoubleForKey:@"dv"];
        float fv = [c decodeFloatForKey:@"fv"];
        _bv = [c decodeBoolForKey:@"bv"];
        _sv = [[c decodeObjectForKey:@"sv"] retain];
        _dat = [[c decodeObjectForKey:@"dat"] retain];
        _arr = [[c decodeObjectForKey:@"arr"] retain];
        _other = [[c decodeObjectForKey:@"other"] retain];
        NSPoint pt = [c decodePointForKey:@"pt"];
        NSRect rc = [c decodeRectForKey:@"rc"];
        NSSize sz = [c decodeSizeForKey:@"sz"];
        NSUInteger len = 0;
        const uint8_t *p = [c decodeBytesForKey:@"by" returnedLength:&len];
        printf("boxPrim i32=%d i64=%lld intg=%ld fv=%g pt=%g,%g rc=%g,%g,%g,%g sz=%g,%g bytes=%lu:%02x%02x%02x\n",
               i32, i64, (long)intg, fv, pt.x, pt.y, rc.origin.x, rc.origin.y, rc.size.width, rc.size.height,
               sz.width, sz.height, (unsigned long)len, len > 0 ? p[0] : 0, len > 1 ? p[1] : 0, len > 2 ? p[2] : 0);
    }
    return self;
}
@end

static void c_karch1(void) {
    F163Box *o = [[[F163Box alloc] init] autorelease];
    o->_iv = 9;
    F163Box *b = [[[F163Box alloc] init] autorelease];
    b->_iv = -5; b->_dv = 3.25; b->_bv = YES; b->_sv = @"hé"; b->_dat = [NSData dataWithBytes:"ab" length:2];
    b->_arr = @[o, o];
    b->_other = o;
    NSData *arc = [NSKeyedArchiver archivedDataWithRootObject:b];
    B("arcNonNil", arc != nil);
    B("arcMagic", [[[[NSString alloc] initWithData:[arc subdataWithRange:NSMakeRange(0,8)] encoding:NSASCIIStringEncoding] autorelease] isEqualToString:@"bplist00"]);
    F163Box *ub = [NSKeyedUnarchiver unarchiveObjectWithData:arc];
    printf("ub iv=%d dv=%.17g bv=%d sv=[%s] dat=[%s] arrCount=%lu otherIv=%d shared=%d otherShared=%d\n",
           ub->_iv, ub->_dv, ub->_bv, [ub->_sv UTF8String], [[ub->_dat description] UTF8String],
           (unsigned long)[ub->_arr count], ub->_other->_iv,
           [ub->_arr objectAtIndex:0] == [ub->_arr objectAtIndex:1],
           ub->_other == [ub->_arr objectAtIndex:0]);
    NSArray *mix = @[@"s", @42, @1.5, [NSData dataWithBytes:"xy" length:2],
                     [NSDate dateWithTimeIntervalSince1970:0], [NSNull null], @{@"k": @[@1, @2]}];
    NSData *a2 = [NSKeyedArchiver archivedDataWithRootObject:mix];
    id u2 = [NSKeyedUnarchiver unarchiveObjectWithData:a2];
    S("mixDesc", sortedDesc(u2));
    g_tmp = tmpDir(@"F163-karch1");
    NSString *path = [g_tmp stringByAppendingPathComponent:@"a.plist"];
    B("archiveFile", [NSKeyedArchiver archiveRootObject:mix toFile:path]);
    B("fileExists", [[NSFileManager defaultManager] fileExistsAtPath:path]);
    S("fileDesc", sortedDesc([NSKeyedUnarchiver unarchiveObjectWithFile:path]));
    @try {
        id g = [NSKeyedUnarchiver unarchiveObjectWithData:[@"junk" dataUsingEncoding:NSUTF8StringEncoding]];
        printf("garbage=%s\n", g ? "obj" : "nil");
    } @catch (NSException *e) { printf("garbage=EXC:%s\n", [[e name] UTF8String]); }
    NSError *e = nil;
    NSData *sec = [NSKeyedArchiver archivedDataWithRootObject:mix requiringSecureCoding:YES error:&e];
    printf("secureNonNil=%d ", sec != nil); errLine("secureErr", e); e = nil;
    if (sec) {
        id su = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSArray class] fromData:sec error:&e];
        S("secureDesc", sortedDesc(su)); errLine("secureUnErr", e); e = nil;
    }
    NSData *seq = [NSArchiver archivedDataWithRootObject:mix];
    S("seqDesc", sortedDesc([NSUnarchiver unarchiveObjectWithData:seq]));
    printf("seqLenPos=%d\n", [seq length] > 0);
}

/* ---------- NSBundle ---------- */
static void c_bundle1(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    g_tmp = tmpDir(@"F163-bundle1");
    NSString *bpath = [g_tmp stringByAppendingPathComponent:@"F163.bundle"];
    NSString *contents = [bpath stringByAppendingPathComponent:@"Contents"];
    [fm createDirectoryAtPath:[contents stringByAppendingPathComponent:@"MacOS"] withIntermediateDirectories:YES attributes:nil error:NULL];
    [fm createDirectoryAtPath:[contents stringByAppendingPathComponent:@"Resources/en.lproj"] withIntermediateDirectories:YES attributes:nil error:NULL];
    NSDictionary *info = @{@"CFBundleIdentifier": @"com.example.F163", @"CFBundleExecutable": @"F163tool", @"CFBundleName": @"F163"};
    [[NSPropertyListSerialization dataWithPropertyList:info format:NSPropertyListXMLFormat_v1_0 options:0 error:NULL] writeToFile:[contents stringByAppendingPathComponent:@"Info.plist"] atomically:YES];
    [@"tool" writeToFile:[contents stringByAppendingPathComponent:@"MacOS/F163tool"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"data" writeToFile:[contents stringByAppendingPathComponent:@"Resources/data.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"other" writeToFile:[contents stringByAppendingPathComponent:@"Resources/other.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"\"hello\" = \"HELLO\";\n\"only\" = \"ONLY\";\n" writeToFile:[contents stringByAppendingPathComponent:@"Resources/en.lproj/Localizable.strings"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"\"k\" = \"V\";\n" writeToFile:[contents stringByAppendingPathComponent:@"Resources/en.lproj/Other.strings"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSBundle *b = [NSBundle bundleWithPath:bpath];
    B("nonNil", b != nil);
    S("ident", [b bundleIdentifier]);
    S("resNorm", norm([b resourcePath]));
    S("exeNorm", norm([b executablePath]));
    S("infoName", [[b objectForInfoDictionaryKey:@"CFBundleName"] description]);
    S("resDataNorm", norm([b pathForResource:@"data" ofType:@"txt"]));
    B("resMissing", [b pathForResource:@"nope" ofType:@"txt"] == nil);
    NSArray *all = [[b pathsForResourcesOfType:@"txt" inDirectory:nil] valueForKey:@"lastPathComponent"];
    S("allTxt", [[all sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
    S("locHello", [b localizedStringForKey:@"hello" value:@"def" table:nil]);
    S("locOnly", [b localizedStringForKey:@"only" value:@"def" table:nil]);
    S("locMissing", [b localizedStringForKey:@"missing" value:@"def" table:nil]);
    S("locOther", [b localizedStringForKey:@"k" value:@"def" table:@"Other"]);
    S("locTableMissing", [b localizedStringForKey:@"k" value:@"def" table:@"Nope"]);
    B("infoKeys", [[[b infoDictionary] allKeys] containsObject:@"CFBundleIdentifier"]);
    S("bundlePathNorm", norm([b bundlePath]));
    B("loaded", [b isLoaded]);
    B("exeExists", [fm fileExistsAtPath:[b executablePath]]);
    NSBundle *fb = [NSBundle bundleForClass:[NSString class]];
    S("clsLast", [[fb bundlePath] lastPathComponent]);
    S("clsIdent", [fb bundleIdentifier]);
    NSBundle *mb = [NSBundle mainBundle];
    B("mainNonNil", mb != nil);
    B("mainIdentNil", [mb bundleIdentifier] == nil);
    B("mainExeIsArgv0", [[mb executablePath] isEqualToString:[[[NSProcessInfo processInfo] arguments] objectAtIndex:0]]);
    B("nilBundle", [NSBundle bundleWithPath:[g_tmp stringByAppendingPathComponent:@"nope"]] == nil);
}

/* ---------- NSLock / NSOperationQueue ---------- */
static void c_lock1(void) {
    NSLock *l = [[[NSLock alloc] init] autorelease];
    S("lockNameNil", [l name]);
    [l setName:@"mylock"];
    S("lockName", [l name]);
    B("tryFresh", [l tryLock]);
    B("tryHeldSameThread", [l tryLock]);
    [l unlock];
    B("tryAfter", [l tryLock]);
    [l unlock];
    B("lockBeforePast", [l lockBeforeDate:[NSDate dateWithTimeIntervalSince1970:0]]);
    [l unlock];
    [l lock];
    B("lockBeforeHeldPast", [l lockBeforeDate:[NSDate dateWithTimeIntervalSince1970:0]]);
    [l unlock];
    NSRecursiveLock *rl = [[[NSRecursiveLock alloc] init] autorelease];
    [rl lock]; [rl lock];
    B("recTry", [rl tryLock]);
    [rl unlock]; [rl unlock]; [rl unlock];
    B("recAfter", [rl tryLock]); [rl unlock];
    NSCondition *cond = [[[NSCondition alloc] init] autorelease];
    [cond lock];
    B("condWaitPast", [cond waitUntilDate:[NSDate dateWithTimeIntervalSince1970:0]]);
    [cond signal];
    [cond broadcast];
    [cond unlock];
    NSConditionLock *cl = [[[NSConditionLock alloc] initWithCondition:3] autorelease];
    I("clCond", [cl condition]);
    B("clTryMatch", [cl tryLockWhenCondition:3]);
    B("clTryMismatch", [cl tryLockWhenCondition:4]);
    [cl unlockWithCondition:5];
    I("clCond5", [cl condition]);
    B("clTry5", [cl tryLockWhenCondition:5]);
    [cl unlock];
    NSOperationQueue *q = [[[NSOperationQueue alloc] init] autorelease];
    [q setMaxConcurrentOperationCount:1];
    NSMutableArray *order = [NSMutableArray array];
    NSLock *guard = [[[NSLock alloc] init] autorelease];
    NSBlockOperation *op1 = [NSBlockOperation blockOperationWithBlock:^{ [guard lock]; [order addObject:@"a"]; [guard unlock]; }];
    NSBlockOperation *op2 = [NSBlockOperation blockOperationWithBlock:^{ [guard lock]; [order addObject:@"b"]; [guard unlock]; }];
    [op2 addDependency:op1];
    [q addOperation:op2];
    [q addOperation:op1];
    [q waitUntilAllOperationsAreFinished];
    S("order", [order componentsJoinedByString:@""]);
    U("countAfter", [q operationCount]);
    B("op1Finished", [op1 isFinished]);
    B("op1Cancelled", [op1 isCancelled]);
    [q setSuspended:YES];
    B("suspended", [q isSuspended]);
    [q setSuspended:NO];
    B("max1", [q maxConcurrentOperationCount] == 1);
    NSMutableArray *order2 = [NSMutableArray array];
    [q addOperations:@[[NSBlockOperation blockOperationWithBlock:^{ [guard lock]; [order2 addObject:@"x"]; [guard unlock]; }]] waitUntilFinished:YES];
    S("order2", [order2 componentsJoinedByString:@""]);
    S("qName", [q name]);
    B("mainQueue", [NSOperationQueue mainQueue] != nil);
    NSOperationQueue *q2 = [[[NSOperationQueue alloc] init] autorelease];
    [q2 setMaxConcurrentOperationCount:2];
    B("max2", [q2 maxConcurrentOperationCount] == 2);
    NSOperation *inv = [[[NSInvocationOperation alloc] initWithTarget:[NSMutableArray class] selector:@selector(array) object:nil] autorelease];
    [q2 addOperation:inv];
    [q2 waitUntilAllOperationsAreFinished];
    B("invFinished", [inv isFinished]);
    NSOperation *blk = [[[NSBlockOperation alloc] init] autorelease];
    B("notStarted", ![blk isFinished] && ![blk isExecuting]);
    [blk cancel];
    B("cancelled", [blk isCancelled]);
}

/* ---------- NSValue / NSNull ---------- */
static void c_value1(void) {
    NSRange r = NSMakeRange(3, 7);
    NSValue *vr = [NSValue valueWithRange:r];
    NSRange out; [vr getValue:&out];
    R("rangeOut", out);
    S("rangeType", [NSString stringWithUTF8String:[vr objCType]]);
    P("rangeDesc", vr);
    B("rangeEq", [vr isEqualToValue:[NSValue valueWithRange:NSMakeRange(3,7)]]);
    B("rangeNeq", [vr isEqualToValue:[NSValue valueWithRange:NSMakeRange(3,8)]]);
    NSPoint pt = NSMakePoint(1.5, -2.25);
    NSValue *vp = [NSValue valueWithPoint:pt];
    NSPoint po; [vp getValue:&po];
    printf("pointOut=%g,%g type=%s desc=%s\n", po.x, po.y, [vp objCType], [[vp description] UTF8String]);
    NSSize sz = NSMakeSize(3.5, 4.5);
    NSValue *vs = [NSValue valueWithSize:sz];
    NSSize so; [vs getValue:&so];
    printf("sizeOut=%g,%g type=%s\n", so.width, so.height, [vs objCType]);
    NSRect rc = NSMakeRect(1, 2, 3, 4);
    NSValue *vrc = [NSValue valueWithRect:rc];
    NSRect ro; [vrc getValue:&ro];
    printf("rectOut=%g,%g,%g,%g type=%s\n", ro.origin.x, ro.origin.y, ro.size.width, ro.size.height, [vrc objCType]);
    static int anchor = 7;
    NSValue *vptr = [NSValue valueWithPointer:&anchor];
    B("ptrEq", [vptr pointerValue] == &anchor);
    B("ptrNull", [[NSValue valueWithPointer:NULL] pointerValue] == NULL);
    NSObject *obj = [[[NSObject alloc] init] autorelease];
    NSValue *vnr = [NSValue valueWithNonretainedObject:obj];
    B("nonretained", [vnr nonretainedObjectValue] == obj);
    struct Pair { int a; double b; };
    struct Pair pair = {5, 2.5};
    NSValue *vpair = [NSValue valueWithBytes:&pair objCType:@encode(struct Pair)];
    struct Pair pout; [vpair getValue:&pout];
    printf("pairOut=%d,%g type=%s\n", pout.a, pout.b, [vpair objCType]);
    B("pairEq", [vpair isEqualToValue:[NSValue valueWithBytes:&pair objCType:@encode(struct Pair)]]);
    NSNull *n1 = [NSNull null];
    NSNull *n2 = [NSNull null];
    B("nullSame", n1 == n2);
    P("nullDesc", n1);
    B("nullEq", [n1 isEqual:n2]);
    B("nullIsNull", [n1 isKindOfClass:[NSNull class]]);
    B("nullNotValue", [n1 isEqual:[NSValue valueWithPointer:NULL]]);
    S("arrayDesc", [[@[@"a", n1, @1] description] stringByReplacingOccurrencesOfString:@"\n" withString:@""]);
    B("nullHashStable", [n1 hash] == [n2 hash]);
}

const Case cases[] = {
    {"fh1", c_fh1}, {"data1", c_data1}, {"str6", c_str6}, {"num6", c_num6},
    {"dec6", c_dec6}, {"date6", c_date6}, {"dfmt1", c_dfmt1}, {"plist1", c_plist1},
    {"karch1", c_karch1}, {"bundle1", c_bundle1}, {"lock1", c_lock1}, {"value1", c_value1},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    const char *caseName = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--case") == 0 && i + 1 < argc) caseName = argv[++i];
        else if (strcmp(argv[i], "-AppleLocale") == 0 && i + 1 < argc) g_locale = argv[++i];
    }
    setenv("TZ", "GMT", 1);
    tzset();
    setvbuf(stdout, NULL, _IONBF, 0);
    if (caseName) { case_body(caseName); return 0; }
    for (int i = 0; cases[i].name; i++) run_case(argv[0], cases[i].name);
    return 0;
}
