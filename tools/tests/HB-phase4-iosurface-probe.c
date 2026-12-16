/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-phase4-iosurface-probe.c: Host-vs-guest differential probe for Phase 4
 * Pillar B (W8) — real IOSurface cross-process Mach ports.
 *
 * Verifies:
 *   1. CREATE_AND_PORT: non-global IOSurfaceCreate -> IOSurfaceCreateMachPort
 *      (send-only right, isInUse=1, NULL/special/plain-port rejection, port
 *      name reuse non-aliasing).
 *   2. CROSS_PROC_BIDIR_RW: Mach IPC send of IOSurface Mach port to exec'd
 *      child -> IOSurfaceLookupFromMachPort -> bidirectional shared pixel
 *      read/write + seed propagation across processes.
 *   3. NON_GLOBAL_ISOLATION: non-global surface ID rejected by IOSurfaceLookup
 *      in a fresh exec'd process without the Mach port.
 *   4. CREATOR_DEATH_SURVIVAL: exec'd creator sends Mach port and exits;
 *      receiver looks up surface after waitpid and reads intact pixels.
 *   5. PORT_DEALLOC_USECOUNT: IOSurfaceIsInUse 0->1 on CreateMachPort,
 *      returns 1->0 after last send right is deallocated (NO_SENDERS).
 *   6. INPROC_LOOKUP_REFCOUNT: in-process Lookup + LookupFromMachPort wrapper
 *      refcount balance (releasing wrapper keeps original usable for
 *      CreateMachPort).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#if __has_include(<bootstrap.h>)
#include <bootstrap.h>
#else
extern mach_port_t bootstrap_port;
kern_return_t bootstrap_register(mach_port_t bp, const char *service_name, mach_port_t sp);
kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
#endif

static mach_port_t get_bootport(void) {
    mach_port_t bp = MACH_PORT_NULL;
    kern_return_t kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp);
    return (kr == KERN_SUCCESS && MACH_PORT_VALID(bp)) ? bp : bootstrap_port;
}

static IOSurfaceRef make_surface(uint32_t w, uint32_t h, int is_global) {
    int32_t iw = (int32_t)w, ih = (int32_t)h, bpe = 4;
    uint32_t pf = 'BGRA';
    CFNumberRef nw = CFNumberCreate(NULL, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(NULL, kCFNumberSInt32Type, &ih);
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberSInt32Type, &bpe);
    CFNumberRef np = CFNumberCreate(NULL, kCFNumberSInt32Type, &pf);
    const void *keys[5] = {
        kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
        kIOSurfacePixelFormat, kIOSurfaceIsGlobal
    };
    const void *vals[5] = { nw, nh, nb, np, is_global ? kCFBooleanTrue : kCFBooleanFalse };
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, vals, is_global ? 5 : 4,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d); CFRelease(nw); CFRelease(nh); CFRelease(nb); CFRelease(np);
    return s;
}

struct port_msg_tx {
    mach_msg_header_t h;
    mach_msg_body_t b;
    mach_msg_port_descriptor_t d;
    uint32_t tag;
};

struct port_msg_rx {
    mach_msg_header_t h;
    mach_msg_body_t b;
    mach_msg_port_descriptor_t d;
    uint32_t tag;
    char trailer[128];
};

static int send_port_msg(mach_port_t dst, mach_port_t port_to_send, mach_msg_type_name_t disp,
                         mach_port_t reply_port, uint32_t tag) {
    struct port_msg_tx msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX |
        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, reply_port ? MACH_MSG_TYPE_MAKE_SEND_ONCE : 0);
    msg.h.msgh_size = sizeof(msg);
    msg.h.msgh_remote_port = dst;
    msg.h.msgh_local_port = reply_port;
    msg.h.msgh_id = 0x50344201;
    msg.b.msgh_descriptor_count = 1;
    msg.d.name = port_to_send;
    msg.d.disposition = disp;
    msg.d.type = MACH_MSG_PORT_DESCRIPTOR;
    msg.tag = tag;
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                    MACH_PORT_NULL, 5000, MACH_PORT_NULL) == KERN_SUCCESS;
}

static int recv_port_msg(mach_port_t rcv, mach_port_t *out_port, mach_port_t *out_reply, uint32_t *out_tag) {
    struct port_msg_rx msg;
    memset(&msg, 0, sizeof(msg));
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(msg),
                                rcv, 5000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) return 0;
    if (!(msg.h.msgh_bits & MACH_MSGH_BITS_COMPLEX) || msg.b.msgh_descriptor_count < 1) return 0;
    if (out_port) *out_port = msg.d.name;
    if (out_reply) *out_reply = msg.h.msgh_remote_port;
    if (out_tag) *out_tag = msg.tag;
    return 1;
}

struct ack_msg_tx {
    mach_msg_header_t h;
    uint32_t vals[8];
};

struct ack_msg_rx {
    mach_msg_header_t h;
    uint32_t vals[8];
    char trailer[128];
};

static int send_ack(mach_port_t reply_so, const uint32_t vals[8]) {
    struct ack_msg_tx msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_MOVE_SEND_ONCE);
    msg.h.msgh_size = sizeof(msg);
    msg.h.msgh_remote_port = reply_so;
    msg.h.msgh_id = 0x50344202;
    memcpy(msg.vals, vals, sizeof(msg.vals));
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                    MACH_PORT_NULL, 5000, MACH_PORT_NULL) == KERN_SUCCESS;
}

static int recv_ack(mach_port_t rcv, uint32_t vals[8]) {
    struct ack_msg_rx msg;
    memset(&msg, 0, sizeof(msg));
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(msg),
                                rcv, 5000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) return 0;
    memcpy(vals, msg.vals, sizeof(msg.vals));
    return 1;
}

static pid_t spawn_self(const char *argv0, const char *mode, const char *arg1) {
    pid_t pid = fork();
    if (pid == 0) {
        char *av[4] = { (char *)argv0, (char *)mode, (char *)arg1, NULL };
        execvp(argv0, av);
        _exit(127);
    }
    return pid;
}

static int wait_child(pid_t pid) {
    int st = 0;
    if (pid <= 0) return -1;
    while (waitpid(pid, &st, 0) < 0) {
        /* retry EINTR */
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int child_rw(const char *svc) {
    mach_port_t sp = MACH_PORT_NULL;
    if (bootstrap_look_up(get_bootport(), svc, &sp) != KERN_SUCCESS) return 2;

    /* Create a receive port to get the IOSurface Mach port from parent. */
    mach_port_t rcv = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rcv) != KERN_SUCCESS) return 3;
    if (mach_port_insert_right(mach_task_self(), rcv, rcv, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) return 4;

    /* Send our receive port's send right to parent so parent can send us the IOSurface port. */
    if (!send_port_msg(sp, rcv, MACH_MSG_TYPE_COPY_SEND, MACH_PORT_NULL, 0x11)) return 5;

    mach_port_t surf_port = MACH_PORT_NULL, reply_so = MACH_PORT_NULL;
    uint32_t tag = 0;
    if (!recv_port_msg(rcv, &surf_port, &reply_so, &tag)) return 6;

    uint32_t res[8] = {0};
    IOSurfaceRef s = IOSurfaceLookupFromMachPort(surf_port);
    if (s) {
        res[0] = (uint32_t)IOSurfaceGetWidth(s);
        res[1] = (uint32_t)IOSurfaceGetHeight(s);
        res[2] = (uint32_t)IOSurfaceGetBytesPerRow(s);
        res[3] = (uint32_t)IOSurfaceGetPixelFormat(s);

        uint32_t seed_r = 0;
        IOSurfaceLock(s, kIOSurfaceLockReadOnly, &seed_r);
        uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(s);
        size_t stride = IOSurfaceGetBytesPerRow(s) / 4;
        uint32_t p0 = base[0];
        uint32_t p1 = base[15 * stride + 7];
        uint32_t p2 = base[31 * stride + 63];
        IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);

        res[4] = (p0 == 0xDEADBEEFu && p1 == 0x11223344u && p2 == 0xA5A55A5Au) ? 1u : 0u;
        res[5] = seed_r;

        /* Write back new pixels under write lock so parent observes them. */
        uint32_t seed_w = 0;
        IOSurfaceLock(s, 0, &seed_w);
        base = (uint32_t *)IOSurfaceGetBaseAddress(s);
        base[0] = 0xCAFEBABEu;
        base[15 * stride + 7] = 0x55667788u;
        base[31 * stride + 63] = 0x99AABBCCu;
        IOSurfaceUnlock(s, 0, &seed_w);
        res[6] = seed_w;
        res[7] = (uint32_t)IOSurfaceIsInUse(s);
        CFRelease(s);
    }
    mach_port_deallocate(mach_task_self(), surf_port);
    send_ack(reply_so, res);
    mach_port_mod_refs(mach_task_self(), rcv, MACH_PORT_RIGHT_RECEIVE, -1);
    mach_port_deallocate(mach_task_self(), sp);
    return 0;
}

static int child_noglobal(const char *id_str) {
    IOSurfaceID id = (IOSurfaceID)strtoul(id_str, NULL, 10);
    IOSurfaceRef s = IOSurfaceLookup(id);
    if (s) {
        CFRelease(s);
        return 1; /* unexpected lookup success */
    }
    return 0;
}

static int child_creator(const char *svc) {
    mach_port_t sp = MACH_PORT_NULL;
    if (bootstrap_look_up(get_bootport(), svc, &sp) != KERN_SUCCESS) return 2;

    IOSurfaceRef s = make_surface(64, 32, 0);
    if (!s) return 3;

    IOSurfaceLock(s, 0, NULL);
    uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(s);
    size_t stride = IOSurfaceGetBytesPerRow(s) / 4;
    base[0] = 0xF00DCAFEu;
    base[15 * stride + 3] = 0x0BADF00Du;
    IOSurfaceUnlock(s, 0, NULL);

    mach_port_t p = IOSurfaceCreateMachPort(s);
    if (!MACH_PORT_VALID(p)) { CFRelease(s); return 4; }

    int ok = send_port_msg(sp, p, MACH_MSG_TYPE_COPY_SEND, MACH_PORT_NULL, 0x22);
    mach_port_deallocate(mach_task_self(), p);
    CFRelease(s);
    mach_port_deallocate(mach_task_self(), sp);
    return ok ? 0 : 5;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--child-rw") == 0) return child_rw(argv[2]);
    if (argc >= 3 && strcmp(argv[1], "--child-noglobal") == 0) return child_noglobal(argv[2]);
    if (argc >= 3 && strcmp(argv[1], "--child-creator") == 0) return child_creator(argv[2]);

    /* 1. CREATE_AND_PORT */
    IOSurfaceRef s = make_surface(64, 32, 0);
    if (!s) { printf("FAIL create\n"); return 1; }
    size_t w = IOSurfaceGetWidth(s), h = IOSurfaceGetHeight(s);
    size_t bpe = IOSurfaceGetBytesPerElement(s), bpr = IOSurfaceGetBytesPerRow(s);
    size_t alloc = IOSurfaceGetAllocSize(s);
    uint32_t pf = IOSurfaceGetPixelFormat(s);
    uint32_t seed0 = IOSurfaceGetSeed(s);
    int inuse0 = IOSurfaceIsInUse(s) ? 1 : 0;

    uint32_t seed1 = 0;
    IOSurfaceLock(s, 0, &seed1);
    uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(s);
    size_t stride = bpr / 4;
    base[0] = 0xDEADBEEFu;
    base[15 * stride + 7] = 0x11223344u;
    base[31 * stride + 63] = 0xA5A55A5Au;
    IOSurfaceUnlock(s, 0, NULL);

    mach_port_t p = IOSurfaceCreateMachPort(s);
    mach_port_urefs_t srefs = 0, rrefs = 0;
    int has_send = (MACH_PORT_VALID(p) &&
        mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &srefs) == KERN_SUCCESS && srefs > 0) ? 1 : 0;
    int has_recv = (MACH_PORT_VALID(p) &&
        mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE, &rrefs) == KERN_SUCCESS && rrefs > 0) ? 1 : 0;
    int inuse_port = IOSurfaceIsInUse(s) ? 1 : 0;

    /* Invalid / special / plain port rejection */
    int null_rej = (IOSurfaceLookupFromMachPort(MACH_PORT_NULL) == NULL) ? 1 : 0;
    int task_rej = (IOSurfaceLookupFromMachPort(mach_task_self()) == NULL) ? 1 : 0;
    mach_port_t plain = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &plain);
    mach_port_insert_right(mach_task_self(), plain, plain, MACH_MSG_TYPE_MAKE_SEND);
    int plain_rej = (IOSurfaceLookupFromMachPort(plain) == NULL) ? 1 : 0;
    mach_port_destroy(mach_task_self(), plain);

    printf("P4_CREATE w=%zu h=%zu bpe=%zu bpr=%zu alloc=%zu pf=%08x seed0=%u seed1=%u inuse0=%d\n",
           w, h, bpe, bpr, alloc, pf, seed0, seed1, inuse0);
    printf("P4_PORT valid=%d send=%d recv=%d inuse_port=%d null_rej=%d task_rej=%d plain_rej=%d\n",
           MACH_PORT_VALID(p) ? 1 : 0, has_send, has_recv, inuse_port, null_rej, task_rej, plain_rej);

    /* 2. CROSS_PROC_BIDIR_RW */
    char svc1[96];
    snprintf(svc1, sizeof(svc1), "org.eden.p4.iosurf.rw.%d", (int)getpid());
    mach_port_t srv1 = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &srv1);
    mach_port_insert_right(mach_task_self(), srv1, srv1, MACH_MSG_TYPE_MAKE_SEND);
    kern_return_t bkr1 = bootstrap_register(get_bootport(), svc1, srv1);

    pid_t pid1 = spawn_self(argv[0], "--child-rw", svc1);
    mach_port_t child_rcv = MACH_PORT_NULL;
    int got_child = (bkr1 == KERN_SUCCESS) && recv_port_msg(srv1, &child_rcv, NULL, NULL);

    mach_port_t ack_rcv = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &ack_rcv);
    int sent_surf = got_child && send_port_msg(child_rcv, p, MACH_MSG_TYPE_COPY_SEND, ack_rcv, 0x33);

    uint32_t cres[8] = {0};
    int got_ack = sent_surf && recv_ack(ack_rcv, cres);
    int rc1 = wait_child(pid1);

    uint32_t pseed_after = IOSurfaceGetSeed(s);
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, NULL);
    base = (uint32_t *)IOSurfaceGetBaseAddress(s);
    int child_pix_ok = (base[0] == 0xCAFEBABEu &&
                        base[15 * stride + 7] == 0x55667788u &&
                        base[31 * stride + 63] == 0x99AABBCCu) ? 1 : 0;
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);

    printf("P4_XPROC_RW rc=%d got_ack=%d cw=%u ch=%u cbpr=%u cpf=%08x parent_pix_ok=%u cseed_r=%u cseed_w=%u cinuse=%u pseed_after=%u child_pix_ok=%d\n",
           rc1, got_ack, cres[0], cres[1], cres[2], cres[3], cres[4], cres[5], cres[6], cres[7],
           pseed_after, child_pix_ok);

    if (MACH_PORT_VALID(child_rcv)) mach_port_deallocate(mach_task_self(), child_rcv);
    mach_port_destroy(mach_task_self(), ack_rcv);
    mach_port_destroy(mach_task_self(), srv1);

    /* 3. NON_GLOBAL_ISOLATION */
    char idbuf[32];
    snprintf(idbuf, sizeof(idbuf), "%u", (unsigned)IOSurfaceGetID(s));
    int rc_ng = wait_child(spawn_self(argv[0], "--child-noglobal", idbuf));
    printf("P4_NONGLOBAL_ISOLATION child_rc=%d\n", rc_ng);

    /* 4. CREATOR_DEATH_SURVIVAL */
    char svc2[96];
    snprintf(svc2, sizeof(svc2), "org.eden.p4.iosurf.surv.%d", (int)getpid());
    mach_port_t srv2 = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &srv2);
    mach_port_insert_right(mach_task_self(), srv2, srv2, MACH_MSG_TYPE_MAKE_SEND);
    kern_return_t bkr2 = bootstrap_register(get_bootport(), svc2, srv2);

    pid_t pid2 = spawn_self(argv[0], "--child-creator", svc2);
    mach_port_t surv_port = MACH_PORT_NULL;
    int got_surv = (bkr2 == KERN_SUCCESS) && recv_port_msg(srv2, &surv_port, NULL, NULL);
    int rc2 = wait_child(pid2);

    int surv_ok = 0;
    size_t sw = 0, sh = 0;
    if (got_surv && MACH_PORT_VALID(surv_port)) {
        IOSurfaceRef s2 = IOSurfaceLookupFromMachPort(surv_port);
        if (s2) {
            sw = IOSurfaceGetWidth(s2);
            sh = IOSurfaceGetHeight(s2);
            IOSurfaceLock(s2, kIOSurfaceLockReadOnly, NULL);
            uint32_t *b2 = (uint32_t *)IOSurfaceGetBaseAddress(s2);
            size_t st2 = IOSurfaceGetBytesPerRow(s2) / 4;
            surv_ok = (b2[0] == 0xF00DCAFEu && b2[15 * st2 + 3] == 0x0BADF00Du) ? 1 : 0;
            IOSurfaceUnlock(s2, kIOSurfaceLockReadOnly, NULL);
            CFRelease(s2);
        }
        mach_port_deallocate(mach_task_self(), surv_port);
    }
    mach_port_destroy(mach_task_self(), srv2);
    printf("P4_CREATOR_DEATH rc=%d got_port=%d sw=%zu sh=%zu pix_ok=%d\n",
           rc2, got_surv, sw, sh, surv_ok);

    /* 5. PORT_DEALLOC_USECOUNT + PORT_REUSE_NONALIAS */
    mach_port_t p_old_name = p;
    mach_port_deallocate(mach_task_self(), p);
    int dead_rej = (IOSurfaceLookupFromMachPort(p_old_name) == NULL) ? 1 : 0;
    int inuse_after_dealloc = 1;
    for (int i = 0; i < 40; i++) {
        if (!IOSurfaceIsInUse(s)) { inuse_after_dealloc = 0; break; }
        usleep(10000);
    }
    /* Allocate a fresh plain port to test name reuse non-aliasing */
    mach_port_t reuse_port = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reuse_port);
    mach_port_insert_right(mach_task_self(), reuse_port, reuse_port, MACH_MSG_TYPE_MAKE_SEND);
    int reuse_rej = (IOSurfaceLookupFromMachPort(reuse_port) == NULL) ? 1 : 0;
    mach_port_destroy(mach_task_self(), reuse_port);

    printf("P4_PORT_DEALLOC dead_rej=%d inuse_after=%d reuse_rej=%d\n",
           dead_rej, inuse_after_dealloc, reuse_rej);

    /* 6. INPROC_LOOKUP_REFCOUNT */
    IOSurfaceRef w1 = IOSurfaceLookup(IOSurfaceGetID(s));
    int w1_ok = (w1 != NULL && w1 != s && IOSurfaceGetID(w1) == IOSurfaceGetID(s)) ? 1 : 0;
    if (w1) CFRelease(w1);
    mach_port_t p2 = IOSurfaceCreateMachPort(s);
    IOSurfaceRef w2 = MACH_PORT_VALID(p2) ? IOSurfaceLookupFromMachPort(p2) : NULL;
    int w2_ok = (w2 != NULL && w2 != s && IOSurfaceGetID(w2) == IOSurfaceGetID(s)) ? 1 : 0;
    if (w2) CFRelease(w2);
    if (MACH_PORT_VALID(p2)) mach_port_deallocate(mach_task_self(), p2);
    mach_port_t p3 = IOSurfaceCreateMachPort(s);
    int p3_ok = MACH_PORT_VALID(p3) ? 1 : 0;
    if (MACH_PORT_VALID(p3)) mach_port_deallocate(mach_task_self(), p3);
    CFRelease(s);

    printf("P4_INPROC_REFCOUNT w1_ok=%d w2_ok=%d p3_ok=%d\n", w1_ok, w2_ok, p3_ok);
    printf("HB-PHASE4-IOSURFACE-PASS\n");
    return 0;
}
