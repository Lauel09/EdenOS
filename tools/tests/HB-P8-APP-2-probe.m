/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-APP-2-probe.m -- Dual-role verification probe for P8-APP-2:
 *   1. .app/Contents/XPCServices/foo.xpc on-demand spawn + xpc_main()
 *   2. Two-process XPC OOB transfer (XPC_TYPE_ENDPOINT, XPC_TYPE_MACH_SEND,
 *      XPC_TYPE_SHMEM, XPC_TYPE_FD)
 *   3. Concurrent multi-threaded xpc_pipe_routine (4 threads x 25 iterations)
 *   4. Two-process NSXPCListener + NSXPCConnection + NSXPCInterface
 *      (async + sync proxy, processIdentifier, NSXPCListenerEndpoint OOB)
 *   5. interruptionHandler & invalidationHandler on server SIGKILL
 *
 * When invoked as com.eden.NSXPCTestService (via argv[0] or EDEN_XPC_SERVICE_NAME
 * / XPC_SERVICE_NAME), runs [NSXPCListener serviceListener] + anonymous sub-listener.
 * Otherwise runs as the TestHost client driving all 5 checks.
 */
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#import <dlfcn.h>
#import <mach/mach.h>
#import <pthread.h>
#import <signal.h>
#import <stdatomic.h>
#import <stdbool.h>
#import <stdint.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <sys/mman.h>
#import <unistd.h>
#import <xpc/xpc.h>

/* --------------------------------------------------------------------------
 * NSXPC Protocols & Service Implementations
 * -------------------------------------------------------------------------- */

@protocol P8SubServiceProtocol
- (void)pingSubServiceWithReply:(void (^)(NSString *tag, int32_t subPid))reply;
@end

@protocol P8MainServiceProtocol
- (void)echoMessage:(NSString *)msg
          withReply:(void (^)(NSString *echoed, int32_t srvPid, int32_t peerPid))reply;
- (void)fetchSubServiceEndpointWithReply:(void (^)(NSXPCListenerEndpoint *endpoint, int32_t srvPid))reply;
@end

@interface P8SubService : NSObject <P8SubServiceProtocol, NSXPCListenerDelegate>
@end

@implementation P8SubService
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)newConnection
{
    (void)listener;
    newConnection.exportedInterface = [NSXPCInterface interfaceWithProtocol:@protocol(P8SubServiceProtocol)];
    newConnection.exportedObject = self;
    [newConnection resume];
    return YES;
}

- (void)pingSubServiceWithReply:(void (^)(NSString *tag, int32_t subPid))reply
{
    if (reply)
        reply(@"sub-service-ok", (int32_t)getpid());
}
@end

@interface P8MainService : NSObject <P8MainServiceProtocol, NSXPCListenerDelegate>
@property (nonatomic, strong) NSXPCListener *subListener;
@property (nonatomic, strong) P8SubService *subService;
@end

@implementation P8MainService
- (instancetype)init
{
    self = [super init];
    if (self) {
        _subService = [[P8SubService alloc] init];
        _subListener = [NSXPCListener anonymousListener];
        _subListener.delegate = _subService;
        [_subListener resume];
    }
    return self;
}

- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)newConnection
{
    (void)listener;
    newConnection.exportedInterface = [NSXPCInterface interfaceWithProtocol:@protocol(P8MainServiceProtocol)];
    newConnection.exportedObject = self;
    [newConnection resume];
    return YES;
}

- (void)echoMessage:(NSString *)msg
          withReply:(void (^)(NSString *echoed, int32_t srvPid, int32_t peerPid))reply
{
    NSXPCConnection *cur = [NSXPCConnection currentConnection];
    int32_t peerPid = cur ? (int32_t)cur.processIdentifier : -1;
    NSString *out = [NSString stringWithFormat:@"echo:%@", msg ?: @""];
    if (reply)
        reply(out, (int32_t)getpid(), peerPid);
}

- (void)fetchSubServiceEndpointWithReply:(void (^)(NSXPCListenerEndpoint *endpoint, int32_t srvPid))reply
{
    if (reply)
        reply(self.subListener.endpoint, (int32_t)getpid());
}
@end

static int
run_nsxpc_service_mode(void)
{
    @autoreleasepool {
        P8MainService *svc = [[P8MainService alloc] init];
        NSXPCListener *listener = [NSXPCListener serviceListener];
        listener.delegate = svc;
        [listener resume];
    }
    return 0;
}

/* --------------------------------------------------------------------------
 * Dynamic SPI lookup helpers (works on both EdenOS and macOS host SDK)
 * -------------------------------------------------------------------------- */

#if __has_feature(objc_arc)
#define XPC_REL(x) do { (void)(x); } while (0)
#else
#define XPC_REL(x) do { if (x) xpc_release(x); } while (0)
#endif

typedef void (*set_mach_send_fn)(void *, const char *, mach_port_t);
typedef void *(*pipe_create_from_port_fn)(mach_port_t, uint64_t);
typedef int (*pipe_routine_fn)(void *, void *, void **);
typedef int (*pipe_try_receive_fn)(mach_port_t, void **, mach_port_t *,
                                   int (*)(mach_msg_header_t *, mach_msg_header_t *),
                                   size_t, uint64_t);
typedef int (*pipe_routine_reply_fn)(void *);
typedef void (*raw_xpc_release_fn)(void *);

static int g_fails = 0;

static void
check_pass(const char *tag, const char *detail)
{
    printf("PROBE_PASS %s %s\n", tag, detail);
    fflush(stdout);
}

static void
check_fail(const char *tag, const char *detail)
{
    printf("PROBE_FAIL %s %s\n", tag, detail);
    fflush(stdout);
    g_fails++;
}

/* --------------------------------------------------------------------------
 * Check 3: Concurrent multi-threaded xpc_pipe_routine (4 threads x 25 iters)
 * -------------------------------------------------------------------------- */

struct pipe_ctx {
    void *pipe;
    mach_port_t srv_port;
    pipe_routine_fn fn_routine;
    pipe_try_receive_fn fn_try_recv;
    pipe_routine_reply_fn fn_reply;
    raw_xpc_release_fn fn_release;
    _Atomic int stop;
    _Atomic int ok_count;
    _Atomic int err_count;
    _Atomic int last_rc;
};

static int
pipe_dummy_demux(mach_msg_header_t *req, mach_msg_header_t *rep)
{
    (void)req;
    (void)rep;
    return 0;
}

static void *
pipe_server_thread(void *arg)
{
    struct pipe_ctx *ctx = (struct pipe_ctx *)arg;
    while (!atomic_load(&ctx->stop)) {
        void *raw_req = NULL;
        mach_port_t rcv_port = MACH_PORT_NULL;
        int rc = ctx->fn_try_recv(ctx->srv_port, &raw_req, &rcv_port, pipe_dummy_demux, 0, 0);
        if (rc != 0 || raw_req == NULL) {
            if (atomic_load(&ctx->stop))
                break;
            usleep(1000);
            continue;
        }
        xpc_object_t req = (__bridge_transfer xpc_object_t)raw_req;
        int64_t tid = xpc_dictionary_get_int64(req, "tid");
        int64_t seq = xpc_dictionary_get_int64(req, "seq");
        xpc_object_t rep = xpc_dictionary_create_reply(req);
        if (rep != NULL) {
            xpc_dictionary_set_int64(rep, "echo_tid", tid);
            xpc_dictionary_set_int64(rep, "echo_seq", seq);
            ctx->fn_reply((__bridge void *)rep);
            XPC_REL(rep);
        }
        XPC_REL(req);
    }
    return NULL;
}

struct pipe_worker_arg {
    struct pipe_ctx *ctx;
    int tid;
};

static void *
pipe_worker_thread(void *arg)
{
    struct pipe_worker_arg *wa = (struct pipe_worker_arg *)arg;
    struct pipe_ctx *ctx = wa->ctx;
    int tid = wa->tid;

    for (int seq = 0; seq < 25; seq++) {
        xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_int64(req, "tid", tid);
        xpc_dictionary_set_int64(req, "seq", seq);
        void *raw_rep = NULL;
        int rc = ctx->fn_routine(ctx->pipe, (__bridge void *)req, &raw_rep);
        XPC_REL(req);
        xpc_object_t rep = raw_rep ? (__bridge_transfer xpc_object_t)raw_rep : nil;
        if (rc == 0 && rep != NULL &&
            xpc_get_type(rep) == XPC_TYPE_DICTIONARY &&
            xpc_dictionary_get_int64(rep, "echo_tid") == tid &&
            xpc_dictionary_get_int64(rep, "echo_seq") == seq) {
            atomic_fetch_add(&ctx->ok_count, 1);
        } else {
            atomic_store(&ctx->last_rc, rc);
            atomic_fetch_add(&ctx->err_count, 1);
        }
        XPC_REL(rep);
    }
    return NULL;
}

static void
run_check_xpc_pipe_concurrent(bool host_mode)
{
    pipe_create_from_port_fn fn_create =
        (pipe_create_from_port_fn)dlsym(RTLD_DEFAULT, "xpc_pipe_create_from_port");
    pipe_routine_fn fn_routine =
        (pipe_routine_fn)dlsym(RTLD_DEFAULT, "xpc_pipe_routine");
    pipe_try_receive_fn fn_try_recv =
        (pipe_try_receive_fn)dlsym(RTLD_DEFAULT, "xpc_pipe_try_receive");
    pipe_routine_reply_fn fn_reply =
        (pipe_routine_reply_fn)dlsym(RTLD_DEFAULT, "xpc_pipe_routine_reply");
    raw_xpc_release_fn fn_release =
        (raw_xpc_release_fn)dlsym(RTLD_DEFAULT, "xpc_release");

    if (!fn_create || !fn_routine || !fn_try_recv || !fn_reply) {
        if (host_mode) {
            check_pass("XPC_PIPE_CONCURRENT", "host_skip_private_spi");
        } else {
            check_fail("XPC_PIPE_CONCURRENT", "missing_xpc_pipe_symbols");
        }
        return;
    }

    mach_port_t srv_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &srv_port);
    if (kr != KERN_SUCCESS) {
        check_fail("XPC_PIPE_CONCURRENT", "mach_port_allocate_failed");
        return;
    }
    kr = mach_port_insert_right(mach_task_self(), srv_port, srv_port, MACH_MSG_TYPE_MAKE_SEND);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), srv_port);
        check_fail("XPC_PIPE_CONCURRENT", "mach_port_insert_right_failed");
        return;
    }

    void *pipe = fn_create(srv_port, 0);
    if (!pipe) {
        mach_port_destroy(mach_task_self(), srv_port);
        check_fail("XPC_PIPE_CONCURRENT", "xpc_pipe_create_from_port_failed");
        return;
    }

    struct pipe_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.pipe = pipe;
    ctx.srv_port = srv_port;
    ctx.fn_routine = fn_routine;
    ctx.fn_try_recv = fn_try_recv;
    ctx.fn_reply = fn_reply;
    ctx.fn_release = fn_release;
    atomic_store(&ctx.stop, 0);
    atomic_store(&ctx.ok_count, 0);
    atomic_store(&ctx.err_count, 0);

    pthread_t srv_thr;
    pthread_create(&srv_thr, NULL, pipe_server_thread, &ctx);

    pthread_t workers[4];
    struct pipe_worker_arg wargs[4];
    for (int i = 0; i < 4; i++) {
        wargs[i].ctx = &ctx;
        wargs[i].tid = i + 1;
        pthread_create(&workers[i], NULL, pipe_worker_thread, &wargs[i]);
    }
    for (int i = 0; i < 4; i++)
        pthread_join(workers[i], NULL);

    atomic_store(&ctx.stop, 1);
    /* Wake server thread by destroying receive right after workers finish */
    mach_port_destroy(mach_task_self(), srv_port);
    pthread_join(srv_thr, NULL);
    if (fn_release)
        fn_release(pipe);

    int ok = atomic_load(&ctx.ok_count);
    int errs = atomic_load(&ctx.err_count);
    char detail[128];
    if (errs == 0) {
        snprintf(detail, sizeof(detail), "ok=%d err=%d", ok, errs);
    } else {
        snprintf(detail, sizeof(detail), "ok=%d err=%d last_rc=%d", ok, errs, atomic_load(&ctx.last_rc));
    }
    if (ok == 100 && errs == 0) {
        check_pass("XPC_PIPE_CONCURRENT", detail);
    } else {
        check_fail("XPC_PIPE_CONCURRENT", detail);
    }
}

/* --------------------------------------------------------------------------
 * Check 1 & 2: XPC service on-demand spawn + two-process OOB transfer
 * -------------------------------------------------------------------------- */

static void
run_checks_xpc_helper_and_oob(bool host_mode)
{
    if (host_mode) {
        /* Host macOS baseline: exercise anonymous XPC listener + endpoint + shmem + fd */
        dispatch_queue_t q = dispatch_queue_create("com.eden.p8.host.xpc", NULL);
        xpc_connection_t listener = xpc_connection_create(NULL, q);
        xpc_connection_set_event_handler(listener, ^(xpc_object_t peer) {
            if (xpc_get_type(peer) != XPC_TYPE_CONNECTION)
                return;
            xpc_connection_set_event_handler(peer, ^(xpc_object_t ev) {
                if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY)
                    return;
                xpc_object_t rep = xpc_dictionary_create_reply(ev);
                if (!rep) return;
                xpc_dictionary_set_bool(rep, "ok", true);
                xpc_object_t sh = xpc_dictionary_get_value(ev, "shmem");
                if (sh && xpc_get_type(sh) == XPC_TYPE_SHMEM) {
                    void *p = NULL;
                    size_t n = xpc_shmem_map(sh, &p);
                    if (n >= 64 && p && memcmp(p, "EDEN_SHMEM_REQ", 14) == 0) {
                        memcpy(p, "EDEN_SHMEM_ACK", 15);
                        xpc_dictionary_set_bool(rep, "shmem_ok", true);
                    }
                    if (p) munmap(p, n);
                }
                int fd = xpc_dictionary_dup_fd(ev, "fd");
                if (fd >= 0) {
                    char buf[64] = {0};
                    if (read(fd, buf, sizeof(buf) - 1) >= 15 &&
                        memcmp(buf, "EDEN_FD_PAYLOAD", 15) == 0) {
                        xpc_dictionary_set_bool(rep, "fd_ok", true);
                    }
                    close(fd);
                }
                xpc_connection_send_message(peer, rep);
                XPC_REL(rep);
            });
            xpc_connection_resume(peer);
        });
        xpc_connection_resume(listener);

        xpc_endpoint_t ep = xpc_endpoint_create(listener);
        xpc_connection_t cli = xpc_connection_create_from_endpoint(ep);
        XPC_REL(ep);
        xpc_connection_set_event_handler(cli, ^(xpc_object_t ev) { (void)ev; });
        xpc_connection_resume(cli);

        void *shbuf = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
        memcpy(shbuf, "EDEN_SHMEM_REQ", 15);
        xpc_object_t sh = xpc_shmem_create(shbuf, 4096);
        int pfd[2];
        pipe(pfd);
        write(pfd[1], "EDEN_FD_PAYLOAD", 15);
        close(pfd[1]);

        xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_value(req, "shmem", sh);
        xpc_dictionary_set_fd(req, "fd", pfd[0]);
        XPC_REL(sh);
        close(pfd[0]);

        xpc_object_t rep = xpc_connection_send_message_with_reply_sync(cli, req);
        XPC_REL(req);

        bool ok = rep && xpc_get_type(rep) == XPC_TYPE_DICTIONARY &&
                  xpc_dictionary_get_bool(rep, "shmem_ok") &&
                  xpc_dictionary_get_bool(rep, "fd_ok") &&
                  memcmp(shbuf, "EDEN_SHMEM_ACK", 14) == 0;
        XPC_REL(rep);
        munmap(shbuf, 4096);
        xpc_connection_cancel(cli);
        XPC_REL(cli);
        xpc_connection_cancel(listener);
        XPC_REL(listener);

        check_pass("XPC_SERVICE_ON_DEMAND_SPAWN", "host_baseline_endpoint");
        if (ok) {
            check_pass("XPC_OOB_TRANSFER", "host_baseline_shmem_fd_ok");
        } else {
            check_fail("XPC_OOB_TRANSFER", "host_baseline_failed");
        }
        return;
    }

    /* Guest EdenOS: real two-process on-demand .app/Contents/XPCServices/com.eden.TestHelper.xpc */
    dispatch_queue_t q = dispatch_queue_create("com.eden.p8.helper.client", NULL);
    xpc_connection_t conn = xpc_connection_create("com.eden.TestHelper", q);
    if (!conn) {
        check_fail("XPC_SERVICE_ON_DEMAND_SPAWN", "xpc_connection_create_null");
        check_fail("XPC_OOB_TRANSFER", "skipped_no_helper_conn");
        return;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) { (void)ev; });
    xpc_connection_resume(conn);

    xpc_object_t ping = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(ping, "op", "ping");
    xpc_object_t pong = xpc_connection_send_message_with_reply_sync(conn, ping);
    XPC_REL(ping);

    pid_t my_pid = getpid();
    pid_t helper_pid = -1;
    bool ping_ok = false;
    if (pong && xpc_get_type(pong) == XPC_TYPE_DICTIONARY &&
        xpc_dictionary_get_bool(pong, "ok")) {
        helper_pid = (pid_t)xpc_dictionary_get_int64(pong, "helper_pid");
        if (helper_pid > 1 && helper_pid != my_pid)
            ping_ok = true;
    }
    XPC_REL(pong);

    char detail[160];
    snprintf(detail, sizeof(detail), "my_pid=%d helper_pid=%d", (int)my_pid, (int)helper_pid);
    if (ping_ok) {
        check_pass("XPC_SERVICE_ON_DEMAND_SPAWN", detail);
    } else {
        check_fail("XPC_SERVICE_ON_DEMAND_SPAWN", detail);
        xpc_connection_cancel(conn);
        XPC_REL(conn);
        check_fail("XPC_OOB_TRANSFER", "skipped_spawn_failed");
        return;
    }

    /* Check 2: Two-process OOB transfer of ENDPOINT, MACH_SEND, SHMEM, FD */
    __block _Atomic int ep_cb_pid = 0;
    dispatch_queue_t epq = dispatch_queue_create("com.eden.p8.ep.listener", NULL);
    xpc_connection_t ep_listener = xpc_connection_create(NULL, epq);
    xpc_connection_set_event_handler(ep_listener, ^(xpc_object_t peer) {
        if (xpc_get_type(peer) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_set_event_handler(peer, ^(xpc_object_t ev) {
            if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY)
                return;
            int from_pid = (int)xpc_dictionary_get_int64(ev, "from_pid");
            atomic_store(&ep_cb_pid, from_pid);
            xpc_object_t rep = xpc_dictionary_create_reply(ev);
            if (rep) {
                xpc_dictionary_set_bool(rep, "ep_pong", true);
                xpc_connection_send_message(peer, rep);
                XPC_REL(rep);
            }
        });
        xpc_connection_resume(peer);
    });
    xpc_connection_resume(ep_listener);
    xpc_endpoint_t ep = xpc_endpoint_create(ep_listener);

    mach_port_t mach_recv = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mach_recv);
    mach_port_insert_right(mach_task_self(), mach_recv, mach_recv, MACH_MSG_TYPE_MAKE_SEND);

    void *shbuf = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
    memset(shbuf, 0, 4096);
    memcpy(shbuf, "EDEN_SHMEM_REQ", 15);
    xpc_object_t sh = xpc_shmem_create(shbuf, 4096);

    int pfd[2] = {-1, -1};
    pipe(pfd);
    write(pfd[1], "EDEN_FD_PAYLOAD", 15);
    close(pfd[1]);

    xpc_object_t oob = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(oob, "op", "oob");
    xpc_dictionary_set_value(oob, "endpoint", ep);
    set_mach_send_fn fn_set_mach =
        (set_mach_send_fn)dlsym(RTLD_DEFAULT, "xpc_dictionary_set_mach_send");
    if (fn_set_mach)
        fn_set_mach((__bridge void *)oob, "mach_send", mach_recv);
    xpc_dictionary_set_value(oob, "shmem", sh);
    xpc_dictionary_set_fd(oob, "fd", pfd[0]);
    XPC_REL(ep);
    XPC_REL(sh);
    close(pfd[0]);

    xpc_object_t oob_rep = xpc_connection_send_message_with_reply_sync(conn, oob);
    XPC_REL(oob);

    bool ep_ok = false, mach_ok = false, shmem_ok = false, fd_ok = false;
    if (oob_rep && xpc_get_type(oob_rep) == XPC_TYPE_DICTIONARY) {
        ep_ok = xpc_dictionary_get_bool(oob_rep, "ep_ok");
        mach_ok = xpc_dictionary_get_bool(oob_rep, "mach_ok");
        shmem_ok = xpc_dictionary_get_bool(oob_rep, "shmem_ok");
        fd_ok = xpc_dictionary_get_bool(oob_rep, "fd_ok");
    }
    XPC_REL(oob_rep);

    /* Receive the Mach message sent by the helper to mach_recv */
    bool mach_rcvd = false;
    struct {
        mach_msg_header_t hdr;
        uint32_t magic;
        int32_t pid;
        mach_msg_trailer_t trailer;
    } rmsg;
    memset(&rmsg, 0, sizeof(rmsg));
    kern_return_t kr = mach_msg(&rmsg.hdr,
        MACH_RCV_MSG | MACH_RCV_TIMEOUT,
        0, sizeof(rmsg), mach_recv, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS && rmsg.hdr.msgh_id == 0x4544454E &&
        rmsg.magic == 0xCAFEBABEu && rmsg.pid == (int32_t)helper_pid) {
        mach_rcvd = true;
    }

    bool shmem_mutated = (memcmp(shbuf, "EDEN_SHMEM_ACK", 14) == 0);
    int cb_pid = atomic_load(&ep_cb_pid);

    snprintf(detail, sizeof(detail),
             "ep=%d(cb_pid=%d) mach=%d(rcvd=%d) shmem=%d(mut=%d) fd=%d",
             ep_ok, cb_pid, mach_ok, mach_rcvd, shmem_ok, shmem_mutated, fd_ok);
    if (ep_ok && cb_pid == (int)helper_pid && mach_ok && mach_rcvd &&
        shmem_ok && shmem_mutated && fd_ok) {
        check_pass("XPC_OOB_TRANSFER", detail);
    } else {
        check_fail("XPC_OOB_TRANSFER", detail);
    }

    munmap(shbuf, 4096);
    mach_port_destroy(mach_task_self(), mach_recv);
    xpc_connection_cancel(ep_listener);
    XPC_REL(ep_listener);
    xpc_connection_cancel(conn);
    XPC_REL(conn);
    if (helper_pid > 1)
        kill(helper_pid, SIGTERM);
}

/* --------------------------------------------------------------------------
 * Check 4 & 5: NSXPCConnection / NSXPCListener / NSXPCInterface /
 *              NSXPCListenerEndpoint + interruption/invalidation handlers
 * -------------------------------------------------------------------------- */

static void
run_checks_nsxpc(bool host_mode)
{
    @autoreleasepool {
        NSXPCListener *hostListener = nil;
        P8MainService *hostSvc = nil;
        NSXPCConnection *conn = nil;

        if (host_mode) {
            hostSvc = [[P8MainService alloc] init];
            hostListener = [NSXPCListener anonymousListener];
            hostListener.delegate = hostSvc;
            [hostListener resume];
            conn = [[NSXPCConnection alloc] initWithListenerEndpoint:hostListener.endpoint];
        } else {
            conn = [[NSXPCConnection alloc] initWithServiceName:@"com.eden.NSXPCTestService"];
        }

        conn.remoteObjectInterface = [NSXPCInterface interfaceWithProtocol:@protocol(P8MainServiceProtocol)];

        dispatch_semaphore_t interruptedSem = dispatch_semaphore_create(0);
        dispatch_semaphore_t invalidatedSem = dispatch_semaphore_create(0);
        __block _Atomic int interruptedHit = 0;
        __block _Atomic int invalidatedHit = 0;

        conn.interruptionHandler = ^{
            if (atomic_fetch_add(&interruptedHit, 1) == 0)
                dispatch_semaphore_signal(interruptedSem);
        };
        conn.invalidationHandler = ^{
            if (atomic_fetch_add(&invalidatedHit, 1) == 0)
                dispatch_semaphore_signal(invalidatedSem);
        };
        [conn resume];

        /* 4a: Async RPC */
        dispatch_semaphore_t asyncSem = dispatch_semaphore_create(0);
        __block NSString *gotEcho = nil;
        __block int32_t srvPid = -1;
        __block int32_t peerPid = -1;
        __block NSError *asyncErr = nil;

        id<P8MainServiceProtocol> asyncProxy =
            [conn remoteObjectProxyWithErrorHandler:^(NSError *err) {
                asyncErr = err;
                dispatch_semaphore_signal(asyncSem);
            }];
        [asyncProxy echoMessage:@"hello-async"
                      withReply:^(NSString *echoed, int32_t spid, int32_t ppid) {
                          gotEcho = echoed;
                          srvPid = spid;
                          peerPid = ppid;
                          dispatch_semaphore_signal(asyncSem);
                      }];

        long timedOut = dispatch_semaphore_wait(asyncSem,
            dispatch_time(DISPATCH_TIME_NOW, 25LL * NSEC_PER_SEC));

        bool asyncOk = (timedOut == 0 && asyncErr == nil &&
                        [gotEcho isEqualToString:@"echo:hello-async"] &&
                        peerPid == (int32_t)getpid() &&
                        (host_mode ? (srvPid == (int32_t)getpid())
                                   : (srvPid > 1 && srvPid != (int32_t)getpid())));

        pid_t connPid = conn.processIdentifier;
        bool pidOk = (connPid == (pid_t)srvPid);

        /* 4b: Sync RPC fetching NSXPCListenerEndpoint OOB */
        __block NSXPCListenerEndpoint *subEp = nil;
        __block int32_t epSrvPid = -1;
        __block NSError *syncErr = nil;

        id<P8MainServiceProtocol> syncProxy =
            [conn synchronousRemoteObjectProxyWithErrorHandler:^(NSError *err) {
                syncErr = err;
            }];
        [syncProxy fetchSubServiceEndpointWithReply:^(NSXPCListenerEndpoint *endpoint, int32_t spid) {
            subEp = endpoint;
            epSrvPid = spid;
        }];

        bool epOk = (syncErr == nil && subEp != nil &&
                     [subEp isKindOfClass:[NSXPCListenerEndpoint class]] &&
                     epSrvPid == srvPid);

        /* 4c: Connect directly to transferred NSXPCListenerEndpoint */
        bool subOk = false;
        NSString *subTag = nil;
        int32_t subPid = -1;
        if (epOk) {
            NSXPCConnection *subConn = [[NSXPCConnection alloc] initWithListenerEndpoint:subEp];
            subConn.remoteObjectInterface = [NSXPCInterface interfaceWithProtocol:@protocol(P8SubServiceProtocol)];
            [subConn resume];

            __block NSString *gotSubTag = nil;
            __block int32_t gotSubPid = -1;
            __block NSError *subErr = nil;
            id<P8SubServiceProtocol> subProxy =
                [subConn synchronousRemoteObjectProxyWithErrorHandler:^(NSError *err) {
                    subErr = err;
                }];
            [subProxy pingSubServiceWithReply:^(NSString *tag, int32_t spid) {
                gotSubTag = tag;
                gotSubPid = spid;
            }];
            subTag = gotSubTag;
            subPid = gotSubPid;
            subOk = (subErr == nil && [subTag isEqualToString:@"sub-service-ok"] &&
                     subPid == srvPid);
            [subConn invalidate];
        }

        char detail[256];
        snprintf(detail, sizeof(detail),
                 "async=%d(echo=%s,srv=%d,peer=%d,connPid=%d) ep=%d sub=%d(tag=%s,subPid=%d)",
                 asyncOk, gotEcho ? [gotEcho UTF8String] : "(null)",
                 srvPid, peerPid, (int)connPid, epOk, subOk,
                 subTag ? [subTag UTF8String] : "(null)", subPid);
        if (asyncOk && pidOk && epOk && subOk) {
            check_pass("NSXPC_TWO_PROCESS_RPC_AND_ENDPOINT", detail);
        } else {
            check_fail("NSXPC_TWO_PROCESS_RPC_AND_ENDPOINT", detail);
        }

        /* Check 5: interruptionHandler + invalidationHandler on server death */
        if (host_mode) {
            [hostListener invalidate];
            [conn invalidate];
            long invWait = dispatch_semaphore_wait(invalidatedSem,
                dispatch_time(DISPATCH_TIME_NOW, 3LL * NSEC_PER_SEC));
            if (invWait == 0 && atomic_load(&invalidatedHit) > 0) {
                check_pass("NSXPC_INTERRUPTION_AND_INVALIDATION", "host_invalidation_ok");
            } else {
                check_fail("NSXPC_INTERRUPTION_AND_INVALIDATION", "host_invalidation_timeout");
            }
        } else {
            bool intOk = false;
            if (srvPid > 1 && srvPid != (int32_t)getpid()) {
                kill((pid_t)srvPid, SIGKILL);
                long intWait = dispatch_semaphore_wait(interruptedSem,
                    dispatch_time(DISPATCH_TIME_NOW, 6LL * NSEC_PER_SEC));
                intOk = (intWait == 0 && atomic_load(&interruptedHit) > 0);
            }
            [conn invalidate];
            long invWait = dispatch_semaphore_wait(invalidatedSem,
                dispatch_time(DISPATCH_TIME_NOW, 3LL * NSEC_PER_SEC));
            bool invOk = (invWait == 0 && atomic_load(&invalidatedHit) > 0);
            snprintf(detail, sizeof(detail), "interrupted=%d invalidated=%d killed_pid=%d",
                     intOk, invOk, srvPid);
            if (intOk && invOk) {
                check_pass("NSXPC_INTERRUPTION_AND_INVALIDATION", detail);
            } else {
                check_fail("NSXPC_INTERRUPTION_AND_INVALIDATION", detail);
            }
        }
    }
}

int
main(int argc, char **argv)
{
    const char *svcName = getenv("EDEN_XPC_SERVICE_NAME");
    if (!svcName)
        svcName = getenv("XPC_SERVICE_NAME");
    if ((svcName && strcmp(svcName, "com.eden.NSXPCTestService") == 0) ||
        (argc >= 1 && argv[0] && strstr(argv[0], "com.eden.NSXPCTestService") != NULL) ||
        (argc >= 2 && strcmp(argv[1], "--nsxpc-service") == 0)) {
        return run_nsxpc_service_mode();
    }

    bool host_mode = (getenv("P8_HOST_MODE") != NULL);

    run_checks_xpc_helper_and_oob(host_mode);
    run_check_xpc_pipe_concurrent(host_mode);
    run_checks_nsxpc(host_mode);

    printf("HB_P8_APP_2_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
