// SPDX-License-Identifier: MPL-2.0
// F28 differential probe: Foundation file and process classes
// (NSFileManager, NSFileHandle, NSProcessInfo, NSBundle, NSKeyedArchiver/
// NSKeyedUnarchiver/NSCoder, NSTask, NSFileWrapper).  stdout is the contract;
// compare against files.host.txt.  Optional argv[1] is a comma list of section
// names so one binary bisects any crashing section.  No absolute paths, no
// dates, no addresses: only stable facts and booleans.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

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

static NSString *shortDomain(NSString *d) {
    if ([d isEqualToString:NSCocoaErrorDomain]) return @"cocoa";
    if ([d isEqualToString:NSPOSIXErrorDomain]) return @"posix";
    if ([d isEqualToString:NSOSStatusErrorDomain]) return @"osstatus";
    if ([d isEqualToString:NSMachErrorDomain]) return @"mach";
    return d;
}

static const char *e(NSError *err) {
    static char buf[256];
    if (err == nil) return "nil";
    snprintf(buf, sizeof buf, "%s:%ld", [[shortDomain([err domain]) description] UTF8String],
             (long)[err code]);
    return buf;
}

static NSString *tmpBase(NSString *tag) {
    return [NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"f28-%@-%d", tag, (int)getpid()]];
}

static NSString *sortedJoined(NSArray *a, NSString *sep) {
    return [[a sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:sep];
}

static NSString *hex(NSData *d) {
    NSMutableString *h = [NSMutableString string];
    const unsigned char *b = [d bytes];
    for (NSUInteger i = 0; i < [d length]; i++) [h appendFormat:@"%02x", b[i]];
    return h;
}



// ---------------------------------------------------------------- filemanager
static void probeFileManager(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *base = tmpBase(@"fm");
    [fm removeItemAtPath:base error:NULL];
    NSError *err = nil;
    BOOL made = [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:&err];
    p("FM make=%d err=%s", flag(made), e(err));
    err = nil;
    BOOL again = [fm createDirectoryAtPath:base withIntermediateDirectories:NO attributes:nil error:&err];
    p("FM make_again=%d err=%s", flag(again), e(err));
    err = nil;
    BOOL again2 = [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:&err];
    p("FM make_again_inter=%d err=%s", flag(again2), e(err));

    NSString *fa = [base stringByAppendingPathComponent:@"a.txt"];
    BOOL created = [fm createFileAtPath:fa contents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    p("FM create_file=%d exists=%d", flag(created), flag([fm fileExistsAtPath:fa]));
    BOOL isDir = YES;
    BOOL ex = [fm fileExistsAtPath:fa isDirectory:&isDir];
    p("FM exists_file=%d isdir_out=%d", flag(ex), flag(isDir));
    err = nil;
    NSDictionary *attrs = [fm attributesOfItemAtPath:fa error:&err];
    p("FM attrs type=%s size=%llu perm=%03o err=%s",
      s([attrs objectForKey:NSFileType]),
      [[attrs objectForKey:NSFileSize] unsignedLongLongValue],
      (unsigned)[[attrs objectForKey:NSFilePosixPermissions] unsignedLongValue] & 0777, e(err));
    err = nil;
    NSDictionary *dattrs = [fm attributesOfItemAtPath:base error:&err];
    p("FM attrs_dir type=%s err=%s", s([dattrs objectForKey:NSFileType]), e(err));
    err = nil;
    NSDictionary *mattrs = [fm attributesOfItemAtPath:[base stringByAppendingPathComponent:@"nope"] error:&err];
    p("FM attrs_missing nil=%d err=%s", flag(mattrs == nil), e(err));

    [fm createFileAtPath:[base stringByAppendingPathComponent:@"b.txt"] contents:[NSData data] attributes:nil];
    [fm createDirectoryAtPath:[base stringByAppendingPathComponent:@"sub"] withIntermediateDirectories:NO attributes:nil error:NULL];
    err = nil;
    NSArray *list = [fm contentsOfDirectoryAtPath:base error:&err];
    p("FM list=%s err=%s", s(sortedJoined(list, @",")), e(err));
    err = nil;
    NSArray *mlist = [fm contentsOfDirectoryAtPath:[base stringByAppendingPathComponent:@"nope"] error:&err];
    p("FM list_missing nil=%d err=%s", flag(mlist == nil), e(err));

    NSString *copy = [base stringByAppendingPathComponent:@"c.txt"];
    err = nil;
    BOOL copied = [fm copyItemAtPath:fa toPath:copy error:&err];
    p("FM copy=%d eq=%d err=%s", flag(copied),
      flag([[fm contentsAtPath:copy] isEqual:[fm contentsAtPath:fa]]), e(err));
    err = nil;
    BOOL copyAgain = [fm copyItemAtPath:fa toPath:copy error:&err];
    p("FM copy_exists=%d err=%s", flag(copyAgain), e(err));
    err = nil;
    BOOL copyMissing = [fm copyItemAtPath:[base stringByAppendingPathComponent:@"nope"] toPath:[base stringByAppendingPathComponent:@"x"] error:&err];
    p("FM copy_missing=%d err=%s", flag(copyMissing), e(err));

    NSString *moved = [base stringByAppendingPathComponent:@"m.txt"];
    err = nil;
    BOOL movedOk = [fm moveItemAtPath:copy toPath:moved error:&err];
    p("FM move=%d old_gone=%d new_there=%d err=%s", flag(movedOk),
      flag(![fm fileExistsAtPath:copy]), flag([fm fileExistsAtPath:moved]), e(err));
    err = nil;
    BOOL moveExists = [fm moveItemAtPath:moved toPath:fa error:&err];
    p("FM move_exists=%d err=%s", flag(moveExists), e(err));

    err = nil;
    BOOL removed = [fm removeItemAtPath:moved error:&err];
    p("FM remove=%d gone=%d err=%s", flag(removed), flag(![fm fileExistsAtPath:moved]), e(err));
    err = nil;
    BOOL removeAgain = [fm removeItemAtPath:moved error:&err];
    p("FM remove_again=%d err=%s", flag(removeAgain), e(err));

    NSString *tree = [base stringByAppendingPathComponent:@"tree"];
    [fm createDirectoryAtPath:[tree stringByAppendingPathComponent:@"sub"] withIntermediateDirectories:YES attributes:nil error:NULL];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@"two.txt"] contents:nil attributes:nil];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@".hidden"] contents:nil attributes:nil];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@"sub/one.txt"] contents:nil attributes:nil];
    NSMutableArray *all = [NSMutableArray array];
    for (NSString *n in [fm enumeratorAtPath:tree]) [all addObject:n];
    p("FM enum=%s", s(sortedJoined(all, @",")));
    NSURL *treeURL = [NSURL fileURLWithPath:tree];
    NSMutableArray *nohidden = [NSMutableArray array];
    NSDirectoryEnumerator *en = [fm enumeratorAtURL:treeURL
        includingPropertiesForKeys:[NSArray array] options:NSDirectoryEnumerationSkipsHiddenFiles
        errorHandler:nil];
    for (NSURL *u in en) [nohidden addObject:[u lastPathComponent]];
    p("FM enum_nohidden=%s", s(sortedJoined(nohidden, @",")));
    NSMutableArray *shallow = [NSMutableArray array];
    NSDirectoryEnumerator *en2 = [fm enumeratorAtURL:treeURL
        includingPropertiesForKeys:[NSArray array] options:NSDirectoryEnumerationSkipsSubdirectoryDescendants
        errorHandler:nil];
    for (NSURL *u in en2) [shallow addObject:[u lastPathComponent]];
    p("FM enum_shallow=%s", s(sortedJoined(shallow, @",")));
    NSDirectoryEnumerator *e1 = [fm enumeratorAtPath:tree];
    NSString *firstEntry = [e1 nextObject];
    p("FM enum_has_attrs=%d", flag(firstEntry != nil &&
        [[e1 fileAttributes] objectForKey:NSFileType] != nil));

    NSString *linkPath = [base stringByAppendingPathComponent:@"lnk"];
    [fm createSymbolicLinkAtPath:linkPath withDestinationPath:fa error:NULL];
    err = nil;
    NSString *dest = [fm destinationOfSymbolicLinkAtPath:linkPath error:&err];
    p("FM symlink dest_is_abs=%d err=%s",
      flag([dest isEqualToString:fa]), e(err));
    NSDictionary *lattrs = [fm attributesOfItemAtPath:linkPath error:NULL];
    p("FM attrs_link type=%s", s([lattrs objectForKey:NSFileType]));
    NSString *dangling = [base stringByAppendingPathComponent:@"dangling"];
    [fm createSymbolicLinkAtPath:dangling withDestinationPath:
        [base stringByAppendingPathComponent:@"nope"] error:NULL];
    err = nil;
    NSDictionary *dlattrs = [fm attributesOfItemAtPath:dangling error:&err];
    p("FM attrs_dangling type=%s err=%s", s([dlattrs objectForKey:NSFileType]), e(err));
    p("FM dangling_exists=%d", flag([fm fileExistsAtPath:dangling]));

    [fm removeItemAtPath:base error:NULL];
}

// ----------------------------------------------------------------- filehandle
static void probeFileHandle(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *base = tmpBase(@"fh");
    [fm removeItemAtPath:base error:NULL];
    [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *path = [base stringByAppendingPathComponent:@"h.txt"];
    [fm createFileAtPath:path contents:[NSData data] attributes:nil];

    NSFileHandle *w = [NSFileHandle fileHandleForWritingAtPath:path];
    p("FH writer=%d", flag(w != nil));
    [w writeData:[@"abcdef" dataUsingEncoding:NSUTF8StringEncoding]];
    [w seekToFileOffset:2];
    [w writeData:[@"XY" dataUsingEncoding:NSUTF8StringEncoding]];
    [w synchronizeFile];
    p("FH w_offset=%llu", [w offsetInFile]);
    [w closeFile];

    NSFileHandle *r = [NSFileHandle fileHandleForReadingAtPath:path];
    p("FH reader=%d", flag(r != nil));
    NSData *d = [r readDataOfLength:3];
    p("FH read3=%s", s([hex(d) description]));
    p("FH offset_after=%llu", [r offsetInFile]);
    NSData *rest = [r readDataToEndOfFile];
    p("FH read_rest=%s", s([hex(rest) description]));
    NSData *eof = [r readDataToEndOfFile];
    p("FH read_eof len=%lu", (unsigned long)[eof length]);
    NSError *err = nil;
    NSData *up = [r readDataUpToLength:5 error:&err];
    p("FH read_up_eof len=%lu err=%s", (unsigned long)[up length], e(err));
    [r seekToFileOffset:100];
    NSData *past = [r readDataOfLength:4];
    p("FH read_past len=%lu offset=%llu", (unsigned long)[past length], [r offsetInFile]);
    [r seekToFileOffset:0];
    NSData *all = [r readDataToEndOfFile];
    p("FH read_all=%s", s([hex(all) description]));
    [r closeFile];

    p("FH missing=%d", flag([NSFileHandle fileHandleForReadingAtPath:
        [base stringByAppendingPathComponent:@"nope"]] == nil));

    NSFileHandle *u = [NSFileHandle fileHandleForUpdatingAtPath:path];
    p("FH updater=%d", flag(u != nil));
    [u seekToFileOffset:0];
    [u writeData:[@"zz" dataUsingEncoding:NSUTF8StringEncoding]];
    [u seekToFileOffset:0];
    p("FH update_read=%s", s([hex([u readDataOfLength:4]) description]));
    [u truncateFileAtOffset:2];
    p("FH truncate_size=%llu", [u seekToEndOfFile]);
    [u closeFile];

    NSString *after = [[NSString alloc] initWithData:[NSData dataWithContentsOfFile:path]
        encoding:NSUTF8StringEncoding];
    p("FH final=%s", s(after));
    [after release];
    [fm removeItemAtPath:base error:NULL];
}

// ---------------------------------------------------------------- processinfo
static void probeProcessInfo(void) {
    NSProcessInfo *pi = [NSProcessInfo processInfo];
    NSArray *args = [pi arguments];
    p("PI argc=%lu arg1=%s", (unsigned long)[args count],
      [args count] > 1 ? s([args objectAtIndex:1]) : "-");
    p("PI procname=%s", s([pi processName]));
    p("PI procname_is_arg0_base=%d",
      flag([[pi processName] isEqual:[[args objectAtIndex:0] lastPathComponent]]));
    NSDictionary *env = [pi environment];
    p("PI env_probe=%s", s([env objectForKey:@"F28_PROBE"]));
    p("PI env_home_set=%d env_path_set=%d", flag([env objectForKey:@"HOME"] != nil),
      flag([env objectForKey:@"PATH"] != nil));
    NSOperatingSystemVersion v = [pi operatingSystemVersion];
    p("PI osver_ge_10_0=%d osver_major_pos=%d osver_minor_ge0=%d osver_patch_ge0=%d",
      flag(v.majorVersion >= 10), flag(v.majorVersion > 0), flag(v.minorVersion >= 0),
      flag(v.patchVersion >= 0));
    NSString *vs = [pi operatingSystemVersionString];
    p("PI osverstr_prefix=%d osverstr_has_major=%d",
      flag([vs hasPrefix:@"Version "]),
      flag(vs != nil && [vs rangeOfString:[NSString stringWithFormat:@"%ld", (long)v.majorVersion]].location != NSNotFound));
    p("PI osname=%s", s([pi operatingSystemName]));
    p("PI cpus_ge1=%d mem_ge_1g=%d mem_mult_4k=%d uptime_ge0=%d",
      flag([pi processorCount] >= 1), flag([pi physicalMemory] >= (1ULL << 30)),
      flag(([pi physicalMemory] % 4096) == 0), flag([pi systemUptime] >= 0.0));
    p("PI active_cpus_le=%d", flag([pi activeProcessorCount] <= [pi processorCount]));
    const char *userEnv = getenv("USER");
    const char *homeEnv = getenv("HOME");
    p("PI user_matches_env=%d home_matches_env=%d",
      flag(userEnv != NULL && [[pi userName] isEqualToString:[NSString stringWithUTF8String:userEnv]]),
      flag(homeEnv != NULL && [NSHomeDirectory() isEqualToString:[NSString stringWithUTF8String:homeEnv]]));
    p("PI hostname_nonempty=%d guid_nonempty=%d", flag([[pi hostName] length] > 0),
      flag([[pi globallyUniqueString] length] > 0));
    p("PI pid_pos=%d", flag([pi processIdentifier] > 0));
}

// --------------------------------------------------------------------- bundle
static void writeFile(NSString *path, NSString *text) {
    [[text dataUsingEncoding:NSUTF8StringEncoding] writeToFile:path atomically:YES];
}

static void probeBundle(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *base = tmpBase(@"bundle");
    [fm removeItemAtPath:base error:NULL];
    NSString *bundlePath = [base stringByAppendingPathComponent:@"Test.bundle"];
    NSString *contents = [bundlePath stringByAppendingPathComponent:@"Contents"];
    NSString *res = [contents stringByAppendingPathComponent:@"Resources"];
    NSString *en = [res stringByAppendingPathComponent:@"English.lproj"];
    [fm createDirectoryAtPath:en withIntermediateDirectories:YES attributes:nil error:NULL];
    NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
        @"com.eden.f28test", @"CFBundleIdentifier",
        @"F28Test", @"CFBundleName",
        @"7", @"CFBundleVersion",
        @"1.2", @"CFBundleShortVersionString",
        @"BNDL", @"CFBundlePackageType", nil];
    [info writeToFile:[contents stringByAppendingPathComponent:@"Info.plist"] atomically:YES];
    writeFile([res stringByAppendingPathComponent:@"data.txt"], @"payload");
    [fm createDirectoryAtPath:[res stringByAppendingPathComponent:@"sub"] withIntermediateDirectories:NO attributes:nil error:NULL];
    writeFile([[res stringByAppendingPathComponent:@"sub"] stringByAppendingPathComponent:@"data2.txt"], @"sub");
    writeFile([en stringByAppendingPathComponent:@"Localizable.strings"],
              @"\"hello\" = \"Hello F28\";\n\"other\" = \"Other\";\n");

    NSError *err = nil;
    NSBundle *b = [NSBundle bundleWithPath:bundlePath];
    p("B bundle=%d err=%s", flag(b != nil), e(err));
    p("B path_suffix=%d", flag([[b bundlePath] hasSuffix:@"Test.bundle"]));
    p("B id=%s", s([b bundleIdentifier]));
    p("B info_name=%s version=%s short=%s pkg=%s",
      s([b objectForInfoDictionaryKey:@"CFBundleName"]),
      s([b objectForInfoDictionaryKey:@"CFBundleVersion"]),
      s([b objectForInfoDictionaryKey:@"CFBundleShortVersionString"]),
      s([b objectForInfoDictionaryKey:@"CFBundlePackageType"]));
    p("B res_suffix=%d", flag([[b resourcePath] hasSuffix:@"Contents/Resources"]));
    p("B path_data=%d", flag([[b pathForResource:@"data" ofType:@"txt"] isEqual:
        [res stringByAppendingPathComponent:@"data.txt"]]));
    p("B path_data_dir=%d", flag([[b pathForResource:@"data2" ofType:@"txt" inDirectory:@"sub"] hasSuffix:@"sub/data2.txt"]));
    p("B path_missing=%d", flag([b pathForResource:@"nope" ofType:@"txt"] == nil));
    p("B url_data=%d", flag([[b URLForResource:@"data" withExtension:@"txt"] isFileURL]));
    p("B localized=%s", s([b localizedStringForKey:@"hello" value:@"?" table:nil]));
    p("B localized_missing=%s", s([b localizedStringForKey:@"absent" value:@"fallback" table:nil]));
    NSArray *locs = [b localizations];
    p("B localizations=%s", s(sortedJoined(locs, @",")));
    p("B preferred=%s", s(sortedJoined([b preferredLocalizations], @",")));
    p("B dev=%s", s([b developmentLocalization]));
    p("B exec_nil=%d", flag([b executablePath] == nil));
    p("B loaded=%d", flag(![b isLoaded]));
    p("B load=%d", flag([b load]));
    NSError *berr = nil;
    p("B load_err=%d err=%s", flag([b loadAndReturnError:&berr]), e(berr));
    p("B principal=%d", flag([b principalClass] == nil));
    p("B unload=%d", flag([b unload]));
    p("B preflight=%d", flag([b preflightAndReturnError:NULL]));

    NSBundle *main = [NSBundle mainBundle];
    NSString *exe = [[NSProcessInfo processInfo] arguments][0];
    p("B main_exec=%d", flag([[main executablePath] isEqual:exe]));
    p("B main_bundle_is_exedir=%d", flag([[main bundlePath] isEqual:[exe stringByDeletingLastPathComponent]]));
    p("B main_res_under_exedir=%d", flag([[main resourcePath] hasPrefix:[exe stringByDeletingLastPathComponent]]));
    p("B main_id=%s", s([main bundleIdentifier]));
    p("B all_bundles_has_main=%d", flag([[NSBundle allBundles] containsObject:main]));
    p("B main_localizations=[%s] main_preferred=%s",
      s(sortedJoined([main localizations], @",")), s(sortedJoined([main preferredLocalizations], @",")));
    [fm removeItemAtPath:base error:NULL];
}

// ---------------------------------------------------------------------- keyed
static NSString *plistXML(id obj) {
    NSData *d = [NSPropertyListSerialization dataWithPropertyList:obj
        format:NSPropertyListXMLFormat_v1_0 options:0 error:NULL];
    return d ? [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease] : nil;
}

static NSString *archiveClassNames(NSDictionary *plist) {
    NSArray *objects = [plist objectForKey:@"$objects"];
    NSMutableArray *names = [NSMutableArray array];
    for (id o in objects) {
        if ([o isKindOfClass:[NSDictionary class]] && [o objectForKey:@"$classname"])
            [names addObject:[o objectForKey:@"$classname"]];
    }
    return sortedJoined(names, @",");
}

static NSString *archiveTopKeys(NSDictionary *plist) {
    return sortedJoined([[plist objectForKey:@"$top"] allKeys], @",");
}

static NSData *dataFromHex(const char *hex) {
    size_t n = strlen(hex) / 2;
    NSMutableData *d = [NSMutableData dataWithLength:n];
    unsigned char *b = [d mutableBytes];
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(hex + 2 * i, "%2x", &v);
        b[i] = (unsigned char)v;
    }
    return d;
}

/* Host NSKeyedArchiver output for the src dictionary below: the guest must
   read an archive produced by Apple's implementation. */
static const char *hostKeyedArchiveHex =
    "62706c6973743030d4010203040506070a582476657273696f6e592461726368697665725424746f7058246f626a6563747312000186a05f100f4e534b657965644172636869766572d1080954726f6f748001af10110b0c1d1e1f2021222728292f303132363955246e756c6cd30d0e0f10161c574e532e6b6579735a4e532e6f626a656374735624636c617373a5111213141580028003800480058006a51718191a1b8007800b800c800d800e801051645464617461516e51735464617465d20e0f2326a2242580088009800a5161234004000000000000d22a2b2c2d5a24636c6173736e616d655824636c6173736573574e534172726179a22c2e584e534f626a6563744378797a102a53737472d2330f3435574e532e74696d6523c1cd204320000000800fd22a2b3738564e5344617465a2372ed22a2b3a3b5c4e5344696374696f6e617279a23a2e00080011001a00240029003200370049004c005100530067006d0074007c0087008e009400960098009a009c009e00a400a600a800aa00ac00ae00b000b200b700b900bb00c000c500c800ca00cc00ce00d000d900de00e900f200fa00fd0106010a010c01100115011d01260128012d01340137013c01490000000000000201000000000000003c0000000000000000000000000000014c";

static void probeKeyed(void) {
    NSDate *date = [NSDate dateWithTimeIntervalSince1970:1000000];
    NSDictionary *src = [NSDictionary dictionaryWithObjectsAndKeys:
        @"str", @"s",
        [NSNumber numberWithInt:42], @"n",
        [NSArray arrayWithObjects:@"a", [NSNumber numberWithDouble:2.5], nil], @"d",
        [NSData dataWithBytes:"xyz" length:3], @"data",
        date, @"date", nil];
    NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:src];
    p("K arch_len_gt0=%d", flag([arch length] > 0));
    id plist = [NSPropertyListSerialization propertyListWithData:arch options:0 format:NULL error:NULL];
    p("K plist_dict=%d archiver=%s version=%s top=%s objects_ge6=%d",
      flag([plist isKindOfClass:[NSDictionary class]]),
      s([plist objectForKey:@"$archiver"]), s([plist objectForKey:@"$version"]),
      s(archiveTopKeys(plist)), flag([[plist objectForKey:@"$objects"] count] >= 6));
    p("K classes=%s", s(archiveClassNames(plist)));
    id back = [NSKeyedUnarchiver unarchiveObjectWithData:arch];
    p("K roundtrip=%d eq=%d", flag(back != nil), flag([back isEqual:src]));
    id hostBack = [NSKeyedUnarchiver unarchiveObjectWithData:dataFromHex(hostKeyedArchiveHex)];
    p("K host_archive=%d eq=%d", flag(hostBack != nil), flag([hostBack isEqual:src]));
    p("K back_s=%s back_n=%s back_d=%s", s([back objectForKey:@"s"]),
      s([back objectForKey:@"n"]),
      s([[back objectForKey:@"d"] componentsJoinedByString:@","]));

    NSError *err = nil;
    NSData *secure = [NSKeyedArchiver archivedDataWithRootObject:src requiringSecureCoding:YES error:&err];
    p("K secure_arch=%d err=%s", flag(secure != nil), e(err));
    NSSet *classes = [NSSet setWithObjects:[NSDictionary class], [NSArray class],
        [NSString class], [NSNumber class], [NSData class], [NSDate class], nil];
    err = nil;
    id sback = [NSKeyedUnarchiver unarchivedObjectOfClasses:classes fromData:secure error:&err];
    p("K secure_unarch=%d eq=%d err=%s", flag(sback != nil), flag([sback isEqual:src]), e(err));
    err = nil;
    id wrong = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSString class] fromData:secure error:&err];
    p("K secure_wrong nil=%d err=%s", flag(wrong == nil), e(err));
    err = nil;
    NSData *garbage = [@"not an archive" dataUsingEncoding:NSUTF8StringEncoding];
    id g = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSString class] fromData:garbage error:&err];
    p("K secure_garbage nil=%d err=%s", flag(g == nil), e(err));
    err = nil;
    id empty = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSString class] fromData:[NSData data] error:&err];
    p("K secure_empty nil=%d err=%s", flag(empty == nil), e(err));

    NSString *xml = plistXML(plist);
    p("K xml_has_keyedarchiver=%d", flag(xml != nil && [xml rangeOfString:@"NSKeyedArchiver"].location != NSNotFound));
}

// ----------------------------------------------------------------------- task
static void probeTask(void) {
    NSTask *t = [[[NSTask alloc] init] autorelease];
    [t setLaunchPath:@"/bin/sh"];
    [t setArguments:[NSArray arrayWithObjects:@"-c", @"exit 7", nil]];
    [t launch];
    [t waitUntilExit];
    p("T exit=%d reason=%d running=%d", [t terminationStatus], (int)[t terminationReason],
      flag([t isRunning]));

    NSTask *t2 = [[[NSTask alloc] init] autorelease];
    NSPipe *pipe = [NSPipe pipe];
    [t2 setLaunchPath:@"/bin/sh"];
    [t2 setArguments:[NSArray arrayWithObjects:@"-c", @"printf hi", nil]];
    [t2 setStandardOutput:pipe];
    [t2 launch];
    NSData *out = [[pipe fileHandleForReading] readDataToEndOfFile];
    [t2 waitUntilExit];
    p("T out=%s status=%d", s([[[NSString alloc] initWithData:out encoding:NSUTF8StringEncoding] autorelease]),
      [t2 terminationStatus]);

    NSTask *t3 = [[[NSTask alloc] init] autorelease];
    [t3 setLaunchPath:@"/bin/sleep"];
    [t3 setArguments:[NSArray arrayWithObject:@"10"]];
    [t3 launch];
    [t3 terminate];
    [t3 waitUntilExit];
    p("T term_status=%d reason=%d running=%d", [t3 terminationStatus],
      (int)[t3 terminationReason], flag([t3 isRunning]));

    NSTask *t4 = [[[NSTask alloc] init] autorelease];
    [t4 setLaunchPath:@"/no/such/f28/binary"];
    @try {
        [t4 launch];
        p("T missing_launch=noexcept");
    } @catch (NSException *ex) {
        p("T missing_launch=%s", s([ex name]));
    }

    NSTask *t5 = [[[NSTask alloc] init] autorelease];
    NSPipe *pipe5 = [NSPipe pipe];
    [t5 setLaunchPath:@"/bin/sh"];
    [t5 setArguments:[NSArray arrayWithObjects:@"-c", @"printf %s \"$F28X\"", nil]];
    [t5 setEnvironment:[NSDictionary dictionaryWithObject:@"envval" forKey:@"F28X"]];
    [t5 setStandardOutput:pipe5];
    [t5 launch];
    NSData *out5 = [[pipe5 fileHandleForReading] readDataToEndOfFile];
    [t5 waitUntilExit];
    p("T env_out=%s", s([[[NSString alloc] initWithData:out5 encoding:NSUTF8StringEncoding] autorelease]));
}

// -------------------------------------------------------------------- wrapper
static void probeWrapper(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *base = tmpBase(@"wrap");
    [fm removeItemAtPath:base error:NULL];
    [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:NULL];

    NSFileWrapper *dir = [[[NSFileWrapper alloc] initDirectoryWithFileWrappers:
        [NSDictionary dictionary]] autorelease];
    [dir addRegularFileWithContents:[@"wrapped" dataUsingEncoding:NSUTF8StringEncoding]
                  preferredFilename:@"a.txt"];
    [dir addSymbolicLinkWithDestination:@"/tmp" preferredFilename:@"link"];
    NSData *ser = [dir serializedRepresentation];
    p("W ser_len_gt0=%d", flag([ser length] > 0));
    NSFileWrapper *back = [[[NSFileWrapper alloc] initWithSerializedRepresentation:ser] autorelease];
    p("W back_dir=%d keys=%s", flag([back isDirectory]),
      s(sortedJoined([[back fileWrappers] allKeys], @",")));
    p("W a_contents=%s link_dest=%s",
      s([[[NSString alloc] initWithData:[[[back fileWrappers] objectForKey:@"a.txt"] regularFileContents]
          encoding:NSUTF8StringEncoding] autorelease]),
      s([[[back fileWrappers] objectForKey:@"link"] symbolicLinkDestination]));

    NSURL *url = [NSURL fileURLWithPath:[base stringByAppendingPathComponent:@"Out"]];
    NSError *err = nil;
    BOOL wrote = [dir writeToURL:url options:NSFileWrapperWritingAtomic originalContentsURL:nil error:&err];
    p("W write=%d err=%s", flag(wrote), e(err));
    NSString *out = [base stringByAppendingPathComponent:@"Out"];
    p("W disk_file=%d disk_a=%d disk_link=%d",
      flag([fm fileExistsAtPath:[out stringByAppendingPathComponent:@"a.txt"]]),
      flag([[NSString stringWithContentsOfFile:[out stringByAppendingPathComponent:@"a.txt"]]
            isEqual:@"wrapped"]),
      flag([[[fm destinationOfSymbolicLinkAtPath:[out stringByAppendingPathComponent:@"link"] error:NULL]
            description] isEqual:@"/tmp"]));
    [fm removeItemAtPath:base error:NULL];
}

// ----------------------------------------------------------------------- main
static void runSection(const char *name, void (*fn)(void)) {
    p("=== %s ===", name);
    @try {
        fn();
    } @catch (NSException *ex) {
        p("SECTION %s EXCEPTION %s", name, s([ex name]));
    }
}

static int want(const char *only, const char *name) {
    if (only == NULL) return 1;
    size_t n = strlen(name);
    const char *q = only;
    while ((q = strstr(q, name)) != NULL) {
        if ((q == only || q[-1] == ',') && (q[n] == ',' || q[n] == '\0')) return 1;
        q += n;
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argv;
    const char *only = argc > 1 ? argv[1] : NULL;
    if (want(only, "filemanager")) runSection("filemanager", probeFileManager);
    if (want(only, "filehandle")) runSection("filehandle", probeFileHandle);
    if (want(only, "processinfo")) runSection("processinfo", probeProcessInfo);
    if (want(only, "bundle")) runSection("bundle", probeBundle);
    if (want(only, "keyed")) runSection("keyed", probeKeyed);
    if (want(only, "task")) runSection("task", probeTask);
    if (want(only, "wrapper")) runSection("wrapper", probeWrapper);
    printf("F28-FILES-DONE\n");
    return 0;
}
