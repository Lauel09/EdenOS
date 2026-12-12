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

typedef struct { mach_port_t port; } serve_arg_t;
static void *serve_thread(void *arg);

static int spawn_serve(mach_port_t port)
{
    serve_arg_t *a = malloc(sizeof(*a));
    pthread_t th;
    if (a == NULL)
        return -1;
    a->port = port;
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
            mach_msg_ool_descriptor32_t *od = (mach_msg_ool_descriptor32_t *)up;
            if (od->size > 0 && od->address != 0)
                vm_deallocate(mach_task_self(), (vm_address_t)od->address,
                              (vm_size_t)od->size);
            up += 3;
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
        MACH_MSGH_BITS_REMOTE(req_bits), 0, 0,
        complex ? MACH_MSGH_BITS_COMPLEX : 0);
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

static void handle_40202(mach_port_t reply_port, unsigned int req_bits)
{
    mach_port_t p0 = new_conn_port();
    mach_port_t p1 = new_conn_port();
    uint32_t ticket = rand32();
    if (ticket == 0)
        ticket = 1;
    unsigned char buf[120];
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    uint32_t *w = (uint32_t *)buf;
    memset(buf, 0, sizeof(buf));
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSGH_BITS_REMOTE(req_bits), 0, 0,
                                      MACH_MSGH_BITS_COMPLEX);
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
        spawn_serve(p0);
    if (p1 != MACH_PORT_NULL)
        spawn_serve(p1);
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
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSGH_BITS_REMOTE(req_bits), 0, 0,
                                      MACH_MSGH_BITS_COMPLEX);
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
        spawn_serve(p);
}

static void dispatch(mach_msg_header_t *h)
{
    mach_port_t reply_port = h->msgh_remote_port;
    unsigned int req_bits = h->msgh_bits;
    int32_t id = h->msgh_id;
    if (reply_port == MACH_PORT_NULL) {
        fprintf(stderr, "W4SKY no reply port: dropped id=%d size=%u\n", id,
                h->msgh_size);
        return;
    }
    static const uint32_t r40254[4] = {0, 1, 0, 0x10};
    static const uint32_t r40273[6] = {0, 1, 0, 0x4000, 0x4000, 0x8000};
    switch (id) {
    case 40202:
        handle_40202(reply_port, req_bits);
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
    default:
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
        dispatch(h);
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
            spawn_serve(p);
        }
    }
    if (ok == 0) {
        fprintf(stderr, "W4SKY FAIL no service checked in\n");
        return 1;
    }
    fprintf(stderr, "W4SKY ready ports=%d CARenderServer=%u uuid=%s\n", ok,
            carender, g_uuid);
    fflush(stderr);
    for (;;)
        pause();
    return 0;
}
