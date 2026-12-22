// SPDX-License-Identifier: MPL-2.0
// F22 differential probe: Foundation value semantics (compare/hash/copy/
// serialization), file manager, URL, date formatter, notification center,
// user defaults, JSON and property lists. stdout is the contract; compare
// against values.host.txt. No addresses, no unordered collection dumps.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static void p(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void p(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
}

static const char *s(id v) { return v ? [[v description] UTF8String] : "<nil>"; }
static int flag(BOOL v) { return v ? 1 : 0; }

static NSString *jsonString(id obj) {
    NSData *d = [NSJSONSerialization dataWithJSONObject:obj options:0 error:NULL];
    if (d == nil) return nil;
    return [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
}

static NSString *plistXML(id obj, NSError **err) {
    NSData *d = [NSPropertyListSerialization dataWithPropertyList:obj
        format:NSPropertyListXMLFormat_v1_0 options:0 error:err];
    if (d == nil) return nil;
    return [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
}

static NSString *hexData(NSData *d) {
    NSMutableString *h = [NSMutableString string];
    const unsigned char *b = [d bytes];
    for (NSUInteger i = 0; i < [d length]; i++) [h appendFormat:@"%02x", b[i]];
    return h;
}

static NSString *jsonHex(id obj) {
    NSData *d = [NSJSONSerialization dataWithJSONObject:obj options:0 error:NULL];
    return d ? hexData(d) : nil;
}

@interface F22Observer : NSObject {
    int _count;
    NSString *_lastName;
    NSString *_lastObject;
    NSString *_lastValue;
}
- (int)count;
- (NSString *)lastName;
- (NSString *)lastObject;
- (NSString *)lastValue;
- (void)note:(NSNotification *)n;
@end

@implementation F22Observer
- (int)count { return _count; }
- (NSString *)lastName { return _lastName; }
- (NSString *)lastObject { return _lastObject; }
- (NSString *)lastValue { return _lastValue; }
- (void)note:(NSNotification *)n {
    _count++;
    [_lastName release];
    [_lastObject release];
    [_lastValue release];
    _lastName = [[[n name] description] copy];
    _lastObject = [[[n object] description] copy];
    _lastValue = [[[[n userInfo] objectForKey:@"v"] description] copy];
}
- (void)dealloc { [_lastName release]; [_lastObject release]; [_lastValue release]; [super dealloc]; }
@end

static void probeStrings(void) {
    NSString *a = @"alpha", *b = [NSString stringWithFormat:@"al%@", @"pha"];
    p("STR eq_same=%d eq_concrete=%d eq_diff=%d", flag([a isEqualToString:@"alpha"]),
      flag([a isEqual:a]), flag([a isEqualToString:@"alphb"]));
    p("STR hash_same=%d hash_concrete=%d", flag([@"x" hash] == [@"x" hash]),
      flag([a hash] == [b hash]));
    p("STR cmp_lt=%d cmp_eq=%d cmp_gt=%d ci=%d", (int)([@"abc" compare:@"abd"] == NSOrderedAscending),
      (int)([@"abc" compare:@"abc"] == NSOrderedSame), (int)([@"abd" compare:@"abc"] == NSOrderedDescending),
      (int)([@"ABC" caseInsensitiveCompare:@"abc"] == NSOrderedSame));
    p("STR cmp_opts=%d", (int)([@"Abc" compare:@"abc" options:NSCaseInsensitiveSearch] == NSOrderedSame));
    p("STR copy_identity=%d mutable_eq=%d", flag([a copy] == a), flag([[a mutableCopy] isEqual:a]));
    p("STR len_ascii=%lu len_unicode=%lu", (unsigned long)[@"hello" length], (unsigned long)[@"h\u00e9llo" length]);
    p("STR utf8=%d", flag([[[NSString alloc] initWithUTF8String:"h\u00e9llo"] isEqualToString:@"h\u00e9llo"]));
    p("STR range=%lu,%lu", (unsigned long)[@"hello" rangeOfString:@"ll"].location,
      (unsigned long)[@"hello" rangeOfString:@"ll"].length);
    p("STR sub=%s up=%s low=%s", s([@"hello" substringWithRange:NSMakeRange(1, 3)]),
      s([@"hello" uppercaseString]), s([@"HELLO" lowercaseString]));
    p("STR data_len=%lu", (unsigned long)[[@"abc" dataUsingEncoding:NSUTF8StringEncoding] length]);
    p("STR prefix=%d suffix=%d hasPrefix=%d", flag([@"hello" hasPrefix:@"he"]),
      flag([@"hello" hasSuffix:@"lo"]), flag([@"hello" containsString:@"ell"]));
    p("STR int=%d double=%d", [@"42" intValue], (int)[@"42" doubleValue]);
    p("STR components=%lu", (unsigned long)[[@"a:b:c" componentsSeparatedByString:@":"] count]);
    p("STR empty_len=%lu null_desc=%s", (unsigned long)[@"" length], s([NSNull null]));
}

static void probeArrays(void) {
    NSArray *a = [NSArray arrayWithObjects:@"one", @"two", @"three", nil];
    NSArray *b = [NSArray arrayWithObjects:@"one", @"two", @"three", nil];
    NSMutableArray *m = [[a mutableCopy] autorelease];
    p("ARR count=%lu eq=%d hash_eq=%d copy_eq=%d", (unsigned long)[a count], flag([a isEqual:b]),
      flag([a hash] == [b hash]), flag([[a copy] isEqual:a]));
    p("ARR contains=%d index=%lu missing=%d", flag([a containsObject:@"two"]),
      (unsigned long)[a indexOfObject:@"three"], (int)([a indexOfObject:@"four"] == NSNotFound));
    p("ARR join=%s first=%s last=%s", s([a componentsJoinedByString:@"-"]),
      s([a firstObject]), s([a lastObject]));
    [m addObject:@"four"];
    [m removeObjectAtIndex:0];
    p("ARR mut count=%lu joined=%s", (unsigned long)[m count], s([m componentsJoinedByString:@","]));
    NSArray *sorted = [a sortedArrayUsingSelector:@selector(compare:)];
    p("ARR sorted=%s", s([sorted componentsJoinedByString:@","]));
    p("ARR sub=%s literal_count=%lu", s([[a subarrayWithRange:NSMakeRange(1, 1)] componentsJoinedByString:@","]),
      (unsigned long)[@[ @"x", @"y" ] count]);
    p("ARR json=%s", s(jsonString(@[ @1, @2, @3 ])));
    p("ARR plist_roundtrip=%d", flag([[NSPropertyListSerialization propertyListWithData:
        [NSPropertyListSerialization dataWithPropertyList:a format:NSPropertyListXMLFormat_v1_0 options:0 error:NULL]
        options:0 format:NULL error:NULL] isEqual:a]));
}

static void probeDictionaries(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"v1", @"k1", @"v2", @"k2", @3, @"n", nil];
    NSDictionary *e = [NSDictionary dictionaryWithObjectsAndKeys:
        @"v2", @"k2", @"v1", @"k1", @3, @"n", nil];
    NSMutableDictionary *m = [[d mutableCopy] autorelease];
    p("DIC count=%lu eq=%d hash_eq=%d copy_eq=%d", (unsigned long)[d count], flag([d isEqual:e]),
      flag([d hash] == [e hash]), flag([[d copy] isEqual:d]));
    p("DIC get=%s missing_nil=%d n_int=%d", s([d objectForKey:@"k1"]),
      flag([d objectForKey:@"nope"] == nil), [[d objectForKey:@"n"] intValue]);
    NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
    p("DIC keys=%s", s([keys componentsJoinedByString:@","]));
    [m setObject:@"v3" forKey:@"k3"];
    [m removeObjectForKey:@"k1"];
    p("DIC mut count=%lu k3=%s k1_nil=%d", (unsigned long)[m count], s([m objectForKey:@"k3"]),
      flag([m objectForKey:@"k1"] == nil));
    p("DIC json=%s", s(jsonString(@{ @"k" : @"v" })));
    NSDictionary *nested = @{ @"a" : @[ @1, @{ @"b" : @"c" } ], @"d" : @YES };
    NSData *jd = [NSJSONSerialization dataWithJSONObject:nested options:0 error:NULL];
    id back = jd ? [NSJSONSerialization JSONObjectWithData:jd options:0 error:NULL] : nil;
    p("DIC json_roundtrip=%d", flag([back isEqual:nested]));
    p("DIC plist_roundtrip=%d", flag([[NSPropertyListSerialization propertyListWithData:
        [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListXMLFormat_v1_0 options:0 error:NULL]
        options:0 format:NULL error:NULL] isEqual:d]));
    p("DIC literal=%s", s([@{ @"one" : @1 } objectForKey:@"one"]));
}

static void probeData(void) {
    const char bytes[] = { 'a', 'b', 'c', 0, 'd' };
    NSData *d = [NSData dataWithBytes:bytes length:5];
    NSData *e = [NSData dataWithBytes:bytes length:5];
    NSData *sub = [d subdataWithRange:NSMakeRange(1, 2)];
    p("DAT len=%lu eq=%d hash_eq=%d copy_eq=%d", (unsigned long)[d length], flag([d isEqual:e]),
      flag([d hash] == [e hash]), flag([[d copy] isEqual:d]));
    p("DAT sub_len=%lu sub=%s", (unsigned long)[sub length],
      s([[[NSString alloc] initWithData:sub encoding:NSUTF8StringEncoding] autorelease]));
    p("DAT base64=%s", s([d base64EncodedStringWithOptions:0]));
    NSData *b64 = [[[NSData alloc] initWithBase64EncodedString:@"YWJjAGQ=" options:0] autorelease];
    p("DAT base64_roundtrip=%d", flag([b64 isEqual:d]));
    NSMutableData *m = [[d mutableCopy] autorelease];
    [m appendBytes:"e" length:1];
    p("DAT mut_len=%lu", (unsigned long)[m length]);
    p("DAT plist_roundtrip=%d", flag([[NSPropertyListSerialization propertyListWithData:
        [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL]
        options:0 format:NULL error:NULL] isEqual:d]));
    p("DAT empty_len=%lu", (unsigned long)[[NSData data] length]);
}

static void probeNumbers(void) {
    NSNumber *i = [NSNumber numberWithInt:42];
    NSNumber *d = [NSNumber numberWithDouble:42.0];
    NSNumber *f = [NSNumber numberWithFloat:1.5f];
    p("NUM int_eq_double=%d hash_eq=%d cmp=%d", flag([i isEqualToNumber:d]), flag([i hash] == [d hash]),
      (int)([i compare:d] == NSOrderedSame));
    p("NUM desc_i=%s desc_d=%s desc_yes=%s desc_f=%s", s([i description]), s([d description]),
      s([@YES description]), s([f description]));
    p("NUM values i=%d d=%.1f f=%.1f b=%d", [i intValue], [d doubleValue], [f floatValue], [@YES boolValue]);
    p("NUM char=%d short=%d ll=%lld ull=%llu", [[NSNumber numberWithChar:'a'] intValue],
      [[NSNumber numberWithShort:-3] intValue], [[NSNumber numberWithLongLong:-1234567890123LL] longLongValue],
      [[NSNumber numberWithUnsignedLongLong:18446744073709551615ULL] unsignedLongLongValue]);
    p("NUM types i=%s d=%s b=%s", [i objCType], [d objCType], [@YES objCType]);
    p("NUM str=%s eq_str=%d", s([i stringValue]), flag([i isEqual:@42]));
    p("NUM neg_zero=%d", flag([[NSNumber numberWithDouble:-0.0] isEqualToNumber:[NSNumber numberWithDouble:0.0]]));
    p("NUM nan_self=%d", flag([[NSNumber numberWithDouble:NAN] isEqualToNumber:[NSNumber numberWithDouble:NAN]]));
}

static void probeFileManager(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *base = [NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"f22probe-%d", (int)getpid()]];
    [fm removeItemAtPath:base error:NULL];
    BOOL made = [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:NULL];
    p("FM singleton=%d made=%d exists=%d isdir=%d", flag(fm == [NSFileManager defaultManager]),
      flag(made), flag([fm fileExistsAtPath:base]), flag([fm fileExistsAtPath:base isDirectory:NULL]));
    BOOL isDir = NO;
    [fm fileExistsAtPath:base isDirectory:&isDir];
    p("FM isdir_out=%d", flag(isDir));
    NSString *file = [base stringByAppendingPathComponent:@"f.txt"];
    BOOL wrote = [[NSData dataWithBytes:"hello" length:5] writeToFile:file atomically:YES];
    p("FM wrote=%d file_exists=%d readable=%d", flag(wrote), flag([fm fileExistsAtPath:file]),
      flag([fm isReadableFileAtPath:file]));
    NSDictionary *attrs = [fm attributesOfItemAtPath:file error:NULL];
    p("FM size=%llu type=%s", [[attrs objectForKey:NSFileSize] unsignedLongLongValue],
      s([attrs objectForKey:NSFileType]));
    p("FM contents=%lu", (unsigned long)[[fm contentsAtPath:file] length]);
    p("FM dirlist=%lu", (unsigned long)[[fm contentsOfDirectoryAtPath:base error:NULL] count]);
    NSString *copy = [base stringByAppendingPathComponent:@"c.txt"];
    p("FM copy=%d copy_eq=%d", flag([fm copyItemAtPath:file toPath:copy error:NULL]),
      flag([[fm contentsAtPath:copy] isEqual:[fm contentsAtPath:file]]));
    NSString *moved = [base stringByAppendingPathComponent:@"m.txt"];
    p("FM move=%d old_gone=%d new_there=%d", flag([fm moveItemAtPath:copy toPath:moved error:NULL]),
      flag(![fm fileExistsAtPath:copy]), flag([fm fileExistsAtPath:moved]));
    p("FM remove=%d gone=%d remove_again=%d", flag([fm removeItemAtPath:base error:NULL]),
      flag(![fm fileExistsAtPath:base]), flag([fm removeItemAtPath:base error:NULL]));
    p("FM missing_exists=%d cwd_nonempty=%d", flag([fm fileExistsAtPath:@"/no/such/f22/path"]),
      flag([[fm currentDirectoryPath] length] > 0));
}

static void probeURLs(void) {
    NSURL *u = [NSURL URLWithString:@"https://example.com:8443/a/b?x=1&y=2#frag"];
    p("URL scheme=%s host=%s port=%d path=%s", s([u scheme]), s([u host]), [[u port] intValue], s([u path]));
    p("URL query=%s fragment=%s abs=%s", s([u query]), s([u fragment]), s([u absoluteString]));
    p("URL file=%d scheme=%s", flag([[NSURL fileURLWithPath:@"/tmp/f22"] isFileURL]),
      s([[NSURL fileURLWithPath:@"/tmp/f22"] scheme]));
    NSURL *esc = [NSURL URLWithString:@"https://example.com/a%20b"];
    p("URL esc_path=%s", s([esc path]));
    NSURL *rel = [NSURL URLWithString:@"b/c" relativeToURL:[NSURL URLWithString:@"https://example.com/a/"]];
    p("URL rel=%s", s([rel absoluteString]));
    p("URL append=%s", s([[NSURL URLWithString:@"https://example.com/a"] URLByAppendingPathComponent:@"b c"]));
    p("URL components=%s", s([[[NSURL URLWithString:@"https://example.com/a/b/c"] pathComponents]
        componentsJoinedByString:@","]));
    p("URL std=%s", s([[NSURL URLWithString:@"https://example.com/a/../b"] standardizedURL]));
    p("URL bad_space=%d", flag([NSURL URLWithString:@"https://example.com/a b"] == nil));
    NSURLComponents *c = [NSURLComponents componentsWithString:@"https://example.com:8443/p/q?x=1&y=2#f"];
    p("UC scheme=%s host=%s port=%d path=%s", s([c scheme]), s([c host]), [[c port] intValue], s([c path]));
    p("UC query=%s frag=%s items=%lu", s([c query]), s([c fragment]),
      (unsigned long)[[c queryItems] count]);
    p("UC item0=%s=%s", s([[[c queryItems] objectAtIndex:0] name]),
      s([[[c queryItems] objectAtIndex:0] value]));
    c.path = @"/a b";
    p("UC set_path=%s pct=%s url=%s", s([c path]), s([c percentEncodedPath]), s([[c URL] absoluteString]));
    NSURLComponents *e = [NSURLComponents componentsWithURL:[NSURL URLWithString:@"https://example.com/x"]
        resolvingAgainstBaseURL:NO];
    p("UC from_url=%s", s([e string]));
}

static void probeDates(void) {
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1234567890];
    NSDate *later = [NSDate dateWithTimeIntervalSince1970:1234567990];
    p("DATE epoch=%.0f", [d timeIntervalSince1970]);
    p("DATE cmp_lt=%d cmp_eq=%d earlier=%d later=%d", (int)([d compare:later] == NSOrderedAscending),
      (int)([d compare:d] == NSOrderedSame), flag([[d earlierDate:later] isEqualToDate:d]),
      flag([[d laterDate:later] isEqualToDate:later]));
    p("DATE interval=%.0f since=%.0f", [later timeIntervalSinceDate:d],
      [[NSDate dateWithTimeIntervalSinceReferenceDate:0] timeIntervalSince1970]);
    NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
    [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"UTC"]];
    [f setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
    p("DATE fmt=%s", s([f stringFromDate:d]));
    NSDate *parsed = [f dateFromString:@"2009-02-13 23:31:30"];
    p("DATE parse=%.0f", [parsed timeIntervalSince1970]);
    [f setDateFormat:@"EEE MMM d"];
    p("DATE fmt2=%s", s([f stringFromDate:d]));
    p("DATE parse_bad=%d", flag([f dateFromString:@"not a date"] == nil));
    p("DATE distant_past=%d", flag([NSDate distantPast] != nil));
    p("DATE now_sane=%d", flag([[NSDate date] timeIntervalSince1970] > 1600000000.0));
}

static void probeNotifications(void) {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    F22Observer *o = [[[F22Observer alloc] init] autorelease];
    [nc addObserver:o selector:@selector(note:) name:@"F22Note" object:nil];
    [nc postNotificationName:@"F22Note" object:@"obj1" userInfo:@{ @"v" : @7 }];
    p("NOTIF count=%d name=%s object=%s value=%s", [o count], s([o lastName]), s([o lastObject]),
      s([o lastValue]));
    [nc postNotificationName:@"Other" object:nil];
    p("NOTIF filtered=%d", [o count]);
    [nc postNotificationName:@"F22Note" object:nil];
    p("NOTIF nil_object=%d object=%s", [o count], s([o lastObject]));
    [nc removeObserver:o name:@"F22Note" object:nil];
    [nc postNotificationName:@"F22Note" object:@"x"];
    p("NOTIF removed=%d", [o count]);
    NSNotification *n = [NSNotification notificationWithName:@"N" object:@"O" userInfo:@{ @"k" : @"v" }];
    p("NOTIF desc name=%s object=%s info=%s", s([n name]), s([n object]),
      s([[n userInfo] objectForKey:@"k"]));
}

static void probeDefaults(void) {
    NSUserDefaults *u = [NSUserDefaults standardUserDefaults];
    p("DEF singleton=%d", flag(u == [NSUserDefaults standardUserDefaults]));
    NSString *suite = @"com.eden.f22probe";
    NSUserDefaults *sd = [[[NSUserDefaults alloc] initWithSuiteName:suite] autorelease];
    [sd removePersistentDomainForName:suite];
    [sd setObject:@"str" forKey:@"kStr"];
    [sd setInteger:42 forKey:@"kInt"];
    [sd setBool:YES forKey:@"kBool"];
    [sd setObject:@[ @"a", @"b" ] forKey:@"kArr"];
    p("DEF get=%s int=%ld bool=%d arr=%lu", s([sd objectForKey:@"kStr"]), (long)[sd integerForKey:@"kInt"],
      [sd boolForKey:@"kBool"], (unsigned long)[[sd arrayForKey:@"kArr"] count]);
    [sd removeObjectForKey:@"kStr"];
    p("DEF removed_nil=%d missing_int=%ld missing_bool=%d", flag([sd objectForKey:@"kStr"] == nil),
      (long)[sd integerForKey:@"kMissing"], [sd boolForKey:@"kMissing"]);
    [sd registerDefaults:@{ @"kReg" : @"reg" }];
    p("DEF reg=%s reg_not_persisted=%d", s([sd objectForKey:@"kReg"]),
      flag([[sd objectForKey:@"kReg"] isEqual:@"reg"]));
    [sd synchronize];
    NSUserDefaults *sd2 = [[[NSUserDefaults alloc] initWithSuiteName:suite] autorelease];
    p("DEF sync_readback=%d", flag([[sd2 objectForKey:@"kInt"] integerValue] == 42));
    [sd removePersistentDomainForName:suite];
    p("DEF desc_count_positive=%d", flag([[[sd dictionaryRepresentation] description] length] > 0));
}

static void probeJSON(void) {
    p("JSON arr=%s", s(jsonString(@[ @1, @2, @3 ])));
    p("JSON one=%s", s(jsonString(@{ @"k" : @"v" })));
    p("JSON str=%s", s(jsonString(@[ @"h\u00e9llo" ])));
    p("JSON esc=%s", s(jsonString(@[ @"a\"b\\c\nd\te/f" ])));
    p("JSON bool=%s null=%s", s(jsonString(@[ @YES ])), s(jsonString(@[ [NSNull null] ])));
    p("JSON num=%s", s(jsonString(@[ @1.5, @(-2), @1e10 ])));
    NSData *jd = [@"{\"a\":[1,true,null],\"b\":{\"c\":\"d\"}}" dataUsingEncoding:NSUTF8StringEncoding];
    id o = [NSJSONSerialization JSONObjectWithData:jd options:0 error:NULL];
    p("JSON parse a0=%d b=%s", [[[o objectForKey:@"a"] objectAtIndex:0] intValue],
      s([[o objectForKey:@"b"] objectForKey:@"c"]));
    id mut = [NSJSONSerialization JSONObjectWithData:jd options:NSJSONReadingMutableContainers error:NULL];
    p("JSON mutable=%d", flag([[mut objectForKey:@"a"] isKindOfClass:[NSMutableArray class]]));
    NSError *err = nil;
    id bad = [NSJSONSerialization JSONObjectWithData:[@"{bad" dataUsingEncoding:NSUTF8StringEncoding]
        options:0 error:&err];
    p("JSON bad_nil=%d domain=%s code=%ld", flag(bad == nil), s([err domain]), (long)[err code]);
    p("JSON valid_frag=%d", flag([NSJSONSerialization isValidJSONObject:@"x"] == NO));
    id frag = [NSJSONSerialization JSONObjectWithData:[@"\"x\"" dataUsingEncoding:NSUTF8StringEncoding]
        options:NSJSONReadingAllowFragments error:NULL];
    p("JSON fragment=%s", s(frag));
    p("JSON nan_invalid=%d", flag([NSJSONSerialization isValidJSONObject:@[ @(NAN) ]] == NO));
}

static void probePlist(void) {
    NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
        @"text", @"str", @7, @"num", @[ @1, @2 ], @"arr", nil];
    NSError *err = nil;
    NSString *xml = plistXML(d, &err);
    p("PLIST xml_header=%d roundtrip=%d", flag([xml hasPrefix:@"<?xml"]),
      flag([[NSPropertyListSerialization propertyListWithData:[xml dataUsingEncoding:NSUTF8StringEncoding]
          options:0 format:NULL error:NULL] isEqual:d]));
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListBinaryFormat_v1_0
        options:0 error:NULL];
    p("PLIST bin_magic=%d roundtrip=%d", flag(bin && [bin length] > 8 &&
        memcmp([bin bytes], "bplist00", 8) == 0),
      flag([[NSPropertyListSerialization propertyListWithData:bin options:0 format:NULL error:NULL] isEqual:d]));
    NSData *os = [@"{ a = 1; b = (x, y); }" dataUsingEncoding:NSUTF8StringEncoding];
    id parsed = [NSPropertyListSerialization propertyListWithData:os
        options:NSPropertyListImmutable format:NULL error:NULL];
    p("PLIST openstep count=%lu b=%s", (unsigned long)[parsed count],
      s([[parsed objectForKey:@"b"] componentsJoinedByString:@","]));
    err = nil;
    id bad = [NSPropertyListSerialization propertyListWithData:[@"{ broken" dataUsingEncoding:NSUTF8StringEncoding]
        options:0 format:NULL error:&err];
    p("PLIST bad_nil=%d code=%ld", flag(bad == nil), (long)[err code]);
    NSDate *when = [NSDate dateWithTimeIntervalSince1970:1000];
    NSData *dw = [NSPropertyListSerialization dataWithPropertyList:@{ @"d" : when }
        format:NSPropertyListXMLFormat_v1_0 options:0 error:NULL];
    NSDate *back = [[NSPropertyListSerialization propertyListWithData:dw options:0 format:NULL error:NULL]
        objectForKey:@"d"];
    p("PLIST date=%.0f", [back timeIntervalSince1970]);
}

static void runSection(const char *name, void (*fn)(void)) {
    @autoreleasepool {
        @try {
            fn();
        } @catch (NSException *e) {
            p("F22-EXC %s %s", name, [[e name] UTF8String]);
        }
    }
}

static void probeURLs2(void) {
    NSURLComponents *c = [NSURLComponents componentsWithString:@"https://example.com"];
    p("UC2 empty_path_nil=%d empty_path_len=%lu query_nil=%d", flag([c path] == nil),
      (unsigned long)[[c path] length], flag([c query] == nil));
    p("UC2 port_nil=%d host=%s string=%s", flag([c port] == nil), s([c host]), s([c string]));
    NSURLComponents *q = [NSURLComponents componentsWithString:@"https://example.com?"];
    p("UC2 empty_query_nil=%d len=%lu items=%lu", flag([q query] == nil), (unsigned long)[[q query] length],
      (unsigned long)[[q queryItems] count]);
    NSURLComponents *qi = [NSURLComponents componentsWithString:@"https://example.com/p?a=1&a=2&b"];
    NSArray *items = [qi queryItems];
    p("UC2 items dup=%lu a0=%s a1=%s b_val_nil=%d", (unsigned long)[items count],
      s([[items objectAtIndex:0] value]), s([[items objectAtIndex:1] value]),
      flag([[items objectAtIndex:2] value] == nil));
    NSURLComponents *esc = [NSURLComponents componentsWithString:@"https://example.com/a%2Fb?x=%26"];
    p("UC2 esc path=%s pct=%s query=%s", s([esc path]), s([esc percentEncodedPath]), s([esc query]));
    NSURLComponents *ui = [NSURLComponents componentsWithString:@"https://user:pass@example.com/x"];
    p("UC2 userinfo user=%s pass=%s pct_user=%s", s([ui user]), s([ui password]), s([ui percentEncodedUser]));
    NSURLComponents *ip6 = [NSURLComponents componentsWithString:@"http://[::1]:8080/x"];
    p("UC2 ipv6 host=%s port=%d", s([ip6 host]), [[ip6 port] intValue]);
    NSURLComponents *set = [NSURLComponents componentsWithString:@"https://example.com/x"];
    [set setQueryItems:@[ [NSURLQueryItem queryItemWithName:@"k" value:nil],
                         [NSURLQueryItem queryItemWithName:@"sp ace" value:@"a&b"] ]];
    p("UC2 setitems query=%s pct=%s", s([set query]), s([set percentEncodedQuery]));
    p("UC2 bad_pct=%d", flag([NSURLComponents componentsWithString:@"https://example.com/%zz"] == nil));
    NSURL *file = [NSURL fileURLWithPath:@"/tmp/a b/c.txt"];
    p("URL2 file abs=%s path=%s last=%s dir=%s", s([file absoluteString]), s([file path]),
      s([file lastPathComponent]), s([[file URLByDeletingLastPathComponent] path]));
    NSURL *rel = [NSURL URLWithString:@"../x/./y" relativeToURL:[NSURL URLWithString:@"https://example.com/a/b/"]];
    p("URL2 rel_std=%s", s([[rel absoluteURL] absoluteString]));
    p("URL2 base=%s", s([[NSURL URLWithString:@"https://example.com/a/b"] baseURL]));
    p("URL2 rel_base=%s", s([[NSURL URLWithString:@"c" relativeToURL:[NSURL URLWithString:@"https://example.com/a/"]] baseURL]));
    p("URL2 slash_add=%s", s([[NSURL URLWithString:@"https://example.com/a"] URLByAppendingPathComponent:@"/b"]));
    p("URL2 query_nil=%d", flag([[NSURL URLWithString:@"https://example.com/a"] query] == nil));
    NSURLComponents *pz = [NSURLComponents componentsWithString:@"https://example.com/%zz"];
    p("UC2 pct_invalid path=%s pct=%s", s([pz path]), s([pz percentEncodedPath]));
    @try {
        [pz setPercentEncodedPath:@"/a%zzb"];
        p("UC2 pct_invalid_set no_raise pct=%s", s([pz percentEncodedPath]));
    } @catch (NSException *e) {
        p("UC2 pct_invalid_set raised=%s", s([e name]));
    }
    @try {
        [pz setPath:@"/a%zzb"];
        p("UC2 path_invalid_set no_raise path=%s pct=%s", s([pz path]), s([pz percentEncodedPath]));
    } @catch (NSException *e) {
        p("UC2 path_invalid_set raised=%s", s([e name]));
    }
    NSURLComponents *empty = [NSURLComponents componentsWithString:@"https://example.com?"];
    p("UC2 empty_query_items=%lu", (unsigned long)[[empty queryItems] count]);
    NSURLComponents *noauth = [NSURLComponents componentsWithString:@"mailto:x@y.z"];
    p("UC2 noauth scheme=%s path=%s host_nil=%d", s([noauth scheme]), s([noauth path]),
      flag([noauth host] == nil));
}

static void probeMisc2(void) {
    NSMutableArray *ma = [NSMutableArray arrayWithCapacity:2];
    [ma addObject:@"a"];
    [ma addObject:@"b"];
    [ma insertObject:@"z" atIndex:0];
    [ma replaceObjectAtIndex:1 withObject:@"A"];
    p("M2 arr mut=%s", s([ma componentsJoinedByString:@","]));
    p("M2 arr immutable_copy=%d", flag([[ma copy] respondsToSelector:@selector(addObject:)] == NO));
    NSMutableDictionary *md = [NSMutableDictionary dictionary];
    [md setObject:@1 forKey:@"a"];
    [md setObject:@2 forKey:@"b"];
    [md removeObjectForKey:@"a"];
    p("M2 dict count=%lu keys=%s", (unsigned long)[md count],
      s([[[md allKeys] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]));
    NSString *tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"f22misc-%d.dat", (int)getpid()]];
    NSData *blob = [NSData dataWithBytes:"xyz\0q" length:5];
    p("M2 data write=%d read_eq=%d", flag([blob writeToFile:tmp atomically:NO]),
      flag([[NSData dataWithContentsOfFile:tmp] isEqual:blob]));
    [[NSFileManager defaultManager] removeItemAtPath:tmp error:NULL];
    NSDecimalNumber *dn = [NSDecimalNumber decimalNumberWithString:@"1.5"];
    p("M2 decimal eq=%d cmp=%d desc=%s", flag([dn isEqual:[NSNumber numberWithDouble:1.5]]),
      (int)([dn compare:@1.5] == NSOrderedSame), s([dn description]));
    p("M2 num bool_eq_int=%d hash=%d", flag([@YES isEqual:@1]), flag([@YES hash] == [@1 hash]));
    NSData *jd = [@"{\"k\":\"v\",\"n\":9223372036854775807,\"u\":\"\\u00e9\"}" dataUsingEncoding:NSUTF8StringEncoding];
    NSDictionary *jo = [NSJSONSerialization JSONObjectWithData:jd options:0 error:NULL];
    p("M2 json bigint=%lld unicode=%s", [[jo objectForKey:@"n"] longLongValue],
      s([jo objectForKey:@"u"]));
    NSData *pretty = [NSJSONSerialization dataWithJSONObject:@{ @"k" : @"v" }
        options:NSJSONWritingPrettyPrinted error:NULL];
    p("M2 json pretty=%d", flag(pretty != nil));
    /* A long leaf: short ASCII leaves are NSTaggedPointerString on macOS and
     * never report NSMutableString, which would test tagging, not the option. */
    id leaves = [NSJSONSerialization JSONObjectWithData:[@"{\"a\":\"a-long-json-string\"}" dataUsingEncoding:NSUTF8StringEncoding]
        options:NSJSONReadingMutableLeaves error:NULL];
    p("M2 json mutable_leaves=%d", flag([[leaves objectForKey:@"a"] isKindOfClass:[NSMutableString class]]));
    NSData *bin = [NSPropertyListSerialization dataWithPropertyList:
        @{ @"d" : [NSDate dateWithTimeIntervalSince1970:500],
           @"b" : @YES, @"x" : [NSData dataWithBytes:"ab" length:2] }
        format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
    NSDictionary *pb = [NSPropertyListSerialization propertyListWithData:bin options:0 format:NULL error:NULL];
    p("M2 plist bin b=%d x=%lu d=%.0f", [[pb objectForKey:@"b"] boolValue],
      (unsigned long)[[pb objectForKey:@"x"] length], [[pb objectForKey:@"d"] timeIntervalSince1970]);
    NSString *suite = @"com.eden.f22misc";
    NSUserDefaults *u1 = [[[NSUserDefaults alloc] initWithSuiteName:suite] autorelease];
    [u1 removePersistentDomainForName:suite];
    [u1 setObject:@"persist" forKey:@"k"];
    [u1 synchronize];
    NSUserDefaults *u2 = [[[NSUserDefaults alloc] initWithSuiteName:suite] autorelease];
    p("M2 defaults persisted=%s", s([u2 objectForKey:@"k"]));
    [u2 removePersistentDomainForName:suite];
    NSDateFormatter *f = [[[NSDateFormatter alloc] init] autorelease];
    [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
    [f setTimeZone:[NSTimeZone timeZoneWithName:@"GMT"]];
    [f setDateFormat:@"HH:mm"];
    p("M2 date fmt_midnight=%s", s([f stringFromDate:[NSDate dateWithTimeIntervalSince1970:0]]));
    F22Observer *o = [[[F22Observer alloc] init] autorelease];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:o selector:@selector(note:) name:@"F22M2" object:@"A"];
    [nc postNotificationName:@"F22M2" object:@"B"];
    int afterB = [o count];
    [nc postNotificationName:@"F22M2" object:@"A" userInfo:nil];
    p("M2 notif filter b=%d a=%d", afterB, [o count]);
    [nc removeObserver:o];
    p("M2 json emoji=%s", s(jsonHex(@[ @"\U0001F600" ])));
    p("M2 json sep=%s", s(jsonHex(@[ @"a\u2028b\u2029c" ])));
    p("M2 json ctrl=%s", s(jsonHex(@[ @"\x1f\x7f" ])));
    p("M2 json valid_nested_nan=%d", flag([NSJSONSerialization isValidJSONObject:@[ @(NAN) ]] == NO));
    p("M2 json valid_nested_date=%d", flag([NSJSONSerialization isValidJSONObject:
        @{ @"a" : @[ [NSDate date] ] }] == NO));
    p("M2 json valid_nested_inf=%d", flag([NSJSONSerialization isValidJSONObject:
        @[ @(INFINITY) ]] == NO));
    p("M2 json valid_nested_key=%d", flag([NSJSONSerialization isValidJSONObject:
        @{ @1 : @"v" }] == NO));
    p("M2 json valid_ok=%d", flag([NSJSONSerialization isValidJSONObject:
        @{ @"a" : @[ @1, @"x", [NSNull null], @YES ] }]));
    NSString *dsuite = @"com.eden.f22misc2";
    NSUserDefaults *ud = [[[NSUserDefaults alloc] initWithSuiteName:dsuite] autorelease];
    [ud removePersistentDomainForName:dsuite];
    [ud setInteger:5000000000L forKey:@"big"];
    p("M2 defaults big_int=%ld", (long)[ud integerForKey:@"big"]);
    [ud setObject:@"YES" forKey:@"strYes"];
    [ud setObject:@"NO" forKey:@"strNo"];
    [ud setObject:@"2" forKey:@"strTwo"];
    p("M2 defaults bool_str=%d,%d,%d", [ud boolForKey:@"strYes"], [ud boolForKey:@"strNo"],
      [ud boolForKey:@"strTwo"]);
    [ud setObject:@"keep" forKey:@"k"];
    [ud synchronize];
    NSDictionary *rep1 = [ud dictionaryRepresentation];
    [rep1 count];
    [ud removeObjectForKey:@"k"];
    p("M2 defaults rep_after_remove=%d get_nil=%d",
      flag([[ud dictionaryRepresentation] objectForKey:@"k"] == nil), flag([ud objectForKey:@"k"] == nil));
    [ud setPersistentDomain:@{ @"pd" : @"1" } forName:@"com.eden.f22pd"];
    p("M2 defaults persistent_domain=%s", s([[ud persistentDomainForName:@"com.eden.f22pd"] objectForKey:@"pd"]));
    [ud removePersistentDomainForName:@"com.eden.f22pd"];
    [ud removePersistentDomainForName:dsuite];
}

static int want(const char *only, const char *name) {
    if (only == NULL) return 1;
    size_t n = strlen(name);
    const char *p = only;
    while ((p = strstr(p, name)) != NULL) {
        if ((p == only || p[-1] == ',') && (p[n] == ',' || p[n] == '\0')) return 1;
        p += n;
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *only = argc > 1 ? argv[1] : NULL;
    if (want(only, "strings")) runSection("strings", probeStrings);
    if (want(only, "arrays")) runSection("arrays", probeArrays);
    if (want(only, "dictionaries")) runSection("dictionaries", probeDictionaries);
    if (want(only, "data")) runSection("data", probeData);
    if (want(only, "numbers")) runSection("numbers", probeNumbers);
    if (want(only, "filemanager")) runSection("filemanager", probeFileManager);
    if (want(only, "urls")) runSection("urls", probeURLs);
    if (want(only, "dates")) runSection("dates", probeDates);
    if (want(only, "notifications")) runSection("notifications", probeNotifications);
    if (want(only, "defaults")) runSection("defaults", probeDefaults);
    if (want(only, "json")) runSection("json", probeJSON);
    if (want(only, "plist")) runSection("plist", probePlist);
    if (want(only, "urls2")) runSection("urls2", probeURLs2);
    if (want(only, "misc2")) runSection("misc2", probeMisc2);
    printf("F22-VALUES-DONE\n");
    return 0;
}
