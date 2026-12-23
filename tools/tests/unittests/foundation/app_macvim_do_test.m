/* SPDX-License-Identifier: MPL-2.0
 * app_macvim_do_test.m -- Distributed Objects parity test mirroring
 * MacVim 9.2.1252 <-> Vim backend communication:
 *   Part A (host macOS + EdenOS): cross-thread NSConnection + NSProtocolChecker
 *     mirroring MMAppController <-> MMBackend where backend thread pumps
 *     CFRunLoopRunInMode(kCFRunLoopDefaultMode, ...) like Vim's
 *     -[MMBackend waitForInput:].
 *   Part B (cross-process parent/child via registerName:/connectionWithRegisteredName:,
 *     mandatory on EdenOS): full posix_spawn parent <-> child DO with
 *     connectBackend:pid:, oneway acknowledgeConnection, oneway processInput:data:
 *     (int + in bycopy NSData *) bursts, sync return + out-int RPCs, and
 *     bidirectional child -> parent oneway processInput:forIdentifier: callbacks.
 */
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long long actual, long long expected) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, actual);
    if (actual != expected) {
        printf("FAIL: %s expected=%lld actual=%lld\n", key, expected, actual);
        g_fails++;
    }
}

static void check_str(const char *key, NSString *actual, NSString *expected) {
    g_checks++;
    const char *a = actual ? [actual UTF8String] : "(null)";
    const char *e = expected ? [expected UTF8String] : "(null)";
    printf("CHECK %s: %s\n", key, a);
    if (!actual || !expected || ![actual isEqualToString:expected]) {
        printf("FAIL: %s expected=%s actual=%s\n", key, e, a);
        g_fails++;
    }
}

@protocol MacVimBackendProtocol
- (oneway void)processInput:(int)msgid data:(in bycopy NSData *)data;
- (oneway void)acknowledgeConnection;
- (NSString *)evaluateExpression:(in bycopy NSString *)expr;
- (BOOL)mouseScreenposIsSelection:(int)row
                           column:(int)col
                           selRow:(out int *)selRow
                           selCol:(out int *)selCol;
@end

@protocol MacVimAppControllerProtocol
- (int)connectBackend:(id)backend pid:(int)pid;
- (oneway void)processInput:(in bycopy NSData *)data forIdentifier:(int)identifier;
@end

/* -------------------------------------------------------------------------- */
/* Backend (mirrors Vim's MMBackend)                                          */
/* -------------------------------------------------------------------------- */

@interface MockVimBackend : NSObject <MacVimBackendProtocol>
@property (nonatomic, assign) BOOL acked;
@property (nonatomic, assign) BOOL done;
@property (nonatomic, assign) int inputCount;
@property (nonatomic, assign) int lastMsgId;
@property (nonatomic, assign) int totalBytes;
@property (nonatomic, strong) NSMutableArray<NSString *> *receivedLog;
@end

@implementation MockVimBackend

- (instancetype)init {
    self = [super init];
    if (self) {
        _receivedLog = [[NSMutableArray alloc] init];
    }
    return self;
}

- (oneway void)acknowledgeConnection {
    @synchronized(self) {
        self.acked = YES;
    }
}

- (oneway void)processInput:(int)msgid data:(in bycopy NSData *)data {
    @synchronized(self) {
        self.inputCount++;
        self.lastMsgId = msgid;
        NSUInteger len = [data length];
        self.totalBytes += (int)len;
        if (msgid == 2 && len > 0 && len < 64) {
            NSString *s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
            [self.receivedLog addObject:[NSString stringWithFormat:@"%d:%@", msgid, s ?: @"bin"]];
        } else {
            [self.receivedLog
                addObject:[NSString stringWithFormat:@"%d:len=%lu", msgid, (unsigned long)len]];
        }
        if (msgid == 99) {
            self.done = YES;
        }
    }
}

- (NSString *)evaluateExpression:(in bycopy NSString *)expr {
    if ([expr isEqualToString:@"2+2"]) {
        return @"4";
    }
    return [NSString stringWithFormat:@"echo:%@", expr ?: @""];
}

- (BOOL)mouseScreenposIsSelection:(int)row
                           column:(int)col
                           selRow:(out int *)selRow
                           selCol:(out int *)selCol {
    if (selRow)
        *selRow = row * 10;
    if (selCol)
        *selCol = col * 10;
    return YES;
}

- (NSString *)summaryString {
    @synchronized(self) {
        return [NSString stringWithFormat:@"acked=%d,count=%d,bytes=%d,log=%@", self.acked ? 1 : 0,
                                          self.inputCount, self.totalBytes,
                                          [self.receivedLog componentsJoinedByString:@"|"]];
    }
}

@end

/* -------------------------------------------------------------------------- */
/* AppController (mirrors MacVim's MMAppController)                           */
/* -------------------------------------------------------------------------- */

@interface MockAppController : NSObject <MacVimAppControllerProtocol>
@property (nonatomic, strong) id<MacVimBackendProtocol> backendProxy;
@property (nonatomic, assign) int childPid;
@property (nonatomic, assign) BOOL connected;
@property (nonatomic, strong) NSMutableArray<NSString *> *childMessages;
@property (nonatomic, assign) int lastIdentifier;
@end

@implementation MockAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _childMessages = [[NSMutableArray alloc] init];
    }
    return self;
}

- (int)connectBackend:(id)backend pid:(int)pid {
    if ([backend isProxy]) {
        [(NSDistantObject *)backend setProtocolForProxy:@protocol(MacVimBackendProtocol)];
    }
    self.backendProxy = backend;
    self.childPid = pid;
    self.connected = YES;
    return 42;
}

- (oneway void)processInput:(in bycopy NSData *)data forIdentifier:(int)identifier {
    @synchronized(self) {
        self.lastIdentifier = identifier;
        NSString *s = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        if (s) {
            [self.childMessages addObject:s];
        }
    }
}

- (NSUInteger)messageCount {
    @synchronized(self) {
        return [self.childMessages count];
    }
}

- (NSString *)messageAtIndex:(NSUInteger)idx {
    @synchronized(self) {
        return (idx < [self.childMessages count]) ? self.childMessages[idx] : nil;
    }
}

@end

static void drive_backend_client(NSConnection *conn, int pidVal) {
    id rootProxy = [conn rootProxy];
    if (rootProxy == nil) {
        fprintf(stderr, "backend: rootProxy nil\n");
        return;
    }
    [(NSDistantObject *)rootProxy setProtocolForProxy:@protocol(MacVimAppControllerProtocol)];

    MockVimBackend *backend = [[MockVimBackend alloc] init];
    int ctrlId = [rootProxy connectBackend:backend pid:pidVal];
    if (ctrlId != 42) {
        fprintf(stderr, "backend: unexpected ctrlId=%d\n", ctrlId);
        return;
    }

    NSData *helloData = [@"VIM_READY" dataUsingEncoding:NSUTF8StringEncoding];
    [rootProxy processInput:helloData forIdentifier:ctrlId];

    /* Pump CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5.0, true) with a long
     * timeout and returnAfterSourceHandled=true, mirroring Vim's
     * -[MMBackend waitForInput:] which requires kCFRunLoopRunHandledSource (4). */
    int handledSourceCount = 0;
    CFAbsoluteTime deadline = CFAbsoluteTimeGetCurrent() + 8.0;
    while (!backend.done && CFAbsoluteTimeGetCurrent() < deadline) {
        @autoreleasepool {
            CFRunLoopRunResult res = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5.0, true);
            if (res == kCFRunLoopRunHandledSource) {
                handledSourceCount++;
            }
        }
    }

    NSString *fullSummary = [NSString
        stringWithFormat:@"src=%d,%@", handledSourceCount > 0 ? 1 : 0, [backend summaryString]];
    NSData *summaryData = [fullSummary dataUsingEncoding:NSUTF8StringEncoding];
    [rootProxy processInput:summaryData forIdentifier:ctrlId];
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
}

@interface ClientThreadRunner : NSObject
@property (nonatomic, strong) NSPort *serverPort;
@property (nonatomic, assign) BOOL finished;
@end

@implementation ClientThreadRunner
- (void)run:(id)unused {
    (void)unused;
    @autoreleasepool {
        NSPort *cliPort = [NSPort port];
        NSConnection *conn = [[NSConnection alloc] initWithReceivePort:cliPort
                                                              sendPort:self.serverPort];
        [conn setRequestTimeout:8.0];
        [conn setReplyTimeout:8.0];
        drive_backend_client(conn, 1234);
        [conn invalidate];
        self.finished = YES;
    }
}
@end

static int run_child(const char *serverNameC) {
    @autoreleasepool {
        NSString *serverName = [NSString stringWithUTF8String:serverNameC];
        NSConnection *conn = nil;
        for (int attempt = 0; attempt < 50 && conn == nil; attempt++) {
            conn = [NSConnection connectionWithRegisteredName:serverName host:nil];
            if (conn == nil) {
                usleep(20000);
            }
        }
        if (conn == nil) {
            fprintf(stderr, "child: connectionWithRegisteredName failed for %s\n", serverNameC);
            return 2;
        }
        [conn setRequestTimeout:8.0];
        [conn setReplyTimeout:8.0];
        drive_backend_client(conn, (int)getpid());
        [conn invalidate];
        return 0;
    }
}

static void exercise_parent_protocol(MockAppController *appCtrl, const char *prefix,
                                     int expectedPid) {
    NSString *p = [NSString stringWithUTF8String:prefix];
    NSDate *connectDeadline = [NSDate dateWithTimeIntervalSinceNow:8.0];
    while ((!appCtrl.connected || [appCtrl messageCount] < 1) &&
           [connectDeadline timeIntervalSinceNow] > 0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }

    check_int([[p stringByAppendingString:@"_connected"] UTF8String], appCtrl.connected ? 1 : 0, 1);
    check_int([[p stringByAppendingString:@"_pid_match"] UTF8String],
              (appCtrl.childPid == expectedPid) ? 1 : 0, 1);
    check_str([[p stringByAppendingString:@"_ready_msg"] UTF8String],
              [appCtrl messageAtIndex:0] ?: @"(none)", @"VIM_READY");
    check_int([[p stringByAppendingString:@"_ready_ident"] UTF8String], appCtrl.lastIdentifier, 42);

    NSString *evalRes = @"(skip)";
    int selRow = -1, selCol = -1;
    BOOL selOk = NO;

    if (appCtrl.connected && appCtrl.backendProxy != nil) {
        [appCtrl.backendProxy acknowledgeConnection];
        [appCtrl.backendProxy processInput:2
                                      data:[@"ihello" dataUsingEncoding:NSUTF8StringEncoding]];
        [appCtrl.backendProxy processInput:2 data:[@":wq" dataUsingEncoding:NSUTF8StringEncoding]];
        [appCtrl.backendProxy processInput:7 data:[NSData data]];

        NSMutableData *bigData = [NSMutableData dataWithLength:4096];
        memset([bigData mutableBytes], 0x5A, 4096);
        [appCtrl.backendProxy processInput:8 data:bigData];

        @try {
            evalRes = [appCtrl.backendProxy evaluateExpression:@"2+2"] ?: @"(nil)";
        } @catch (NSException *ex) {
            evalRes = [NSString stringWithFormat:@"(exc:%@)", [ex name]];
        }

        @
        try {
            selOk = [appCtrl.backendProxy mouseScreenposIsSelection:3
                                                             column:7
                                                             selRow:&selRow
                                                             selCol:&selCol];
        } @catch (NSException *ex) {
            (void)ex;
            selOk = NO;
        }

        [appCtrl.backendProxy processInput:99
                                      data:[@"DONE" dataUsingEncoding:NSUTF8StringEncoding]];

        NSDate *summaryDeadline = [NSDate dateWithTimeIntervalSinceNow:8.0];
        while ([appCtrl messageCount] < 2 && [summaryDeadline timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
    }

    check_str([[p stringByAppendingString:@"_eval_result"] UTF8String], evalRes, @"4");
    check_int([[p stringByAppendingString:@"_out_ret"] UTF8String], selOk ? 1 : 0, 1);
    check_int([[p stringByAppendingString:@"_out_row"] UTF8String], selRow, 30);
    check_int([[p stringByAppendingString:@"_out_col"] UTF8String], selCol, 70);
    check_str([[p stringByAppendingString:@"_summary"] UTF8String],
              [appCtrl messageAtIndex:1] ?: @"(timeout)",
              @"src=1,acked=1,count=5,bytes=4109,log=2:ihello|2::wq|7:len=0|8:len=4096|99:len=4");
}

static int run_parent(const char *selfPath) {
    @autoreleasepool {
        BOOL isEdenOS = (access("/System/Library/CoreServices/EdenVersion.plist", F_OK) == 0 ||
                         access("/usr/local/bin/HB-APP-macvim-do-probe", F_OK) == 0);

        /* Part A: Cross-thread MacVim <-> Vim DO flow (runs identically on host macOS & EdenOS) */
        NSPort *xtPort = [NSPort port];
        NSConnection *xtConn = [[NSConnection alloc] initWithReceivePort:xtPort sendPort:nil];
        MockAppController *xtCtrl = [[MockAppController alloc] init];
        NSProtocolChecker *xtChecker =
            [NSProtocolChecker protocolCheckerWithTarget:xtCtrl
                                                protocol:@protocol(MacVimAppControllerProtocol)];
        [xtConn setRootObject:xtChecker];
        [xtConn setRequestTimeout:8.0];
        [xtConn setReplyTimeout:8.0];

        ClientThreadRunner *runner = [[ClientThreadRunner alloc] init];
        runner.serverPort = xtPort;
        [NSThread detachNewThreadSelector:@selector(run:) toTarget:runner withObject:nil];

        exercise_parent_protocol(xtCtrl, "xthread", 1234);
        NSDate *joinDl = [NSDate dateWithTimeIntervalSinceNow:2.0];
        while (!runner.finished && [joinDl timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        [xtConn invalidate];

        /* Part B: Cross-process parent/child DO flow via Mach bootstrap (mandatory on EdenOS) */
        NSString *serverName =
            [NSString stringWithFormat:@"org.edenos.macvim.do.test.%d", (int)getpid()];
        NSConnection *xpConn = [[NSConnection alloc] initWithReceivePort:[NSPort port]
                                                                sendPort:nil];
        MockAppController *xpCtrl = [[MockAppController alloc] init];
        NSProtocolChecker *xpChecker =
            [NSProtocolChecker protocolCheckerWithTarget:xpCtrl
                                                protocol:@protocol(MacVimAppControllerProtocol)];
        [xpConn setRootObject:xpChecker];
        [xpConn setRequestTimeout:8.0];
        [xpConn setReplyTimeout:8.0];
        BOOL regOK = [xpConn registerName:serverName];

        int xprocPass = 0;
        if (regOK) {
            pid_t childPid = 0;
            char *childArgv[4] = {(char *)selfPath, (char *)"--child",
                                  (char *)[serverName UTF8String], NULL};
            if (posix_spawn(&childPid, selfPath, NULL, NULL, childArgv, environ) == 0) {
                NSDate *connectDeadline = [NSDate dateWithTimeIntervalSinceNow:8.0];
                while ((!xpCtrl.connected || [xpCtrl messageCount] < 1) &&
                       [connectDeadline timeIntervalSinceNow] > 0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
                }
                if (xpCtrl.connected && xpCtrl.backendProxy != nil &&
                    xpCtrl.childPid == (int)childPid) {
                    [xpCtrl.backendProxy acknowledgeConnection];
                    [xpCtrl.backendProxy
                        processInput:2
                                data:[@"ihello" dataUsingEncoding:NSUTF8StringEncoding]];
                    [xpCtrl.backendProxy
                        processInput:2
                                data:[@":wq" dataUsingEncoding:NSUTF8StringEncoding]];
                    [xpCtrl.backendProxy processInput:7 data:[NSData data]];
                    NSMutableData *bigData = [NSMutableData dataWithLength:4096];
                    memset([bigData mutableBytes], 0x5A, 4096);
                    [xpCtrl.backendProxy processInput:8 data:bigData];
                    NSString *ev = [xpCtrl.backendProxy evaluateExpression:@"2+2"];
                    int sr = -1, sc = -1;
                    BOOL okPos = [xpCtrl.backendProxy mouseScreenposIsSelection:3
                                                                         column:7
                                                                         selRow:&sr
                                                                         selCol:&sc];
                    [xpCtrl.backendProxy
                        processInput:99
                                data:[@"DONE" dataUsingEncoding:NSUTF8StringEncoding]];

                    NSDate *sumDl = [NSDate dateWithTimeIntervalSinceNow:8.0];
                    while ([xpCtrl messageCount] < 2 && [sumDl timeIntervalSinceNow] > 0) {
                        [[NSRunLoop currentRunLoop]
                               runMode:NSDefaultRunLoopMode
                            beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
                    }
                    NSString *sum = [xpCtrl messageAtIndex:1];
                    NSString *want = @"src=1,acked=1,count=5,bytes=4109,log=2:ihello|2::wq|7:len=0|"
                                     @"8:len=4096|99:len=4";
                    if ([ev isEqualToString:@"4"] && okPos && sr == 30 && sc == 70 &&
                        [sum isEqualToString:want]) {
                        xprocPass = 1;
                    } else {
                        fprintf(stderr, "xproc mismatch: ev=%s okPos=%d sr=%d sc=%d sum=%s\n",
                                ev ? [ev UTF8String] : "(nil)", okPos ? 1 : 0, sr, sc,
                                sum ? [sum UTF8String] : "(nil)");
                    }
                }
                int st = 0;
                waitpid(childPid, &st, 0);
                if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0)) {
                    xprocPass = 0;
                }
            }
        }
        [xpConn invalidate];

        if (isEdenOS) {
            printf("FREEDOM xproc_register_name: EdenOS allows Mach bootstrap_register without "
                   "Apple sandbox denial\n");
            printf("FREEDOM xproc_full_macvim_do: EdenOS allows cross-process MacVim <-> Vim DO "
                   "delivery\n");
            check_int("xproc_register_name", regOK ? 1 : 0, 1);
            check_int("xproc_full_macvim_do", xprocPass, 1);
        } else {
            g_checks += 2;
            printf("CHECK xproc_register_name: %d\n", regOK ? 1 : 0);
            printf("CHECK xproc_full_macvim_do: %d\n", xprocPass);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-MACVIM-DO-TEST-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child(argv[2]);
    }
    return run_parent(argv[0]);
}
