/* SPDX-License-Identifier: MPL-2.0
 * nsconnection_mach_test.m -- Differential parity test for NSMachBootstrapServer,
 * NSMachPort, NSProtocolChecker, NSDistantObject, and NSConnection (cross-thread
 * and cross-process Mach port Distributed Objects, matching MacVim <-> Vim flow).
 */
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

static void check_int(const char *key, long long val) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, val);
}

static void check_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static void require_cond(int cond, const char *msg) {
    if (!cond) {
        g_fails++;
        fprintf(stderr, "FAIL: %s\n", msg);
    }
}

/* -------------------------------------------------------------------------- */
/* Protocols mirroring MacVim <-> Vim Distributed Objects patterns            */
/* -------------------------------------------------------------------------- */

@protocol TestBackendProto <NSObject>
- (oneway void)acknowledgeConnection;
- (oneway void)processInput:(int)code data:(in bycopy NSData *)data;
- (NSString *)evaluateExpr:(in bycopy NSString *)expr errorString:(out bycopy NSString **)errStr;
- (BOOL)queryPos:(int)row col:(int)col outRow:(byref int *)outRow outCol:(byref int *)outCol;
@end

@protocol TestAppProto
- (uint64_t)connectBackend:(in byref id<TestBackendProto>)backend pid:(int)pid;
- (NSString *)echoString:(in bycopy NSString *)s;
- (NSArray *)roundtripArray:(in bycopy NSArray *)arr;
- (NSUInteger)throwRemoteException:(in bycopy NSString *)reason;
@end

@interface TestBackendObj : NSObject <TestBackendProto> {
  @public
    int _ackCount;
    int _lastCode;
    NSData *_lastData;
}
@end

@implementation TestBackendObj
- (oneway void)acknowledgeConnection {
    @synchronized(self) {
        _ackCount++;
    }
}

- (oneway void)processInput:(int)code data:(in bycopy NSData *)data {
    @synchronized(self) {
        _lastCode = code;
        _lastData = [data copy];
    }
}

- (NSString *)evaluateExpr:(in bycopy NSString *)expr errorString:(out bycopy NSString **)errStr {
    if ([expr isEqualToString:@"fail"]) {
        if (errStr != NULL) {
            *errStr = @"syntax-error";
        }
        return nil;
    }
    if (errStr != NULL) {
        *errStr = @"ok";
    }
    return [NSString stringWithFormat:@"val:%@", expr];
}

- (BOOL)queryPos:(int)row col:(int)col outRow:(byref int *)outRow outCol:(byref int *)outCol {
    if (outRow != NULL)
        *outRow = row + 10;
    if (outCol != NULL)
        *outCol = col + 20;
    return YES;
}
@end

@interface TestAppObj : NSObject <TestAppProto> {
  @public
    id _connectedBackend;
    int _connectedPid;
    NSConnection *_peerConn;
}
@end

@implementation TestAppObj
- (uint64_t)connectBackend:(in byref id<TestBackendProto>)backend pid:(int)pid {
    _connectedBackend = backend;
    _connectedPid = pid;
    if ([backend isProxy]) {
        [(NSDistantObject *)backend setProtocolForProxy:@protocol(TestBackendProto)];
        _peerConn = [(NSDistantObject *)backend connectionForProxy];
    }
    [backend acknowledgeConnection];
    return (uint64_t)(0x100000000ULL | (uint64_t)(unsigned int)pid);
}

- (NSString *)echoString:(in bycopy NSString *)s {
    return [NSString stringWithFormat:@"echo:%@", s];
}

- (NSArray *)roundtripArray:(in bycopy NSArray *)arr {
    NSMutableArray *res = [NSMutableArray arrayWithArray:arr];
    [res addObject:@"server-tag"];
    return res;
}

- (NSUInteger)throwRemoteException:(in bycopy NSString *)reason {
    [NSException raise:NSInvalidArgumentException format:@"%@", reason];
    return 0;
}

- (void)runServerLoop:(NSMutableDictionary *)ctx {
    @autoreleasepool {
        NSPort *port = [ctx objectForKey:@"port"];
        NSConnection *srvConn = [[NSConnection alloc] initWithReceivePort:port sendPort:nil];
        NSProtocolChecker *checker =
            [NSProtocolChecker protocolCheckerWithTarget:self protocol:@protocol(TestAppProto)];
        [srvConn setRootObject:checker];
        [srvConn setRequestTimeout:5.0];
        [srvConn setReplyTimeout:5.0];
        NSDate *end = [NSDate dateWithTimeIntervalSinceNow:5.0];
        while (![[ctx objectForKey:@"stop"] boolValue] && [end timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        [srvConn invalidate];
    }
}
@end

@interface PortEchoDelegate : NSObject <NSMachPortDelegate> {
  @public
    int _received;
    uint32_t _lastMsgid;
    NSString *_lastText;
}
@end

@implementation PortEchoDelegate
- (void)handlePortMessage:(NSPortMessage *)message {
    _received++;
    _lastMsgid = [message msgid];
    NSArray *comps = [message components];
    if ([comps count] > 0 && [[comps objectAtIndex:0] isKindOfClass:[NSData class]]) {
        NSData *d = (NSData *)[comps objectAtIndex:0];
        _lastText = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
    }
}
@end

@interface DeathObserver : NSObject {
  @public
    int _diedCount;
}
- (void)onDie:(NSNotification *)note;
@end

@implementation DeathObserver
- (void)onDie:(NSNotification *)note {
    (void)note;
    _diedCount++;
}
@end

/* -------------------------------------------------------------------------- */
/* Cross-process child client for registered Mach bootstrap NSConnection      */
/* -------------------------------------------------------------------------- */

static int run_child_client(const char *serviceName) {
    @autoreleasepool {
        NSString *name = [NSString stringWithUTF8String:serviceName];
        NSConnection *conn = nil;
        for (int tries = 0; tries < 50 && conn == nil; tries++) {
            conn = [NSConnection connectionWithRegisteredName:name host:nil];
            if (conn == nil) {
                usleep(20000);
            }
        }
        if (conn == nil) {
            fprintf(stderr, "child: connectionWithRegisteredName failed for %s\n", serviceName);
            return 2;
        }
        [conn setRequestTimeout:5.0];
        [conn setReplyTimeout:5.0];
        NSDistantObject *proxy = [conn rootProxy];
        if (proxy == nil) {
            fprintf(stderr, "child: rootProxy returned nil\n");
            return 3;
        }
        [proxy setProtocolForProxy:@protocol(TestAppProto)];

        TestBackendObj *backend = [[TestBackendObj alloc] init];
        uint64_t ident = [(id<TestAppProto>)proxy connectBackend:backend pid:getpid()];
        uint64_t expected = 0x100000000ULL | (uint64_t)(unsigned int)getpid();
        if (ident != expected) {
            fprintf(stderr, "child: connectBackend ident=%llu expected=%llu\n",
                    (unsigned long long)ident, (unsigned long long)expected);
            return 4;
        }

        /* Pump runloop briefly so oneway acknowledgeConnection arrives */
        NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:1.0];
        while (backend->_ackCount == 0 && [limit timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
        }
        if (backend->_ackCount != 1) {
            fprintf(stderr, "child: acknowledgeConnection not received (ack=%d)\n",
                    backend->_ackCount);
            return 5;
        }

        NSString *echoed = [(id<TestAppProto>)proxy echoString:@"xproc-vim"];
        if (![echoed isEqualToString:@"echo:xproc-vim"]) {
            fprintf(stderr, "child: echo mismatch (%s)\n", echoed ? [echoed UTF8String] : "(nil)");
            return 6;
        }

        [conn invalidate];
        return 0;
    }
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--child-client") == 0) {
        return run_child_client(argv[2]);
    }

    @autoreleasepool {
        /* 1. NSPortNameServer & NSMachBootstrapServer baseline */
        NSPortNameServer *defNS = [NSPortNameServer systemDefaultPortNameServer];
        NSMachBootstrapServer *mbs = [NSMachBootstrapServer sharedInstance];
        check_int("default_ns_is_mbs", (defNS == mbs) ? 1 : 0);
        require_cond(defNS == mbs,
                     "systemDefaultPortNameServer != NSMachBootstrapServer.sharedInstance");

        BOOL isEdenOS = (access("/System/Library/CoreServices/EdenVersion.plist", F_OK) == 0 ||
                         access("/usr/local/bin/HB-APP-MACVIM-1-connection-probe", F_OK) == 0);

        NSString *unknownName = [NSString stringWithFormat:@"com.eden.unknown.%d", getpid()];
        NSPort *unknownPort = [mbs portForName:unknownName];
        NSPort *unknownEmptyHost = [mbs portForName:unknownName host:@""];
        NSPort *unknownRemote = [mbs portForName:unknownName host:@"remote.invalid"];
        BOOL unknownRemove = [mbs removePortForName:unknownName];
        check_int("mbs_unknown_lookup_nil", (unknownPort == nil) ? 1 : 0);
        check_int("mbs_unknown_empty_host_nil", (unknownEmptyHost == nil) ? 1 : 0);
        check_int("mbs_remote_host_nil", (unknownRemote == nil) ? 1 : 0);
        check_int("mbs_unknown_remove_no", (unknownRemove == NO) ? 1 : 0);
        require_cond(unknownPort == nil, "unknown portForName should be nil");
        require_cond(unknownEmptyHost == nil, "unknown portForName:host:@\"\" should be nil");
        require_cond(unknownRemote == nil, "remote host should be nil");
        require_cond(unknownRemove == NO, "removePortForName should return NO");

        /* On macOS, servicePortWithName: checks in or creates & registers a new NSMachPort
         * (unless blocked by Apple sandbox); use a distinct name so unknownName stays unknown. */
        NSString *mbsSvcName = [NSString stringWithFormat:@"com.eden.mbs.svc.%d", getpid()];
        NSPort *mbsSvcPort = [mbs servicePortWithName:mbsSvcName];
        NSPort *mbsSvcLookup = [mbs portForName:mbsSvcName];
        NSPort *mbsSvcEmptyHost = [mbs portForName:mbsSvcName host:@""];
        NSPort *mbsSvcRemote = [mbs portForName:mbsSvcName host:@"remote.invalid"];
        BOOL mbsSvcRemove = [mbs removePortForName:mbsSvcName];
        if (isEdenOS) {
            printf("FREEDOM mbs_service_port_created: EdenOS allows servicePortWithName without "
                   "Apple sandbox denial\n");
            printf("FREEDOM mbs_service_port_lookup: EdenOS allows portForName lookup of "
                   "servicePortWithName port without Apple sandbox denial\n");
            printf("FREEDOM mbs_service_port_empty_host: EdenOS allows empty-host portForName "
                   "lookup without Apple sandbox denial\n");
            require_cond(mbsSvcPort != nil, "EdenOS servicePortWithName: returned nil");
            require_cond(mbsSvcLookup != nil, "EdenOS portForName: for service port returned nil");
            require_cond(mbsSvcEmptyHost != nil,
                         "EdenOS portForName:host:@\"\" for service port returned nil");
        }
        check_int("mbs_service_port_created", (mbsSvcPort != nil) ? 1 : 0);
        check_int("mbs_service_port_lookup", (mbsSvcLookup != nil) ? 1 : 0);
        check_int("mbs_service_port_empty_host", (mbsSvcEmptyHost != nil) ? 1 : 0);
        check_int("mbs_service_port_remote_nil", (mbsSvcRemote == nil) ? 1 : 0);
        check_int("mbs_service_port_remove_no", (mbsSvcRemove == NO) ? 1 : 0);
        require_cond(mbsSvcRemote == nil, "remote host lookup for service port should be nil");
        require_cond(mbsSvcRemove == NO, "NSMachBootstrapServer removePortForName should be NO");
        [mbsSvcPort invalidate];

        /* 2. NSMachPort + NSPortMessage direct send/receive */
        NSMachPort *mp = (NSMachPort *)[NSPort port];
        check_int("machport_valid", ([mp isValid] && [mp machPort] != 0) ? 1 : 0);
        require_cond([mp isValid] && [mp machPort] != 0, "NSMachPort invalid");

        PortEchoDelegate *portDel = [[PortEchoDelegate alloc] init];
        [mp setDelegate:portDel];
        [mp scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];

        NSData *payload = [@"mach-ping" dataUsingEncoding:NSUTF8StringEncoding];
        NSPortMessage *pmsg =
            [[NSPortMessage alloc] initWithSendPort:mp
                                        receivePort:nil
                                         components:[NSArray arrayWithObject:payload]];
        [pmsg setMsgid:77];
        BOOL sent = [pmsg sendBeforeDate:[NSDate dateWithTimeIntervalSinceNow:2.0]];
        NSDate *pLimit = [NSDate dateWithTimeIntervalSinceNow:1.0];
        while (portDel->_received == 0 && [pLimit timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        check_int("machport_msg_sent", sent ? 1 : 0);
        check_int("machport_msg_recv", portDel->_received);
        check_int("machport_msg_id", (long long)portDel->_lastMsgid);
        check_str("machport_msg_text",
                  portDel->_lastText ? [portDel->_lastText UTF8String] : "(nil)");
        require_cond(sent && portDel->_received == 1 && portDel->_lastMsgid == 77,
                     "NSMachPort message failed");
        [mp removeFromRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [mp invalidate];
        check_int("machport_invalidated", [mp isValid] ? 0 : 1);

        /* 3. NSConnection properties, requestModes, timeouts, invalidate notification */
        NSPort *propPort = [NSPort port];
        NSConnection *propConn = [[NSConnection alloc] initWithReceivePort:propPort sendPort:nil];
        DeathObserver *deathObs = [[DeathObserver alloc] init];
        [[NSNotificationCenter defaultCenter] addObserver:deathObs
                                                 selector:@selector(onDie:)
                                                     name:NSConnectionDidDieNotification
                                                   object:propConn];
        check_int("conn_init_valid", [propConn isValid] ? 1 : 0);
        check_int("conn_default_modes_cnt", (long long)[[propConn requestModes] count]);
        [propConn addRequestMode:@"CustomTestMode"];
        check_int("conn_add_mode_cnt", (long long)[[propConn requestModes] count]);
        [propConn removeRequestMode:@"CustomTestMode"];
        check_int("conn_rem_mode_cnt", (long long)[[propConn requestModes] count]);
        [propConn setRequestTimeout:12.5];
        [propConn setReplyTimeout:7.5];
        check_int("conn_req_timeout_x10", (long long)([propConn requestTimeout] * 10.0));
        check_int("conn_rep_timeout_x10", (long long)([propConn replyTimeout] * 10.0));
        [propConn invalidate];
        check_int("conn_after_inv_valid", [propConn isValid] ? 1 : 0);
        check_int("conn_die_notif_count", deathObs->_diedCount);
        require_cond(![propConn isValid] && deathObs->_diedCount == 1,
                     "NSConnection invalidate/notification failed");
        [[NSNotificationCenter defaultCenter] removeObserver:deathObs];

        /* 4. Cross-thread NSConnection + NSProtocolChecker + NSDistantObject full DO RPCs */
        NSPort *srvPort = [NSPort port];
        NSPort *cliPort = [NSPort port];
        TestAppObj *appObj = [[TestAppObj alloc] init];
        NSMutableDictionary *srvCtx =
            [NSMutableDictionary dictionaryWithObjectsAndKeys:srvPort, @"port", @NO, @"stop", nil];
        [NSThread detachNewThreadSelector:@selector(runServerLoop:)
                                 toTarget:appObj
                               withObject:srvCtx];
        [NSThread sleepForTimeInterval:0.05];

        NSConnection *cliConn = [[NSConnection alloc] initWithReceivePort:cliPort sendPort:srvPort];
        [cliConn setRequestTimeout:5.0];
        [cliConn setReplyTimeout:5.0];
        NSDistantObject *rootProxy = [cliConn rootProxy];
        check_int("xthread_root_proxy_ok", (rootProxy != nil && [rootProxy isProxy]) ? 1 : 0);
        require_cond(rootProxy != nil && [rootProxy isProxy], "cross-thread rootProxy nil");

        [rootProxy setProtocolForProxy:@protocol(TestAppProto)];
        check_int("xthread_proxy_conn_match", ([rootProxy connectionForProxy] == cliConn) ? 1 : 0);

        NSString *echoed = [(id<TestAppProto>)rootProxy echoString:@"macvim-gui"];
        check_str("xthread_echo", echoed ? [echoed UTF8String] : "(nil)");
        require_cond([echoed isEqualToString:@"echo:macvim-gui"], "cross-thread echo mismatch");

        NSArray *rt = [(id<TestAppProto>)rootProxy roundtripArray:@[ @"a", @"b" ]];
        check_int("xthread_array_count", (long long)[rt count]);
        check_str("xthread_array_last", [rt count] > 0 ? [[rt lastObject] UTF8String] : "(nil)");
        require_cond([rt count] == 3 && [[rt lastObject] isEqualToString:@"server-tag"],
                     "roundtripArray mismatch");

        /* Bidirectional byref proxy (client passes TestBackendObj to server; server calls back) */
        TestBackendObj *backend = [[TestBackendObj alloc] init];
        uint64_t ident = [(id<TestAppProto>)rootProxy connectBackend:backend pid:1234];
        check_int("xthread_connect_ident", (long long)(ident & 0xffffffffULL));
        check_int("xthread_connect_hi", (long long)(ident >> 32));
        require_cond(ident == (0x100000000ULL | 1234ULL), "connectBackend return value mismatch");

        NSDate *ackLimit = [NSDate dateWithTimeIntervalSinceNow:1.0];
        while (backend->_ackCount == 0 && [ackLimit timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        check_int("xthread_callback_ack", backend->_ackCount);
        require_cond(backend->_ackCount == 1, "byref acknowledgeConnection callback failed");

        /* Test out-parameter & byref int* RPCs directly through peer proxy */
        if (appObj->_connectedBackend != nil) {
            NSString *errStr = nil;
            NSString *evalRes = [appObj->_connectedBackend evaluateExpr:@"1+1" errorString:&errStr];
            check_str("xthread_eval_ok", evalRes ? [evalRes UTF8String] : "(nil)");
            check_str("xthread_eval_err", errStr ? [errStr UTF8String] : "(nil)");
            require_cond([evalRes isEqualToString:@"val:1+1"] && [errStr isEqualToString:@"ok"],
                         "evaluateExpr failed");

            int outR = 0, outC = 0;
            BOOL qok = [appObj->_connectedBackend queryPos:3 col:5 outRow:&outR outCol:&outC];
            check_int("xthread_query_ok", qok ? 1 : 0);
            check_int("xthread_query_row", outR);
            check_int("xthread_query_col", outC);
            require_cond(qok && outR == 13 && outC == 25, "queryPos out-params failed");
        } else {
            require_cond(0, "server did not receive connectedBackend proxy");
        }

        /* Remote NSException propagation over DO + connection remains usable afterward */
        NSString *caughtName = nil;
        NSString *caughtReason = nil;
        @try {
            (void)[(id<TestAppProto>)rootProxy throwRemoteException:@"do-remote-boom"];
        } @catch (NSException *ex) {
            caughtName = [ex name];
            caughtReason = [ex reason];
        }
        check_str("xthread_remote_exc_name", caughtName ? [caughtName UTF8String] : "(nil)");
        BOOL hasReason = (caughtReason != nil &&
                          [caughtReason rangeOfString:@"do-remote-boom"].location != NSNotFound);
        check_int("xthread_remote_exc_has_reason", hasReason ? 1 : 0);
        require_cond([caughtName isEqualToString:NSInvalidArgumentException] && hasReason,
                     "remote NSException propagation mismatch");

        NSString *afterExc = [(id<TestAppProto>)rootProxy echoString:@"post-exc"];
        check_str("xthread_post_exc_echo", afterExc ? [afterExc UTF8String] : "(nil)");
        require_cond([afterExc isEqualToString:@"echo:post-exc"],
                     "NSConnection unusable after remote exception");

        [cliConn invalidate];
        [srvCtx setObject:@YES forKey:@"stop"];
        [NSThread sleepForTimeInterval:0.05];

        /* 5. NSMachBootstrapServer registerPort + NSConnection registerName + cross-process DO.
         * Note: Sandboxed host macOS denies bootstrap_register (mach-register), while EdenOS
         * (no lockdown) allows MacVim <-> Vim bootstrap registration. */
        NSString *regName = [NSString stringWithFormat:@"com.eden.macvimtest.%d", getpid()];
        NSPort *regPort = [NSPort port];
        NSConnection *regConn = [[NSConnection alloc] initWithReceivePort:regPort sendPort:nil];
        TestAppObj *xprocApp = [[TestAppObj alloc] init];
        NSProtocolChecker *xprocChecker =
            [NSProtocolChecker protocolCheckerWithTarget:xprocApp protocol:@protocol(TestAppProto)];
        [regConn setRootObject:xprocChecker];
        BOOL regOK = [regConn registerName:regName];

        BOOL svcOK = NO;
        NSString *svcName = [NSString stringWithFormat:@"com.eden.macvimsvc.%d", getpid()];
        NSConnection *svcConn = [NSConnection serviceConnectionWithName:svcName
                                                             rootObject:xprocChecker];
        if (svcConn != nil) {
            svcOK = YES;
            [svcConn invalidate];
        }

        int xprocOK = 0;
        if (regOK) {
            /* Spawn child process to connect via connectionWithRegisteredName:host: */
            char *const childArgs[] = {argv[0], (char *)"--child-client",
                                       (char *)[regName UTF8String], NULL};
            pid_t cpid = 0;
            int spErr = posix_spawn(&cpid, argv[0], NULL, NULL, childArgs, environ);
            if (spErr == 0) {
                NSDate *xEnd = [NSDate dateWithTimeIntervalSinceNow:5.0];
                int status = 0;
                pid_t w = 0;
                while ([xEnd timeIntervalSinceNow] > 0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
                    w = waitpid(cpid, &status, WNOHANG);
                    if (w == cpid)
                        break;
                }
                if (w == 0) {
                    kill(cpid, SIGKILL);
                    waitpid(cpid, &status, 0);
                } else if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                    xprocOK = 1;
                }
            }
        }
        [regConn invalidate];

        /* On EdenOS (no Apple sandbox), bootstrap registration and cross-process DO must succeed. */
        if (isEdenOS) {
            printf("FREEDOM conn_register_name: EdenOS allows Mach bootstrap_register without "
                   "Apple sandbox denial\n");
            printf("FREEDOM conn_service_name: EdenOS allows serviceConnectionWithName without "
                   "Apple sandbox denial\n");
            printf("FREEDOM xproc_do_handshake: EdenOS allows cross-process Mach bootstrap DO "
                   "(MacVim <-> Vim)\n");
            require_cond(regOK, "EdenOS NSConnection registerName: failed");
            require_cond(svcOK, "EdenOS NSConnection serviceConnectionWithName: failed");
            require_cond(xprocOK == 1, "EdenOS cross-process NSConnection DO handshake failed");
        }
        check_int("conn_register_name", regOK ? 1 : 0);
        check_int("conn_service_name", svcOK ? 1 : 0);
        check_int("xproc_do_handshake", xprocOK);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-MACVIM-1-CONNECTION-PROBE-DONE\n");
        fflush(stdout);
        return g_fails ? 1 : 0;
    }
}
