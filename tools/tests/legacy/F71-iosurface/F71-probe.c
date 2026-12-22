/* SPDX-License-Identifier: MPL-2.0 */
/* F71 IOSurface offscreen breadth 3 (CANON Phase 3, arm64).
   After F62's 133 checks: Mach-port transfer between processes
   (IOSurfaceCreateMachPort / IOSurfaceLookupFromMachPort semantics, port
   rights, metadata visibility), property-dictionary round-trips, plane
   layout and bytes-per-row alignment invariants across pixel formats,
   lock/unlock and base-address lifetime under multiple locks, use-count and
   purgeable/volatile behavior.  Same source runs on the macOS host (system
   IOSurface) and in the guest (Eden IOSurface).  Every line is
   "F71 <group> <key>=<value>" and deterministic: no addresses, IDs, port
   names or pids, only relations and fixed numbers.
   Usage: F71-probe [golden]   (with golden: per-line MATCH/DIFF report) */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#if __has_include(<bootstrap.h>)
#include <bootstrap.h>
#else
extern mach_port_t bootstrap_port;
kern_return_t bootstrap_register(mach_port_t bp, const char *service_name, mach_port_t sp);
kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
#endif
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>

extern const CFStringRef kIOSurfaceIsGlobal;
extern const CFStringRef kIOSurfaceName;
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef, uint32_t);

static char outbuf[1 << 20];
static size_t outlen, flushed;
static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) {
    if (outlen >= sizeof outbuf - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    va_end(ap);
    if (n > 0) {
        outlen += (size_t)n;
        if (outlen > sizeof outbuf - 1) outlen = sizeof outbuf - 1;
    }
    /* Unbuffered: the guest serial log must show the last line before a crash. */
    fwrite(outbuf + flushed, 1, outlen - flushed, stdout);
    fflush(stdout);
    flushed = outlen;
}

static unsigned long long fnv(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

/* ---- IOSurface helpers ---- */
static CFMutableDictionaryRef dict_new(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static void dict_int(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}
static void dict_bool(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static void dict_str(CFMutableDictionaryRef d, CFStringRef k, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); }
}
static CFMutableDictionaryRef plane_dict(size_t w, size_t h, size_t bpe) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfacePlaneWidth, (long long)w);
    dict_int(d, kIOSurfacePlaneHeight, (long long)h);
    dict_int(d, kIOSurfacePlaneBytesPerElement, (long long)bpe);
    return d;
}
static IOSurfaceRef mk_surface(long long w, long long h, uint32_t fmt, long long bpe,
                               int planes, int global, const char *name) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, w);
    dict_int(d, kIOSurfaceHeight, h);
    dict_int(d, kIOSurfacePixelFormat, fmt);
    dict_int(d, kIOSurfaceBytesPerElement, bpe);
    if (global) dict_bool(d, kIOSurfaceIsGlobal, 1);
    if (name) dict_str(d, kIOSurfaceName, name);
    if (planes) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < planes; i++) {
            CFMutableDictionaryRef p = plane_dict(i == 0 ? (size_t)w : (size_t)((w + 1) / 2),
                i == 0 ? (size_t)h : (size_t)((h + 1) / 2), i == 0 ? 1 : 2);
            CFArrayAppendValue(a, p);
            CFRelease(p);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
    }
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
static void fill_pattern(unsigned char *b, size_t n, unsigned mult, unsigned add) {
    if (!b) return;
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(i * mult + add);
}

/* ---- child helper: fork/exec, output piped back ---- */
static const char *gExe;
static int exe_path(char *buf, size_t n) {
    uint32_t sz = (uint32_t)n;
    if (_NSGetExecutablePath(buf, &sz) != 0) return -1;
    char real[1024];
    if (!realpath(buf, real)) return -1;
    snprintf(buf, n, "%s", real);
    return 0;
}
static pid_t spawn_child(const char *mode, const char *a1, const char *a2, const char *a3) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        execl(gExe, gExe, mode, a1, a2, a3, (char *)NULL);
        _exit(127);
    }
    return pid;
}
static int waitrc(pid_t pid) {
    int st = 0;
    if (waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -2;
}

/* ---- port rights ---- */
static void emit_rights(const char *tag, mach_port_t port) {
    mach_port_urefs_t sr = 0, rr = 0;
    kern_return_t gs = port ? mach_port_get_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, &sr) : KERN_FAILURE;
    kern_return_t gr = port ? mach_port_get_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE, &rr) : KERN_FAILURE;
    emit("F71 %s send-ok=%d send-nz=%d recv-ok=%d recv-nz=%d\n", tag,
         gs == KERN_SUCCESS, sr > 0, gr == KERN_SUCCESS, rr > 0);
}

/* ---- group p: mach ports ---- */
static kern_return_t send_port_kr(mach_port_t dest, mach_port_t port) {
    struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t d[1]; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    msg.h.msgh_remote_port = dest; msg.h.msgh_id = 0x71;
    msg.b.msgh_descriptor_count = 1;
    msg.d[0].name = port; msg.d[0].disposition = MACH_MSG_TYPE_COPY_SEND; msg.d[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.h.msgh_size = sizeof(msg);
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0, MACH_PORT_NULL, 3000, MACH_PORT_NULL);
}
static int send_port(mach_port_t dest, mach_port_t port) { return send_port_kr(dest, port) == KERN_SUCCESS; }
static int recv_port(mach_port_t rp, mach_port_t *out) {
    struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t d[1]; char trailer[128]; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_local_port = rp; msg.h.msgh_size = sizeof(msg);
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(msg), rp, 3000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS || msg.b.msgh_descriptor_count != 1) return 0;
    *out = msg.d[0].name;
    return 1;
}

static void group_port(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F71P");
    emit("F71 p p0 created=%d\n", s != NULL);
    if (!s) return;
    unsigned char *base = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    fill_pattern(base, n, 7, 3);
    IOSurfaceSetValue(s, CFSTR("pk"), CFSTR("pv"));
    uint32_t sd = 0;
    IOSurfaceLock(s, 0, &sd);
    IOSurfaceUnlock(s, 0, &sd);
    emit("F71 p p0 seed=%u\n", IOSurfaceGetSeed(s));

    mach_port_t port = IOSurfaceCreateMachPort(s);
    emit("F71 p p0 port-nz=%d\n", port != MACH_PORT_NULL);
    {
        mach_port_urefs_t sr = 0;
        kern_return_t gs = port ? mach_port_get_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, &sr) : KERN_FAILURE;
        emit("F71 p p0 rights send-ok=%d send-nz=%d\n", gs == KERN_SUCCESS, sr > 0);
    }
    IOSurfaceRef w = port ? IOSurfaceLookupFromMachPort(port) : NULL;
    emit("F71 p p0 wrap=%d id-eq=%d same-ptr=%d\n", w != NULL,
         w && IOSurfaceGetID(w) == IOSurfaceGetID(s), w == s);
    if (w) {
        unsigned char *wb = IOSurfaceGetBaseAddress(w);
        CFTypeRef v = IOSurfaceCopyValue(w, CFSTR("pk"));
        emit("F71 p p0 w-geom w=%zu h=%zu bpr=%zu planes=%zu alloc-eq=%d\n",
             IOSurfaceGetWidth(w), IOSurfaceGetHeight(w), IOSurfaceGetBytesPerRow(w),
             IOSurfaceGetPlaneCount(w), IOSurfaceGetAllocSize(w) == IOSurfaceGetAllocSize(s));
        emit("F71 p p0 w-value=%d base-eq=%d fnv-eq=%d\n", v && CFEqual(v, CFSTR("pv")),
             wb == base, wb && n && fnv(wb, n) == fnv(base, n));
        if (v) CFRelease(v);
        uint32_t lsd = 0;
        kern_return_t lk = IOSurfaceLock(w, 0, &lsd);
        emit("F71 p p0 w-lock=%d seed=%u s-seed=%u\n", lk == 0, lsd, IOSurfaceGetSeed(s));
        if (lk == 0) { uint32_t us = 0; IOSurfaceUnlock(w, 0, &us); emit("F71 p p0 w-unlock=%u\n", us); }
        CFRelease(w);
    }
    emit("F71 p p0 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    if (port) mach_port_deallocate(mach_task_self(), port);

    /* p2: a plain port is not an IOSurface port */
    mach_port_t plain = MACH_PORT_NULL;
    kern_return_t pk = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &plain);
    if (pk == KERN_SUCCESS) pk = mach_port_insert_right(mach_task_self(), plain, plain, MACH_MSG_TYPE_MAKE_SEND);
    emit("F71 p p2 plain=%d lookup-null=%d\n", pk == KERN_SUCCESS,
         pk == KERN_SUCCESS ? IOSurfaceLookupFromMachPort(plain) == NULL : -1);
    if (plain != MACH_PORT_NULL) mach_port_mod_refs(mach_task_self(), plain, MACH_PORT_RIGHT_RECEIVE, -1);

    /* p4: a port right round-trips through mach_msg in-process */
    {
        IOSurfaceRef q = mk_surface(8, 8, 'BGRA', 4, 0, 0, "F71R");
        mach_port_t rp2 = MACH_PORT_NULL;
        kern_return_t qk = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp2);
        if (qk == KERN_SUCCESS) qk = mach_port_insert_right(mach_task_self(), rp2, rp2, MACH_MSG_TYPE_MAKE_SEND);
        mach_port_t src = q ? IOSurfaceCreateMachPort(q) : MACH_PORT_NULL;
        kern_return_t skr = (qk == KERN_SUCCESS && src != MACH_PORT_NULL) ? send_port_kr(rp2, src) : -1;
        int sent = skr == KERN_SUCCESS;
        mach_port_t moved = MACH_PORT_NULL;
        int recvd = sent ? recv_port(rp2, &moved) : 0;
        IOSurfaceRef qw = recvd ? IOSurfaceLookupFromMachPort(moved) : NULL;
        emit("F71 p p4 created=%d sent=%d recv=%d wrap=%d id-eq=%d\n", q != NULL, sent, recvd,
             qw != NULL, qw && q && IOSurfaceGetID(qw) == IOSurfaceGetID(q));
        if (qw) CFRelease(qw);
        if (moved) mach_port_deallocate(mach_task_self(), moved);
        if (src) mach_port_deallocate(mach_task_self(), src);
        if (rp2) mach_port_mod_refs(mach_task_self(), rp2, MACH_PORT_RIGHT_RECEIVE, -1);
        if (q) CFRelease(q);
    }
    /* p3: two live ports hold the surface twice; dropping one keeps it */
    IOSurfaceRef t = mk_surface(8, 8, 'BGRA', 4, 0, 0, "F71Q");
    emit("F71 p p3 created=%d\n", t != NULL);
    if (t) {
        mach_port_t a = IOSurfaceCreateMachPort(t);
        mach_port_t b = IOSurfaceCreateMachPort(t);
        emit("F71 p p3 ports=%d,%d distinct=%d use=%d inuse=%d\n", a != MACH_PORT_NULL,
             b != MACH_PORT_NULL, a != b, IOSurfaceGetUseCount(t), (int)IOSurfaceIsInUse(t));
        if (a) mach_port_deallocate(mach_task_self(), a);
        emit("F71 p p3 inuse-after-a=%d\n", (int)IOSurfaceIsInUse(t));
        if (b) mach_port_deallocate(mach_task_self(), b);
        CFRelease(t);
    }
    CFRelease(s);
}

/* p1: cross-process port transfer runs as a separate mode (see
   xproc_main): macOS 26 on the host does not inherit mach port names across
   fork and refuses unprivileged bootstrap_register, so it cannot be part of
   the host golden.  The golden line records that split. */
static void group_port_x(void) {
    emit("F71 p p1 xproc=separate\n");
}

/* Guest-only: the child is exec'd (mach port names do not survive exec), so
   the port goes to the parent through a bootstrap rendezvous.  The child
   stays alive on a pipe until the parent has resolved the port. */
static mach_port_t bootport(void) {
    mach_port_t bp = MACH_PORT_NULL;
    kern_return_t kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp);
    return kr == KERN_SUCCESS ? bp : bootstrap_port;
}
static int xproc_child(const char *svc, const char *idstr, const char *holdstr) {
    mach_port_t sp = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootport(), svc, &sp);
    IOSurfaceRef cs = kr == KERN_SUCCESS ? IOSurfaceLookup((IOSurfaceID)strtoul(idstr, NULL, 10)) : NULL;
    int vset = 0, pset = 0;
    if (cs) {
        IOSurfaceSetValue(cs, CFSTR("ck"), CFSTR("cv"));
        uint32_t old = 0;
        pset = IOSurfaceSetPurgeable(cs, kIOSurfacePurgeableVolatile, &old) == 0;
        vset = 1;
    }
    mach_port_t cp = cs ? IOSurfaceCreateMachPort(cs) : MACH_PORT_NULL;
    kern_return_t skr = (sp != MACH_PORT_NULL && cp != MACH_PORT_NULL) ? send_port_kr(sp, cp) : -1;
    printf("F71X child boot=%d lookup=%d meta=%d purge=%d port-nz=%d sent=%d skr=%d\n",
           kr == KERN_SUCCESS, cs != NULL, vset, pset, cp != MACH_PORT_NULL, skr == KERN_SUCCESS, skr);
    fflush(stdout);
    struct pollfd hp = { atoi(holdstr), POLLIN, 0 };
    int pr = poll(&hp, 1, 60000);
    char c;
    if (pr > 0) { ssize_t rd = read(hp.fd, &c, 1); (void)rd; }
    _exit(skr == KERN_SUCCESS ? 0 : 1);
}
static int xproc_main(void) {
    mach_port_t rp = MACH_PORT_NULL;
    kern_return_t bkr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
    if (bkr == KERN_SUCCESS) bkr = mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    char svc[64];
    snprintf(svc, sizeof svc, "f71.iosurface.%d", (int)getpid());
    kern_return_t rkr = bkr == KERN_SUCCESS ? bootstrap_register(bootport(), svc, rp) : bkr;
    printf("F71X rp=%d bootreg=%d\n", bkr == KERN_SUCCESS, rkr == KERN_SUCCESS);
    if (rkr != KERN_SUCCESS) return 1;
    IOSurfaceRef s = mk_surface(24, 12, '420f', 1, 2, 1, "F71X");
    unsigned char *base = s ? IOSurfaceGetBaseAddress(s) : NULL;
    size_t n = s ? IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s) : 0;
    fill_pattern(base, n, 11, 5);
    uint32_t sd = 0;
    if (s) { IOSurfaceLock(s, 0, &sd); IOSurfaceUnlock(s, 0, &sd); }
    printf("F71X created=%d seed=%u\n", s != NULL, s ? IOSurfaceGetSeed(s) : 0);
    int hold[2] = { -1, -1 };
    pid_t pid = -1;
    if (s && pipe(hold) == 0) {
        fcntl(hold[1], F_SETFD, FD_CLOEXEC);
        char idbuf[32], holdbuf[16];
        snprintf(idbuf, sizeof idbuf, "%u", (unsigned)IOSurfaceGetID(s));
        snprintf(holdbuf, sizeof holdbuf, "%d", hold[0]);
        pid = spawn_child("portchild", svc, idbuf, holdbuf);
        close(hold[0]);
    }
    mach_port_t got = MACH_PORT_NULL;
    int recvd = recv_port(rp, &got);
    printf("F71X recv=%d\n", recvd);
    int ok = recvd && s;
    if (got) {
        mach_port_urefs_t sr = 0;
        mach_port_get_refs(mach_task_self(), got, MACH_PORT_RIGHT_SEND, &sr);
        printf("F71X rights send-nz=%d\n", sr > 0);
        IOSurfaceRef w = IOSurfaceLookupFromMachPort(got);
        int ideq = w && IOSurfaceGetID(w) == IOSurfaceGetID(s);
        int veq = 0, peq = 0, feq = 0, seq = 0, pleq = 0;
        if (w) {
            CFTypeRef v = IOSurfaceCopyValue(w, CFSTR("ck"));
            veq = v && CFEqual(v, CFSTR("cv"));
            if (v) CFRelease(v);
            uint32_t old = 0;
            peq = IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &old) == 0 && old == 1;
            unsigned char *wb = IOSurfaceGetBaseAddress(w);
            feq = wb && n && fnv(wb, n) == fnv(base, n);
            seq = IOSurfaceGetSeed(w) == IOSurfaceGetSeed(s);
            pleq = IOSurfaceGetPlaneCount(w) == 2 &&
                   IOSurfaceGetBytesPerRowOfPlane(w, 1) == IOSurfaceGetBytesPerRowOfPlane(s, 1) &&
                   IOSurfaceGetOffsetOfPlane(w, 1) == IOSurfaceGetOffsetOfPlane(s, 1);
            CFRelease(w);
        }
        printf("F71X look w=%d id-eq=%d value-eq=%d purge-eq=%d fnv-eq=%d seed-eq=%d plane-eq=%d\n",
               w != NULL, ideq, veq, peq, feq, seq, pleq);
        ok = ok && ideq && veq && peq && feq && seq && pleq;
        mach_port_deallocate(mach_task_self(), got);
    } else {
        ok = 0;
    }
    if (hold[1] >= 0) close(hold[1]);
    int rc = pid > 0 ? waitrc(pid) : -1;
    printf("F71X childrc=%d\n", rc);
    ok = ok && rc == 0;
    int dropped = 0;
    for (int i = 0; s && i < 600; i++) { if (!IOSurfaceIsInUse(s)) { dropped = 1; break; } usleep(5000); }
    printf("F71X afterdrop=%d\n", dropped);
    if (s) CFRelease(s);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
    printf(ok ? "F71XPROC PASS\n" : "F71XPROC FAIL\n");
    return ok ? 0 : 1;
}

/* ---- group d: property dictionary round-trips ---- */
static void group_values(void) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 40);
    dict_int(d, kIOSurfaceHeight, 20);
    dict_int(d, kIOSurfaceBytesPerElement, 4);
    dict_int(d, kIOSurfaceBytesPerRow, 256);
    dict_int(d, kIOSurfaceOffset, 128);
    dict_int(d, kIOSurfacePixelFormat, 'BGRA');
    dict_int(d, kIOSurfaceCacheMode, 0x200);
    dict_str(d, kIOSurfaceName, "F71D");
    dict_bool(d, kIOSurfaceIsGlobal, 1);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F71 d d0 created=%d\n", s != NULL);
    if (s) {
        CFStringRef keys[9] = { kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
            kIOSurfaceBytesPerRow, kIOSurfaceOffset, kIOSurfacePixelFormat,
            kIOSurfaceCacheMode, kIOSurfaceIsGlobal, kIOSurfaceName };
        int have[9];
        for (int i = 0; i < 9; i++) {
            CFTypeRef v = IOSurfaceCopyValue(s, keys[i]);
            have[i] = v != NULL;
            if (v) CFRelease(v);
        }
        emit("F71 d d0 echo w=%d h=%d bpe=%d bpr=%d off=%d fmt=%d cache=%d glob=%d name=%d\n",
             have[0], have[1], have[2], have[3], have[4], have[5], have[6], have[7], have[8]);
        CFDictionaryRef all = IOSurfaceCopyAllValues(s);
        emit("F71 d d0 all-count=%d\n", all ? (int)CFDictionaryGetCount(all) : -1);
        if (all) CFRelease(all);
        emit("F71 d d0 getters bpr=%zu cache=%d\n", IOSurfaceGetBytesPerRow(s), IOSurfaceGetCacheMode(s));
        CFRelease(s);
    }

    /* d1: typed values round-trip and removal */
    IOSurfaceRef t = mk_surface(8, 8, 'BGRA', 4, 0, 0, "F71V");
    emit("F71 d d1 created=%d\n", t != NULL);
    if (!t) return;
    long long nv = -1234567890123LL;
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nv);
    const unsigned char db[6] = { 0, 1, 2, 0, 254, 255 };
    CFDataRef vd = CFDataCreate(kCFAllocatorDefault, db, 6);
    long long av[3] = { 7, 8, 9 };
    CFMutableArrayRef va = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 3; i++) {
        CFNumberRef x = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &av[i]);
        CFArrayAppendValue(va, x); CFRelease(x);
    }
    CFMutableDictionaryRef vx = dict_new();
    dict_int(vx, CFSTR("inner"), 5);
    IOSurfaceSetValue(t, CFSTR("k.s"), CFSTR("hello"));
    IOSurfaceSetValue(t, CFSTR("k.n"), vn);
    IOSurfaceSetValue(t, CFSTR("k.b"), kCFBooleanTrue);
    IOSurfaceSetValue(t, CFSTR("k.d"), vd);
    IOSurfaceSetValue(t, CFSTR("k.a"), va);
    IOSurfaceSetValue(t, CFSTR("k.x"), vx);
    CFTypeRef c = IOSurfaceCopyValue(t, CFSTR("k.s"));
    int okS = c && CFEqual(c, CFSTR("hello")); if (c) CFRelease(c);
    c = IOSurfaceCopyValue(t, CFSTR("k.n"));
    long long back = 0; int okN = c && CFNumberGetValue((CFNumberRef)c, kCFNumberLongLongType, &back) && back == nv;
    if (c) CFRelease(c);
    c = IOSurfaceCopyValue(t, CFSTR("k.b"));
    int okB = c && CFEqual(c, kCFBooleanTrue); if (c) CFRelease(c);
    c = IOSurfaceCopyValue(t, CFSTR("k.d"));
    int okD = c && CFEqual(c, vd); if (c) CFRelease(c);
    c = IOSurfaceCopyValue(t, CFSTR("k.a"));
    int okA = c && CFEqual(c, va); if (c) CFRelease(c);
    c = IOSurfaceCopyValue(t, CFSTR("k.x"));
    int okX = c && CFEqual(c, vx); if (c) CFRelease(c);
    emit("F71 d d1 str=%d num=%d bool=%d data=%d arr=%d dict=%d numval=%lld\n",
         okS, okN, okB, okD, okA, okX, back);
    CFDictionaryRef all = IOSurfaceCopyAllValues(t);
    emit("F71 d d1 all-count=%d has-n=%d\n", all ? (int)CFDictionaryGetCount(all) : -1,
         all ? CFDictionaryContainsKey(all, CFSTR("k.n")) : -1);
    if (all) CFRelease(all);
    IOSurfaceRemoveValue(t, CFSTR("k.n"));
    emit("F71 d d1 removed-null=%d\n", IOSurfaceCopyValue(t, CFSTR("k.n")) == NULL);
    CFRelease(vn); CFRelease(vd); CFRelease(va); CFRelease(vx);

    /* d2: a lookup wrapper sees and writes the same values */
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(t));
    int vis = 0;
    if (w) {
        CFTypeRef v = IOSurfaceCopyValue(w, CFSTR("k.s"));
        vis = v && CFEqual(v, CFSTR("hello"));
        if (v) CFRelease(v);
        IOSurfaceSetValue(w, CFSTR("k.w"), CFSTR("wv"));
    }
    CFTypeRef wv = IOSurfaceCopyValue(t, CFSTR("k.w"));
    emit("F71 d d2 wrap=%d visible=%d back=%d\n", w != NULL, vis, wv && CFEqual(wv, CFSTR("wv")));
    if (wv) CFRelease(wv);
    if (w) CFRelease(w);

    /* d3: remove-all keeps the three base keys */
    IOSurfaceRemoveAllValues(t);
    CFDictionaryRef all2 = IOSurfaceCopyAllValues(t);
    int hasName = 0, hasHda = 0, hasCp = 0;
    if (all2) {
        hasName = CFDictionaryContainsKey(all2, kIOSurfaceName);
        hasHda = CFDictionaryContainsKey(all2, CFSTR("HorizontalDisparityAdjustment"));
        hasCp = CFDictionaryContainsKey(all2, CFSTR("CreationProperties"));
    }
    emit("F71 d d3 all-count=%d name=%d hda=%d cp=%d str-null=%d\n",
         all2 ? (int)CFDictionaryGetCount(all2) : -1, hasName, hasHda, hasCp,
         IOSurfaceCopyValue(t, CFSTR("k.s")) == NULL);
    if (all2) CFRelease(all2);
    CFRelease(t);
}

/* ---- group l: plane layout / bpr alignment invariants ---- */
struct LCase { uint32_t fmt; int bpe; int planes; };
static void group_layout(void) {
    static const struct LCase cases[] = {
        { 'BGRA', 4, 0 }, { 'RGBA', 4, 0 }, { 'L10R', 4, 0 }, { 'w30r', 4, 0 },
        { 'x420', 2, 0 }, { '420v', 1, 2 }, { '420f', 1, 2 },
    };
    static const int widths[] = { 1, 3, 17, 64, 65 };
    for (size_t ci = 0; ci < sizeof cases / sizeof cases[0]; ci++) {
        for (size_t wi = 0; wi < sizeof widths / sizeof widths[0]; wi++) {
            uint32_t f = cases[ci].fmt;
            char tag[32];
            snprintf(tag, sizeof tag, "%c%c%c%c.%d", (int)(f >> 24) & 0xff, (int)(f >> 16) & 0xff,
                     (int)(f >> 8) & 0xff, (int)f & 0xff, widths[wi]);
            IOSurfaceRef s = mk_surface(widths[wi], 8, f, cases[ci].bpe, cases[ci].planes, 0, NULL);
            emit("F71 l %s created=%d\n", tag, s != NULL);
            if (!s) continue;
            size_t bpr = IOSurfaceGetBytesPerRow(s), alloc = IOSurfaceGetAllocSize(s);
            size_t w = IOSurfaceGetWidth(s);
            unsigned char *base = IOSurfaceGetBaseAddress(s);
            emit("F71 l %s bpr=%zu bpr128=%d bprge=%d alloc16k=%d base4k=%d\n", tag, bpr,
                 bpr % 128 == 0, bpr >= w * IOSurfaceGetBytesPerElement(s),
                 alloc % 16384 == 0, base && ((uintptr_t)base % 4096) == 0);
            size_t np = IOSurfaceGetPlaneCount(s);
            for (size_t i = 0; i < np; i++) {
                unsigned char *bp = IOSurfaceGetBaseAddressOfPlane(s, i);
                size_t off = IOSurfaceGetOffsetOfPlane(s, i), sz = IOSurfaceGetSizeOfPlane(s, i);
                size_t pbpr = IOSurfaceGetBytesPerRowOfPlane(s, i);
                size_t ph = IOSurfaceGetHeightOfPlane(s, i);
                emit("F71 l %s pl%zu off16k=%d szge=%d rel=%ld nz=%d\n", tag, i,
                     off % 16384 == 0, sz >= pbpr * ph,
                     base && bp ? (long)(bp - base) : -1, bp != NULL);
            }
            CFRelease(s);
        }
    }
    /* explicit odd rowbytes/offset are preserved verbatim */
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 37);
    dict_int(d, kIOSurfaceHeight, 5);
    dict_int(d, kIOSurfacePixelFormat, 'BGRA');
    dict_int(d, kIOSurfaceBytesPerElement, 4);
    dict_int(d, kIOSurfaceBytesPerRow, 151);
    dict_int(d, kIOSurfaceOffset, 17);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F71 l odd created=%d\n", s != NULL);
    if (s) {
        emit("F71 l odd bpr=%zu off=%zu alloc=%zu\n", IOSurfaceGetBytesPerRow(s),
             IOSurfaceGetOffsetOfPlane(s, 0), IOSurfaceGetAllocSize(s));
        CFRelease(s);
    }
    /* alignment API relations */
    static const size_t av[] = { 0, 1, 75, 128, 129, 1000, 32768, 32769 };
    for (size_t i = 0; i < sizeof av / sizeof av[0]; i++) {
        emit("F71 l align %zu bpr=%zu off=%zu w=%zu\n", av[i],
             IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, av[i]),
             IOSurfaceAlignProperty(kIOSurfaceOffset, av[i]),
             IOSurfaceAlignProperty(kIOSurfaceWidth, av[i]));
    }
}

/* ---- group k: lock/unlock and base lifetime ---- */
static void group_lock(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F71K");
    emit("F71 k k0 created=%d\n", s != NULL);
    if (!s) return;
    unsigned char *b0 = IOSurfaceGetBaseAddress(s);
    emit("F71 k k0 base-stable=%d\n", b0 == IOSurfaceGetBaseAddress(s));
    uint32_t s1 = 0, s2 = 0;
    kern_return_t l1 = IOSurfaceLock(s, 0, &s1);
    kern_return_t l2 = IOSurfaceLock(s, 0, &s2);
    emit("F71 k k0 wlock2=%d seed=%u,%u base-same=%d\n", l1 == 0 && l2 == 0, s1, s2,
         b0 == IOSurfaceGetBaseAddress(s));
    uint32_t u1 = 0, u2 = 0, u3 = 0;
    kern_return_t r1 = IOSurfaceUnlock(s, 0, &u1);
    kern_return_t r2 = IOSurfaceUnlock(s, 0, &u2);
    kern_return_t r3 = IOSurfaceUnlock(s, 0, &u3);
    emit("F71 k k0 unlock=%x,%x,%x seed=%u,%u base-same=%d\n", r1, r2, r3, u1, u2,
         b0 == IOSurfaceGetBaseAddress(s));
    uint32_t rs1 = 0, rs2 = 0, ru1 = 0, ru2 = 0;
    kern_return_t rl1 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &rs1);
    kern_return_t rl2 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &rs2);
    kern_return_t rr1 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &ru1);
    kern_return_t rr2 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &ru2);
    kern_return_t rr3 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &u3);
    emit("F71 k k0 rlock=%x,%x seed=%u,%u runlock=%x,%x,%x\n", rl1, rl2, rs1, rs2, rr1, rr2, rr3);
    uint32_t m1 = 0, m2 = 0;
    kern_return_t ml1 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &m1);
    kern_return_t ml2 = IOSurfaceLock(s, 0, &m2);
    emit("F71 k k0 mixed=%x,%x seed=%u,%u\n", ml1, ml2, m1, m2);
    if (ml2 == 0) IOSurfaceUnlock(s, 0, NULL);
    if (ml1 == 0) IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);
    uint32_t as = 0;
    kern_return_t ak = IOSurfaceLock(s, kIOSurfaceLockAvoidSync, &as);
    emit("F71 k k0 avoid=%x seed=%u\n", ak, as);
    if (ak == 0) IOSurfaceUnlock(s, kIOSurfaceLockAvoidSync, NULL);
    emit("F71 k k0 null-lock=%x null-unlock=%x\n", IOSurfaceLock(NULL, 0, NULL),
         IOSurfaceUnlock(NULL, 0, NULL));
    emit("F71 k k0 null-seed=%x\n", IOSurfaceLock(s, 0, NULL));
    IOSurfaceUnlock(s, 0, NULL);
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    uint32_t ws = 0;
    kern_return_t wl = w ? IOSurfaceLock(w, 0, &ws) : -1;
    emit("F71 k k0 wrap=%d wseed=%u sseed=%u\n", w != NULL, ws, IOSurfaceGetSeed(s));
    if (wl == 0) IOSurfaceUnlock(w, 0, NULL);
    if (w) CFRelease(w);
    emit("F71 k k0 base-end=%d\n", b0 == IOSurfaceGetBaseAddress(s));
    CFRelease(s);
}

/* ---- group u: use count and purgeable ---- */
static void group_use(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F71U");
    emit("F71 u u0 created=%d\n", s != NULL);
    if (!s) return;
    emit("F71 u u0 start use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCount(s);
    IOSurfaceIncrementUseCount(s);
    emit("F71 u u0 inc2 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCount(s);
    emit("F71 u u0 dec1 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCount(s);
    emit("F71 u u0 dec0 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCount(s);
    emit("F71 u u0 clamp use=%d\n", IOSurfaceGetUseCount(s));
    IOSurfaceIncrementUseCountForCategory(s, 0);
    emit("F71 u u0 cat0 use=%d c0=%d c1=%d any0=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(s, 0), (int)IOSurfaceIsInUseForCategory(s, 1),
         (int)IOSurfaceIsInUseForAnyOtherCategory(s, 0));
    IOSurfaceIncrementUseCountForCategory(s, 1);
    emit("F71 u u0 cat1 use=%d c0=%d c1=%d any1=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(s, 0), (int)IOSurfaceIsInUseForCategory(s, 1),
         (int)IOSurfaceIsInUseForAnyOtherCategory(s, 1));
    IOSurfaceDecrementUseCountForCategory(s, 0);
    IOSurfaceDecrementUseCountForCategory(s, 1);
    emit("F71 u u0 catend use=%d c0=%d c1=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(s, 0), (int)IOSurfaceIsInUseForCategory(s, 1));

    unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    memset(b, 0x5A, n);
    uint32_t old = 99;
    kern_return_t pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    emit("F71 u u0 purge-nv=%x old=%u\n", pk, old);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F71 u u0 purge-vol=%x old=%u first=%02x\n", pk, old, b[0]);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F71 u u0 purge-empty=%x old=%u first=%02x\n", pk, old, b[0]);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    emit("F71 u u0 purge-keep=%x old=%u\n", pk, old);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F71 u u0 empty-sticky-vol=%x old=%u\n", pk, old);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    emit("F71 u u0 purge-back-nv=%x old=%u\n", pk, old);
    old = 77;
    pk = IOSurfaceSetPurgeable(s, 9, &old);
    emit("F71 u u0 purge-bad=%x old=%u\n", pk, old);

    memset(b, 0x33, n);
    IOSurfaceIncrementUseCount(s);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F71 u u0 empty-inuse=%x old=%u first=%02x\n", pk, old, b[0]);
    IOSurfaceDecrementUseCount(s);

    memset(b, 0x44, n);
    uint32_t ls = 0;
    IOSurfaceLock(s, 0, &ls);
    old = 99;
    pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F71 u u0 empty-locked=%x old=%u first=%02x\n", pk, old, b[0]);
    IOSurfaceUnlock(s, 0, NULL);

    /* purge state is surface state: visible through a lookup wrapper */
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, NULL);
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    old = 99;
    pk = w ? IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &old) : -1;
    emit("F71 u u0 wrap-purge=%x old=%u\n", pk, old);
    if (w) CFRelease(w);
    CFRelease(s);
}

int main(int argc, char **argv) {
    char exe[1024];
    if (exe_path(exe, sizeof exe) == 0) gExe = exe;
    if (argc == 2 && !strcmp(argv[1], "xproc")) return xproc_main();
    if (argc == 5 && !strcmp(argv[1], "portchild")) return xproc_child(argv[2], argv[3], argv[4]);
    group_port_x();
    group_port();
    group_values();
    group_layout();
    group_lock();
    group_use();
    if (argc == 2) {
        FILE *g = fopen(argv[1], "r");
        if (g) {
            static char gold[4096][256];
            int gn = 0;
            while (gn < 4096 && fgets(gold[gn], sizeof gold[gn], g)) {
                size_t l = strlen(gold[gn]);
                if (l && gold[gn][l-1] == '\n') gold[gn][l-1] = 0;
                gn++;
            }
            fclose(g);
            int gi = 0, bad = 0, matched = 0;
            char *p = outbuf;
            while (p < outbuf + outlen) {
                char *nl = memchr(p, '\n', (size_t)(outbuf + outlen - p));
                size_t len = nl ? (size_t)(nl - p) : (size_t)(outbuf + outlen - p);
                if (len >= 3 && !strncmp(p, "F71", 3)) {
                    int ok = gi < gn && strlen(gold[gi]) == len && !strncmp(gold[gi], p, len);
                    if (ok) matched++; else { bad++; fprintf(stderr, "DIFF line %d: [%.*s]\n", gi + 1, (int)len, p); }
                    gi++;
                }
                p += len + (nl ? 1 : 0);
            }
            fprintf(stderr, "F71-REPORT golden=%d matched=%d bad=%d\n", gn, matched, bad);
        }
    }
    return 0;
}
