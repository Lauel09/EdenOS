/* SPDX-License-Identifier: MPL-2.0
 * HB-P8-FND-2a-serialization-gate.m
 *
 * Host-clean differential parity probe for P8-FND-2a:
 *   1. NSSecureCoding pre-instantiation allowlist & NSDecodingFailurePolicy
 *   2. NSPropertyListSerialization -> CFPropertyList (XML, binary, OpenStep)
 *   3. NSJSONSerialization (locale-independent strtod_l, int64/uint64,
 *      round-trip doubles, JSON5, AllowFragments, SortedKeys, WithoutEscapingSlashes)
 *
 * Emits deterministic `CHECK <key>: <val>` lines for tools/tests/diff-oracle.sh.
 */

#import <Foundation/Foundation.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int gChecks = 0;
static int gFails = 0;

static void emit_check(const char *key, const char *val) {
    gChecks++;
    printf("CHECK %s: %s\n", key, val);
}

static void assert_cond(const char *key, int ok) {
    if (!ok) {
        gFails++;
    }
    emit_check(key, ok ? "ok" : "FAIL");
}

/* --- Test classes for NSSecureCoding --- */

@interface P8GoodRecord : NSObject <NSSecureCoding>
@property (nonatomic, copy) NSString *label;
@property (nonatomic, retain) NSNumber *num;
@property (nonatomic, copy) NSArray *tags;
@end

@implementation P8GoodRecord
+ (BOOL)supportsSecureCoding {
    return YES;
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:self.label forKey:@"label"];
    [coder encodeObject:self.num forKey:@"num"];
    [coder encodeObject:self.tags forKey:@"tags"];
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        self.label = [coder decodeObjectOfClass:[NSString class] forKey:@"label"];
        self.num = [coder decodeObjectOfClass:[NSNumber class] forKey:@"num"];
        NSSet *tagClasses = [NSSet setWithObjects:[NSArray class], [NSString class], nil];
        self.tags = [coder decodeObjectOfClasses:tagClasses forKey:@"tags"];
    }
    return self;
}
@end

static int gEvilAllocCount = 0;
static int gEvilInitCount = 0;

@interface P8EvilSecureRecord : NSObject <NSSecureCoding>
@property (nonatomic, assign) int payload;
@end

@implementation P8EvilSecureRecord
+ (BOOL)supportsSecureCoding {
    return YES;
}
+ (instancetype)allocWithZone:(struct _NSZone *)zone {
    gEvilAllocCount++;
    return [super allocWithZone:zone];
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInt:self.payload forKey:@"payload"];
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    gEvilInitCount++;
    self = [super init];
    if (self != nil) {
        self.payload = [coder decodeIntForKey:@"payload"];
    }
    return self;
}
@end

static int gInsecureAllocCount = 0;

@interface P8InsecureRecord : NSObject <NSCoding>
@property (nonatomic, assign) int val;
@end

@implementation P8InsecureRecord
+ (instancetype)allocWithZone:(struct _NSZone *)zone {
    gInsecureAllocCount++;
    return [super allocWithZone:zone];
}
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInt:self.val forKey:@"val"];
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        self.val = [coder decodeIntForKey:@"val"];
    }
    return self;
}
@end

/* --- 1. NSSecureCoding & NSDecodingFailurePolicy --- */
static void test_secure_coding(void) {
    char buf[256];
    NSError *err = nil;

    P8GoodRecord *good = [[P8GoodRecord alloc] init];
    good.label = @"eden-secure";
    good.num = @42;
    good.tags = @[ @"alpha", @"beta" ];

    NSData *goodData = [NSKeyedArchiver archivedDataWithRootObject:good
                                             requiringSecureCoding:YES
                                                             error:&err];
    assert_cond("sec_arch_good", goodData != nil && err == nil);

    NSSet *goodClasses = [NSSet setWithObjects:[P8GoodRecord class], [NSString class],
                                               [NSNumber class], [NSArray class], nil];
    err = nil;
    P8GoodRecord *decGood = [NSKeyedUnarchiver unarchivedObjectOfClasses:goodClasses
                                                                fromData:goodData
                                                                   error:&err];
    int goodMatch = (decGood != nil && err == nil &&
                     [decGood.label isEqualToString:@"eden-secure"] &&
                     [decGood.num integerValue] == 42 &&
                     [decGood.tags count] == 2 &&
                     [decGood.tags[0] isEqualToString:@"alpha"] &&
                     [decGood.tags[1] isEqualToString:@"beta"]);
    assert_cond("sec_unarch_good", goodMatch);

    /* Non-NSSecureCoding class rejected by archiver when requiringSecureCoding:YES */
    P8InsecureRecord *insec = [[P8InsecureRecord alloc] init];
    insec.val = 99;
    err = nil;
    NSData *insecFail = [NSKeyedArchiver archivedDataWithRootObject:insec
                                              requiringSecureCoding:YES
                                                              error:&err];
    snprintf(buf, sizeof(buf), "nil=%d domain=%s code=%ld",
             insecFail == nil,
             err ? [[err domain] UTF8String] : "nil",
             (long)(err ? [err code] : 0));
    emit_check("sec_arch_insecure_fail", buf);
    if (!(insecFail == nil && err != nil && [err code] == 4866)) gFails++;

    err = nil;
    NSData *insecData = [NSKeyedArchiver archivedDataWithRootObject:insec
                                              requiringSecureCoding:NO
                                                              error:&err];
    assert_cond("sec_arch_insecure_nosec", insecData != nil);

    /* Archive EvilSecureRecord (conforms to NSSecureCoding, but NOT in allowlist) */
    P8EvilSecureRecord *evil = [[P8EvilSecureRecord alloc] init];
    evil.payload = 666;
    err = nil;
    NSData *evilData = [NSKeyedArchiver archivedDataWithRootObject:evil
                                             requiringSecureCoding:YES
                                                             error:&err];
    assert_cond("sec_arch_evil", evilData != nil);

    /* Pre-instantiation rejection via +unarchivedObjectOfClass:fromData:error: */
    gEvilAllocCount = 0;
    gEvilInitCount = 0;
    err = nil;
    id decEvil = [NSKeyedUnarchiver unarchivedObjectOfClass:[P8GoodRecord class]
                                                   fromData:evilData
                                                      error:&err];
    snprintf(buf, sizeof(buf), "nil=%d allocs=%d inits=%d domain=%s code=%ld",
             decEvil == nil, gEvilAllocCount, gEvilInitCount,
             err ? [[err domain] UTF8String] : "nil",
             (long)(err ? [err code] : 0));
    emit_check("sec_unarch_evil_prealloc", buf);
    if (!(decEvil == nil && gEvilAllocCount == 0 && gEvilInitCount == 0 &&
          err != nil && [err code] == 4864)) gFails++;

    /* Nested disallowed object inside NSArray must ALSO be rejected pre-alloc */
    NSArray *mixedArr = @[ good, evil ];
    err = nil;
    NSData *mixedData = [NSKeyedArchiver archivedDataWithRootObject:mixedArr
                                              requiringSecureCoding:YES
                                                              error:&err];
    gEvilAllocCount = 0;
    gEvilInitCount = 0;
    err = nil;
    id decMixed = [NSKeyedUnarchiver unarchivedObjectOfClasses:goodClasses
                                                      fromData:mixedData
                                                         error:&err];
    snprintf(buf, sizeof(buf), "nil=%d allocs=%d inits=%d code=%ld",
             decMixed == nil, gEvilAllocCount, gEvilInitCount,
             (long)(err ? [err code] : 0));
    emit_check("sec_unarch_nested_prealloc", buf);
    if (!(decMixed == nil && gEvilAllocCount == 0 && gEvilInitCount == 0 &&
          err != nil && [err code] == 4864)) gFails++;

    /* NSDecodingFailurePolicyRaiseException vs NSDecodingFailurePolicySetErrorAndReturn */
    gEvilAllocCount = 0;
    gEvilInitCount = 0;
    err = nil;
    NSKeyedUnarchiver *uRaise = [[NSKeyedUnarchiver alloc] initForReadingFromData:evilData error:&err];
    uRaise.decodingFailurePolicy = NSDecodingFailurePolicyRaiseException;
    NSString *excName = @"NONE";
    @try {
        (void)[uRaise decodeObjectOfClass:[P8GoodRecord class] forKey:NSKeyedArchiveRootObjectKey];
    } @catch (NSException *e) {
        excName = [e name];
    }
    snprintf(buf, sizeof(buf), "exc=%s allocs=%d errNil=%d",
             [excName UTF8String], gEvilAllocCount, [uRaise error] == nil);
    emit_check("sec_policy_raise", buf);
    if (!([excName isEqualToString:@"NSInvalidUnarchiveOperationException"] &&
          gEvilAllocCount == 0 && [uRaise error] == nil)) gFails++;

    gEvilAllocCount = 0;
    gEvilInitCount = 0;
    err = nil;
    NSKeyedUnarchiver *uSetErr = [[NSKeyedUnarchiver alloc] initForReadingFromData:evilData error:&err];
    id rSetErr = [uSetErr decodeObjectOfClass:[P8GoodRecord class] forKey:NSKeyedArchiveRootObjectKey];
    snprintf(buf, sizeof(buf), "nil=%d allocs=%d code=%ld",
             rSetErr == nil, gEvilAllocCount,
             (long)([uSetErr error] ? [[uSetErr error] code] : 0));
    emit_check("sec_policy_seterr", buf);
    if (!(rSetErr == nil && gEvilAllocCount == 0 &&
          [uSetErr error] != nil && [[uSetErr error] code] == 4864)) gFails++;

    /* Disabling requiresSecureCoding after enabling must raise */
    NSString *disableExc = @"NONE";
    @try {
        [uSetErr setRequiresSecureCoding:NO];
    } @catch (NSException *e) {
        disableExc = [e name];
    }
    emit_check("sec_disable_raises", [disableExc UTF8String]);
    if (![disableExc isEqualToString:@"NSInvalidUnarchiveOperationException"]) gFails++;

    /* Non-NSSecureCoding class rejected pre-alloc even when explicitly in allowlist */
    gInsecureAllocCount = 0;
    err = nil;
    id decInsec = [NSKeyedUnarchiver unarchivedObjectOfClass:[P8InsecureRecord class]
                                                    fromData:insecData
                                                       error:&err];
    snprintf(buf, sizeof(buf), "nil=%d allocs=%d code=%ld",
             decInsec == nil, gInsecureAllocCount, (long)(err ? [err code] : 0));
    emit_check("sec_unarch_insecure_rejected", buf);
    if (!(decInsec == nil && gInsecureAllocCount == 0 &&
          err != nil && [err code] == 4864)) gFails++;

    /* failWithError: records error under SetErrorAndReturn and blocks further decodes */
    err = nil;
    NSKeyedUnarchiver *uFail = [[NSKeyedUnarchiver alloc] initForReadingFromData:goodData error:&err];
    [uFail failWithError:[NSError errorWithDomain:NSCocoaErrorDomain code:4865 userInfo:nil]];
    long recordedCode = [uFail error] ? (long)[[uFail error] code] : 0;
    id afterFail = [uFail decodeObjectOfClasses:goodClasses forKey:NSKeyedArchiveRootObjectKey];
    snprintf(buf, sizeof(buf), "code=%ld afterNil=%d", recordedCode, afterFail == nil);
    emit_check("sec_fail_with_error_sticky", buf);
    if (!(recordedCode == 4865 && afterFail == nil)) gFails++;
}

/* --- 2. NSPropertyListSerialization -> CFPropertyList --- */
static void test_property_list(void) {
    char buf[256];
    NSError *err = nil;

    const unsigned char rawBytes[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
    NSData *binPayload = [NSData dataWithBytes:rawBytes length:4];
    NSDate *fixedDate = [NSDate dateWithTimeIntervalSinceReferenceDate:700000000.0];
    NSDictionary *src = @{
        @"str" : @"hello-eden",
        @"i64min" : [NSNumber numberWithLongLong:INT64_MIN],
        @"u64max" : [NSNumber numberWithUnsignedLongLong:UINT64_MAX],
        @"dbl" : @3.25,
        @"flagT" : @YES,
        @"flagF" : @NO,
        @"bytes" : binPayload,
        @"date" : fixedDate,
        @"arr" : @[ @"one", @2 ]
    };

    /* XML round-trip */
    NSData *xmlData = [NSPropertyListSerialization dataWithPropertyList:src
                                                                 format:NSPropertyListXMLFormat_v1_0
                                                                options:0
                                                                  error:&err];
    int xmlMagic = (xmlData != nil && [xmlData length] > 5 &&
                    memcmp([xmlData bytes], "<?xml", 5) == 0);
    NSPropertyListFormat xmlFmt = 0;
    err = nil;
    NSDictionary *xmlOut = [NSPropertyListSerialization propertyListWithData:xmlData
                                                                     options:NSPropertyListImmutable
                                                                      format:&xmlFmt
                                                                       error:&err];
    int xmlOk = (xmlMagic && xmlOut != nil && xmlFmt == NSPropertyListXMLFormat_v1_0 &&
                 [xmlOut[@"str"] isEqualToString:@"hello-eden"] &&
                 [xmlOut[@"i64min"] longLongValue] == INT64_MIN &&
                 [xmlOut[@"dbl"] doubleValue] == 3.25 &&
                 [xmlOut[@"flagT"] boolValue] == YES &&
                 [xmlOut[@"flagF"] boolValue] == NO &&
                 [xmlOut[@"bytes"] isEqualToData:binPayload] &&
                 fabs([xmlOut[@"date"] timeIntervalSinceReferenceDate] - 700000000.0) < 1.0 &&
                 [xmlOut[@"arr"] count] == 2);
    snprintf(buf, sizeof(buf), "ok=%d fmt=%lu", xmlOk, (unsigned long)xmlFmt);
    emit_check("plist_xml_roundtrip", buf);
    if (!xmlOk) gFails++;

    /* Binary (bplist00) round-trip + UINT64_MAX + INT64_MIN */
    err = nil;
    NSData *binData = [NSPropertyListSerialization dataWithPropertyList:src
                                                                 format:NSPropertyListBinaryFormat_v1_0
                                                                options:0
                                                                  error:&err];
    int binMagic = (binData != nil && [binData length] > 8 &&
                    memcmp([binData bytes], "bplist00", 8) == 0);
    NSPropertyListFormat binFmt = 0;
    err = nil;
    NSDictionary *binOut = [NSPropertyListSerialization propertyListWithData:binData
                                                                     options:NSPropertyListImmutable
                                                                      format:&binFmt
                                                                       error:&err];
    int binOk = (binMagic && binOut != nil && binFmt == NSPropertyListBinaryFormat_v1_0 &&
                 [binOut[@"str"] isEqualToString:@"hello-eden"] &&
                 [binOut[@"i64min"] longLongValue] == INT64_MIN &&
                 [binOut[@"u64max"] unsignedLongLongValue] == UINT64_MAX &&
                 [binOut[@"dbl"] doubleValue] == 3.25 &&
                 [binOut[@"flagT"] boolValue] == YES &&
                 [binOut[@"flagF"] boolValue] == NO &&
                 [binOut[@"bytes"] isEqualToData:binPayload] &&
                 fabs([binOut[@"date"] timeIntervalSinceReferenceDate] - 700000000.0) < 0.001);
    snprintf(buf, sizeof(buf), "ok=%d fmt=%lu u64=%llu i64=%lld",
             binOk, (unsigned long)binFmt,
             [binOut[@"u64max"] unsignedLongLongValue],
             [binOut[@"i64min"] longLongValue]);
    emit_check("plist_bin_roundtrip", buf);
    if (!binOk) gFails++;

    /* Mutability options on binary plist */
    NSMutableDictionary *binMutC = [NSPropertyListSerialization propertyListWithData:binData
                                                                             options:NSPropertyListMutableContainers
                                                                              format:NULL
                                                                               error:NULL];
    NSMutableDictionary *binMutL = [NSPropertyListSerialization propertyListWithData:binData
                                                                             options:NSPropertyListMutableContainersAndLeaves
                                                                              format:NULL
                                                                               error:NULL];
    [binMutC setObject:@"added" forKey:@"extra"];
    [(NSMutableString *)binMutL[@"str"] appendString:@"!"];
    snprintf(buf, sizeof(buf), "immDict=%d mutCDict=%d mutCAdded=%d mutLAppended=%d",
             [binOut isKindOfClass:[NSMutableDictionary class]],
             [binMutC isKindOfClass:[NSMutableDictionary class]],
             [binMutC[@"extra"] isEqualToString:@"added"],
             [binMutL[@"str"] isEqualToString:@"hello-eden!"]);
    emit_check("plist_bin_mutability", buf);
    if (!([binOut isKindOfClass:[NSMutableDictionary class]] == NO &&
          [binMutC isKindOfClass:[NSMutableDictionary class]] == YES &&
          [binMutC[@"extra"] isEqualToString:@"added"] &&
          [binMutL[@"str"] isEqualToString:@"hello-eden!"])) gFails++;

    /* OpenStep ASCII plist read */
    NSData *osSrc = [@"{ k1 = \"hello\"; k2 = ( \"a\", \"b\" ); k3 = <deadbeef>; }"
        dataUsingEncoding:NSUTF8StringEncoding];
    NSPropertyListFormat osFmt = 0;
    err = nil;
    NSDictionary *osOut = [NSPropertyListSerialization propertyListWithData:osSrc
                                                                    options:NSPropertyListImmutable
                                                                     format:&osFmt
                                                                      error:&err];
    int osOk = (osOut != nil && osFmt == NSPropertyListOpenStepFormat &&
                [osOut[@"k1"] isEqualToString:@"hello"] &&
                [osOut[@"k2"] count] == 2 &&
                [osOut[@"k2"][1] isEqualToString:@"b"] &&
                [osOut[@"k3"] isEqualToData:binPayload]);
    snprintf(buf, sizeof(buf), "ok=%d fmt=%lu", osOk, (unsigned long)osFmt);
    emit_check("plist_openstep_read", buf);
    if (!osOk) gFails++;

    /* OpenStep write returns nil */
    err = nil;
    NSData *osWrite = [NSPropertyListSerialization dataWithPropertyList:@{ @"a" : @"b" }
                                                                 format:NSPropertyListOpenStepFormat
                                                                options:0
                                                                  error:&err];
    assert_cond("plist_openstep_write_nil", osWrite == nil);

    /* Corrupt data populates NSError (3840) */
    err = nil;
    id badPlist = [NSPropertyListSerialization propertyListWithData:[@"<<<not a plist>>>" dataUsingEncoding:NSUTF8StringEncoding]
                                                            options:0
                                                             format:NULL
                                                              error:&err];
    snprintf(buf, sizeof(buf), "nil=%d domain=%s code=%ld",
             badPlist == nil,
             err ? [[err domain] UTF8String] : "nil",
             (long)(err ? [err code] : 0));
    emit_check("plist_corrupt_err", buf);
    if (!(badPlist == nil && err != nil && [err code] == 3840)) gFails++;
}

/* --- 3. NSJSONSerialization --- */
static void test_json(void) {
    char buf[256];
    NSError *err = nil;

    /* Locale-independent float parsing & writing under de_DE.UTF-8 */
    const char *prevLoc = setlocale(LC_NUMERIC, NULL);
    NSString *savedLoc = prevLoc ? [NSString stringWithUTF8String:prevLoc] : @"C";
    setlocale(LC_NUMERIC, "de_DE.UTF-8");

    NSData *deIn = [@"{\"pi\":3.141592653589793,\"neg\":-0.5,\"sci\":1.25e-4}"
        dataUsingEncoding:NSUTF8StringEncoding];
    NSDictionary *deObj = [NSJSONSerialization JSONObjectWithData:deIn options:0 error:&err];
    NSData *deOut = [NSJSONSerialization dataWithJSONObject:@[ @3.14, @0.1 ] options:0 error:&err];
    double dePi = [deObj[@"pi"] doubleValue];
    double deNeg = [deObj[@"neg"] doubleValue];
    double deSci = [deObj[@"sci"] doubleValue];

    setlocale(LC_NUMERIC, [savedLoc UTF8String]);

    int deOk = (deObj != nil && deOut != nil &&
                fabs(dePi - 3.141592653589793) < 1e-15 &&
                deNeg == -0.5 &&
                fabs(deSci - 1.25e-4) < 1e-12);
    snprintf(buf, sizeof(buf), "ok=%d out=%.*s", deOk, (int)[deOut length], (const char *)[deOut bytes]);
    emit_check("json_locale_de", buf);
    if (!deOk) gFails++;

    /* Full-range int64 / uint64 round-trip without precision loss */
    NSArray *intArr = @[
        [NSNumber numberWithUnsignedLongLong:UINT64_MAX],
        [NSNumber numberWithLongLong:INT64_MIN],
        [NSNumber numberWithLongLong:INT64_MAX],
        @0
    ];
    NSData *intData = [NSJSONSerialization dataWithJSONObject:intArr options:0 error:&err];
    NSArray *intBack = [NSJSONSerialization JSONObjectWithData:intData options:0 error:&err];
    unsigned long long uMax = [intBack[0] unsignedLongLongValue];
    long long iMin = [intBack[1] longLongValue];
    long long iMax = [intBack[2] longLongValue];
    snprintf(buf, sizeof(buf), "json=%.*s uMax=%llu iMin=%lld iMax=%lld",
             (int)[intData length], (const char *)[intData bytes], uMax, iMin, iMax);
    emit_check("json_int64_uint64", buf);
    if (!(uMax == UINT64_MAX && iMin == INT64_MIN && iMax == INT64_MAX)) gFails++;

    /* Double round-trip serialization */
    NSArray *fltArr = @[ @(0.1), @(0.3), @(0.1 + 0.2), @(1.23), @(3.141592653589793), @(-0.0) ];
    NSData *fltData = [NSJSONSerialization dataWithJSONObject:fltArr options:0 error:&err];
    NSArray *fltBack = [NSJSONSerialization JSONObjectWithData:fltData options:0 error:&err];
    int fltExact = ([fltBack count] == 6 &&
                    [fltBack[0] doubleValue] == 0.1 &&
                    [fltBack[1] doubleValue] == 0.3 &&
                    [fltBack[2] doubleValue] == (0.1 + 0.2) &&
                    [fltBack[3] doubleValue] == 1.23 &&
                    [fltBack[4] doubleValue] == 3.141592653589793);
    snprintf(buf, sizeof(buf), "exact=%d json=%.*s",
             fltExact, (int)[fltData length], (const char *)[fltData bytes]);
    emit_check("json_float_roundtrip", buf);
    if (!fltExact) gFails++;

    /* JSON5: comments, trailing commas, single-quoted strings, unquoted keys, hex, +num, .5, uint64 */
    const char *j5 =
        "{\n"
        "  // line comment\n"
        "  unquotedKey: 'single-quoted',\n"
        "  /* block comment */\n"
        "  hex: 0x2a,\n"
        "  plus: +5,\n"
        "  leadDot: .5,\n"
        "  bigU64: 18446744073709551615,\n"
        "  arr: [1, 2, 3,],\n"
        "}\n";
    err = nil;
    NSDictionary *j5Obj = [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:j5 length:strlen(j5)]
                                                          options:NSJSONReadingJSON5Allowed
                                                            error:&err];
    int j5Ok = (j5Obj != nil && err == nil &&
                [j5Obj[@"unquotedKey"] isEqualToString:@"single-quoted"] &&
                [j5Obj[@"hex"] integerValue] == 42 &&
                [j5Obj[@"plus"] integerValue] == 5 &&
                [j5Obj[@"leadDot"] doubleValue] == 0.5 &&
                [j5Obj[@"bigU64"] unsignedLongLongValue] == UINT64_MAX &&
                [j5Obj[@"arr"] count] == 3);
    snprintf(buf, sizeof(buf), "ok=%d key=%s hex=%ld u64=%llu",
             j5Ok,
             j5Obj[@"unquotedKey"] ? [j5Obj[@"unquotedKey"] UTF8String] : "nil",
             (long)[j5Obj[@"hex"] integerValue],
             [j5Obj[@"bigU64"] unsignedLongLongValue]);
    emit_check("json5_features", buf);
    if (!j5Ok) gFails++;

    /* AllowFragments */
    NSData *fragStr = [@"\"hello\"" dataUsingEncoding:NSUTF8StringEncoding];
    err = nil;
    id fragFail = [NSJSONSerialization JSONObjectWithData:fragStr options:0 error:&err];
    long fragErrCode = err ? [err code] : 0;
    err = nil;
    id fragOk = [NSJSONSerialization JSONObjectWithData:fragStr options:NSJSONReadingAllowFragments error:&err];
    snprintf(buf, sizeof(buf), "noOptNil=%d errCode=%ld ok=%s",
             fragFail == nil, fragErrCode, fragOk ? [fragOk UTF8String] : "nil");
    emit_check("json_allow_fragments", buf);
    if (!(fragFail == nil && fragErrCode == 3840 && [fragOk isEqualToString:@"hello"])) gFails++;

    /* SortedKeys + WithoutEscapingSlashes */
    NSDictionary *slashDict = @{ @"z" : @"a/b", @"a" : @"c/d" };
    NSData *dEsc = [NSJSONSerialization dataWithJSONObject:slashDict
                                                   options:NSJSONWritingSortedKeys
                                                     error:&err];
    NSData *dNoEsc = [NSJSONSerialization dataWithJSONObject:slashDict
                                                     options:(NSJSONWritingSortedKeys | NSJSONWritingWithoutEscapingSlashes)
                                                       error:&err];
    snprintf(buf, sizeof(buf), "esc=%.*s noesc=%.*s",
             (int)[dEsc length], (const char *)[dEsc bytes],
             (int)[dNoEsc length], (const char *)[dNoEsc bytes]);
    emit_check("json_sorted_slashes", buf);
    if (!(dEsc != nil && dNoEsc != nil &&
          strncmp((const char *)[dEsc bytes], "{\"a\":\"c\\/d\",\"z\":\"a\\/b\"}", [dEsc length]) == 0 &&
          strncmp((const char *)[dNoEsc bytes], "{\"a\":\"c/d\",\"z\":\"a/b\"}", [dNoEsc length]) == 0))
        gFails++;
}

int main(void) {
    @autoreleasepool {
        test_secure_coding();
        test_property_list();
        test_json();
        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("HB-P8-FND-2A-PROBE-DONE\n");
    }
    return gFails ? 1 : 0;
}
