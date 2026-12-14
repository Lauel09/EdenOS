/* SPDX-License-Identifier: MPL-2.0 */
/* P4-iosurface-portlife: <2s host-vs-guest differential probe for kernel-backed
 * IOSurface Mach send-right lifecycle (IOSurfacePortToken + IKOT_IOKIT_IDENT +
 * MACH_NOTIFY_NO_SENDERS). Public SDK API only; deterministic output.
 *
 * Checks:
 *   1. PORT_TYPE_SEND_ONLY: distinct MACH_PORT_TYPE_SEND rights (no RECEIVE),
 *      local use count unchanged, IsInUse == 1, invalid/non-token port -> NULL.
 *   2. INDEPENDENT_TOKEN_DEALLOC: deallocating p1 leaves IsInUse == 1 while p2
 *      lives; deallocating p2 drops IsInUse == 0 synchronously (no sleep).
 *   3. CREATOR_DEATH_SURVIVAL: exec'd child creates global surface, sends port
 *      with MOVE_SEND, releases CFRef, and _exit(7); after waitpid, port is
 *      still MACH_PORT_TYPE_SEND (not DEAD_NAME), LookupFromMachPort succeeds
 *      with intact pixel 0x4544454E, IsInUse == 1; deallocating port drops
 *      IsInUse == 0 synchronously and CFRelease destroys the surface.
 *   4. NON_GLOBAL_PORT_TRANSFER: exec'd child creates non-global surface, sends
 *      port with MOVE_SEND, _exit(0); parent cannot Lookup(id), can
 *      LookupFromMachPort(port) with intact pixel 0xCAFE1234, and deallocating
 *      the port drops IsInUse == 0 synchronously.
 */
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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAGIC_GLOBAL   0x4544454Eu
#define MAGIC_NONGLOB  0xCAFE1234u

static mach_port_t get_bootport(void)
{
    mach_port_t bp = MACH_PORT_NULL;
    kern_return_t kr = task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp);
    return kr == KERN_SUCCESS ? bp : bootstrap_port;
}

static void put_num(CFMutableDictionaryRef d, CFStringRef k, long long v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &v);
    CFDictionarySetValue(d, k, n);
    CFRelease(n);
}

static IOSurfaceRef make_surf(long long w, long long h, int is_global)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    put_num(d, kIOSurfaceWidth, w);
    put_num(d, kIOSurfaceHeight, h);
    put_num(d, kIOSurfaceBytesPerElement, 4);
    put_num(d, kIOSurfacePixelFormat, 0x42475241LL);
    if (is_global)
        CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

static int send_port_move(mach_port_t dest, mach_port_t port)
{
    struct {
        mach_msg_header_t h;
        mach_msg_body_t b;
        mach_msg_port_descriptor_t d[1];
    } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    msg.h.msgh_remote_port = dest;
    msg.h.msgh_id = 0x5034;
    msg.b.msgh_descriptor_count = 1;
    msg.d[0].name = port;
    msg.d[0].disposition = MACH_MSG_TYPE_MOVE_SEND;
    msg.d[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.h.msgh_size = sizeof(msg);
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
        sizeof(msg), 0, MACH_PORT_NULL, 1500, MACH_PORT_NULL) == KERN_SUCCESS;
}

static int recv_port(mach_port_t rp, mach_port_t *out)
{
    struct {
        mach_msg_header_t h;
        mach_msg_body_t b;
        mach_msg_port_descriptor_t d[1];
        char trailer[128];
    } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_local_port = rp;
    msg.h.msgh_size = sizeof(msg);
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
        0, sizeof(msg), rp, 1500, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS || msg.b.msgh_descriptor_count != 1)
        return 0;
    *out = msg.d[0].name;
    return 1;
}

static int wait_rc(pid_t pid)
{
    int st = 0;
    if (waitpid(pid, &st, 0) < 0)
        return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -2;
}

static int child_creator(const char *svc, const char *wfd_s, int is_global, uint32_t magic, int exit_code)
{
    IOSurfaceRef s = make_surf(is_global ? 32 : 16, is_global ? 32 : 16, is_global);
    if (!s)
        _exit(91);
    IOSurfaceLock(s, 0, NULL);
    uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(s);
    if (base)
        base[0] = magic;
    IOSurfaceUnlock(s, 0, NULL);

    mach_port_t sp = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(get_bootport(), svc, &sp);
    mach_port_t p = IOSurfaceCreateMachPort(s);
    int sent = (kr == KERN_SUCCESS && sp != MACH_PORT_NULL && p != MACH_PORT_NULL)
        ? send_port_move(sp, p) : 0;
    if (sp != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), sp);

    uint64_t sid = (uint64_t)IOSurfaceGetID(s);
    ssize_t wr = write(atoi(wfd_s), &sid, sizeof(sid));
    (void)wr;

    CFRelease(s);
    _exit(sent ? exit_code : 92);
}

static int setup_rendezvous(const char *tag, mach_port_t *rp_out, char *svc_buf, size_t svc_sz)
{
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS)
        return 0;
    if (mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
        return 0;
    }
    snprintf(svc_buf, svc_sz, "p4.iosurf.%s.%d", tag, (int)getpid());
    if (bootstrap_register(get_bootport(), svc_buf, rp) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), rp);
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
        return 0;
    }
    *rp_out = rp;
    return 1;
}

static void teardown_rendezvous(mach_port_t rp)
{
    if (rp != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), rp);
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
    }
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "creator") == 0)
        return child_creator(argv[2], argv[3], 1, MAGIC_GLOBAL, 7);
    if (argc == 4 && strcmp(argv[1], "ngcreator") == 0)
        return child_creator(argv[2], argv[3], 0, MAGIC_NONGLOB, 0);

    printf("P4-PORTLIFE-BEGIN\n");

    /* Check 1: PORT_TYPE_SEND_ONLY */
    IOSurfaceRef s = make_surf(64, 64, 1);
    int use0 = s ? IOSurfaceGetUseCount(s) : -1;
    int inuse0 = s ? (int)IOSurfaceIsInUse(s) : -1;
    mach_port_t p1 = s ? IOSurfaceCreateMachPort(s) : MACH_PORT_NULL;
    mach_port_t p2 = s ? IOSurfaceCreateMachPort(s) : MACH_PORT_NULL;
    mach_port_type_t t1 = 0, t2 = 0;
    kern_return_t kr1 = p1 ? mach_port_type(mach_task_self(), p1, &t1) : KERN_FAILURE;
    kern_return_t kr2 = p2 ? mach_port_type(mach_task_self(), p2, &t2) : KERN_FAILURE;
    IOSurfaceRef lp1 = p1 ? IOSurfaceLookupFromMachPort(p1) : NULL;
    int lp1_same = (lp1 && s && IOSurfaceGetID(lp1) == IOSurfaceGetID(s)) ? 1 : 0;
    if (lp1) CFRelease(lp1);

    /* Non-token port and MACH_PORT_NULL must fail lookup cleanly */
    IOSurfaceRef lnull = IOSurfaceLookupFromMachPort(MACH_PORT_NULL);
    mach_port_t dummy = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &dummy);
    mach_port_insert_right(mach_task_self(), dummy, dummy, MACH_MSG_TYPE_MAKE_SEND);
    IOSurfaceRef ldummy = dummy ? IOSurfaceLookupFromMachPort(dummy) : NULL;
    if (ldummy) CFRelease(ldummy);
    if (dummy) {
        mach_port_deallocate(mach_task_self(), dummy);
        mach_port_mod_refs(mach_task_self(), dummy, MACH_PORT_RIGHT_RECEIVE, -1);
    }

    printf("CHECK1 create=%d use0=%d inuse0=%d p1=%d p2=%d distinct=%d p1_send_only=%d p2_send_only=%d use_after=%d inuse_after=%d lookup=%d null_rej=%d dummy_rej=%d\n",
        s != NULL, use0, inuse0, p1 != MACH_PORT_NULL, p2 != MACH_PORT_NULL,
        (p1 != MACH_PORT_NULL && p2 != MACH_PORT_NULL && p1 != p2),
        (kr1 == KERN_SUCCESS && t1 == MACH_PORT_TYPE_SEND),
        (kr2 == KERN_SUCCESS && t2 == MACH_PORT_TYPE_SEND),
        s ? IOSurfaceGetUseCount(s) : -1,
        s ? (int)IOSurfaceIsInUse(s) : -1,
        lp1_same, lnull == NULL, ldummy == NULL);

    /* Check 2: INDEPENDENT_TOKEN_DEALLOC (synchronous MACH_NOTIFY_NO_SENDERS) */
    if (p1) mach_port_deallocate(mach_task_self(), p1);
    int inuse_after_p1 = s ? (int)IOSurfaceIsInUse(s) : -1;
    if (p2) mach_port_deallocate(mach_task_self(), p2);
    int inuse_after_p2 = s ? (int)IOSurfaceIsInUse(s) : -1;
    printf("CHECK2 inuse_after_p1=%d inuse_after_p2=%d\n", inuse_after_p1, inuse_after_p2);
    if (s) CFRelease(s);

    /* Check 3: CREATOR_DEATH_SURVIVAL (global surface, creator _exit(7)) */
    {
        mach_port_t rp = MACH_PORT_NULL;
        char svc[64];
        int reg_ok = setup_rendezvous("glob", &rp, svc, sizeof(svc));
        int pfd[2] = {-1, -1};
        int pipe_ok = (pipe(pfd) == 0);
        char wbuf[16];
        snprintf(wbuf, sizeof(wbuf), "%d", pfd[1]);
        fflush(stdout);
        pid_t pid = (reg_ok && pipe_ok) ? fork() : -1;
        if (pid == 0) {
            close(pfd[0]);
            execl(argv[0], argv[0], "creator", svc, wbuf, (char *)NULL);
            _exit(127);
        }
        if (pfd[1] >= 0) close(pfd[1]);
        mach_port_t bport = MACH_PORT_NULL;
        int got_port = (pid > 0) ? recv_port(rp, &bport) : 0;
        uint64_t bid = 0;
        ssize_t rd = (pfd[0] >= 0) ? read(pfd[0], &bid, sizeof(bid)) : -1;
        if (pfd[0] >= 0) close(pfd[0]);
        int rc = (pid > 0) ? wait_rc(pid) : -1;
        teardown_rendezvous(rp);

        mach_port_type_t bt = 0;
        kern_return_t bkr = bport ? mach_port_type(mach_task_self(), bport, &bt) : KERN_FAILURE;
        IOSurfaceRef bl = bport ? IOSurfaceLookupFromMachPort(bport) : NULL;
        uint32_t pix = 0;
        if (bl) {
            IOSurfaceLock(bl, kIOSurfaceLockReadOnly, NULL);
            uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(bl);
            if (base) pix = base[0];
            IOSurfaceUnlock(bl, kIOSurfaceLockReadOnly, NULL);
        }
        int inuse_dead = bl ? (int)IOSurfaceIsInUse(bl) : -1;
        int use_dead = bl ? IOSurfaceGetUseCount(bl) : -1;
        if (bport) mach_port_deallocate(mach_task_self(), bport);
        int inuse_dealloc = bl ? (int)IOSurfaceIsInUse(bl) : -1;
        int same_id = (bl && rd == (ssize_t)sizeof(bid) && (uint64_t)IOSurfaceGetID(bl) == bid);
        if (bl) CFRelease(bl);
        int freed = 0;
        for (int tries = 0; tries < 50; tries++) {
            IOSurfaceRef after_rel = bid ? IOSurfaceLookup((IOSurfaceID)bid) : NULL;
            if (after_rel == NULL) {
                freed = 1;
                break;
            }
            CFRelease(after_rel);
            usleep(1000);
        }

        printf("CHECK3 rc=%d recv=%d send_only=%d lookup=%d sameid=%d pix=%08x use_dead=%d inuse_dead=%d inuse_dealloc=%d freed=%d\n",
            rc, got_port, (bkr == KERN_SUCCESS && bt == MACH_PORT_TYPE_SEND),
            bl != NULL, same_id, pix, use_dead, inuse_dead, inuse_dealloc, freed);
    }

    /* Check 4: NON_GLOBAL_PORT_TRANSFER */
    {
        mach_port_t rp = MACH_PORT_NULL;
        char svc[64];
        int reg_ok = setup_rendezvous("ng", &rp, svc, sizeof(svc));
        int pfd[2] = {-1, -1};
        int pipe_ok = (pipe(pfd) == 0);
        char wbuf[16];
        snprintf(wbuf, sizeof(wbuf), "%d", pfd[1]);
        fflush(stdout);
        pid_t pid = (reg_ok && pipe_ok) ? fork() : -1;
        if (pid == 0) {
            close(pfd[0]);
            execl(argv[0], argv[0], "ngcreator", svc, wbuf, (char *)NULL);
            _exit(127);
        }
        if (pfd[1] >= 0) close(pfd[1]);
        mach_port_t ngport = MACH_PORT_NULL;
        int got_port = (pid > 0) ? recv_port(rp, &ngport) : 0;
        uint64_t ngid = 0;
        ssize_t rd = (pfd[0] >= 0) ? read(pfd[0], &ngid, sizeof(ngid)) : -1;
        if (pfd[0] >= 0) close(pfd[0]);
        int rc = (pid > 0) ? wait_rc(pid) : -1;
        teardown_rendezvous(rp);

        IOSurfaceRef by_id = ngid ? IOSurfaceLookup((IOSurfaceID)ngid) : NULL;
        int id_rej = (by_id == NULL);
        if (by_id) CFRelease(by_id);

        IOSurfaceRef by_port = ngport ? IOSurfaceLookupFromMachPort(ngport) : NULL;
        uint32_t pix = 0;
        if (by_port) {
            IOSurfaceLock(by_port, kIOSurfaceLockReadOnly, NULL);
            uint32_t *base = (uint32_t *)IOSurfaceGetBaseAddress(by_port);
            if (base) pix = base[0];
            IOSurfaceUnlock(by_port, kIOSurfaceLockReadOnly, NULL);
        }
        int inuse_before = by_port ? (int)IOSurfaceIsInUse(by_port) : -1;
        if (ngport) mach_port_deallocate(mach_task_self(), ngport);
        int inuse_after = by_port ? (int)IOSurfaceIsInUse(by_port) : -1;
        int same_id = (by_port && rd == (ssize_t)sizeof(ngid) && (uint64_t)IOSurfaceGetID(by_port) == ngid);
        if (by_port) CFRelease(by_port);

        printf("CHECK4 rc=%d recv=%d id_rej=%d port_ok=%d sameid=%d pix=%08x inuse_before=%d inuse_after=%d\n",
            rc, got_port, id_rej, by_port != NULL, same_id, pix, inuse_before, inuse_after);
    }

    printf("P4-PORTLIFE-END\n");
    fflush(stdout);
    return 0;
}
