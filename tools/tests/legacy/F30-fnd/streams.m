// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#include <unistd.h>
#include <sys/stat.h>

static NSString *errStr(NSError *e) {
    if (e == nil) return @"nil";
    NSString *dom = [e domain];
    NSString *tag = nil;
    if ([dom isEqualToString:NSPOSIXErrorDomain]) tag = @"posix";
    else if ([dom isEqualToString:NSCocoaErrorDomain]) tag = @"cocoa";
    else if ([dom isEqualToString:NSOSStatusErrorDomain]) tag = @"osstatus";
    else if ([dom isEqualToString:NSMachErrorDomain]) tag = @"mach";
    if (tag) return [NSString stringWithFormat:@"%@:%ld", tag, (long)[e code]];
    return [NSString stringWithFormat:@"err%ld", (long)[e code]];
}

static NSString *txtOf(unsigned char *buf, NSInteger n) {
    if (n <= 0) return @"";
    return [[[NSString alloc] initWithBytes:buf length:n encoding:NSUTF8StringEncoding] autorelease];
}

static void runDataIn(void) {
    printf("=== datain ===\n");
    NSData *data = [@"hello world" dataUsingEncoding:NSUTF8StringEncoding];
    NSInputStream *s = [NSInputStream inputStreamWithData:data];
    printf("DI pre status=%ld has=%d err=%s\n", (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    unsigned char buf[64];
    NSInteger rpre = [s read:buf maxLength:5];
    printf("DI read_pre=%ld\n", (long)rpre);
    [s open];
    printf("DI open status=%ld has=%d err=%s\n", (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    const unsigned char *gb = NULL;
    NSUInteger glen = 777;
    BOOL gok = [s getBuffer:&gb length:&glen];
    printf("DI getbuf=%d len=%lu first=%c\n", gok, (unsigned long)glen, gb ? gb[0] : '-');
    NSInteger r5 = [s read:buf maxLength:5];
    printf("DI read5=%ld txt=%s status=%ld has=%d\n", (long)r5, [txtOf(buf, r5) UTF8String], (long)[s streamStatus], [s hasBytesAvailable]);
    NSInteger rr = [s read:buf maxLength:64];
    printf("DI read_rest=%ld txt=%s status=%ld has=%d\n", (long)rr, [txtOf(buf, rr) UTF8String], (long)[s streamStatus], [s hasBytesAvailable]);
    NSInteger re = [s read:buf maxLength:64];
    printf("DI read_eof=%ld status=%ld has=%d err=%s\n", (long)re, (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    [s close];
    NSInteger rc = [s read:buf maxLength:64];
    printf("DI closed status=%ld has=%d read=%ld err=%s\n", (long)[s streamStatus], [s hasBytesAvailable], (long)rc, [errStr([s streamError]) UTF8String]);
    NSInputStream *es = [NSInputStream inputStreamWithData:[NSData data]];
    [es open];
    long esStatus = (long)[es streamStatus];
    int esHas = [es hasBytesAvailable];
    NSInteger er = [es read:buf maxLength:8];
    printf("DI empty status=%ld has=%d read=%ld status2=%ld\n", esStatus, esHas, (long)er, (long)[es streamStatus]);
    (void)0;
}

static NSString *workDir(void) {
    return [NSHomeDirectory() stringByAppendingPathComponent:@"f30work"];
}

static void runFileIn(void) {
    printf("=== filein ===\n");
    NSString *dir = workDir();
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *path = [dir stringByAppendingPathComponent:@"in.txt"];
    [@"filedata!" writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSInputStream *s = [NSInputStream inputStreamWithFileAtPath:path];
    printf("FI pre status=%ld has=%d err=%s\n", (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    [s open];
    printf("FI open status=%ld has=%d err=%s\n", (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    unsigned char buf[64];
    NSInteger r4 = [s read:buf maxLength:4];
    printf("FI read4=%ld txt=%s status=%ld has=%d\n", (long)r4, [txtOf(buf, r4) UTF8String], (long)[s streamStatus], [s hasBytesAvailable]);
    NSInteger rr = [s read:buf maxLength:64];
    printf("FI read_rest=%ld txt=%s status=%ld has=%d\n", (long)rr, [txtOf(buf, rr) UTF8String], (long)[s streamStatus], [s hasBytesAvailable]);
    NSInteger re = [s read:buf maxLength:64];
    printf("FI read_eof=%ld status=%ld has=%d err=%s\n", (long)re, (long)[s streamStatus], [s hasBytesAvailable], [errStr([s streamError]) UTF8String]);
    [s close];
    NSInteger rc = [s read:buf maxLength:64];
    printf("FI closed status=%ld read=%ld err=%s\n", (long)[s streamStatus], (long)rc, [errStr([s streamError]) UTF8String]);
    NSInputStream *ms = [NSInputStream inputStreamWithFileAtPath:[dir stringByAppendingPathComponent:@"nope.txt"]];
    [ms open];
    NSInteger mr = [ms read:buf maxLength:8];
    printf("FI missing status=%ld has=%d read=%ld err=%s\n", (long)[ms streamStatus], [ms hasBytesAvailable], (long)mr, [errStr([ms streamError]) UTF8String]);
    [ms close];
    printf("FI missing_closed status=%ld\n", (long)[ms streamStatus]);
    NSString *epath = [dir stringByAppendingPathComponent:@"empty.txt"];
    [@"" writeToFile:epath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSInputStream *es = [NSInputStream inputStreamWithFileAtPath:epath];
    [es open];
    long esStatus = (long)[es streamStatus];
    int esHas = [es hasBytesAvailable];
    NSInteger er = [es read:buf maxLength:8];
    printf("FI empty status=%ld has=%d read=%ld status2=%ld has2=%d\n", esStatus, esHas, (long)er, (long)[es streamStatus], [es hasBytesAvailable]);
}

static NSString *hexOf(NSData *d) {
    NSMutableString *m = [NSMutableString string];
    const unsigned char *b = [d bytes];
    for (NSUInteger i = 0; i < [d length]; i++) [m appendFormat:@"%02x", b[i]];
    return m;
}

static void runMemOut(void) {
    printf("=== memout ===\n");
    NSOutputStream *s = [NSOutputStream outputStreamToMemory];
    printf("MO pre status=%ld space=%d err=%s\n", (long)[s streamStatus], [s hasSpaceAvailable], [errStr([s streamError]) UTF8String]);
    NSInteger pre = [s write:(const unsigned char *)"abc" maxLength:3];
    printf("MO write_pre=%ld\n", (long)pre);
    [s open];
    printf("MO open status=%ld space=%d err=%s\n", (long)[s streamStatus], [s hasSpaceAvailable], [errStr([s streamError]) UTF8String]);
    NSInteger w1 = [s write:(const unsigned char *)"abc" maxLength:3];
    NSInteger w2 = [s write:(const unsigned char *)"de" maxLength:2];
    NSData *written = [[s propertyForKey:NSStreamDataWrittenToMemoryStreamKey] retain];
    printf("MO writes=%ld,%ld status=%ld space=%d written=%s\n", (long)w1, (long)w2, (long)[s streamStatus], [s hasSpaceAvailable], [hexOf(written) UTF8String]);
    [s close];
    NSInteger wc = [s write:(const unsigned char *)"x" maxLength:1];
    printf("MO closed status=%ld space=%d write=%ld written=%s err=%s\n", (long)[s streamStatus], [s hasSpaceAvailable], (long)wc, [hexOf(written) UTF8String], [errStr([s streamError]) UTF8String]);
    [written release];
}

static void runBufOut(void) {
    printf("=== bufout ===\n");
    unsigned char buf[4] = {0, 0, 0, 0};
    NSOutputStream *s = [NSOutputStream outputStreamToBuffer:buf capacity:4];
    printf("BO pre status=%ld space=%d\n", (long)[s streamStatus], [s hasSpaceAvailable]);
    [s open];
    printf("BO open status=%ld space=%d\n", (long)[s streamStatus], [s hasSpaceAvailable]);
    NSInteger w3 = [s write:(const unsigned char *)"abc" maxLength:3];
    printf("BO write3=%ld status=%ld space=%d\n", (long)w3, (long)[s streamStatus], [s hasSpaceAvailable]);
    NSInteger wf = [s write:(const unsigned char *)"d" maxLength:1];
    printf("BO write_fit=%ld status=%ld space=%d buf=%.4s\n", (long)wf, (long)[s streamStatus], [s hasSpaceAvailable], buf);
    NSInteger wo = [s write:(const unsigned char *)"e" maxLength:1];
    printf("BO write_over=%ld status=%ld space=%d buf=%.4s\n", (long)wo, (long)[s streamStatus], [s hasSpaceAvailable], buf);
    NSInteger wfull = [s write:(const unsigned char *)"f" maxLength:1];
    printf("BO write_full=%ld status=%ld space=%d\n", (long)wfull, (long)[s streamStatus], [s hasSpaceAvailable]);
    [s close];
    NSInteger wc = [s write:(const unsigned char *)"g" maxLength:1];
    printf("BO closed status=%ld space=%d write=%ld\n", (long)[s streamStatus], [s hasSpaceAvailable], (long)wc);
}

static void runFileOut(void) {
    printf("=== fileout ===\n");
    NSString *dir = workDir();
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *path = [dir stringByAppendingPathComponent:@"out.txt"];
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    NSOutputStream *s = [NSOutputStream outputStreamToFileAtPath:path append:NO];
    printf("FO pre status=%ld space=%d err=%s exists=%d\n", (long)[s streamStatus], [s hasSpaceAvailable], [errStr([s streamError]) UTF8String], [[NSFileManager defaultManager] fileExistsAtPath:path]);
    [s open];
    printf("FO open status=%ld space=%d err=%s exists=%d\n", (long)[s streamStatus], [s hasSpaceAvailable], [errStr([s streamError]) UTF8String], [[NSFileManager defaultManager] fileExistsAtPath:path]);
    NSInteger w = [s write:(const unsigned char *)"hello" maxLength:5];
    printf("FO write=%ld status=%ld space=%d\n", (long)w, (long)[s streamStatus], [s hasSpaceAvailable]);
    [s close];
    NSInteger wc = [s write:(const unsigned char *)"x" maxLength:1];
    NSString *content = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    printf("FO closed status=%ld write=%ld content=%s\n", (long)[s streamStatus], (long)wc, [content UTF8String]);
    NSString *opath = [dir stringByAppendingPathComponent:@"old.txt"];
    [@"oldlongcontent" writeToFile:opath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSOutputStream *ts = [NSOutputStream outputStreamToFileAtPath:opath append:NO];
    [ts open];
    [ts write:(const unsigned char *)"AB" maxLength:2];
    [ts close];
    NSString *tc = [NSString stringWithContentsOfFile:opath encoding:NSUTF8StringEncoding error:NULL];
    printf("FO trunc_open content=%s status=%ld err=%s\n", [tc UTF8String], (long)[ts streamStatus], [errStr([ts streamError]) UTF8String]);
    NSOutputStream *as = [NSOutputStream outputStreamToFileAtPath:opath append:YES];
    [as open];
    [as write:(const unsigned char *)"Z" maxLength:1];
    [as close];
    NSString *ac = [NSString stringWithContentsOfFile:opath encoding:NSUTF8StringEncoding error:NULL];
    printf("FO append content=%s\n", [ac UTF8String]);
    NSOutputStream *bs = [NSOutputStream outputStreamToFileAtPath:[dir stringByAppendingPathComponent:@"nodir/x.txt"] append:NO];
    [bs open];
    NSInteger bw = [bs write:(const unsigned char *)"x" maxLength:1];
    printf("FO badparent status=%ld space=%d write=%ld err=%s\n", (long)[bs streamStatus], [bs hasSpaceAvailable], (long)bw, [errStr([bs streamError]) UTF8String]);
}

@interface F30Delegate : NSObject <NSStreamDelegate>
@property (nonatomic, retain) NSMutableArray *events;
@property (nonatomic, retain) NSMutableString *chunk;
@property (nonatomic, assign) BOOL wroteOut;
@end

@implementation F30Delegate
- (NSString *)collapsed {
    return [[self.events valueForKey:@"stringValue"] componentsJoinedByString:@","];
}
- (void)readChunk {
    NSInputStream *st = nil;
    (void)st;
}
- (void)stream:(NSStream *)stream handleEvent:(NSStreamEvent)eventCode {
    [self.events addObject:@(eventCode)];
    if (eventCode == NSStreamEventHasBytesAvailable && [stream isKindOfClass:[NSInputStream class]]) {
        unsigned char buf[64];
        NSInteger n = [(NSInputStream *)stream read:buf maxLength:sizeof(buf)];
        if (n > 0) [self.chunk appendString:txtOf(buf, n)];
    }
    if (eventCode == NSStreamEventHasSpaceAvailable && [stream isKindOfClass:[NSOutputStream class]] && !self.wroteOut) {
        self.wroteOut = YES;
        [(NSOutputStream *)stream write:(const unsigned char *)"XY" maxLength:2];
        [stream removeFromRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    }
}
@end

static void runDelegate(void) {
    printf("=== delegate ===\n");
    F30Delegate *d1 = [[F30Delegate alloc] init];
    d1.events = [NSMutableArray array];
    d1.chunk = [NSMutableString string];
    NSInputStream *in = [NSInputStream inputStreamWithData:[@"hello world" dataUsingEncoding:NSUTF8StringEncoding]];
    [in setDelegate:d1];
    [in scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
    [in open];
    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
    printf("DL in_events=%s chunk=%s status=%ld\n", [[d1.events componentsJoinedByString:@","] UTF8String], [d1.chunk UTF8String], (long)[in streamStatus]);
    F30Delegate *d2 = [[F30Delegate alloc] init];
    d2.events = [NSMutableArray array];
    d2.chunk = [NSMutableString string];
    NSOutputStream *out = [NSOutputStream outputStreamToMemory];
    [out setDelegate:d2];
    [out scheduleInRunLoop:rl forMode:NSDefaultRunLoopMode];
    [out open];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
    NSData *written = [out propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    printf("DL out_events=%s written=%s status=%ld\n", [[d2.events componentsJoinedByString:@","] UTF8String], [hexOf(written) UTF8String], (long)[out streamStatus]);
    [in removeFromRunLoop:rl forMode:NSDefaultRunLoopMode];
    [out removeFromRunLoop:rl forMode:NSDefaultRunLoopMode];
    [in close];
    [out close];
}

static volatile int gPipeRead = 0;
static volatile int gPipeWrite = 0;
static volatile int gFileRead = 0;
static unsigned char gPipeData[16];
static NSInteger gPipeLen = 0;

static void runHandlers(void) {
    printf("=== handlers ===\n");
    int fds[2];
    if (pipe(fds) != 0) { printf("FH pipe=failed\n"); return; }
    NSFileHandle *rfh = [[NSFileHandle alloc] initWithFileDescriptor:fds[0]];
    NSFileHandle *wfh = [[NSFileHandle alloc] initWithFileDescriptor:fds[1]];
    __block int pipeRead = 0;
    __block NSData *got = nil;
    [rfh setReadabilityHandler:^(NSFileHandle *h) {
        NSData *d = [h availableData];
        if ([d length]) { got = [d retain]; pipeRead = 1; }
    }];
    [wfh writeData:[@"ping" dataUsingEncoding:NSUTF8StringEncoding]];
    NSRunLoop *rl = [NSRunLoop currentRunLoop];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
    printf("FH pipe_read_fired=%d data=%s\n", pipeRead, [hexOf(got) UTF8String]);
    __block int pipeWrite = 0;
    [wfh setWriteabilityHandler:^(__unused NSFileHandle *h) { pipeWrite = 1; }];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
    printf("FH pipe_write_fired=%d\n", pipeWrite);
    NSString *dir = workDir();
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *path = [dir stringByAppendingPathComponent:@"f.txt"];
    [@"data" writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSFileHandle *ffh = [NSFileHandle fileHandleForReadingAtPath:path];
    __block int fileRead = 0;
    [ffh setReadabilityHandler:^(__unused NSFileHandle *h) { fileRead = 1; }];
    [rl runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
    printf("FH file_read_fired=%d\n", fileRead);
    [rfh setReadabilityHandler:nil];
    [wfh setWriteabilityHandler:nil];
    [ffh setReadabilityHandler:nil];
}

static void runBundle(void) {
    printf("=== bundle ===\n");
    NSBundle *main = [NSBundle mainBundle];
    NSArray *arch = [main executableArchitectures];
    printf("BA main=%s main_exec_set=%d\n", [[arch componentsJoinedByString:@","] UTF8String], arch != nil);
    NSString *dir = workDir();
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *bpath = [dir stringByAppendingPathComponent:@"NoExec.bundle"];
    NSString *resDir = [[bpath stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"Resources"];
    [[NSFileManager defaultManager] createDirectoryAtPath:resDir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSDictionary *info = @{@"CFBundleExecutable": @"NoExec"};
    NSString *infoPath = [[bpath stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"Info.plist"];
    [info writeToFile:infoPath atomically:YES];
    NSBundle *nb = [NSBundle bundleWithPath:bpath];
    NSArray *narch = [nb executableArchitectures];
    printf("BA noexec=%s noexec_nil=%d noexec_count=%lu exec_nil=%d\n", narch ? "set" : "<nil>", narch == nil, (unsigned long)[narch count], [nb executablePath] == nil);
    NSString *apath = [dir stringByAppendingPathComponent:@"ArchT.bundle"];
    NSString *macDir = [[apath stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"MacOS"];
    [[NSFileManager defaultManager] createDirectoryAtPath:macDir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSDictionary *ainfo = @{@"CFBundleExecutable": @"ArchT"};
    [ainfo writeToFile:[[apath stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"Info.plist"] atomically:YES];
    NSString *selfExe = [[NSProcessInfo processInfo] arguments][0];
    NSString *dest = [macDir stringByAppendingPathComponent:@"ArchT"];
    BOOL copied = [[NSFileManager defaultManager] copyItemAtPath:selfExe toPath:dest error:NULL];
    NSBundle *ab = [NSBundle bundleWithPath:apath];
    NSArray *aarch = [ab executableArchitectures];
    printf("BA withexe_copy=%d arch=%s arch_nil=%d exec_set=%d\n", copied, [[aarch componentsJoinedByString:@","] UTF8String], aarch == nil, [ab executablePath] != nil);
}

static void runEnumerator(void) {
    printf("=== enumerator ===\n");
    NSString *dir = workDir();
    NSDictionary *keys = @[];
    NSArray *opts = @[];
    (void)opts;
    __block int calls = 0;
    __block NSError *lastErr = nil;
    __block BOOL rootErr = NO;
    NSURL *missing = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"nope-dir"]];
    NSDirectoryEnumerator *e1 = [[NSFileManager defaultManager] enumeratorAtURL:missing includingPropertiesForKeys:keys options:0 errorHandler:^BOOL(NSURL *url, NSError *error) {
        calls++; lastErr = [error retain]; rootErr = [url isEqual:missing]; return YES;
    }];
    NSMutableArray *items1 = [NSMutableArray array]; NSURL *u;
    while ((u = [e1 nextObject])) [items1 addObject:[u lastPathComponent]];
    printf("EN missing items=%s calls=%d err=%s root=%d\n", [[items1 componentsJoinedByString:@","] UTF8String], calls, [errStr(lastErr) UTF8String], rootErr);
    [lastErr release]; lastErr = nil; calls = 0; rootErr = NO;
    NSString *froot = [dir stringByAppendingPathComponent:@"in.txt"];
    NSURL *furl = [NSURL fileURLWithPath:froot];
    NSDirectoryEnumerator *e2 = [[NSFileManager defaultManager] enumeratorAtURL:furl includingPropertiesForKeys:keys options:0 errorHandler:^BOOL(NSURL *url, NSError *error) {
        calls++; lastErr = [error retain]; rootErr = [url isEqual:furl]; return YES;
    }];
    NSMutableArray *items2 = [NSMutableArray array];
    while ((u = [e2 nextObject])) [items2 addObject:[u lastPathComponent]];
    printf("EN fileroot items=%s calls=%d err=%s root=%d\n", [[items2 componentsJoinedByString:@","] UTF8String], calls, [errStr(lastErr) UTF8String], rootErr);
    [lastErr release]; lastErr = nil; calls = 0; rootErr = NO;
    // /tmp is world-traversable, so the drop to nobody still reaches root
    // (a temp dir under $HOME is 0700 and would fail at the root URL).
    NSString *root = [@"/tmp" stringByAppendingPathComponent:[NSString stringWithFormat:@"f30-enum-%d", getpid()]];
    NSString *locked = [root stringByAppendingPathComponent:@"locked"];
    [[NSFileManager defaultManager] createDirectoryAtPath:locked withIntermediateDirectories:YES attributes:nil error:NULL];
    [@"x" writeToFile:[root stringByAppendingPathComponent:@"afile.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"x" writeToFile:[root stringByAppendingPathComponent:@"visible.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    [@"x" writeToFile:[locked stringByAppendingPathComponent:@"secret.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    chmod([locked fileSystemRepresentation], 0000);
    uid_t uid = getuid();
    setreuid(-1, uid == 0 ? 65534 : uid);
    NSURL *rurl = [NSURL fileURLWithPath:root];
    NSDirectoryEnumerator *e3 = [[NSFileManager defaultManager] enumeratorAtURL:rurl includingPropertiesForKeys:keys options:0 errorHandler:^BOOL(NSURL *url, NSError *error) {
        calls++; lastErr = [error retain]; rootErr = [url isEqual:rurl]; return YES;
    }];
    NSMutableArray *items3 = [NSMutableArray array];
    while ((u = [e3 nextObject])) [items3 addObject:[u lastPathComponent]];
    setreuid(-1, uid == 0 ? 0 : uid);
    chmod([locked fileSystemRepresentation], 0755);
    [items3 sortUsingSelector:@selector(compare:)];
    printf("EN locked items=%s calls=%d err=%s root=%d\n", [[items3 componentsJoinedByString:@","] UTF8String], calls, [errStr(lastErr) UTF8String], rootErr);
    [[NSFileManager defaultManager] removeItemAtPath:root error:NULL];
}

static void runDefaults(void) {
    printf("=== defaults ===\n");
    NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
    [ud removeObjectForKey:@"f30s"];
    printf("UD missing obj_nil=%d bool=%d int=%zd str_nil=%d\n", [ud objectForKey:@"f30s"] == nil, [ud boolForKey:@"f30s"], [ud integerForKey:@"f30s"], [ud stringForKey:@"f30s"] == nil);
    [ud setObject:@"val" forKey:@"f30s"];
    [ud setInteger:42 forKey:@"f30i"];
    [ud setBool:YES forKey:@"f30b"];
    [ud setDouble:2.5 forKey:@"f30d"];
    [ud setFloat:1.5f forKey:@"f30f"];
    [ud setObject:@[@"a", @"b"] forKey:@"f30arr"];
    [ud setObject:[@"xyz" dataUsingEncoding:NSUTF8StringEncoding] forKey:@"f30data"];
    NSString *arrStr = [[[ud arrayForKey:@"f30arr"] componentsJoinedByString:@","] retain];
    NSData *data = [ud dataForKey:@"f30data"];
    printf("UD get s=%s i=%zd b=%d d=%f f=%f arr=%s data=%s\n", [[ud stringForKey:@"f30s"] UTF8String], [ud integerForKey:@"f30i"], [ud boolForKey:@"f30b"], [ud doubleForKey:@"f30d"], [ud floatForKey:@"f30f"], [arrStr UTF8String], [hexOf(data) UTF8String]);
    NSDictionary *rep = [ud dictionaryRepresentation];
    BOOL sync = [ud synchronize];
    printf("UD rep_has=%d,%d sync=%d\n", [rep objectForKey:@"f30s"] != nil, [rep objectForKey:@"f30i"] != nil, sync);
    NSData *plist = [NSPropertyListSerialization dataWithPropertyList:rep format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
    id serRep = plist ? [NSPropertyListSerialization propertyListWithData:plist options:0 format:NULL error:NULL] : nil;
    printf("UD3 ser_rep=%d len_ok=%d\n", serRep != nil && [[(NSDictionary *)serRep objectForKey:@"f30s"] isEqual:@"val"], plist != nil && [plist length] > 0);
    NSUserDefaults *ud2 = [[NSUserDefaults alloc] init];
    printf("UD reread s=%s i=%zd\n", [[ud2 stringForKey:@"f30s"] UTF8String], [ud2 integerForKey:@"f30i"]);
    BOOL freshHas = [ud2 objectForKey:@"f30s"] != nil;
    NSData *binData = [ud dataForKey:@"f30data"];
    BOOL binRt = binData != nil && [[NSString alloc] initWithData:binData encoding:NSUTF8StringEncoding] != nil;
    NSString *prefsDir = [[NSString stringWithUTF8String:getenv("HOME")] stringByAppendingPathComponent:@"Library/Preferences"];
    [[NSFileManager defaultManager] createDirectoryAtPath:prefsDir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *plistPath = [prefsDir stringByAppendingPathComponent:@".f30w.plist"];
    BOOL homeWrite = [@"x" writeToFile:plistPath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    printf("UD2 fresh_has=%d bin_rt=%d home_write=%d\n", freshHas, binRt, homeWrite);
    [ud registerDefaults:@{@"f30reg": @"regval"}];
    printf("UD reg=%s reg_after_set\n", [[ud stringForKey:@"f30reg"] UTF8String]);
    [ud setObject:@"override" forKey:@"f30reg"];
    printf("UD reg_override=%s\n", [[ud stringForKey:@"f30reg"] UTF8String]);
    [ud removeObjectForKey:@"f30s"];
    printf("UD removed s_nil=%d rep_has_after=%d\n", [ud stringForKey:@"f30s"] == nil, [[ud dictionaryRepresentation] objectForKey:@"f30s"] != nil);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        NSString *tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"f30home-%d", getpid()]];
        [[NSFileManager defaultManager] createDirectoryAtPath:tmp withIntermediateDirectories:YES attributes:nil error:NULL];
        setenv("HOME", [tmp fileSystemRepresentation], 1);
        NSDictionary *sections = @{
            @"datain": ^{ runDataIn(); },
            @"filein": ^{ runFileIn(); },
            @"memout": ^{ runMemOut(); },
            @"bufout": ^{ runBufOut(); },
            @"fileout": ^{ runFileOut(); },
            @"delegate": ^{ runDelegate(); },
            @"handlers": ^{ runHandlers(); },
            @"bundle": ^{ runBundle(); },
            @"enumerator": ^{ runEnumerator(); },
            @"defaults": ^{ runDefaults(); },
        };
        NSArray *order = @[@"datain", @"filein", @"memout", @"bufout", @"fileout", @"delegate", @"handlers", @"bundle", @"enumerator", @"defaults"];
        NSString *sel = argc > 1 ? [NSString stringWithUTF8String:argv[1]] : nil;
        for (NSString *name in order) {
            if (sel && ![name isEqualToString:sel]) continue;
            void (^block)(void) = sections[name];
            @try { block(); }
            @catch (NSException *e) { printf("SECTION %s EXCEPTION %s\n", [name UTF8String], [[e name] UTF8String]); }
        }
        (void)0;
    }
    printf("F30-STREAMS-DONE\n");
    return 0;
}
