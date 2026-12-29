/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host ThreadSanitizer test for GitHub #354: several threads create, name,
 * read, move and close SkyLight windows through the real SkyLight.c tables.
 * A small Mach fake server answers the window RPCs so the test needs no VM.
 */
#include "../../../../Frameworks/SkyLight/SkyLight.c"

#include <stdatomic.h>

#define NTHREADS 4
#define NITERS 60

static mach_port_t g_fake_port = MACH_PORT_NULL;
static atomic_int g_fake_stop;
static atomic_uint g_next_wid = 1000;
static atomic_int g_fails;

static void *fake_server(void *arg) {
    (void)arg;
    uint8_t buf[2048] __attribute__((aligned(8)));
    while (!atomic_load(&g_fake_stop)) {
        memset(buf, 0, sizeof(buf));
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        if (mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), g_fake_port, 50,
                     MACH_PORT_NULL) != KERN_SUCCESS)
            continue;
        if (h->msgh_remote_port == MACH_PORT_NULL)
            continue;
        uint32_t rep[32] __attribute__((aligned(8)));
        memset(rep, 0, sizeof(rep));
        mach_msg_header_t *rh = (mach_msg_header_t *)rep;
        rh->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
        rh->msgh_remote_port = h->msgh_remote_port;
        rh->msgh_local_port = MACH_PORT_NULL;
        rh->msgh_id = h->msgh_id + 100;
        if (h->msgh_id == 30263) {
            rep[6] = 1;              /* window port descriptor count */
            rep[7] = MACH_PORT_NULL; /* no server window port needed */
            rep[12] = atomic_fetch_add(&g_next_wid, 1);
            rh->msgh_size = 24 + 7 * 4;
        } else {
            rh->msgh_size = sizeof(mach_msg_header_t);
        }
        mach_msg(rh, MACH_SEND_MSG | MACH_SEND_TIMEOUT, rh->msgh_size, 0, MACH_PORT_NULL, 100,
                 MACH_PORT_NULL);
    }
    return NULL;
}

static CGSConnectionID add_fake_connection(void) {
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p) != KERN_SUCCESS ||
        mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
        fprintf(stderr, "fake connection port failed\n");
        exit(1);
    }
    g_fake_port = p;
    CGSConnectionID cid = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_CONN; i++) {
        if (!sls_conns[i].used) {
            memset(&sls_conns[i], 0, sizeof(sls_conns[i]));
            sls_conns[i].used = 1;
            sls_conns[i].cid = sls_next_id++;
            sls_conns[i].port[0] = p;
            sls_conns[i].event = MACH_PORT_NULL;
            cid = sls_conns[i].cid;
            break;
        }
    }
    pthread_mutex_unlock(&sls_lock);
    if (cid == 0) {
        fprintf(stderr, "no connection slot\n");
        exit(1);
    }
    return cid;
}

static CGSWindowID create_window(CGSConnectionID cid, float x, float y) {
    CGRect r = CGRectMake(0, 0, 120, 80);
    CGSRegionRef region = NULL;
    if (SLSNewRegionWithRect(&r, &region) != kSLSErrorSuccess)
        return 0;
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 1, x, y, region, &wid);
    SLSReleaseRegion(region);
    return rc == kSLSErrorSuccess ? wid : 0;
}

struct worker_arg {
    int id;
    CGSConnectionID cid;
    CGSWindowID shared;
};

static void *worker(void *vp) {
    struct worker_arg *a = vp;
    for (int i = 0; i < NITERS; i++) {
        CGSWindowID wid = create_window(a->cid, (float)a->id, (float)i);
        if (wid == 0) {
            atomic_fetch_add(&g_fails, 1);
            continue;
        }

        CFStringRef title = CFStringCreateWithFormat(NULL, NULL, CFSTR("window-%d-%d"), a->id, i);
        CFStringRef shared_title =
            CFStringCreateWithFormat(NULL, NULL, CFSTR("shared-%d-%d"), a->id, i);
        SLSSetWindowTitle(a->cid, wid, title);
        SLSSetWindowTitle(a->cid, a->shared, shared_title);

        void *value = NULL;
        if (SLSCopyWindowProperty(a->cid, a->shared, CFSTR("kCGSWindowTitle"), &value) ==
                kSLSErrorSuccess &&
            value != NULL) {
            if (CFGetTypeID((CFTypeRef)value) != CFStringGetTypeID())
                atomic_fetch_add(&g_fails, 1);
            CFRelease((CFTypeRef)value);
        }

        CGRect b;
        int extra = 0;
        if (SLSGetWindowGeometry(a->cid, a->shared, &b, &extra) != kSLSErrorSuccess ||
            b.size.width <= 0.0)
            atomic_fetch_add(&g_fails, 1);

        CGPoint p = CGPointMake((CGFloat)a->id, (CGFloat)i);
        SLSMoveWindow(a->cid, wid, &p);
        SLSMoveWindow(a->cid, a->shared, &p);
        SLSReleaseWindow(a->cid, wid);
        CFRelease(title);
        CFRelease(shared_title);
    }
    return NULL;
}

int main(void) {
    CGSConnectionID cid = add_fake_connection();
    pthread_t server;
    pthread_create(&server, NULL, fake_server, NULL);

    CGSWindowID shared = create_window(cid, 1.0f, 2.0f);
    if (shared == 0) {
        fprintf(stderr, "shared window create failed\n");
        return 1;
    }

    pthread_t th[NTHREADS];
    struct worker_arg args[NTHREADS];
    for (int i = 0; i < NTHREADS; i++) {
        args[i].id = i;
        args[i].cid = cid;
        args[i].shared = shared;
        pthread_create(&th[i], NULL, worker, &args[i]);
    }
    for (int i = 0; i < NTHREADS; i++)
        pthread_join(th[i], NULL);

    SLSReleaseWindow(cid, shared);
    atomic_store(&g_fake_stop, 1);
    pthread_join(server, NULL);

    int fails = atomic_load(&g_fails);
    printf("skywindow_lock_test: FAILS=%d\n", fails);
    return fails ? 1 : 0;
}
