/* SPDX-License-Identifier: MPL-2.0 */
/* W8 cross-process IOSurface differential probe (CANON Phase 4B).
   Same source on macOS host (system IOSurface) and in ravynOS guest
   (Eden IOSurface framework + IOSurfaceRoot kext). Public SDK API only.
   Modes (exec'd children are fresh processes):
     (none)                    parent orchestration
     idchild <id>              global surface: Lookup(id), read+write pixel
     ngchild <id>              non-global surface: Lookup(id) must fail
     mmchild <svc> <id>        Lookup(id), CreateMachPort, mach_msg-send
                               the port right to the bootstrap service
     bcreator <svc> <wfd> <rfd> creates global surface B, sends its mach
                               port to <svc>, reports id via pipe, blocks
                               for parent go-byte, then _exit(7)
     xpcchild <id>             Lookup(id), XPC object round-trip in-process
   Host-measured Apple facts this pins (macOS host, 2026-12-13):
     create: use=0 inuse=0 seed=0; IncrementUseCount -> use=1 inuse=1;
     write lock seed=1; mach port creation does not change local use;
     non-global Lookup(id) from another process = NULL, global = ok;
     mach port received via mach_msg resolves in the receiver;
     after DecUseCount to 0 with a live mach port, IsInUse stays 1.
   (Fork/exec mach-name inheritance differs host vs XNU and is not used.)
   Prints W8 key=value lines; IOSurfaceIDs are normalized by
   W8-compare.py. */
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#if __has_include(<bootstrap.h>)
#include <bootstrap.h>
#else
extern mach_port_t bootstrap_port;
kern_return_t bootstrap_register(mach_port_t bp, const char *service_name, mach_port_t sp);
kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
#endif
static mach_port_t bootport(void)
{
    mach_port_t bp = MACH_PORT_NULL;
    kern_return_t kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp);
    return kr == KERN_SUCCESS ? bp : bootstrap_port;
}
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define PIX1 0x11223344u
#define PIX2 0xCAFEBABEu
#define PIX3 0x0BADF00Du
#define PIXB 0x5555AAAAu

static void num(CFMutableDictionaryRef d, CFStringRef k, long long v)
{ CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &v); CFDictionarySetValue(d, k, n); CFRelease(n); }

static IOSurfaceRef mk_surf(long long w, long long h, int global)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    num(d, kIOSurfaceWidth, w); num(d, kIOSurfaceHeight, h);
    num(d, kIOSurfaceBytesPerElement, 4); num(d, kIOSurfacePixelFormat, 0x42475241LL);
    if (global) CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef s = IOSurfaceCreate(d); CFRelease(d); return s;
}

static uint32_t *px(IOSurfaceRef s, size_t x, size_t y)
{ unsigned char *b = s ? IOSurfaceGetBaseAddress(s) : NULL; return b ? (uint32_t *)(b + y * IOSurfaceGetBytesPerRow(s) + x * 4) : NULL; }

static int send_port(mach_port_t dest, mach_port_t port)
{
    struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t d[1]; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    msg.h.msgh_remote_port = dest; msg.h.msgh_id = 0x1234;
    msg.b.msgh_descriptor_count = 1;
    msg.d[0].name = port; msg.d[0].disposition = MACH_MSG_TYPE_COPY_SEND; msg.d[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.h.msgh_size = sizeof(msg);
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0, MACH_PORT_NULL, 3000, MACH_PORT_NULL) == KERN_SUCCESS;
}

static int recv_port(mach_port_t rp, mach_port_t *out)
{
    struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t d[1]; char trailer[128]; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_local_port = rp; msg.h.msgh_size = sizeof(msg);
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(msg), rp, 3000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS || msg.b.msgh_descriptor_count != 1) return 0;
    *out = msg.d[0].name; return 1;
}

static int waitrc(pid_t pid)
{ int st = 0; if (waitpid(pid, &st, 0) < 0) return -1; return WIFEXITED(st) ? WEXITSTATUS(st) : -2; }

static pid_t spawn(char *argv0, char *mode, char *a1, char *a2, char *a3)
{
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        if (a3) execvp(argv0, (char *[]){ argv0, mode, a1, a2, a3, NULL });
        else if (a2) execvp(argv0, (char *[]){ argv0, mode, a1, a2, NULL });
        else if (a1) execvp(argv0, (char *[]){ argv0, mode, a1, NULL });
        else execvp(argv0, (char *[]){ argv0, mode, NULL });
        _exit(127);
    }
    return pid;
}

static int idchild(const char *ids, int isglobal)
{
    IOSurfaceID id = (IOSurfaceID)strtoull(ids, NULL, 10);
    IOSurfaceRef s = IOSurfaceLookup(id);
    const char *tag = isglobal ? "W8IDCHILD" : "W8NGCHILD";
    printf("%s lookup=%d sameid=%d SEED=%u USE=%d INUSE=%d\n", tag,
        s ? 1 : 0, s && IOSurfaceGetID(s) == id, s ? IOSurfaceGetSeed(s) : 0u,
        s ? IOSurfaceGetUseCount(s) : -1, s ? (int)IOSurfaceIsInUse(s) : -1);
    fflush(stdout);
    if (!s) return 1;
    uint32_t sd = 0; IOSurfaceLock(s, kIOSurfaceLockReadOnly, &sd);
    uint32_t *p1 = px(s, 10, 5), *p2 = px(s, 0, 0);
    printf("%s pix1=%08x pix2=%08x lockseed=%u\n", tag, p1 ? *p1 : 0u, p2 ? *p2 : 0u, sd);
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);
    IOSurfaceIncrementUseCount(s);
    printf("%s afterinc USE=%d INUSE=%d\n", tag, IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    uint32_t sw = 0; IOSurfaceLock(s, 0, &sw);
    uint32_t *p3 = px(s, 1, 1); if (p3) *p3 = PIX3;
    uint32_t su = 0; IOSurfaceUnlock(s, 0, &su);
    printf("%s write lockseed=%u unlockseed=%u getseed=%u\n", tag, sw, su, IOSurfaceGetSeed(s));
    fflush(stdout);
    _exit(0); /* no DecUseCount/CFRelease: task-death cleanup is under test */
}

static int mmchild(const char *svc, const char *ids, const char *rfd)
{
    mach_port_t sp = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootport(), svc, &sp);
    IOSurfaceRef s = kr == KERN_SUCCESS ? IOSurfaceLookup((IOSurfaceID)strtoull(ids, NULL, 10)) : NULL;
    mach_port_t p2 = s ? IOSurfaceCreateMachPort(s) : MACH_PORT_NULL;
    int sent = (sp != MACH_PORT_NULL && p2 != MACH_PORT_NULL) ? send_port(sp, p2) : 0;
    printf("W8MMCHILD boot=%d lookup=%d portne0=%d sent=%d\n", kr == KERN_SUCCESS, s ? 1 : 0, p2 != MACH_PORT_NULL, sent);
    fflush(stdout);
    char c; ssize_t rd = read(atoi(rfd), &c, 1); (void)rd; /* stay alive while parent looks up */
    _exit(sent ? 0 : 1);
}

static int bcreator(const char *svc, const char *wfd, const char *rfd)
{
    IOSurfaceRef b = mk_surf(32, 32, 1);
    if (!b) { printf("W8BCREATOR create=0\n"); fflush(stdout); return 1; }
    uint32_t sd = 0; IOSurfaceLock(b, 0, &sd);
    uint32_t *p = px(b, 2, 2); if (p) *p = PIXB;
    IOSurfaceUnlock(b, 0, NULL);
    IOSurfaceIncrementUseCount(b);
    mach_port_t sp = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootport(), svc, &sp);
    mach_port_t bp = IOSurfaceCreateMachPort(b);
    int sent = (sp != MACH_PORT_NULL && bp != MACH_PORT_NULL) ? send_port(sp, bp) : 0;
    uint64_t id = IOSurfaceGetID(b);
    ssize_t wr = write(atoi(wfd), &id, sizeof(id)); (void)wr;
    printf("W8BCREATOR boot=%d sent=%d USE=%d INUSE=%d seed=%u\n", kr == KERN_SUCCESS, sent,
        IOSurfaceGetUseCount(b), (int)IOSurfaceIsInUse(b), IOSurfaceGetSeed(b));
    fflush(stdout);
    char c; ssize_t rd = read(atoi(rfd), &c, 1); (void)rd;
    _exit(7); /* die holding CF ref + use count + mach port */
}

static int xpcchild(const char *ids)
{
    IOSurfaceRef s = IOSurfaceLookup((IOSurfaceID)strtoull(ids, NULL, 10));
    xpc_object_t xo = s ? IOSurfaceCreateXPCObject(s) : NULL;
    IOSurfaceRef s2 = xo ? IOSurfaceLookupFromXPCObject(xo) : NULL;
    printf("W8XPCCHILD lookup=%d obj=%d xlookup=%d sameid=%d\n", s ? 1 : 0, xo != NULL,
        s2 ? 1 : 0, s2 && s && IOSurfaceGetID(s2) == IOSurfaceGetID(s));
    fflush(stdout);
    _exit(s && s2 ? 0 : 1);
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "idchild")) return idchild(argv[2], 1);
    if (argc == 3 && !strcmp(argv[1], "ngchild")) return idchild(argv[2], 0);
    if (argc == 5 && !strcmp(argv[1], "mmchild")) return mmchild(argv[2], argv[3], argv[4]);
    if (argc == 5 && !strcmp(argv[1], "bcreator")) return bcreator(argv[2], argv[3], argv[4]);
    if (argc == 3 && !strcmp(argv[1], "xpcchild")) return xpcchild(argv[2]);

    printf("W8-BEGIN\n"); fflush(stdout);
    IOSurfaceRef a = mk_surf(64, 48, 1);
    printf("W8 create=%d id=%llu W=%zu H=%zu BPE=%zu BPR=%zu ALLOC=%zu FMT=%08x SEED0=%u USE0=%d INUSE0=%d\n",
        a ? 1 : 0, a ? (unsigned long long)IOSurfaceGetID(a) : 0ULL,
        a ? IOSurfaceGetWidth(a) : 0UL, a ? IOSurfaceGetHeight(a) : 0UL,
        a ? IOSurfaceGetBytesPerElement(a) : 0UL, a ? IOSurfaceGetBytesPerRow(a) : 0UL,
        a ? IOSurfaceGetAllocSize(a) : 0UL, a ? (unsigned)IOSurfaceGetPixelFormat(a) : 0u,
        a ? IOSurfaceGetSeed(a) : 0u, a ? IOSurfaceGetUseCount(a) : -1, a ? (int)IOSurfaceIsInUse(a) : -1);
    if (!a) { printf("W8-END\n"); return 1; }
    IOSurfaceID aid = IOSurfaceGetID(a);
    char aidbuf[32]; snprintf(aidbuf, sizeof(aidbuf), "%llu", (unsigned long long)aid);
    IOSurfaceIncrementUseCount(a);
    printf("W8 afterinc USE=%d INUSE=%d\n", IOSurfaceGetUseCount(a), (int)IOSurfaceIsInUse(a));
    uint32_t sd = 999; IOSurfaceLock(a, 0, &sd);
    *px(a, 10, 5) = PIX1; *px(a, 0, 0) = PIX2;
    uint32_t su = 999; IOSurfaceUnlock(a, 0, &su);
    printf("W8 writelock seed=%u unlockseed=%u getseed=%u\n", sd, su, IOSurfaceGetSeed(a));

    mach_port_t port = IOSurfaceCreateMachPort(a);
    IOSurfaceRef ip = port ? IOSurfaceLookupFromMachPort(port) : NULL;
    printf("W8 machport ne0=%d USE=%d INUSE=%d inproc lookup=%d sameid=%d\n",
        port != MACH_PORT_NULL, IOSurfaceGetUseCount(a), (int)IOSurfaceIsInUse(a),
        ip ? 1 : 0, ip && IOSurfaceGetID(ip) == aid);
    if (ip) CFRelease(ip);

    /* bootstrap rendezvous for mach_msg cross-process port transfer */
    mach_port_t rp = MACH_PORT_NULL;
    kern_return_t bkr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
    if (bkr == KERN_SUCCESS) bkr = mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    char svc[64]; snprintf(svc, sizeof(svc), "w8iosurface.%d", (int)getpid());
    kern_return_t rkr = bkr == KERN_SUCCESS ? bootstrap_register(bootport(), svc, rp) : bkr;
    printf("W8 bootreg=%d\n", rkr == KERN_SUCCESS);
    int gomm[2]; if (pipe(gomm)) gomm[0] = gomm[1] = -1;
    char mmrbuf[8]; snprintf(mmrbuf, sizeof(mmrbuf), "%d", gomm[0]);
    pid_t pid = spawn(argv[0], "mmchild", svc, aidbuf, mmrbuf);
    mach_port_t got = MACH_PORT_NULL;
    int recvd = rkr == KERN_SUCCESS ? recv_port(rp, &got) : 0;
    IOSurfaceRef ms = (recvd && got) ? IOSurfaceLookupFromMachPort(got) : NULL;
    uint32_t mv = 0;
    if (ms) { uint32_t ls; IOSurfaceLock(ms, kIOSurfaceLockReadOnly, &ls); uint32_t *q = px(ms, 10, 5); mv = q ? *q : 0; IOSurfaceUnlock(ms, kIOSurfaceLockReadOnly, NULL); }
    ssize_t wr0 = write(gomm[1], "x", 1); (void)wr0;
    printf("W8MM recv=%d lookup=%d sameid=%d pix=%08x mmchildrc=%d\n", recvd, ms ? 1 : 0,
        ms && IOSurfaceGetID(ms) == aid, mv, waitrc(pid));
    if (ms) CFRelease(ms);
    if (got) mach_port_deallocate(mach_task_self(), got);

    /* XPC: in-process round-trip + exec'd child round-trip */
    xpc_object_t xo = IOSurfaceCreateXPCObject(a);
    IOSurfaceRef xs = xo ? IOSurfaceLookupFromXPCObject(xo) : NULL;
    printf("W8XPC obj=%d lookup=%d sameid=%d\n", xo != NULL, xs ? 1 : 0, xs && IOSurfaceGetID(xs) == aid);
    if (xs) CFRelease(xs);
    if (xo) xpc_release(xo);
    pid = spawn(argv[0], "xpcchild", aidbuf, NULL, NULL);
    printf("W8 xpcchild rc=%d\n", waitrc(pid));

    /* exec'd child: global lookup-by-ID, cross-process pixels both ways */
    pid = spawn(argv[0], "idchild", aidbuf, NULL, NULL);
    printf("W8 execchild rc=%d parentseed=%u pix3=%08x pix1=%08x\n", waitrc(pid),
        IOSurfaceGetSeed(a), *px(a, 1, 1), *px(a, 10, 5));

    /* non-global surface C: exec'd child must NOT lookup by ID */
    IOSurfaceRef c = mk_surf(16, 16, 0);
    IOSurfaceIncrementUseCount(c);
    char cidbuf[32]; snprintf(cidbuf, sizeof(cidbuf), "%llu", c ? (unsigned long long)IOSurfaceGetID(c) : 0ULL);
    printf("W8NG create=%d\n", c ? 1 : 0);
    pid = spawn(argv[0], "ngchild", cidbuf, NULL, NULL);
    printf("W8 ngchild rc=%d\n", waitrc(pid));
    if (c) { IOSurfaceDecrementUseCount(c); CFRelease(c); }

    /* creator dies holding global surface B (via pipe + bootstrap port) */
    mach_port_t rp2 = MACH_PORT_NULL;
    kern_return_t b2kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp2);
    if (b2kr == KERN_SUCCESS) b2kr = mach_port_insert_right(mach_task_self(), rp2, rp2, MACH_MSG_TYPE_MAKE_SEND);
    char svc2[64]; snprintf(svc2, sizeof(svc2), "w8iosurface.%d.b", (int)getpid());
    kern_return_t r2kr = b2kr == KERN_SUCCESS ? bootstrap_register(bootport(), svc2, rp2) : b2kr;
    int pfd[2], gfd[2]; if (pipe(pfd) || pipe(gfd)) { printf("W8B pipefail=1\n"); }
    char wbuf[8], rbuf[8]; snprintf(wbuf, sizeof(wbuf), "%d", pfd[1]); snprintf(rbuf, sizeof(rbuf), "%d", gfd[0]);
    pid = spawn(argv[0], "bcreator", svc2, wbuf, rbuf);
    uint64_t bid = 0;
    ssize_t rd = read(pfd[0], &bid, sizeof(bid)); (void)rd;
    mach_port_t bport = MACH_PORT_NULL;
    int brecvd = r2kr == KERN_SUCCESS ? recv_port(rp2, &bport) : 0;
    IOSurfaceRef bl = (brecvd && bport) ? IOSurfaceLookupFromMachPort(bport) : NULL;
    uint32_t bv = 0, bs = 0;
    if (bl) { IOSurfaceLock(bl, kIOSurfaceLockReadOnly, &bs); uint32_t *q = px(bl, 2, 2); bv = q ? *q : 0; IOSurfaceUnlock(bl, kIOSurfaceLockReadOnly, NULL); }
    IOSurfaceRef bg = IOSurfaceLookup(bid);
    printf("W8B bootreg2=%d recvport=%d lookupport=%d pix=%08x seed=%u lookupid=%d id=%llu\n",
        r2kr == KERN_SUCCESS, brecvd, bl ? 1 : 0, bv, bs, bg ? 1 : 0, (unsigned long long)bid);
    ssize_t wr = write(gfd[1], "x", 1); (void)wr;
    printf("W8B creatorchild rc=%d\n", waitrc(pid));
    if (bl) { uint32_t *q = px(bl, 2, 2); printf("W8B afterdeath pix=%08x INUSE=%d SEED=%u\n", q ? *q : 0u, (int)IOSurfaceIsInUse(bl), IOSurfaceGetSeed(bl)); }
    if (bl) CFRelease(bl);
    if (bg) CFRelease(bg);
    if (bport) mach_port_deallocate(mach_task_self(), bport);
    usleep(50000);
    IOSurfaceRef b2 = IOSurfaceLookup(bid);
    printf("W8B afterrelease lookupnull=%d\n", b2 == NULL);
    if (b2) CFRelease(b2);

    IOSurfaceDecrementUseCount(a);
    printf("W8 final USE=%d INUSE=%d SEED=%u\n", IOSurfaceGetUseCount(a), (int)IOSurfaceIsInUse(a), IOSurfaceGetSeed(a));
    if (port) mach_port_deallocate(mach_task_self(), port);
    printf("W8 afterportdealloc USE=%d INUSE=%d\n", IOSurfaceGetUseCount(a), (int)IOSurfaceIsInUse(a));
    CFRelease(a);
    printf("W8-END\n"); fflush(stdout);
    return 0;
}
