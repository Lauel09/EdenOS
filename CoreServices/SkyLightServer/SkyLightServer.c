/* SkyLightServer -- guest SkyLight endpoints (CANON Phase 4C).
 * Clean room: service names Docs/specs/skylight-bootstrap.md; MIG wire
 * shapes Docs/specs/skylight-mig.md from host probes
 * tools/tests/skylight-probe{,2}/host-trace.txt. No Apple code copied.
 * Anything the specs do not define gets a MIG_BAD_ID error reply. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <mach/task.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include "CARenderServerCore.h"

#define RECV_BUFSZ 8192

static const char *kNames[] = {
    "com.apple.windowserver",
    "com.apple.windowserver.active",
    "com.apple.windowserver.watchdog",
    "com.apple.CARenderServer",
    "com.apple.CoreDisplay.master",
    "com.apple.CoreDisplay.Notification",
    "com.apple.iohideventsystem",
    "com.apple.backboard.hid-services.xpc",
    "com.apple.SpatialConnect.host",
    "com.apple.VirtualDisplay",
};
#define N_NAMES (sizeof(kNames) / sizeof(kNames[0]))

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_uuid[37];
static uint32_t g_counter;
static uint32_t g_seq;

/* Window lifecycle state (W6).  Message ids and body layouts are the host
 * facts recorded in Docs/arm64/W6.md; a connection's windows die with it. */
#define MAX_WIN 64
struct sconn;

struct swin {
    int used;
    uint32_t wid;
    mach_port_t port;          /* server receive right, send right moved out */
    struct sconn *conn;
    int x, y, w, h;
};

struct sconn {
    mach_port_t port[2];
    mach_port_t client[2];     /* send rights to the client's 40202 ports */
    struct sconn *next;        /* live connection list (event delivery) */
    int dead;
};

static struct sconn *g_conns;

struct cleanup_arg {
    struct sconn *conn;
    mach_port_t notify;
};

static void *cleanup_thread_main(void *arg);

static struct swin g_wins[MAX_WIN];
static uint32_t g_next_wid = 0x100;
static pthread_mutex_t g_wlock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t rand32(void)
{
    uint32_t v = 0;
    arc4random_buf(&v, sizeof(v));
    return v;
}

static void make_uuid(void)
{
    static const char hexd[] = "0123456789ABCDEF";
    unsigned char b[16];
    int o = 0;
    arc4random_buf(b, sizeof(b));
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            g_uuid[o++] = '-';
        g_uuid[o++] = hexd[b[i] >> 4];
        g_uuid[o++] = hexd[b[i] & 0xf];
    }
    g_uuid[o] = '\0';
}

static mach_port_t new_conn_port(void)
{
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p)
        != KERN_SUCCESS)
        return MACH_PORT_NULL;
    if (mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND)
        != KERN_SUCCESS) {
        mach_port_destruct(mach_task_self(), p, 0, 0);
        return MACH_PORT_NULL;
    }
    return p;
}

typedef struct { mach_port_t port; struct sconn *conn; } serve_arg_t;
static void *serve_thread(void *arg);

static int spawn_serve(mach_port_t port, struct sconn *conn)
{
    serve_arg_t *a = malloc(sizeof(*a));
    pthread_t th;
    if (a == NULL)
        return -1;
    a->port = port;
    a->conn = conn;
    if (pthread_create(&th, NULL, serve_thread, a) != 0) {
        free(a);
        return -1;
    }
    pthread_detach(th);
    return 0;
}

static void cleanup_descriptors(mach_msg_header_t *h)
{
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX))
        return;
    mach_msg_body_t *body = (mach_msg_body_t *)((char *)h + sizeof(*h));
    uint32_t *up = (uint32_t *)((char *)body + sizeof(*body));
    int count;
    memcpy(&count, &body->msgh_descriptor_count, sizeof(count));
    /* smallest descriptor is 12 bytes: never walk past the message */
    int maxcount = (int)((h->msgh_size - sizeof(*h) - sizeof(*body)) / 12);
    if (count > maxcount) {
        fprintf(stderr, "W4SKY descriptor count=%d exceeds message id=%d\n",
                count, h->msgh_id);
        count = maxcount;
    }
    for (int i = 0; i < count; i++) {
        mach_msg_type_descriptor_t *td = (mach_msg_type_descriptor_t *)up;
        unsigned int type = td->type;
        if (type == MACH_MSG_PORT_DESCRIPTOR) {
            mach_msg_port_descriptor_t *pd = (mach_msg_port_descriptor_t *)up;
            if (pd->name != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), pd->name);
            up += 3;
        } else if (type == MACH_MSG_OOL_DESCRIPTOR) {
            mach_msg_ool_descriptor_t *od = (mach_msg_ool_descriptor_t *)up;
            if (od->size > 0 && od->address != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)od->address,
                              (vm_size_t)od->size);
            up += 4;
        } else if (type == MACH_MSG_OOL_PORTS_DESCRIPTOR) {
            mach_msg_ool_ports_descriptor_t *op =
                (mach_msg_ool_ports_descriptor_t *)up;
            mach_port_t *ports = (mach_port_t *)op->address;
            for (unsigned int j = 0; j < op->count; j++)
                if (ports[j] != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), ports[j]);
            if (op->count > 0 && op->address != NULL)
                vm_deallocate(mach_task_self(), (vm_address_t)op->address,
                              (vm_size_t)round_page(op->count *
                                                    sizeof(mach_port_t)));
            up += 4;
        } else {
            fprintf(stderr, "W4SKY descriptor type=%u id=%d (not cleaned)\n",
                    type, h->msgh_id);
            break;
        }
    }
}

static void send_simple(mach_port_t reply_port, unsigned int req_bits,
                        int req_id, int complex, uint32_t *words, int nwords,
                        uint32_t size)
{
    unsigned char buf[256];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    memset(buf, 0, sizeof(buf));
    size_t total = sizeof(mach_msg_header_t) + (size_t)nwords * 4;
    if (size != 0)
        total = size;
    h->msgh_bits = MACH_MSGH_BITS_SET(
        MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0,
        complex ? MACH_MSGH_BITS_COMPLEX : 0);
    (void)req_bits;
    h->msgh_size = (mach_msg_size_t)total;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = req_id + 100;
    if (nwords > 0)
        memcpy(buf + sizeof(*h), words, (size_t)nwords * 4);
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG, (mach_msg_size_t)total, 0,
                                MACH_PORT_NULL, MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "W4SKY send id=%d kr=%d\n", h->msgh_id, (int)kr);
}

static void reply_error(mach_port_t reply_port, unsigned int req_bits,
                        int req_id)
{
    if (reply_port == MACH_PORT_NULL)
        return;
    uint32_t w[2];
    w[0] = 0x01000000u;       /* NDR_record, MIG standard */
    w[1] = (uint32_t)MIG_BAD_ID;
    send_simple(reply_port, req_bits, req_id, 0, w, 2, 32);
}

static void handle_40202(mach_port_t reply_port, unsigned int req_bits,
                         struct sconn *conn, mach_msg_header_t *req)
{
    if (conn == NULL)
        conn = calloc(1, sizeof(*conn));
    /* The request carries the client's two receive ports (W5/W6: the first is
     * the port SLSGetEventPort returns).  Keep a send right past the
     * post-dispatch descriptor cleanup so input events can be delivered. */
    uint32_t *mw = (uint32_t *)req;
    if (conn != NULL && (req->msgh_bits & MACH_MSGH_BITS_COMPLEX) && mw[6] >= 2) {
        mach_port_t c0 = mw[7], c1 = mw[10];
        pthread_mutex_lock(&g_wlock);
        if (c0 != MACH_PORT_NULL &&
            mach_port_mod_refs(mach_task_self(), c0, MACH_PORT_RIGHT_SEND, 1)
                == KERN_SUCCESS)
            conn->client[0] = c0;
        if (c1 != MACH_PORT_NULL &&
            mach_port_mod_refs(mach_task_self(), c1, MACH_PORT_RIGHT_SEND, 1)
                == KERN_SUCCESS)
            conn->client[1] = c1;
        conn->next = g_conns;
        g_conns = conn;
        pthread_mutex_unlock(&g_wlock);
    }
    mach_port_t p0 = new_conn_port();
    mach_port_t p1 = new_conn_port();
    uint32_t ticket = rand32();
    if (ticket == 0)
        ticket = 1;
    if (conn != NULL) {
        conn->port[0] = p0;
        conn->port[1] = p1;
    }
    unsigned char buf[120];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    uint32_t *w = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0,
                                      MACH_MSGH_BITS_COMPLEX);
    (void)req_bits;
    h->msgh_size = 120;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = 40302;
    w[6] = 2;
    mach_msg_port_descriptor_t *d0 =
        (mach_msg_port_descriptor_t *)(buf + 28);
    mach_msg_port_descriptor_t *d1 =
        (mach_msg_port_descriptor_t *)(buf + 40);
    d0->name = p0;
    d0->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d0->type = MACH_MSG_PORT_DESCRIPTOR;
    d1->name = p1;
    d1->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d1->type = MACH_MSG_PORT_DESCRIPTOR;
    uint32_t *inl = (uint32_t *)(buf + 52);
    inl[0] = 0;
    inl[1] = 1;
    inl[2] = ticket;
    inl[3] = 0xa9;
    inl[4] = 0;
    inl[5] = 0x25;
    memcpy(buf + 76, g_uuid, 36);
    buf[76 + 36] = 0;
    fprintf(stderr, "W4SKY 40202 connect ticket=%08x ports=%u,%u\n",
            ticket, p0, p1);
    fflush(stderr);
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG, 120, 0, MACH_PORT_NULL,
                                MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "W4SKY 40302 send kr=%d\n", (int)kr);
    if (p0 != MACH_PORT_NULL)
        spawn_serve(p0, conn);
    if (p1 != MACH_PORT_NULL)
        spawn_serve(p1, conn);
    if (conn != NULL && p0 != MACH_PORT_NULL) {
        mach_port_t notify = MACH_PORT_NULL;
        mach_port_t prev = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                               &notify) == KERN_SUCCESS
            && mach_port_insert_right(mach_task_self(), notify, notify,
                                      MACH_MSG_TYPE_MAKE_SEND)
               == KERN_SUCCESS
            && mach_port_request_notification(mach_task_self(), p0,
                    MACH_NOTIFY_NO_SENDERS, 0, notify,
                    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev) == KERN_SUCCESS) {
            pthread_t th;
            struct cleanup_arg *ca = malloc(sizeof(*ca));
            if (ca != NULL) {
                ca->conn = conn;
                ca->notify = notify;
                if (pthread_create(&th, NULL, cleanup_thread_main, ca)
                    == 0)
                    pthread_detach(th);
                else
                    free(ca);
            }
        }
    }
}

static void handle_40208(mach_port_t reply_port, unsigned int req_bits)
{
    mach_port_t p = new_conn_port();
    uint32_t c;
    pthread_mutex_lock(&g_lock);
    c = ++g_counter;
    pthread_mutex_unlock(&g_lock);
    unsigned char buf[56];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    uint32_t *w = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0,
                                      MACH_MSGH_BITS_COMPLEX);
    (void)req_bits;
    h->msgh_size = 56;
    h->msgh_remote_port = reply_port;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_reserved = 0;
    h->msgh_id = 40308;
    w[6] = 1;
    mach_msg_port_descriptor_t *d =
        (mach_msg_port_descriptor_t *)(buf + 28);
    d->name = p;
    d->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d->type = MACH_MSG_PORT_DESCRIPTOR;
    uint32_t *inl = (uint32_t *)(buf + 40);
    inl[0] = 0;
    inl[1] = 1;
    inl[2] = c;
    inl[3] = 0xa9;
    fprintf(stderr, "W4SKY 40208 counter=%u port=%u\n", c, p);
    fflush(stderr);
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG, 56, 0, MACH_PORT_NULL,
                                MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "W4SKY 40308 send kr=%d\n", (int)kr);
    if (p != MACH_PORT_NULL)
        spawn_serve(p, NULL);
}

/* ---- W6 window lifecycle (ids/layouts: Docs/arm64/W6.md) ---- */

static struct swin *swin_find(uint32_t wid)
{
    for (int i = 0; i < MAX_WIN; i++)
        if (g_wins[i].used && g_wins[i].wid == wid)
            return &g_wins[i];
    return NULL;
}

/* First OOL payload of a complex request is the serialized bounded region:
 * 80000000, 2, y0, 4, x0, x1, y1, 2, 7fffffff (host fact, single rect). */
static void region_from_msg(mach_msg_header_t *h, int *x, int *y, int *w,
                            int *ht)
{
    *x = *y = *w = *ht = 0;
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX))
        return;
    uint32_t *mw = (uint32_t *)h;
    if (mw[6] < 1)
        return;
    uint64_t addr = (uint64_t)mw[7] | ((uint64_t)mw[8] << 32);
    if (addr == 0)
        return;
    uint32_t *p = (uint32_t *)(uintptr_t)addr;
    /* OOL byte count is descriptor word 3 (LP64: address 2 words, flags, size);
     * the empty region (12 B) has no bounds. */
    if (p[0] != 0x80000000u || mw[10] < 36)
        return;
    int y0 = (int)p[2], x0 = (int)p[4], x1 = (int)p[5], y1 = (int)p[6];
    *x = x0;
    *y = y0;
    *w = x1 - x0;
    *ht = y1 - y0;
}

static void reply_retcode(mach_port_t reply_port, int req_id, int ret)
{
    uint32_t w[3] = { 0, 1, (uint32_t)ret };
    send_simple(reply_port, 0, req_id, 0, w, 3, 36);
}

static void handle_30263(mach_port_t reply_port, mach_msg_header_t *h,
                         struct sconn *conn)
{
    int x, y, w, ht;
    region_from_msg(h, &x, &y, &w, &ht);
    mach_port_t wp = new_conn_port();
    uint32_t wid = 0;
    pthread_mutex_lock(&g_wlock);
    for (int i = 0; i < MAX_WIN; i++) {
        if (!g_wins[i].used) {
            wid = g_next_wid++;
            g_wins[i].used = 1;
            g_wins[i].wid = wid;
            g_wins[i].port = wp;
            g_wins[i].conn = conn;
            g_wins[i].x = x;
            g_wins[i].y = y;
            g_wins[i].w = w;
            g_wins[i].h = ht;
            break;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    fprintf(stderr, "W6SKY 30263 create wid=%u bounds=%d,%d,%d,%d port=%u\n",
            wid, x, y, w, ht, wp);
    fflush(stderr);
    unsigned char buf[68];
    mach_msg_header_t *rh = (mach_msg_header_t *)buf;
    uint32_t *rw = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    rh->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0, 0,
                                       MACH_MSGH_BITS_COMPLEX);
    rh->msgh_size = 68;
    rh->msgh_remote_port = reply_port;
    rh->msgh_id = 30363;
    rw[6] = 1;
    mach_msg_port_descriptor_t *d =
        (mach_msg_port_descriptor_t *)(buf + 28);
    d->name = wp;
    d->disposition = MACH_MSG_TYPE_MOVE_SEND;
    d->type = MACH_MSG_PORT_DESCRIPTOR;
    rw[10] = 0;
    rw[11] = 1;
    rw[12] = wid;
    rw[13] = 0x000d3457;
    rw[14] = 0x00030007;
    rw[15] = 1;
    rw[16] = 0xdf7d28d9;
    kern_return_t kr = mach_msg(rh, MACH_SEND_MSG, 68, 0, MACH_PORT_NULL,
                                MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "W6SKY 30363 send kr=%d\n", (int)kr);
}

static void handle_30006(mach_msg_header_t *h)
{
    uint32_t *w = (uint32_t *)h;
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(w[8]);
    if (s != NULL) {
        s->x = (int)w[9];
        s->y = (int)w[10];
    }
    pthread_mutex_unlock(&g_wlock);
}

static void handle_30242(mach_port_t reply_port, mach_msg_header_t *h)
{
    int x, y, w, ht;
    region_from_msg(h, &x, &y, &w, &ht);
    uint32_t wid;
    /* Two OOL descriptors precede the inline 0,1,wid,offx,offy,0x24,0. */
    memcpy(&wid, (uint32_t *)h + 17, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (s != NULL) {
        s->x = x;
        s->y = y;
        s->w = w;
        s->h = ht;
    }
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30242, 0);
}

static void handle_30010(mach_port_t reply_port, mach_msg_header_t *h)
{
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    int ret = swin_find(wid) != NULL ? 0 : 1000;
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30010, ret);
}

static void handle_30059(mach_port_t reply_port, mach_msg_header_t *h)
{
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    int ret = swin_find(wid) != NULL ? 0 : 1000;
    pthread_mutex_unlock(&g_wlock);
    reply_retcode(reply_port, 30059, ret);
}

static void handle_30005(mach_msg_header_t *h)
{
    uint32_t wid;
    memcpy(&wid, (uint32_t *)h + 8, sizeof(wid));
    pthread_mutex_lock(&g_wlock);
    struct swin *s = swin_find(wid);
    if (s != NULL) {
        if (s->port != MACH_PORT_NULL)
            mach_port_mod_refs(mach_task_self(), s->port,
                               MACH_PORT_RIGHT_RECEIVE, -1);
        s->port = MACH_PORT_NULL;
        s->used = 0;
    }
    pthread_mutex_unlock(&g_wlock);
}

static void *cleanup_thread_main(void *arg)
{
    struct cleanup_arg *a = arg;
    unsigned char *buf = malloc(RECV_BUFSZ);
    if (buf != NULL) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, RECV_BUFSZ);
        mach_msg(h, MACH_RCV_MSG, 0, RECV_BUFSZ, a->notify, MACH_PORT_NULL,
                 MACH_PORT_NULL);
        free(buf);
    }
    pthread_mutex_lock(&g_wlock);
    int freed = 0;
    for (int i = 0; i < MAX_WIN; i++) {
        if (g_wins[i].used && g_wins[i].conn == a->conn) {
            if (g_wins[i].port != MACH_PORT_NULL)
                mach_port_mod_refs(mach_task_self(), g_wins[i].port,
                                   MACH_PORT_RIGHT_RECEIVE, -1);
            g_wins[i].port = MACH_PORT_NULL;
            g_wins[i].used = 0;
            freed++;
        }
    }
    a->conn->dead = 1;
    for (struct sconn **pp = &g_conns; *pp != NULL; pp = &(*pp)->next) {
        if (*pp == a->conn) {
            *pp = a->conn->next;
            break;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (a->conn->client[i] != MACH_PORT_NULL) {
            mach_port_mod_refs(mach_task_self(), a->conn->client[i],
                               MACH_PORT_RIGHT_SEND, -1);
            a->conn->client[i] = MACH_PORT_NULL;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    for (int i = 0; i < 2; i++) {
        if (a->conn->port[i] != MACH_PORT_NULL) {
            mach_port_mod_refs(mach_task_self(), a->conn->port[i],
                               MACH_PORT_RIGHT_RECEIVE, -1);
            a->conn->port[i] = MACH_PORT_NULL;
        }
    }
    fprintf(stderr, "W6SKY connection cleanup windows=%d\n", freed);
    fflush(stderr);
    mach_port_mod_refs(mach_task_self(), a->notify, MACH_PORT_RIGHT_SEND, -1);
    mach_port_mod_refs(mach_task_self(), a->notify, MACH_PORT_RIGHT_RECEIVE,
                       -1);
    free(a);
    return NULL;
}

/* ---- W7: input events to the connection event ports ----
 * W2's hidd forwards IOHID events to clients of com.apple.iohideventsystem.
 * The full host event record is not known yet (Docs/arm64/W7.md: the only
 * observed host delivery to the event port is a 24-byte header-only message,
 * id 0), so the server sends exactly that observed wakeup to the client's
 * first 40202 port (the one SLSGetEventPort returns). */
typedef struct __IOHIDEventSystemClient *IOHIDEventSystemClientRef;
extern IOHIDEventSystemClientRef IOHIDEventSystemClientCreateSimpleClient(CFAllocatorRef);
extern void IOHIDEventSystemClientRegisterEventCallback(IOHIDEventSystemClientRef,
    void (*)(void *, void *, void *, void *), void *, void *);
extern void IOHIDEventSystemClientScheduleWithRunLoop(IOHIDEventSystemClientRef,
    CFRunLoopRef, CFStringRef);

static int g_event_seq;

static void deliver_event(void)
{
    int n = 0;
    pthread_mutex_lock(&g_wlock);
    g_event_seq++;
    for (struct sconn *c = g_conns; c != NULL; c = c->next) {
        if (c->dead || c->client[0] == MACH_PORT_NULL)
            continue;
        mach_msg_header_t h;
        memset(&h, 0, sizeof(h));
        h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
        h.msgh_size = sizeof(h);
        h.msgh_remote_port = c->client[0];
        h.msgh_id = 0;
        kern_return_t kr = mach_msg(&h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                    sizeof(h), 0, MACH_PORT_NULL, 10,
                                    MACH_PORT_NULL);
        if (kr == KERN_SUCCESS) {
            n++;
        } else if (kr == MACH_SEND_INVALID_DEST) {
            mach_port_mod_refs(mach_task_self(), c->client[0],
                               MACH_PORT_RIGHT_SEND, -1);
            c->client[0] = MACH_PORT_NULL;
        }
    }
    pthread_mutex_unlock(&g_wlock);
    fprintf(stderr, "W7SKY event seq=%d delivered=%d\n", g_event_seq, n);
    fflush(stderr);
}

static void hid_event_cb(void *target, void *refcon, void *sender, void *event)
{
    (void)target;
    (void)refcon;
    (void)sender;
    (void)event;
    deliver_event();
}

static void *hid_thread_main(void *arg)
{
    (void)arg;
    IOHIDEventSystemClientRef client =
        IOHIDEventSystemClientCreateSimpleClient(kCFAllocatorDefault);
    if (client == NULL) {
        fprintf(stderr, "W7SKY [EDEN-UNIMPL] no IOHIDEventSystemClient; "
                "input events are not delivered\n");
        fflush(stderr);
        return NULL;
    }
    IOHIDEventSystemClientRegisterEventCallback(client, hid_event_cb, NULL, NULL);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(),
                                             kCFRunLoopDefaultMode);
    fprintf(stderr, "W7SKY input client ready\n");
    fflush(stderr);
    CFRunLoopRun();
    return NULL;
}

static void spawn_hid_thread(void)
{
    pthread_t th;
    if (pthread_create(&th, NULL, hid_thread_main, NULL) == 0)
        pthread_detach(th);
}

static void dispatch(mach_msg_header_t *h, struct sconn *conn)
{
    mach_port_t reply_port = h->msgh_remote_port;
    unsigned int req_bits = h->msgh_bits;
    int32_t id = h->msgh_id;
    /* On receive, msgh_remote_port is the reply port (a send-once name) or
     * MACH_PORT_NULL for a one-way message; the local bits are rewritten by
     * the kernel and do not say whether a reply is expected. */
    int wants_reply = reply_port != MACH_PORT_NULL;
    if (!wants_reply) {
        switch (id) {
        case 30006:
            handle_30006(h);
            break;
        case 30025:
            break;
        case 30005:
            handle_30005(h);
            break;
        default:
            fprintf(stderr,
                    "W6SKY [EDEN-UNIMPL] one-way id=%d size=%u\n", id,
                    h->msgh_size);
            fflush(stderr);
            break;
        }
        return;
    }
    if (reply_port == MACH_PORT_NULL) {
        fprintf(stderr, "W4SKY no reply port: dropped id=%d size=%u\n", id,
                h->msgh_size);
        return;
    }
    static const uint32_t r40254[4] = {0, 1, 0, 0x10};
    static const uint32_t r40273[6] = {0, 1, 0, 0x4000, 0x4000, 0x8000};
    static const uint32_t r30710[3] = {0, 1, 0};
    switch (id) {
    case 40202:
        handle_40202(reply_port, req_bits, conn, h);
        break;
    case 40254:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r40254, 4, 40);
        break;
    case 40273:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r40273, 6, 48);
        break;
    case 40208:
        handle_40208(reply_port, req_bits);
        break;
    case 30263:
        handle_30263(reply_port, h, conn);
        break;
    case 30610:
        send_simple(reply_port, req_bits, id, 0, (uint32_t *)r30710, 3, 36);
        break;
    case 30242:
        handle_30242(reply_port, h);
        break;
    case 30010:
        handle_30010(reply_port, h);
        break;
    case 30059:
        handle_30059(reply_port, h);
        break;
    default:
        if (ca_render_server_dispatch(h))
            break;
        fprintf(stderr,
                "W4SKY [EDEN-UNIMPL] SkyLightServer id=%d size=%u -- "
                "error reply MIG_BAD_ID\n",
                id, h->msgh_size);
        fflush(stderr);
        reply_error(reply_port, req_bits, id);
        break;
    }
}

static void *serve_thread(void *arg)
{
    serve_arg_t *a = arg;
    mach_port_t port = a->port;
    struct sconn *conn = a->conn;
    free(a);
    unsigned char *buf = malloc(RECV_BUFSZ);
    if (buf == NULL)
        return NULL;
    for (;;) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, RECV_BUFSZ);
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG, 0, RECV_BUFSZ, port,
                                    MACH_PORT_NULL, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "W4SKY recv port=%u kr=%d stop\n", port, (int)kr);
            fflush(stderr);
            break;
        }
        if (h->msgh_size < sizeof(*h) || h->msgh_size > RECV_BUFSZ) {
            fprintf(stderr, "W4SKY bad size=%u id=%d drop\n", h->msgh_size,
                    h->msgh_id);
            continue;
        }
        dispatch(h, conn);
        cleanup_descriptors(h);
    }
    free(buf);
    return NULL;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
    make_uuid();
    {
        uint32_t r = rand32();
        pthread_mutex_lock(&g_lock);
        g_counter = r & 0xffffu;
        g_seq = r;
        pthread_mutex_unlock(&g_lock);
    }
    int ok = 0;
    mach_port_t carender = MACH_PORT_NULL;
    for (unsigned int i = 0; i < N_NAMES; i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr =
            bootstrap_check_in(bootstrap_port, kNames[i], &p);
        fprintf(stderr, "W4SKY checkin %s kr=%d port=%u\n", kNames[i],
                (int)kr, p);
        if (strcmp(kNames[i], "com.apple.CARenderServer") == 0)
            carender = p;
        if (kr == KERN_SUCCESS && p != MACH_PORT_NULL) {
            ok++;
            spawn_serve(p, NULL);
        }
    }
    if (ok == 0) {
        fprintf(stderr, "W4SKY FAIL no service checked in\n");
        return 1;
    }
    ca_render_server_init();
    fprintf(stderr, "W4SKY ready ports=%d CARenderServer=%u uuid=%s\n", ok,
            carender, g_uuid);
    fflush(stderr);
    spawn_hid_thread();
    for (;;)
        pause();
    return 0;
}
