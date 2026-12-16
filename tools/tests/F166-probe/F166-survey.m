/* SPDX-License-Identifier: MPL-2.0 */
/* F166 survey: Foundation breadth-33 differential probe (fork per case).
   Host golden = two identical host runs against macOS Foundation, -AppleLocale en_US pinned, TZ=GMT. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <pthread.h>
#include <objc/runtime.h>
#include <objc/objc-sync.h>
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
static void A(const char *label, NSArray *a) {
    printf("%s=[%s]\n", label, a ? [[a componentsJoinedByString:@","] UTF8String] : "(nil)");
}
static void R(const char *label, NSRange r) {
    printf("%s={%lu,%lu}\n", label, (unsigned long)r.location, (unsigned long)r.length);
}
static void I(const char *label, long long v) { printf("%s=%lld\n", label, v); }
static void U(const char *label, unsigned long long v) { printf("%s=%llu\n", label, v); }
static void B(const char *label, BOOL v) { printf("%s=%d\n", label, v ? 1 : 0); }
static void D(const char *label, double v) { printf("%s=%.17g\n", label, v); }
static void Hx(const char *label, NSData *d) {
    const unsigned char *b = [d bytes];
    printf("%s=", label);
    for (NSUInteger i = 0; i < [d length]; i++) printf("%02x", b[i]);
    printf("\n");
}
static void XC(const char *label, void (^blk)(void)) {
    @try { blk(); printf("%s=noexc\n", label); }
    @catch (NSException *e) { printf("%s=EXC:%s\n", label, [[e name] UTF8String]); }
    @catch (id e) { printf("%s=EXC:other\n", label); }
}
static void errLine(const char *label, NSError *e) {
    printf("%s=%s/%ld\n", label, e ? [[e domain] UTF8String] : "(nil)", e ? (long)[e code] : 0L);
}
static const char *C(NSString *s) { return s ? [s UTF8String] : "(nil)"; }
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
    NSString *home = NSHomeDirectory();
    if (home && [p hasPrefix:home]) return [@"<HOME>" stringByAppendingString:[p substringFromIndex:[home length]]];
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
    char path[] = "/tmp/F166-survey.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("== %s TMP-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd, 1); close(fd); alarm(60);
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

/* ---------- NSURL / NSURLComponents ---------- */
static void ULine(const char *label, NSURL *u) {
    if (!u) { printf("%s=(nil)\n", label); return; }
    printf("%s=[%s] scheme=%s host=%s port=%s path=[%s] q=%s f=%s user=%s pass=%s file=%d last=%s ext=%s\n",
           label, C(norm([u absoluteString])), C([u scheme]), C([u host]),
           C([u port] ? [[u port] stringValue] : nil), C([u path]), C([u query]), C([u fragment]),
           C([u user]), C([u password]), [u isFileURL] ? 1 : 0,
           C([u lastPathComponent]), C([u pathExtension]));
}
static void c_url5(void) {
    const char *urls[] = {
        "http://user:pass@example.com:8080/a/b/../c?q=1#frag",
        "http://example.com", "http://example.com/", "http://example.com/a%20b",
        "file:///tmp/x", "file:/tmp/x", "mailto:user@example.com",
        "ftp://ftp.example.com/pub/file.txt;type=i", "data:text/plain;base64,SGVsbG8=",
        "//example.com/path", "/relative/path", "?query", "#frag",
        "http://[::1]:8080/x", "http://example.com/a?b=c&d=e#f", "",
        " http://example.com", "http://exa mple.com", "http://example.com/%zz",
        "http://example.com/%41", "http://example.com/a//b/./c",
        NULL
    };
    for (int i = 0; urls[i]; i++) {
        char label[16]; snprintf(label, sizeof label, "u%d", i);
        NSURL *u = [NSURL URLWithString:[NSString stringWithUTF8String:urls[i]]];
        ULine(label, u);
        if (u) {
            char l2[24]; snprintf(l2, sizeof l2, "u%d.std", i);
            ULine(l2, [u standardizedURL]);
        }
    }
    NSURL *base = [NSURL URLWithString:@"http://example.com/dir/"];
    NSURL *rel = [NSURL URLWithString:@"sub/x?y#z" relativeToURL:base];
    ULine("rel", rel);
    ULine("relAbs", [rel absoluteURL]);
    ULine("relBase", [rel baseURL]);
    ULine("relStd", [[NSURL URLWithString:@"../up"] absoluteURL]);
    NSURL *f = [NSURL fileURLWithPath:@"/tmp/a b/c.txt"];
    ULine("filePath", f);
    B("fileIsFile", [f isFileURL]);
    S("filePathStr", [f path]);
    S("fileDesc", [f description]);
    NSURL *app = [[NSURL URLWithString:@"http://example.com/a/b.txt"] URLByAppendingPathComponent:@"c.d"];
    ULine("append", app);
    ULine("appendExt", [[NSURL URLWithString:@"http://example.com/a/b"] URLByAppendingPathExtension:@"json"]);
    ULine("delLast", [[NSURL URLWithString:@"http://example.com/a/b/c.txt"] URLByDeletingLastPathComponent]);
    ULine("delExt", [[NSURL URLWithString:@"http://example.com/a/b.txt"] URLByDeletingPathExtension]);
    S("resourceSpec", [[NSURL URLWithString:@"http://example.com/a?b#c"] resourceSpecifier]);
    A("pathComponents", [[NSURL URLWithString:@"http://example.com/a/b/"] pathComponents]);
    B("hasDirPath", [[NSURL URLWithString:@"http://example.com/a/b/"] hasDirectoryPath]);
    B("eqTrailing", [[NSURL URLWithString:@"http://example.com/a"] isEqual:[NSURL URLWithString:@"http://example.com/a"]]);
    B("eqSlash", [[NSURL URLWithString:@"http://example.com/a"] isEqual:[NSURL URLWithString:@"http://example.com/a/"]]);
    B("eqRelAbs", [rel isEqual:[rel absoluteURL]]);
    NSURL *spaceURL = [NSURL URLWithString:@"http://x/y z"];
    B("badSpaceNil", spaceURL == nil);
    S("badSpace", [spaceURL absoluteString]);

    NSURLComponents *c = [NSURLComponents componentsWithString:@"http://user:pass@example.com:8080/a/b?q=1#f"];
    S("c.scheme", [c scheme]); S("c.host", [c host]); P("c.port", [c port]);
    S("c.path", [c path]); S("c.query", [c query]); S("c.fragment", [c fragment]);
    S("c.user", [c user]); S("c.password", [c password]);
    S("c.string", [c string]); S("c.pePath", [c percentEncodedPath]);
    for (NSURLQueryItem *it in [c queryItems]) printf("c.item=%s=%s\n", C([it name]), C([it value]));
    [c setScheme:@"https"]; [c setHost:@"EXAMPLE.org"]; [c setPort:@443];
    [c setPath:@"/x y/z"]; [c setQuery:@"a=1&b=2"]; [c setFragment:@"fg"];
    S("c2.string", [c string]); S("c2.encoded", [c percentEncodedQuery]);
    S("c2.pePath", [c percentEncodedPath]);
    [c setPercentEncodedQuery:@"a=%20&b=%zz"];
    S("c3.query", [c query]);
    [c setPercentEncodedPath:@"/p%20q"];
    S("c3.path", [c path]);
    [c setQueryItems:@[[NSURLQueryItem queryItemWithName:@"k" value:@"v v"],
                       [NSURLQueryItem queryItemWithName:@"n" value:nil],
                       [NSURLQueryItem queryItemWithName:@"e" value:@""]]];
    S("c4.string", [c string]);
    [c setQueryItems:[c queryItems]];
    S("c5.string", [c string]);
    NSURL *cu = [c URL];
    S("c6.url", [cu absoluteString]);
    NSURLComponents *c7 = [NSURLComponents componentsWithString:@"relative/path?x=1"];
    S("c7.scheme", [c7 scheme]); S("c7.path", [c7 path]); S("c7.query", [c7 query]);
    S("c7.url", [[c7 URL] absoluteString]);
    S("c7.rel", [[c7 URLRelativeToURL:[NSURL URLWithString:@"http://base/dir/"]] absoluteString]);
    NSURLComponents *c8 = [NSURLComponents componentsWithURL:[NSURL URLWithString:@"http://a/b?c=1"] resolvingAgainstBaseURL:NO];
    S("c8.string", [c8 string]);
    NSURLComponents *c9 = [NSURLComponents componentsWithString:@"http://a/b%zz"];
    S("c9.string", [c9 string]); S("c9.path", [c9 path]);
    NSURLComponents *c10 = [NSURLComponents componentsWithString:@"http://a/b%20c"];
    S("c10.pePath", [c10 percentEncodedPath]); S("c10.path", [c10 path]);
    NSURLComponents *c11 = [NSURLComponents componentsWithString:@"http://a?x=1&x=2&y=&z"];
    NSArray *qi = [c11 queryItems];
    printf("c11.n=%lu\n", (unsigned long)[qi count]);
    for (NSURLQueryItem *it in qi) printf("c11.item=%s=%s\n", C([it name]), C([it value]));
    NSURLComponents *c12 = [NSURLComponents componentsWithString:@"http://a?"];
    printf("c12.items=%s\n", [c12 queryItems] ? "arr" : "(nil)");
    NSURLComponents *c13 = [NSURLComponents componentsWithString:@"http://a#f"];
    S("c13.query", [c13 query]); S("c13.fragment", [c13 fragment]);
}

/* ---------- NSFileManager attribute matrix ---------- */
static void attrLine(const char *label, NSString *path, NSArray *keys) {
    NSError *e = nil;
    NSDictionary *a = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:&e];
    printf("%s.err=%s\n", label, a ? "-" : [[NSString stringWithFormat:@"%@/%ld", [e domain], (long)[e code]] UTF8String]);
    for (NSString *k in keys) {
        id v = [a objectForKey:k];
        if (!v) { printf("%s.%s=(nil)\n", label, [k UTF8String]); continue; }
        if ([k isEqualToString:NSFileOwnerAccountID])
            printf("%s.%s=%d\n", label, [k UTF8String], [(NSNumber *)v intValue] == getuid());
        else if ([v isKindOfClass:[NSDate class]])
            printf("%s.%s=%.0f\n", label, [k UTF8String], [(NSDate *)v timeIntervalSinceReferenceDate]);
        else
            printf("%s.%s=%s\n", label, [k UTF8String], [[v description] UTF8String]);
    }
}
static void c_fm2(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    g_tmp = tmpDir(@"F166-fm2");
    NSString *file = [g_tmp stringByAppendingPathComponent:@"f.txt"];
    NSString *dir = [g_tmp stringByAppendingPathComponent:@"d"];
    NSString *link = [g_tmp stringByAppendingPathComponent:@"l"];
    NSString *dangling = [g_tmp stringByAppendingPathComponent:@"dl"];
    [fm createDirectoryAtPath:dir withIntermediateDirectories:NO attributes:@{NSFilePosixPermissions: @0750} error:NULL];
    B("createFile", [fm createFileAtPath:file contents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding]
                              attributes:@{NSFilePosixPermissions: @0640}]);
    NSArray *fk = @[NSFileType, NSFileSize, NSFilePosixPermissions, NSFileOwnerAccountID,
                    NSFileExtensionHidden, NSFileReferenceCount];
    attrLine("file", file, fk);
    attrLine("dir", dir, @[NSFileType, NSFilePosixPermissions]);
    NSDate *md = [NSDate dateWithTimeIntervalSinceReferenceDate:600000000];
    NSError *se = nil;
    B("setAttrs", [fm setAttributes:@{NSFilePosixPermissions: @0600, NSFileModificationDate: md} ofItemAtPath:file error:&se]);
    errLine("setAttrs.err", se);
    attrLine("file2", file, @[NSFilePosixPermissions, NSFileModificationDate]);
    B("symlink", [fm createSymbolicLinkAtPath:link withDestinationPath:@"f.txt" error:NULL]);
    S("symDest", [fm destinationOfSymbolicLinkAtPath:link error:NULL]);
    attrLine("link", link, @[NSFileType, NSFileSize]);
    B("dangling", [fm createSymbolicLinkAtPath:dangling withDestinationPath:@"nope" error:NULL]);
    attrLine("dangling", dangling, @[NSFileType, NSFileSize]);
    S("danglingDest", [fm destinationOfSymbolicLinkAtPath:dangling error:NULL]);
    B("fileExistsLink", [fm fileExistsAtPath:link]);
    B("fileExistsDangling", [fm fileExistsAtPath:dangling]);
    B("isDir", [fm fileExistsAtPath:dir isDirectory:NULL]);
    BOOL isd = NO; [fm fileExistsAtPath:file isDirectory:&isd];
    B("fileIsDir", isd);
    B("readable", [fm isReadableFileAtPath:file]);
    B("writable", [fm isWritableFileAtPath:file]);
    B("executable", [fm isExecutableFileAtPath:file]);
    B("dirExecutable", [fm isExecutableFileAtPath:dir]);

    NSString *tree = [g_tmp stringByAppendingPathComponent:@"tree"];
    [fm createDirectoryAtPath:[tree stringByAppendingPathComponent:@"b"] withIntermediateDirectories:YES attributes:nil error:NULL];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@"a.txt"] contents:[@"a" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@"b/c.txt"] contents:[@"c" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    [fm createFileAtPath:[tree stringByAppendingPathComponent:@".hidden"] contents:[@"h" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
    NSArray *flat = [[fm contentsOfDirectoryAtPath:tree error:NULL] sortedArrayUsingSelector:@selector(compare:)];
    A("contents", flat);
    NSArray *subs = [[fm subpathsAtPath:tree] sortedArrayUsingSelector:@selector(compare:)];
    A("subpaths", subs);
    NSMutableArray *enum1 = [NSMutableArray array];
    for (NSString *p in [fm enumeratorAtPath:tree]) [enum1 addObject:p];
    [enum1 sortUsingSelector:@selector(compare:)];
    A("enum1", enum1);
    NSMutableArray *enum2 = [NSMutableArray array];
    for (NSURL *u in [fm enumeratorAtURL:[NSURL fileURLWithPath:tree]
             includingPropertiesForKeys:nil options:NSDirectoryEnumerationSkipsHiddenFiles
                             errorHandler:nil])
        [enum2 addObject:[u lastPathComponent]];
    [enum2 sortUsingSelector:@selector(compare:)];
    A("enum2", enum2);
    NSMutableArray *enum3 = [NSMutableArray array];
    NSDirectoryEnumerator *de = [fm enumeratorAtURL:[NSURL fileURLWithPath:tree]
                        includingPropertiesForKeys:nil options:0 errorHandler:nil];
    for (NSURL *u in de) [enum3 addObject:[u lastPathComponent]];
    [enum3 sortUsingSelector:@selector(compare:)];
    A("enum3", enum3);

    NSString *copy = [g_tmp stringByAppendingPathComponent:@"copy.txt"];
    B("copyItem", [fm copyItemAtPath:file toPath:copy error:NULL]);
    B("contentsEqual", [fm contentsEqualAtPath:file andPath:copy]);
    NSString *moved = [g_tmp stringByAppendingPathComponent:@"moved.txt"];
    B("moveItem", [fm moveItemAtPath:copy toPath:moved error:NULL]);
    B("copyGone", [fm fileExistsAtPath:copy]);
    B("movedThere", [fm fileExistsAtPath:moved]);
    B("removeItem", [fm removeItemAtPath:moved error:NULL]);
    B("removedGone", [fm fileExistsAtPath:moved]);
    NSError *re = nil;
    [fm removeItemAtPath:moved error:&re];
    errLine("removeMissingErr", re);

    B("defaultSame", [NSFileManager defaultManager] == fm);
    S("displayName", [fm displayNameAtPath:file]);
    NSArray *dirContents = [fm directoryContentsAtPath:tree];
    B("dirContentsCount", [dirContents count] == 4);
    NSDictionary *fsa = [fm attributesOfFileSystemForPath:g_tmp error:NULL];
    NSArray *fsk = [[fsa allKeys] sortedArrayUsingSelector:@selector(compare:)];
    A("fsKeys", fsk);
    B("fsSizePos", [[fsa objectForKey:NSFileSystemSize] unsignedLongLongValue] > 0);
    B("fsFreeNonNeg", [fsa objectForKey:NSFileSystemFreeSize] != nil);
}

/* ---------- NSProcessInfo ---------- */
static void c_proc2(void) {
    NSProcessInfo *pi = [NSProcessInfo processInfo];
    B("pidPos", [pi processIdentifier] > 0);
    S("processName", [[pi processName] stringByReplacingOccurrencesOfString:@"-host" withString:@""]);
    [pi setProcessName:@"F166-renamed"];
    S("processNameSet", [pi processName]);
    [pi setProcessName:@"F166-survey"];
    S("processNameBack", [pi processName]);
    NSArray *args = [pi arguments];
    B("argsNonEmpty", [args count] > 0);
    B("argsLocale", [args containsObject:@"-AppleLocale"]);
    B("argsFirstSelf", [[args objectAtIndex:0] containsString:@"F166-survey"]);
    setenv("F166_CUSTOM", "v1", 1);
    NSDictionary *env = [pi environment];
    S("envCustom", [env objectForKey:@"F166_CUSTOM"]);
    B("envHome", [env objectForKey:@"HOME"] != nil);
    B("envPath", [env objectForKey:@"PATH"] != nil);
    B("envMatchesGetenv", [[env objectForKey:@"F166_CUSTOM"] isEqualToString:[NSString stringWithUTF8String:getenv("F166_CUSTOM")]]);
    NSOperatingSystemVersion v = [pi operatingSystemVersion];
    I("osMajorRange", v.majorVersion >= 0);
    I("osMinorRange", v.minorVersion >= 0);
    B("osStringNonEmpty", [[pi operatingSystemVersionString] length] > 0);
    B("osAtLeastZero", [pi isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion){0,0,0}]);
    B("osAtLeastHuge", [pi isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion){9999,0,0}]);
    B("osAtLeastSelf", [pi isOperatingSystemAtLeastVersion:v]);
    B("procCount", [pi processorCount] >= 1);
    B("activeCount", [pi activeProcessorCount] >= 1);
    B("activeLE", [pi activeProcessorCount] <= [pi processorCount]);
    B("memPos", [pi physicalMemory] > 0);
    NSTimeInterval u1 = [pi systemUptime];
    NSTimeInterval u2 = [pi systemUptime];
    B("uptimePos", u1 > 0);
    B("uptimeMono", u2 >= u1);
    NSString *g1 = [pi globallyUniqueString];
    NSString *g2 = [pi globallyUniqueString];
    B("guidNonEmpty", [g1 length] > 0);
    B("guidUnique", ![g1 isEqualToString:g2]);
    B("guidNoSlash", [g1 rangeOfString:@"/"].location == NSNotFound);
    S("hostName", [pi hostName] ? @"(set)" : @"(nil)");
    B("userNameSet", [pi userName] != nil);
    B("fullUserNameSet", [pi fullUserName] != nil);
    B("hostNoSpace", [[pi hostName] rangeOfString:@" "].location == NSNotFound);
}

static NSInteger g_undoState = 0;
@interface UndoTarget : NSObject
- (void)setState:(NSNumber *)v;
@end
@implementation UndoTarget
- (void)setState:(NSNumber *)v { g_undoState = [v integerValue]; }
@end

@interface NoteRec : NSObject {
@public
    NSMutableArray *log;
    NSNotificationCenter *center;
    NSString *selfName;
}
- (void)note:(NSNotification *)n;
- (void)noteAndRemove:(NSNotification *)n;
@end
@implementation NoteRec
- (id)init { if ((self = [super init])) { log = [NSMutableArray new]; } return self; }
- (void)dealloc { [log release]; [super dealloc]; }
- (void)note:(NSNotification *)n {
    [log addObject:[NSString stringWithFormat:@"%@:%@:%@", [[n name] description] ?: @"(nil)",
                    [[n object] description] ?: @"(nil)",
                    [[n userInfo] objectForKey:@"k"] ?: @"(nil)"]];
}
- (void)noteAndRemove:(NSNotification *)n {
    [log addObject:[NSString stringWithFormat:@"rm:%@", [n name]]];
    [[NSNotificationCenter defaultCenter] removeObserver:self name:[n name] object:nil];
}
@end

/* ---------- NSUserDefaults ---------- */
static void defMatrix(NSUserDefaults *d, NSString *key, id val) {
    [d setObject:val forKey:key];
    printf("%s obj=%s\n", [key UTF8String], [[[d objectForKey:key] description] UTF8String]);
    B(" bool", [d boolForKey:key]);
    I(" int", (long long)[d integerForKey:key]);
    D(" dbl", [d doubleForKey:key]);
    S(" str", [d stringForKey:key]);
    S(" arr", [d arrayForKey:key] ? @"arr" : @"(nil)");
    S(" dict", [d dictionaryForKey:key] ? @"dict" : @"(nil)");
    S(" strarr", [d stringArrayForKey:key] ? @"arr" : @"(nil)");
    S(" data", [d dataForKey:key] ? @"data" : @"(nil)");
    [d removeObjectForKey:key];
}
static void c_def2(void) {
    NSUserDefaults *std = [NSUserDefaults standardUserDefaults];
    B("stdSame", [NSUserDefaults standardUserDefaults] == std);
    S("argLocale", [std stringForKey:@"AppleLocale"]);
    P("argLocaleObj", [std objectForKey:@"AppleLocale"]);
    S("argMissing", [std stringForKey:@"F166-NoSuchKey"]);
    B("argMissingBool", [std boolForKey:@"F166-NoSuchKey"]);
    I("argMissingInt", (long long)[std integerForKey:@"F166-NoSuchKey"]);
    [std registerDefaults:@{@"F166RegStr": @"reg", @"F166RegInt": @7, @"F166RegBool": @YES}];
    S("regStr", [std stringForKey:@"F166RegStr"]);
    I("regInt", (long long)[std integerForKey:@"F166RegInt"]);
    B("regBool", [std boolForKey:@"F166RegBool"]);
    [std setObject:@"over" forKey:@"F166RegStr"];
    S("regOver", [std stringForKey:@"F166RegStr"]);
    [std removeObjectForKey:@"F166RegStr"];
    S("regRestored", [std stringForKey:@"F166RegStr"]);

    NSDictionary *vol = @{@"F166VolKey": @"A", @"F166VolNum": @42};
    [std setVolatileDomain:vol forName:@"F166Volatile"];
    printf("volNamesHas=%d\n", [[std volatileDomainNames] containsObject:@"F166Volatile"]);
    P("volA", [[std volatileDomainForName:@"F166Volatile"] objectForKey:@"F166VolKey"]);
    S("volReadA", [std stringForKey:@"F166VolKey"]);
    I("volReadN", (long long)[std integerForKey:@"F166VolNum"]);
    P("dictRepA", [[std dictionaryRepresentation] objectForKey:@"F166VolKey"]);
    [std removeVolatileDomainForName:@"F166Volatile"];
    printf("volNamesHas2=%d\n", [[std volatileDomainNames] containsObject:@"F166Volatile"]);
    S("volGoneA", [std stringForKey:@"F166VolKey"]);

    NSString *suite = @"os.ravyn.F166.probe";
    NSUserDefaults *d = [[NSUserDefaults alloc] initWithSuiteName:suite];
    B("suiteNonNil", d != nil);
    [d removePersistentDomainForName:suite];
    [d setObject:@"strval" forKey:@"s"];
    [d setInteger:123 forKey:@"i"];
    [d setBool:YES forKey:@"b"];
    [d setDouble:2.5 forKey:@"f"];
    [d setObject:@[@"x", @"y"] forKey:@"arr"];
    [d setObject:@{@"k": @1} forKey:@"dict"];
    [d setObject:[@"bytes" dataUsingEncoding:NSUTF8StringEncoding] forKey:@"data"];
    [d setObject:@[@1, @"two"] forKey:@"mixed"];
    [d setObject:@"http://example.com/x" forKey:@"urlstr"];
    [d synchronize];
    S("s", [d stringForKey:@"s"]);
    I("i", (long long)[d integerForKey:@"i"]);
    B("b", [d boolForKey:@"b"]);
    D("f", [d doubleForKey:@"f"]);
    I("floatAsInt", (long long)[d integerForKey:@"f"]);
    S("intAsStr", [d stringForKey:@"i"]);
    B("intAsBool", [d boolForKey:@"i"]);
    S("boolAsStr", [d stringForKey:@"b"]);
    S("mixedStrArr", [d stringArrayForKey:@"mixed"] ? @"arr" : @"(nil)");
    S("arrAsStr", [d stringForKey:@"arr"]);
    S("dictAsStr", [d stringForKey:@"dict"]);
    S("dataAsStr", [d stringForKey:@"data"]);
    NSArray *pkeys = [[[d persistentDomainForName:suite] allKeys] sortedArrayUsingSelector:@selector(compare:)];
    S("persistKeys", [pkeys componentsJoinedByString:@","]);
    B("syncAgain", [d synchronize]);
    [d removePersistentDomainForName:suite];
    B("goneAfterRemove", [d objectForKey:@"s"] == nil);

    defMatrix(d, @"m1", @YES);
    defMatrix(d, @"m2", @42);
    defMatrix(d, @"m3", @"42");
    defMatrix(d, @"m4", @"YES");
    defMatrix(d, @"m5", @"hello");
    defMatrix(d, @"m6", @[@1, @2]);
    [d removePersistentDomainForName:suite];
    [d release];
}

/* ---------- NSRunLoop / NSTimer ---------- */
@interface TimerTarget : NSObject {
@public
    int fires;
    int selFires;
    int blockFires;
}
- (void)tick:(NSTimer *)t;
- (void)three:(NSTimer *)t;
- (void)delayed:(id)obj;
@end
@implementation TimerTarget
- (void)tick:(NSTimer *)t { fires++; }
- (void)three:(NSTimer *)t { fires++; if (fires >= 3) [t invalidate]; }
- (void)delayed:(id)obj { selFires++; }
@end
static void spin(NSTimeInterval max, BOOL (^done)(void)) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:max];
    while (!done() && [deadline timeIntervalSinceNow] > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
}
static void c_runloop1(void) {
    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    B("rlNonNil", rl != nil);
    B("mainIsCurrent", [NSRunLoop mainRunLoop] == rl);
    S("defaultMode", NSDefaultRunLoopMode);
    S("commonModes", NSRunLoopCommonModes);
    B("modeNilOutside", [rl currentMode] == nil);
    B("runModePast", [rl runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:-1]]);
    TimerTarget *tt = [TimerTarget new];
    NSTimer *t = [NSTimer timerWithTimeInterval:0.01 target:tt selector:@selector(tick:) userInfo:@"info" repeats:NO];
    B("tValid0", [t isValid]);
    B("tFireDateFuture", [[t fireDate] timeIntervalSinceNow] >= 0);
    D("tInterval", [t timeInterval]);
    P("tUserInfo", [t userInfo]);
    [rl addTimer:t forMode:NSDefaultRunLoopMode];
    NSDate *lim = [rl limitDateForMode:NSDefaultRunLoopMode];
    B("limitNonNil", lim != nil);
    spin(1.0, ^{ return (BOOL)(tt->fires > 0); });
    I("tFires", tt->fires);
    B("tInvalidAfterFire", ![t isValid]);
    B("tFireDatePast", [[t fireDate] timeIntervalSinceNow] <= 0);

    tt->fires = 0;
    NSTimer *t3 = [NSTimer scheduledTimerWithTimeInterval:0.005 target:tt selector:@selector(three:) userInfo:nil repeats:YES];
    spin(2.0, ^{ return (BOOL)(tt->fires >= 3); });
    I("t3Fires", tt->fires);
    B("t3Invalid", ![t3 isValid]);
    [t3 fire];
    I("t3AfterManualFire", tt->fires);

    tt->fires = 0;
    NSTimer *t4 = [NSTimer timerWithTimeInterval:0.01 target:tt selector:@selector(tick:) userInfo:nil repeats:YES];
    [rl addTimer:t4 forMode:NSDefaultRunLoopMode];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.08]];
    /* Fire counts depend on host timer coalescing; pin "ran" and "stops". */
    B("t4Ran", tt->fires >= 1);
    [t4 invalidate];
    int t4stop = tt->fires;
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.03]];
    B("t4Stopped", tt->fires == t4stop);

    tt->selFires = 0;
    [rl performSelector:@selector(delayed:) target:tt argument:nil order:0 modes:@[NSDefaultRunLoopMode]];
    spin(1.0, ^{ return (BOOL)(tt->selFires > 0); });
    I("performSel", tt->selFires);
    [rl performSelector:@selector(delayed:) target:tt argument:nil order:0 modes:@[NSDefaultRunLoopMode]];
    [NSRunLoop cancelPreviousPerformRequestsWithTarget:tt];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    I("performCancelled", tt->selFires);

    __block int pb = 0;
    [rl performBlock:^{ pb++; }];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    I("performBlock", pb);
    /* performBlock:inModes: is absent from the macOS 2026 runtime
       (host: unrecognized selector); not pinned. */
    [tt release];
}

/* ---------- NSPredicate ---------- */
static void c_pred6(void) {
    NSArray *arr = @[@1, @2, @3];
    NSDictionary *obj = @{@"name": @"Bob", @"age": @42, @"tags": @[@"a", @"b"]};
    NSDictionary *obj2 = @{@"name": @"Amy", @"age": @30, @"tags": @[@"b"]};
    NSPredicate *p1 = [NSPredicate predicateWithValue:YES];
    NSPredicate *p0 = [NSPredicate predicateWithValue:NO];
    S("trueFmt", [p1 predicateFormat]);
    S("falseFmt", [p0 predicateFormat]);
    B("trueEval", [p1 evaluateWithObject:nil]);
    B("falseEval", [p0 evaluateWithObject:nil]);
    B("trueConst", [[p1 constantValue] boolValue]);
    B("falseConst", [[p0 constantValue] boolValue]);

    NSPredicate *pa = [NSPredicate predicateWithFormat:@"age > 40"];
    NSPredicate *pb = [NSPredicate predicateWithFormat:@"name BEGINSWITH 'A'"];
    B("paObj", [pa evaluateWithObject:obj]);
    B("paObj2", [pa evaluateWithObject:obj2]);
    B("pbObj", [pb evaluateWithObject:obj]);
    B("pbObj2", [pb evaluateWithObject:obj2]);
    S("paFmt", [pa predicateFormat]);
    S("pbFmt", [pb predicateFormat]);
    I("paOp", [(NSComparisonPredicate *)pa predicateOperatorType]);
    I("paMod", [(NSComparisonPredicate *)pa comparisonPredicateModifier]);
    U("paOpts", [(NSComparisonPredicate *)pa options]);
    P("paLeft", [(NSComparisonPredicate *)pa leftExpression]);
    P("paRight", [(NSComparisonPredicate *)pa rightExpression]);
    I("paLeftType", [[(NSComparisonPredicate *)pa leftExpression] expressionType]);
    S("paLeftKey", [[(NSComparisonPredicate *)pa leftExpression] keyPath]);
    P("paRightConst", [[(NSComparisonPredicate *)pa rightExpression] constantValue]);

    NSPredicate *pAnd = [NSCompoundPredicate andPredicateWithSubpredicates:@[pa, pb]];
    NSPredicate *pOr = [NSCompoundPredicate orPredicateWithSubpredicates:@[pa, pb]];
    NSPredicate *pNot = [NSCompoundPredicate notPredicateWithSubpredicate:pa];
    B("and", [pAnd evaluateWithObject:obj]);
    B("or", [pOr evaluateWithObject:obj2]);
    B("not", [pNot evaluateWithObject:obj]);
    I("andType", [(NSCompoundPredicate *)pAnd compoundPredicateType]);
    A("andSubs", [[(NSCompoundPredicate *)pAnd subpredicates] valueForKey:@"predicateFormat"]);
    S("andFmt", [pAnd predicateFormat]);
    S("orFmt", [pOr predicateFormat]);
    S("notFmt", [pNot predicateFormat]);

    NSPredicate *pin = [NSPredicate predicateWithFormat:@"SELF IN {1, 2, 3}"];
    B("in1", [pin evaluateWithObject:@2]);
    B("in0", [pin evaluateWithObject:@4]);
    S("inFmt", [pin predicateFormat]);
    NSPredicate *pinArr = [NSPredicate predicateWithFormat:@"SELF IN %@", arr];
    B("inArr", [pinArr evaluateWithObject:@3]);
    S("inArrFmt", [pinArr predicateFormat]);
    NSPredicate *pAny = [NSPredicate predicateWithFormat:@"ANY tags == 'b'"];
    B("anyObj", [pAny evaluateWithObject:obj]);
    B("anyObj2", [pAny evaluateWithObject:obj2]);
    S("anyFmt", [pAny predicateFormat]);
    NSPredicate *pCount = [NSPredicate predicateWithFormat:@"tags.@count >= 2"];
    B("countObj", [pCount evaluateWithObject:obj]);
    B("countObj2", [pCount evaluateWithObject:obj2]);
    NSPredicate *pNil = [NSPredicate predicateWithFormat:@"missing == nil"];
    B("nilObj", [pNil evaluateWithObject:obj]);
    B("nilNil", [pNil evaluateWithObject:nil]);

    NSPredicate *pVar = [NSPredicate predicateWithFormat:@"age > $limit"];
    B("varEval", [pVar evaluateWithObject:obj substitutionVariables:@{@"limit": @40}]);
    B("varEvalNo", [pVar evaluateWithObject:obj substitutionVariables:@{@"limit": @50}]);
    S("varFmt", [pVar predicateFormat]);
    NSPredicate *pVar2 = [pVar predicateWithSubstitutionVariables:@{@"limit": @41}];
    S("var2Fmt", [pVar2 predicateFormat]);
    B("var2Eval", [pVar2 evaluateWithObject:obj]);
    XC("varMissing", ^{ [pVar evaluateWithObject:obj substitutionVariables:@{}]; });

    NSPredicate *pBlock = [NSPredicate predicateWithBlock:^BOOL(id o, NSDictionary *b) { return [o intValue] % 2 == 0; }];
    B("block2", [pBlock evaluateWithObject:@4]);
    B("block3", [pBlock evaluateWithObject:@3]);
    B("blockNil", [pBlock evaluateWithObject:nil]);
    S("blockFmt", [pBlock predicateFormat]);

    NSPredicate *pFmt = [NSPredicate predicateWithFormat:@"SELF == %@ AND name == %K", @"x", @"name"];
    S("fmtFmt", [pFmt predicateFormat]);
    NSPredicate *pQ = [NSPredicate predicateWithFormat:@"name == 'O''Brien'"];
    S("quoteFmt", [pQ predicateFormat]);
    B("quoteEval", [pQ evaluateWithObject:@{@"name": @"O'Brien"}]);
    NSPredicate *pEsc = [NSPredicate predicateWithFormat:@"name == %@", @"a'b"];
    S("escFmt", [pEsc predicateFormat]);
    B("escEval", [pEsc evaluateWithObject:@{@"name": @"a'b"}]);
    NSPredicate *pInt = [NSPredicate predicateWithFormat:@"age == %d", 42];
    B("intEval", [pInt evaluateWithObject:obj]);
    S("intFmt", [pInt predicateFormat]);
    NSPredicate *pFloat = [NSPredicate predicateWithFormat:@"SELF < %f", 1.5];
    B("floatEval", [pFloat evaluateWithObject:@1.0]);
    S("floatFmt", [pFloat predicateFormat]);
    NSPredicate *pStr = [NSPredicate predicateWithFormat:@"SELF == %s", "abc"];
    B("cstrEval", [pStr evaluateWithObject:@"abc"]);
    S("cstrFmt", [pStr predicateFormat]);
    NSPredicate *pLike = [NSPredicate predicateWithFormat:@"name LIKE 'B*'"];
    B("like", [pLike evaluateWithObject:obj]);
    NSPredicate *pMatches = [NSPredicate predicateWithFormat:@"name MATCHES '[A-Z]ob'"];
    B("matches", [pMatches evaluateWithObject:obj]);
    NSPredicate *pCI = [NSPredicate predicateWithFormat:@"name CONTAINS[cd] 'BO'"];
    B("containsCD", [pCI evaluateWithObject:obj]);
    S("containsCDFmt", [pCI predicateFormat]);
    NSPredicate *pBetween = [NSPredicate predicateWithFormat:@"age BETWEEN {40, 50}"];
    B("between", [pBetween evaluateWithObject:obj]);
    S("betweenFmt", [pBetween predicateFormat]);
    NSPredicate *pTrueFmt = [NSPredicate predicateWithFormat:@"TRUEPREDICATE"];
    S("truePredFmt", [pTrueFmt predicateFormat]);
    B("truePredEval", [pTrueFmt evaluateWithObject:nil]);
    NSPredicate *pSelfTrue = [NSPredicate predicateWithFormat:@"SELF == SELF"];
    B("selfTrue", [pSelfTrue evaluateWithObject:@"q"]);
    XC("badFormat1", ^{ [NSPredicate predicateWithFormat:@"SELF =="]; });
    XC("badFormat2", ^{ [NSPredicate predicateWithFormat:@"("]; });
    XC("badFormat3", ^{ [NSPredicate predicateWithFormat:@"SELF CONTAINS"]; });
    XC("badFormat4", ^{ [NSPredicate predicateWithFormat:@"%K", @"a b"]; });

    NSExpression *ek = [NSExpression expressionForKeyPath:@"a.b"];
    I("ekType", [ek expressionType]);
    S("ekKey", [ek keyPath]);
    S("ekDesc", [ek description]);
    NSExpression *ec = [NSExpression expressionForConstantValue:@42];
    I("ecType", [ec expressionType]);
    P("ecVal", [ec constantValue]);
    S("ecDesc", [ec description]);
    NSExpression *ea = [NSExpression expressionForAggregate:@[[NSExpression expressionForConstantValue:@1],
                                                              [NSExpression expressionForConstantValue:@2]]];
    I("eaType", [ea expressionType]);
    P("eaVal", [ea collection]);
    NSExpression *ee = [NSExpression expressionForEvaluatedObject];
    I("eeType", [ee expressionType]);
    P("eeVal", [ee expressionValueWithObject:@"ev" context:nil]);
    NSExpression *ef = [NSExpression expressionForFunction:@"sum:" arguments:@[[NSExpression expressionForConstantValue:@[@1, @2, @3]]]];
    P("efVal", [ef expressionValueWithObject:nil context:nil]);
    S("efDesc", [ef description]);
}

/* ---------- NSSortDescriptor ---------- */
static void c_sortdesc5(void) {
    NSArray *strs = @[@"banana", @"Apple", @"cherry", @"apple", @"Ápple"];
    NSSortDescriptor *dc = [NSSortDescriptor sortDescriptorWithKey:nil ascending:YES selector:@selector(compare:)];
    B("dcKeyNil", [dc key] == nil);
    B("dcAsc", [dc ascending]);
    S("dcSel", NSStringFromSelector([dc selector]));
    A("sortedCompare", [strs sortedArrayUsingDescriptors:@[dc]]);
    NSSortDescriptor *dci = [NSSortDescriptor sortDescriptorWithKey:nil ascending:YES selector:@selector(caseInsensitiveCompare:)];
    A("sortedCI", [strs sortedArrayUsingDescriptors:@[dci]]);
    NSSortDescriptor *dl = [NSSortDescriptor sortDescriptorWithKey:nil ascending:YES selector:@selector(localizedCaseInsensitiveCompare:)];
    A("sortedLocalized", [strs sortedArrayUsingDescriptors:@[dl]]);
    NSSortDescriptor *ddesc = [NSSortDescriptor sortDescriptorWithKey:nil ascending:NO selector:@selector(compare:)];
    A("sortedDesc", [strs sortedArrayUsingDescriptors:@[ddesc]]);
    NSSortDescriptor *drev = [ddesc reversedSortDescriptor];
    B("revAsc", [drev ascending]);
    A("sortedRev", [strs sortedArrayUsingDescriptors:@[drev]]);

    NSArray *dicts = @[@{@"a": @"x", @"b": @2}, @{@"a": @"y", @"b": @1}, @{@"a": @"x", @"b": @1}];
    NSSortDescriptor *k1 = [NSSortDescriptor sortDescriptorWithKey:@"a" ascending:YES];
    NSSortDescriptor *k2 = [NSSortDescriptor sortDescriptorWithKey:@"b" ascending:YES];
    A("byA", [[dicts sortedArrayUsingDescriptors:@[k1]] valueForKey:@"b"]);
    A("byAB", [[dicts sortedArrayUsingDescriptors:@[k1, k2]] valueForKey:@"b"]);
    A("byBA", [[dicts sortedArrayUsingDescriptors:@[k2, k1]] valueForKey:@"b"]);
    S("k1key", [k1 key]);
    P("k1desc", k1);
    NSComparisonResult cr = [k1 compareObject:@{@"a": @"m"} toObject:@{@"a": @"n"}];
    I("k1cmp", cr);
    NSComparisonResult cr2 = [k1 compareObject:@{@"a": @"n"} toObject:@{@"a": @"m"}];
    I("k1cmp2", cr2);
    XC("k1cmpMissing", ^{ [k1 compareObject:@{} toObject:@{@"a": @"m"}]; });
    NSArray *mixed = @[@{@"a": @"b"}, @{@"a": @2}, @{@"a": @"1"}];
    XC("mixedSort", ^{ [mixed sortedArrayUsingDescriptors:@[k1]]; });
    NSSortDescriptor *kn = [NSSortDescriptor sortDescriptorWithKey:@"n" ascending:YES];
    NSArray *nums = @[@{@"n": @10}, @{@"n": @2}, @{@"n": @1.5}];
    A("numSort", [[nums sortedArrayUsingDescriptors:@[kn]] valueForKey:@"n"]);
    NSArray *withNil = @[@{@"n": @10}, @{}, @{@"n": @2}];
    XC("nilKeySort", ^{ [withNil sortedArrayUsingDescriptors:@[kn]]; });
    NSArray *nils = @[@{@"n": @10}, @{@"n": [NSNull null]}, @{@"n": @2}];
    XC("nullKeySort", ^{ [nils sortedArrayUsingDescriptors:@[kn]]; });
}

/* ---------- NSIndexSet / NSRange / NSIndexPath edges ---------- */
static void c_idxrange1(void) {
    NSIndexSet *s = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(5, 10)];
    U("count", [s count]);
    U("first", [s firstIndex]);
    U("last", [s lastIndex]);
    B("has5", [s containsIndex:5]);
    B("has14", [s containsIndex:14]);
    B("has15", [s containsIndex:15]);
    B("hasMax", [s containsIndex:NSUIntegerMax]);
    B("containsRange", [s containsIndexesInRange:NSMakeRange(5, 10)]);
    B("containsRange2", [s containsIndexesInRange:NSMakeRange(6, 9)]);
    B("containsRange3", [s containsIndexesInRange:NSMakeRange(5, 11)]);
    B("intersects", [s intersectsIndexesInRange:NSMakeRange(14, 5)]);
    B("intersects2", [s intersectsIndexesInRange:NSMakeRange(15, 5)]);
    U("countInRange", [s countOfIndexesInRange:NSMakeRange(7, 3)]);
    U("gt14", [s indexGreaterThanIndex:14]);
    U("gt13", [s indexGreaterThanIndex:13]);
    U("lt5", [s indexLessThanIndex:5]);
    U("lt6", [s indexLessThanIndex:6]);
    U("gte15", [s indexGreaterThanOrEqualToIndex:15]);
    U("lte4", [s indexLessThanOrEqualToIndex:4]);
    NSUInteger buf[4] = {0, 0, 0, 0};
    U("get4", [s getIndexes:buf maxCount:4 inIndexRange:NULL]);
    printf("buf=%lu,%lu,%lu,%lu\n", (unsigned long)buf[0], (unsigned long)buf[1], (unsigned long)buf[2], (unsigned long)buf[3]);
    NSRange rem = NSMakeRange(10, 5);
    U("get4r", [s getIndexes:buf maxCount:4 inIndexRange:&rem]);
    R("rem", rem);
    printf("buf2=%lu,%lu,%lu,%lu\n", (unsigned long)buf[0], (unsigned long)buf[1], (unsigned long)buf[2], (unsigned long)buf[3]);
    NSMutableString *idx = [NSMutableString string];
    [s enumerateIndexesUsingBlock:^(NSUInteger i, BOOL *stop) { [idx appendFormat:@"%lu,", (unsigned long)i]; if (i >= 8) *stop = YES; }];
    S("enumIdx", idx);
    NSMutableString *rng = [NSMutableString string];
    [s enumerateRangesUsingBlock:^(NSRange r, BOOL *stop) { [rng appendFormat:@"{%lu,%lu},", (unsigned long)r.location, (unsigned long)r.length]; }];
    S("enumRng", rng);
    NSIndexSet *s2 = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(5, 3)];
    [s2 enumerateRangesUsingBlock:^(NSRange r, BOOL *stop) { printf("s2rng={%lu,%lu}\n", (unsigned long)r.location, (unsigned long)r.length); }];
    U("passEven", [s indexPassingTest:^BOOL(NSUInteger i, BOOL *stop) { return i % 2 == 0; }]);
    U("passGe10", [s indexPassingTest:^BOOL(NSUInteger i, BOOL *stop) { return i >= 10; }]);
    U("passNone", [s indexPassingTest:^BOOL(NSUInteger i, BOOL *stop) { return i > 100; }]);
    NSIndexSet *even = [s indexesPassingTest:^BOOL(NSUInteger i, BOOL *stop) { return i % 2 == 0; }];
    U("evenCount", [even count]);
    NSIndexSet *rev = [s indexesWithOptions:NSEnumerationReverse passingTest:^BOOL(NSUInteger i, BOOL *stop) { if (i == 12) *stop = YES; return YES; }];
    U("revFirst", [rev firstIndex]);
    NSIndexSet *inRange = [s indexesInRange:NSMakeRange(8, 4) options:0 passingTest:^BOOL(NSUInteger i, BOOL *stop) { return YES; }];
    U("inRangeCount", [inRange count]);
    U("inRangeFirst", [inRange firstIndex]);
    B("equal", [s isEqualToIndexSet:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(5, 10)]]);
    B("containsSet", [s containsIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(6, 2)]]);
    NSMutableIndexSet *ms = [NSMutableIndexSet indexSet];
    [ms addIndex:3]; [ms addIndexesInRange:NSMakeRange(10, 2)]; [ms addIndexes:[NSIndexSet indexSetWithIndex:20]];
    U("msCount", [ms count]);
    [ms removeIndex:10]; [ms removeIndexesInRange:NSMakeRange(19, 5)];
    U("msCount2", [ms count]);
    U("msFirst", [ms firstIndex]);
    U("msLast", [ms lastIndex]);
    [ms shiftIndexesStartingAtIndex:11 by:-1];
    NSMutableString *mss = [NSMutableString string];
    [ms enumerateIndexesUsingBlock:^(NSUInteger i, BOOL *stop) { [mss appendFormat:@"%lu,", (unsigned long)i]; }];
    S("msIdx", mss);
    [ms removeAllIndexes];
    U("msEmpty", [ms count]);
    U("msEmptyFirst", [ms firstIndex]);
    U("msEmptyLast", [ms lastIndex]);
    XC("indexMax", ^{ [NSIndexSet indexSetWithIndex:NSUIntegerMax]; });
    XC("rangeOverflow", ^{ [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(NSUIntegerMax - 1, 5)]; });

    R("maxNotFound", NSMakeRange(NSNotFound, 1));
    R("maxNormal", NSMakeRange(NSNotFound - 1, 1));
    B("locIn", NSLocationInRange(1, NSMakeRange(1, 3)));
    B("locIn2", NSLocationInRange(4, NSMakeRange(1, 3)));
    B("locIn3", NSLocationInRange(1, NSMakeRange(1, 0)));
    B("equalR", NSEqualRanges(NSMakeRange(1, 2), NSMakeRange(1, 2)));
    B("notEqualR", NSEqualRanges(NSMakeRange(1, 2), NSMakeRange(1, 3)));
    R("unionOverlap", NSUnionRange(NSMakeRange(1, 3), NSMakeRange(2, 5)));
    R("unionDisjoint", NSUnionRange(NSMakeRange(1, 3), NSMakeRange(10, 2)));
    R("unionAdjacent", NSUnionRange(NSMakeRange(1, 3), NSMakeRange(4, 2)));
    R("unionEmpty", NSUnionRange(NSMakeRange(1, 3), NSMakeRange(0, 0)));
    R("unionEmptyFirst", NSUnionRange(NSMakeRange(0, 0), NSMakeRange(1, 3)));
    R("interOverlap", NSIntersectionRange(NSMakeRange(1, 5), NSMakeRange(3, 5)));
    R("interNone", NSIntersectionRange(NSMakeRange(1, 2), NSMakeRange(5, 2)));
    R("interAdjacent", NSIntersectionRange(NSMakeRange(1, 3), NSMakeRange(4, 2)));
    S("rangeStr", NSStringFromRange(NSMakeRange(1, 2)));
    R("rangeParse", NSRangeFromString(@"{1, 2}"));
    R("rangeParseSp", NSRangeFromString(@"{ 3 , 4 }"));
    R("rangeParseBad", NSRangeFromString(@"abc"));
    R("rangeParseEmpty", NSRangeFromString(@""));
    R("rangeParseSingle", NSRangeFromString(@"{7}"));
    R("rangeParseNeg", NSRangeFromString(@"{-1, 2}"));

    NSUInteger idxs[3] = {1, 2, 3};
    NSIndexPath *ip = [NSIndexPath indexPathWithIndexes:idxs length:3];
    U("ipLen", [ip length]);
    U("ip0", [ip indexAtPosition:0]);
    U("ip2", [ip indexAtPosition:2]);
    P("ipDesc", ip);
    NSIndexPath *ip2 = [ip indexPathByAddingIndex:4];
    U("ip2Len", [ip2 length]);
    U("ip2Last", [ip2 indexAtPosition:3]);
    NSIndexPath *ip3 = [ip indexPathByRemovingLastIndex];
    U("ip3Len", [ip3 length]);
    B("ipEq", [ip isEqual:[NSIndexPath indexPathWithIndexes:idxs length:3]]);
    B("ipHash", [ip hash] == [[NSIndexPath indexPathWithIndexes:idxs length:3] hash]);
    B("ipNe", ![ip isEqual:ip3]);
    I("ipCmpPrefix", [ip3 compare:ip]);
    I("ipCmpSelf", [ip compare:ip]);
    I("ipCmpLonger", [ip2 compare:ip]);
    NSUInteger out[2] = {0, 0};
    [ip2 getIndexes:out];
    printf("ipOut=%lu,%lu\n", (unsigned long)out[0], (unsigned long)out[1]);
}

/* ---------- NSJSONSerialization edges ---------- */
static void jsonRead(const char *label, const char *json, NSJSONReadingOptions opt) {
    NSData *d = [NSData dataWithBytes:json length:strlen(json)];
    NSError *e = nil;
    id o = [NSJSONSerialization JSONObjectWithData:d options:opt error:&e];
    if (o) printf("%s=%s\n", label, [sortedDesc(o) UTF8String]);
    else printf("%s=ERR %s/%ld\n", label, [[e domain] UTF8String], (long)[e code]);
}
static void c_json5(void) {
    jsonRead("empty", "", 0);
    jsonRead("ws", "   \t\n ", 0);
    jsonRead("null", "null", 0);
    jsonRead("nullFrag", "null", NSJSONReadingFragmentsAllowed);
    jsonRead("true", "true", 0);
    jsonRead("num", "42", 0);
    jsonRead("numFrag", "42", NSJSONReadingFragmentsAllowed);
    jsonRead("str", "\"hi\"", 0);
    jsonRead("strFrag", "\"hi\"", NSJSONReadingFragmentsAllowed);
    jsonRead("arr", "[1,2]", 0);
    jsonRead("obj", "{\"a\":1}", 0);
    jsonRead("trailing", "{\"a\":1} x", 0);
    jsonRead("twoValues", "1 2", NSJSONReadingFragmentsAllowed);
    jsonRead("leadingZero", "01", 0);
    jsonRead("leadingZeroFrag", "01", NSJSONReadingFragmentsAllowed);
    jsonRead("dot5", ".5", NSJSONReadingFragmentsAllowed);
    jsonRead("oneDot", "1.", NSJSONReadingFragmentsAllowed);
    jsonRead("plus", "+1", NSJSONReadingFragmentsAllowed);
    jsonRead("expBad", "1e", NSJSONReadingFragmentsAllowed);
    jsonRead("inf", "Infinity", NSJSONReadingFragmentsAllowed);
    jsonRead("nan", "NaN", NSJSONReadingFragmentsAllowed);
    jsonRead("bom", "\xEF\xBB\xBF{\"a\":1}", 0);
    jsonRead("badutff", "{\"a\":\"\xFF\"}", 0);
    jsonRead("loneSurrogate", "\"\\ud800\"", NSJSONReadingFragmentsAllowed);
    jsonRead("surrogatePair", "\"\\ud83d\\ude00\"", NSJSONReadingFragmentsAllowed);
    jsonRead("nulEscape", "\"a\\u0000b\"", NSJSONReadingFragmentsAllowed);
    jsonRead("escapedSlash", "\"a\\/b\"", NSJSONReadingFragmentsAllowed);
    jsonRead("badEscape", "\"a\\q\"", NSJSONReadingFragmentsAllowed);
    jsonRead("dupKey", "{\"a\":1,\"a\":2}", 0);
    jsonRead("bigExp", "1e999", NSJSONReadingFragmentsAllowed);
    jsonRead("bigInt", "123456789012345678901234567890", NSJSONReadingFragmentsAllowed);
    jsonRead("negZero", "-0", NSJSONReadingFragmentsAllowed);
    jsonRead("comment", "{\"a\":1}/*x*/", 0);
    jsonRead("singleQuote", "{'a':1}", 0);
    jsonRead("trailingComma", "[1,2,]", 0);

    NSData *dd = [@"{\"a\":{\"b\":[1,\"s\"]},\"n\":null}" dataUsingEncoding:NSUTF8StringEncoding];
    id plain = [NSJSONSerialization JSONObjectWithData:dd options:0 error:NULL];
    id mutC = [NSJSONSerialization JSONObjectWithData:dd options:NSJSONReadingMutableContainers error:NULL];
    id mutL = [NSJSONSerialization JSONObjectWithData:dd options:NSJSONReadingMutableLeaves error:NULL];
    id mutB = [NSJSONSerialization JSONObjectWithData:dd options:NSJSONReadingMutableContainers|NSJSONReadingMutableLeaves error:NULL];
    printf("classes plain=%d,%d,%d,%d\n", [plain isKindOfClass:[NSMutableDictionary class]],
           [[plain objectForKey:@"a"] isKindOfClass:[NSMutableDictionary class]],
           [[[plain objectForKey:@"a"] objectForKey:@"b"] isKindOfClass:[NSMutableArray class]],
           [[[[plain objectForKey:@"a"] objectForKey:@"b"] objectAtIndex:1] isKindOfClass:[NSMutableString class]]);
    printf("classes mutC=%d,%d,%d,%d\n", [mutC isKindOfClass:[NSMutableDictionary class]],
           [[mutC objectForKey:@"a"] isKindOfClass:[NSMutableDictionary class]],
           [[[mutC objectForKey:@"a"] objectForKey:@"b"] isKindOfClass:[NSMutableArray class]],
           [[[[mutC objectForKey:@"a"] objectForKey:@"b"] objectAtIndex:1] isKindOfClass:[NSMutableString class]]);
    printf("classes mutL=%d,%d,%d,%d\n", [mutL isKindOfClass:[NSMutableDictionary class]],
           [[mutL objectForKey:@"a"] isKindOfClass:[NSMutableDictionary class]],
           [[[mutL objectForKey:@"a"] objectForKey:@"b"] isKindOfClass:[NSMutableArray class]],
           [[[[mutL objectForKey:@"a"] objectForKey:@"b"] objectAtIndex:1] isKindOfClass:[NSMutableString class]]);
    printf("classes mutB=%d,%d,%d,%d\n", [mutB isKindOfClass:[NSMutableDictionary class]],
           [[mutB objectForKey:@"a"] isKindOfClass:[NSMutableDictionary class]],
           [[[mutB objectForKey:@"a"] objectForKey:@"b"] isKindOfClass:[NSMutableArray class]],
           [[[[mutB objectForKey:@"a"] objectForKey:@"b"] objectAtIndex:1] isKindOfClass:[NSMutableString class]]);
    id frag = [NSJSONSerialization JSONObjectWithData:[@"42" dataUsingEncoding:NSUTF8StringEncoding] options:NSJSONReadingFragmentsAllowed error:NULL];
    P("frag42", frag);
    id nullObj = [NSJSONSerialization JSONObjectWithData:[@"null" dataUsingEncoding:NSUTF8StringEncoding] options:NSJSONReadingFragmentsAllowed error:NULL];
    B("nullIsNull", nullObj == [NSNull null]);
    NSData *bad = [NSData dataWithBytes:"\xFF\xFE" length:2];
    NSError *ue = nil;
    id uo = [NSJSONSerialization JSONObjectWithData:bad options:0 error:&ue];
    B("utf16NoBomNil", uo == nil);
    errLine("utf16NoBomErr", ue);

    NSDictionary *sorted = @{@"z": @1, @"a": @2, @"m": @{@"y": @1, @"b": @2}};
    NSData *w = [NSJSONSerialization dataWithJSONObject:sorted options:NSJSONWritingSortedKeys error:NULL];
    S("writeSorted", [[[NSString alloc] initWithData:w encoding:NSUTF8StringEncoding] autorelease]);
    NSData *wp = [NSJSONSerialization dataWithJSONObject:sorted options:NSJSONWritingSortedKeys|NSJSONWritingPrettyPrinted error:NULL];
    S("writePretty", [[[NSString alloc] initWithData:wp encoding:NSUTF8StringEncoding] autorelease]);
    NSArray *nums = @[@0, @1, @-1, @(1.5), @(0.1), @(1e10), @(1e300), @(LLONG_MAX), @(ULLONG_MAX), @YES];
    for (NSNumber *n in nums) {
        NSData *nd = [NSJSONSerialization dataWithJSONObject:@[n] options:0 error:NULL];
        S([[n description] UTF8String], nd ? [[[NSString alloc] initWithData:nd encoding:NSUTF8StringEncoding] autorelease] : @"(nil)");
    }
    B("writeNaN", [NSJSONSerialization dataWithJSONObject:@[@(NAN)] options:0 error:NULL] != nil);
    B("writeInf", [NSJSONSerialization dataWithJSONObject:@[@(INFINITY)] options:0 error:NULL] != nil);
    NSArray *strs = @[@"a/b", @"a\"b", @"a\\b", @"a\nb", @"a\tb",
                      [NSString stringWithCharacters:(const unichar[]){'a', 1, 'b'} length:3], @"é", @"😀"];
    for (NSString *s in strs) {
        NSData *sd = [NSJSONSerialization dataWithJSONObject:@[s] options:0 error:NULL];
        S([[s description] UTF8String], sd ? [[[NSString alloc] initWithData:sd encoding:NSUTF8StringEncoding] autorelease] : @"(nil)");
    }
    NSData *slashd = [NSJSONSerialization dataWithJSONObject:@[@"a/b"] options:NSJSONWritingWithoutEscapingSlashes error:NULL];
    S("writeNoSlashOpt", slashd ? [[[NSString alloc] initWithData:slashd encoding:NSUTF8StringEncoding] autorelease] : @"(nil)");
    NSMutableString *nul = [NSMutableString stringWithString:@"a"];
    [nul appendString:[NSString stringWithCharacters:(const unichar[]){0} length:1]];
    [nul appendString:@"b"];
    NSData *nuld = [NSJSONSerialization dataWithJSONObject:@[nul] options:0 error:NULL];
    S("writeNul", nuld ? [[[NSString alloc] initWithData:nuld encoding:NSUTF8StringEncoding] autorelease] : @"(nil)");
    id back = [NSJSONSerialization JSONObjectWithData:[@"\"a\\u0000b\"" dataUsingEncoding:NSUTF8StringEncoding] options:NSJSONReadingFragmentsAllowed error:NULL];
    U("readNulLen", [back length]);
    printf("readNulChars=%d,%d,%d\n", [back characterAtIndex:0], [back characterAtIndex:1], [back characterAtIndex:2]);
    NSData *fragOK = [NSJSONSerialization dataWithJSONObject:@"top" options:NSJSONWritingFragmentsAllowed error:NULL];
    S("writeFrag", fragOK ? [[[NSString alloc] initWithData:fragOK encoding:NSUTF8StringEncoding] autorelease] : @"(nil)");
    NSData *fragNo = [NSJSONSerialization dataWithJSONObject:@"top" options:0 error:NULL];
    S("writeFragNo", fragNo ? @"ok" : @"nil");
    NSDictionary *dateObj = @{@"d": [NSDate dateWithTimeIntervalSinceReferenceDate:0]};
    B("validDate", [NSJSONSerialization isValidJSONObject:dateObj]);
    B("validDict", [NSJSONSerialization isValidJSONObject:@{@"a": @1}]);
    B("validSet", [NSJSONSerialization isValidJSONObject:[NSSet set]]);
    B("validTopStr", [NSJSONSerialization isValidJSONObject:@"x"]);
    B("validNull", [NSJSONSerialization isValidJSONObject:[NSNull null]]);
    B("validEmpty", [NSJSONSerialization isValidJSONObject:@{}]);
    NSError *we = nil;
    NSData *wd = [NSJSONSerialization dataWithJSONObject:@{@"d": [NSDate dateWithTimeIntervalSinceReferenceDate:0]} options:0 error:&we];
    B("writeDateNil", wd == nil);
    errLine("writeDateErr", we);
    NSDictionary *numKey = [NSDictionary dictionaryWithObject:@1 forKey:@2];
    NSError *we2 = nil;
    B("writeNumKeyNil", [NSJSONSerialization dataWithJSONObject:numKey options:0 error:&we2] == nil);
    errLine("writeNumKeyErr", we2);
    NSDictionary *nonStrKey = [NSDictionary dictionaryWithObject:@1 forKey:[NSDate dateWithTimeIntervalSinceReferenceDate:0]];
    B("writeNonStrKeyNil", [NSJSONSerialization dataWithJSONObject:nonStrKey options:0 error:NULL] == nil);
}

/* ---------- NSNotificationCenter ---------- */
static void c_notif2(void) {
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    B("defaultSame", nc == [NSNotificationCenter defaultCenter]);
    NoteRec *r1 = [[NoteRec new] autorelease];
    NoteRec *r2 = [[NoteRec new] autorelease];
    [nc addObserver:r1 selector:@selector(note:) name:@"A" object:nil];
    [nc addObserver:r2 selector:@selector(note:) name:nil object:@"X"];
    [nc postNotificationName:@"A" object:nil];
    [nc postNotificationName:@"A" object:@"X"];
    [nc postNotificationName:@"B" object:@"X"];
    [nc postNotificationName:@"B" object:@"Y"];
    A("r1", r1->log);
    A("r2", r2->log);

    NoteRec *r3 = [[NoteRec new] autorelease];
    [nc addObserver:r3 selector:@selector(note:) name:@"A" object:nil];
    [nc addObserver:r3 selector:@selector(note:) name:@"A" object:@"Q"];
    [nc postNotificationName:@"A" object:@"Q"];
    A("r3both", r3->log);
    [r3->log removeAllObjects];
    [nc removeObserver:r3 name:@"A" object:nil];
    [nc postNotificationName:@"A" object:@"Q"];
    A("r3removed", r3->log);
    [nc removeObserver:r3];
    [nc postNotificationName:@"A" object:@"Q"];
    A("r3removedAll", r3->log);

    __block int blockCount = 0;
    id token = [nc addObserverForName:@"C" object:nil queue:nil usingBlock:^(NSNotification *n) { blockCount++; }];
    [nc postNotificationName:@"C" object:nil];
    [nc postNotificationName:@"C" object:nil];
    [nc removeObserver:token];
    [nc postNotificationName:@"C" object:nil];
    I("blockCount", blockCount);

    NSOperationQueue *q = [[NSOperationQueue alloc] init];
    __block int qCount = 0;
    id qtoken = [nc addObserverForName:@"D" object:nil queue:q usingBlock:^(NSNotification *n) { qCount++; }];
    [nc postNotificationName:@"D" object:nil];
    [q waitUntilAllOperationsAreFinished];
    I("queueCount", qCount);
    [nc removeObserver:qtoken];
    [nc postNotificationName:@"D" object:nil];
    [q waitUntilAllOperationsAreFinished];
    I("queueCount2", qCount);
    [q release];

    NoteRec *r4 = [[NoteRec new] autorelease];
    [nc addObserver:r4 selector:@selector(noteAndRemove:) name:@"E" object:nil];
    [nc postNotificationName:@"E" object:nil];
    [nc postNotificationName:@"E" object:nil];
    A("selfRemove", r4->log);

    NoteRec *r5 = [[NoteRec new] autorelease];
    [nc addObserver:r5 selector:@selector(note:) name:@"F" object:nil];
    NSNotification *note = [NSNotification notificationWithName:@"F" object:@"O" userInfo:@{@"k": @"v"}];
    [nc postNotification:note];
    A("r5", r5->log);
    [nc postNotificationName:@"F" object:@"O" userInfo:nil];
    A("r5b", r5->log);
    P("noteDesc", note);
    S("noteName", [note name]);
    P("noteObj", [note object]);
    P("noteInfo", [note userInfo]);
    B("noteEq", [note isEqual:[NSNotification notificationWithName:@"F" object:@"O" userInfo:@{@"k": @"v"}]]);
    B("noteEqNo", [note isEqual:[NSNotification notificationWithName:@"F" object:@"O" userInfo:nil]]);
    XC("postNilName", ^{ [nc postNotificationName:nil object:nil]; });
    XC("postNilNameUser", ^{ [nc postNotificationName:nil object:nil userInfo:@{}]; });
}

/* ---------- NSUndoManager ---------- */
/* Host requires an open group for every registration when groupsByEvent is NO. */
static void undoReg(NSUndoManager *um, id target, SEL sel, id obj) {
    BOOL opened = [um groupingLevel] == 0;
    if (opened) [um beginUndoGrouping];
    [um registerUndoWithTarget:target selector:sel object:obj];
    if (opened) [um endUndoGrouping];
}
static void c_undo1(void) {
    NSUndoManager *um = [[NSUndoManager alloc] init];
    [um setGroupsByEvent:NO];
    B("groupsByEvent", [um groupsByEvent]);
    I("levelsDefault", (long long)[um levelsOfUndo]);
    B("canUndo0", [um canUndo]);
    B("canRedo0", [um canRedo]);
    B("regEnabled", [um isUndoRegistrationEnabled]);
    I("grouping0", [um groupingLevel]);
    S("undoName0", [um undoActionName]);
    S("redoName0", [um redoActionName]);
    S("undoMenu0", [um undoMenuItemTitle]);
    S("redoMenu0", [um redoMenuItemTitle]);
    UndoTarget *t = [UndoTarget new];
    g_undoState = 0;
    /* Registration without an open group raises (host: NSInternalInconsistencyException).
       prepareWithInvocationTarget is not used: forwarding of register-passed args is
       broken on arm64 (forwarding.m NSObjCForward reads variadic stack args). */
    XC("undoNoGroup", ^{ [um registerUndoWithTarget:t selector:@selector(setState:) object:@7]; });
    [um beginUndoGrouping];
    [um registerUndoWithTarget:t selector:@selector(setState:) object:@7];
    [um endUndoGrouping];
    B("canUndo1", [um canUndo]);
    S("undoName1", [um undoActionName]);
    S("redoName1", [um redoActionName]);
    [um undo];
    I("stateAfterUndo", g_undoState);
    B("canUndoAfter", [um canUndo]);
    B("canRedoAfter", [um canRedo]);
    S("redoNameAfter", [um redoActionName]);
    [um redo];
    I("stateAfterRedo", g_undoState);
    B("canRedoAfter2", [um canRedo]);

    g_undoState = 0;
    [um beginUndoGrouping];
    [um registerUndoWithTarget:t selector:@selector(setState:) object:@5];
    [um setActionName:@"Do Five"];
    [um endUndoGrouping];
    S("actionName", [um undoActionName]);
    S("menuTitle", [um undoMenuItemTitle]);
    S("menuForName", [um undoMenuTitleForUndoActionName:@"Named"]);
    [um undo];
    I("state5", g_undoState);
    [um redo];
    I("state5r", g_undoState);

    g_undoState = 0;
    [um beginUndoGrouping];
    I("grouping1", [um groupingLevel]);
    [um registerUndoWithTarget:t selector:@selector(setState:) object:@1];
    [um registerUndoWithTarget:t selector:@selector(setState:) object:@2];
    B("canUndoInGroup", [um canUndo]);
    [um endUndoGrouping];
    B("canUndoAfterGroup", [um canUndo]);
    [um undo];
    I("stateGroupUndo", g_undoState);
    [um redo];
    I("stateGroupRedo", g_undoState);

    g_undoState = 0;
    [um setLevelsOfUndo:1];
    I("levelsSet", (long long)[um levelsOfUndo]);
    undoReg(um, t, @selector(setState:), @1);
    undoReg(um, t, @selector(setState:), @2);
    [um undo];
    I("levelsUndo1", g_undoState);
    B("levelsCanUndo", [um canUndo]);
    [um removeAllActions];
    B("canUndoRemoved", [um canUndo]);

    g_undoState = 0;
    [um disableUndoRegistration];
    B("regDisabled", ![um isUndoRegistrationEnabled]);
    undoReg(um, t, @selector(setState:), @9);
    [um enableUndoRegistration];
    B("canUndoDisabled", [um canUndo]);

    undoReg(um, t, @selector(setState:), @3);
    undoReg(um, t, @selector(setState:), @4);
    [um removeAllActionsWithTarget:t];
    B("canUndoRemovedTarget", [um canUndo]);

    [um beginUndoGrouping];
    [um registerUndoWithTarget:t selector:@selector(setState:) object:@8];
    XC("undoInGroup", ^{ [um undo]; });
    [um endUndoGrouping];
    [um undoNestedGroup];
    I("stateNested", g_undoState);

    NoteRec *rec = [[NoteRec new] autorelease];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:rec selector:@selector(note:) name:NSUndoManagerWillUndoChangeNotification object:nil];
    [nc addObserver:rec selector:@selector(note:) name:NSUndoManagerDidUndoChangeNotification object:nil];
    [nc addObserver:rec selector:@selector(note:) name:NSUndoManagerWillRedoChangeNotification object:nil];
    [nc addObserver:rec selector:@selector(note:) name:NSUndoManagerDidRedoChangeNotification object:nil];
    undoReg(um, t, @selector(setState:), @11);
    [um undo];
    [um redo];
    A("notes", rec->log);
    [nc removeObserver:rec];
    A("runLoopModes", [um runLoopModes]);
    [t release];
    [um release];
}

/* ---------- NSMeasurement / NSUnit ---------- */
@interface MeasTarget : NSObject
@end
@implementation MeasTarget
@end
static void c_meas1(void) {
    NSUnitLength *m = [NSUnitLength meters], *km = [NSUnitLength kilometers];
    NSUnitLength *mi = [NSUnitLength miles], *ft = [NSUnitLength feet], *inch = [NSUnitLength inches];
    S("mSym", [m symbol]);
    S("kmSym", [km symbol]);
    S("miSym", [mi symbol]);
    S("ftSym", [ft symbol]);
    S("inchSym", [inch symbol]);
    B("mIsDimension", [m isKindOfClass:[NSDimension class]]);
    S("mBaseSym", [[[m class] baseUnit] symbol]);
    NSMeasurement *x = [[[NSMeasurement alloc] initWithDoubleValue:1 unit:km] autorelease];
    D("xVal", [x doubleValue]);
    S("xUnit", [[x unit] symbol]);
    B("xCanM", [x canBeConvertedToUnit:m]);
    B("xCanKg", [x canBeConvertedToUnit:[NSUnitMass kilograms]]);
    D("kmToM", [[x measurementByConvertingToUnit:m] doubleValue]);
    D("kmToMi", [[x measurementByConvertingToUnit:mi] doubleValue]);
    D("miToKm", [[[[NSMeasurement alloc] initWithDoubleValue:1 unit:mi] autorelease] measurementByConvertingToUnit:km] ? [[[[[NSMeasurement alloc] initWithDoubleValue:1 unit:mi] autorelease] measurementByConvertingToUnit:km] doubleValue] : 0);
    D("ftToInch", [[[[NSMeasurement alloc] initWithDoubleValue:1 unit:ft] autorelease] measurementByConvertingToUnit:inch] ? [[[[[NSMeasurement alloc] initWithDoubleValue:1 unit:ft] autorelease] measurementByConvertingToUnit:inch] doubleValue] : 0);
    NSMeasurement *a = [[[NSMeasurement alloc] initWithDoubleValue:3 unit:m] autorelease];
    NSMeasurement *b = [[[NSMeasurement alloc] initWithDoubleValue:2 unit:m] autorelease];
    D("add", [[a measurementByAddingMeasurement:b] doubleValue]);
    D("sub", [[a measurementBySubtractingMeasurement:b] doubleValue]);
    B("eq", [a isEqual:[[[NSMeasurement alloc] initWithDoubleValue:3 unit:m] autorelease]]);
    B("ne", [a isEqual:b]);
    B("hashEq", [a hash] == [[[[NSMeasurement alloc] initWithDoubleValue:3 unit:m] autorelease] hash]);
    P("desc", a);
    XC("addMismatch", ^{ [a measurementByAddingMeasurement:[[[NSMeasurement alloc] initWithDoubleValue:1 unit:km] autorelease]]; });
    XC("convMismatch", ^{ [a measurementByConvertingToUnit:[NSUnitMass kilograms]]; });
    NSUnitTemperature *c = [NSUnitTemperature celsius], *f = [NSUnitTemperature fahrenheit], *k = [NSUnitTemperature kelvin];
    D("100CtoF", [[[[NSMeasurement alloc] initWithDoubleValue:100 unit:c] autorelease] measurementByConvertingToUnit:f] ? [[[[[NSMeasurement alloc] initWithDoubleValue:100 unit:c] autorelease] measurementByConvertingToUnit:f] doubleValue] : 0);
    D("32FtoC", [[[[NSMeasurement alloc] initWithDoubleValue:32 unit:f] autorelease] measurementByConvertingToUnit:c] ? [[[[[NSMeasurement alloc] initWithDoubleValue:32 unit:f] autorelease] measurementByConvertingToUnit:c] doubleValue] : 0);
    D("0CtoK", [[[[NSMeasurement alloc] initWithDoubleValue:0 unit:c] autorelease] measurementByConvertingToUnit:k] ? [[[[[NSMeasurement alloc] initWithDoubleValue:0 unit:c] autorelease] measurementByConvertingToUnit:k] doubleValue] : 0);
    D("0KtoC", [[[[NSMeasurement alloc] initWithDoubleValue:0 unit:k] autorelease] measurementByConvertingToUnit:c] ? [[[[[NSMeasurement alloc] initWithDoubleValue:0 unit:k] autorelease] measurementByConvertingToUnit:c] doubleValue] : 0);
    NSUnitMass *kg = [NSUnitMass kilograms], *lb = [NSUnitMass poundsMass];
    D("1lbKg", [[[[NSMeasurement alloc] initWithDoubleValue:1 unit:lb] autorelease] measurementByConvertingToUnit:kg] ? [[[[[NSMeasurement alloc] initWithDoubleValue:1 unit:lb] autorelease] measurementByConvertingToUnit:kg] doubleValue] : 0);
    NSUnitDuration *sec = [NSUnitDuration seconds], *min = [NSUnitDuration minutes];
    D("90sMin", [[[[NSMeasurement alloc] initWithDoubleValue:90 unit:sec] autorelease] measurementByConvertingToUnit:min] ? [[[[[NSMeasurement alloc] initWithDoubleValue:90 unit:sec] autorelease] measurementByConvertingToUnit:min] doubleValue] : 0);
    NSMeasurementFormatter *fmt = [[NSMeasurementFormatter alloc] init];
    [fmt setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease]];
    S("fmtKm", [fmt stringFromMeasurement:x]);
    S("fmtM", [fmt stringFromMeasurement:a]);
    [fmt setUnitOptions:NSMeasurementFormatterUnitOptionsProvidedUnit];
    S("fmtKmProv", [fmt stringFromMeasurement:x]);
    [fmt release];
}

/* ---------- Threading edges ---------- */
@interface ThreadRec : NSObject {
@public
    NSCondition *cond;
    NSMutableArray *log;
    int done;
}
- (void)work:(NSString *)tag;
@end
@implementation ThreadRec
- (id)init { if ((self = [super init])) { cond = [NSCondition new]; log = [NSMutableArray new]; } return self; }
- (void)dealloc { [cond release]; [log release]; [super dealloc]; }
- (void)work:(NSString *)tag {
    @autoreleasepool {
        NSThread *cur = [NSThread currentThread];
        [cur setName:tag];
        NSMutableDictionary *td = [cur threadDictionary];
        [td setObject:tag forKey:@"F166k"];
        [cond lock];
        [log addObject:[NSString stringWithFormat:@"%@ main=%d name=%@ dict=%@",
                        tag, [NSThread isMainThread] ? 1 : 0, [cur name], [td objectForKey:@"F166k"]]];
        [log addObject:[NSString stringWithFormat:@"%@ curIsMain=%d", tag, cur == [NSThread mainThread] ? 1 : 0]];
        done++;
        [cond broadcast];
        [cond unlock];
    }
}
@end
static void c_thread2(void) {
    B("multiBefore", [NSThread isMultiThreaded]);
    B("mainNow", [NSThread isMainThread]);
    B("mainEq", [NSThread currentThread] == [NSThread mainThread]);
    B("mainNameEq", [[NSThread mainThread] name] == [[NSThread currentThread] name]);
    ThreadRec *tr = [[ThreadRec new] autorelease];
    [NSThread detachNewThreadSelector:@selector(work:) toTarget:tr withObject:@"t1"];
    [NSThread detachNewThreadSelector:@selector(work:) toTarget:tr withObject:@"t2"];
    [tr->cond lock];
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5];
    while (tr->done < 2 && [deadline timeIntervalSinceNow] > 0)
        [tr->cond waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
    int got = tr->done;
    [tr->cond unlock];
    I("threadsDone", got);
    B("multiAfter", [NSThread isMultiThreaded]);
    NSArray *sorted = [tr->log sortedArrayUsingSelector:@selector(compare:)];
    for (NSString *l in sorted) printf("thr=%s\n", [l UTF8String]);
    B("mainDictClean", [[[NSThread currentThread] threadDictionary] objectForKey:@"F166k"] == nil);
    B("threadDictSame", [[NSThread currentThread] threadDictionary] == [[NSThread currentThread] threadDictionary]);
    [NSThread sleepForTimeInterval:0.01];

    NSLock *l = [[NSLock alloc] init];
    B("lockNameNil", [l name] == nil);
    [l setName:@"L"];
    S("lockName", [l name]);
    [l lock];
    B("lockTry2", [l tryLock]);
    [l unlock];
    B("lockTry3", [l tryLock]);
    [l unlock];
    B("lockTryAfter", [l tryLock]);
    [l unlock];
    [l release];
    NSRecursiveLock *rl = [[NSRecursiveLock alloc] init];
    B("rec1", [rl tryLock]);
    B("rec2", [rl tryLock]);
    [rl unlock]; [rl unlock];
    B("recAfter", [rl tryLock]);
    [rl unlock];
    [rl release];
    NSCondition *cond = [[NSCondition alloc] init];
    B("condPast", [cond waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:-0.01]]);
    [cond release];
    NSConditionLock *cl = [[NSConditionLock alloc] initWithCondition:5];
    I("clCond", (long long)[cl condition]);
    B("cl5", [cl tryLockWhenCondition:5]);
    B("cl4", [cl tryLockWhenCondition:4]);
    [cl unlockWithCondition:7];
    I("clCond2", (long long)[cl condition]);
    B("cl7", [cl tryLockWhenCondition:7]);
    [cl unlock];
    [cl release];

    NSOperationQueue *q = [[NSOperationQueue alloc] init];
    __block int opRuns = 0;
    __block int opDone = 0;
    id opLock = [[NSObject alloc] init];
    NSBlockOperation *op = [NSBlockOperation blockOperationWithBlock:^{ @synchronized(opLock) { opRuns++; } }];
    [op addExecutionBlock:^{ @synchronized(opLock) { opRuns++; } }];
    U("execBlocks", (unsigned long)[[op executionBlocks] count]);
    [op setCompletionBlock:^{ @synchronized(opLock) { opDone++; } }];
    [q addOperation:op];
    [q waitUntilAllOperationsAreFinished];
    for (int i = 0; i < 500 && opDone == 0; i++) usleep(1000);
    I("opRuns", opRuns);
    I("opDone", opDone);
    B("opFinished", [op isFinished]);
    B("opCancelled", [op isCancelled]);
    NSBlockOperation *op2 = [NSBlockOperation blockOperationWithBlock:^{ @synchronized(opLock) { opRuns += 100; } }];
    [op2 cancel];
    [q addOperation:op2];
    [q waitUntilAllOperationsAreFinished];
    I("opRunsCancelled", opRuns);
    B("op2Cancelled", [op2 isCancelled]);
    [q setSuspended:YES];
    __block int suspRuns = 0;
    [q addOperationWithBlock:^{ suspRuns++; }];
    U("suspCount", (unsigned long)[q operationCount]);
    B("suspFlag", [q isSuspended]);
    [q setSuspended:NO];
    [q waitUntilAllOperationsAreFinished];
    I("suspRuns", suspRuns);
    U("queueCountEnd", (unsigned long)[q operationCount]);
    [q release];

    id syncObj = [[NSObject alloc] init];
    @synchronized(syncObj) { B("syncIn", YES); }
    I("syncEnter", (long long)objc_sync_enter(syncObj));
    I("syncExit", (long long)objc_sync_exit(syncObj));
    [syncObj release];
}

const Case cases[] = {
    {"url5", c_url5}, {"fm2", c_fm2}, {"proc2", c_proc2}, {"def2", c_def2},
    {"runloop1", c_runloop1}, {"pred6", c_pred6}, {"sortdesc5", c_sortdesc5},
    {"idxrange1", c_idxrange1}, {"json5", c_json5}, {"notif2", c_notif2},
    {"undo1", c_undo1}, {"meas1", c_meas1}, {"thread2", c_thread2},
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
