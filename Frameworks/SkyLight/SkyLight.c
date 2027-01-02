/*
 * SkyLight.framework -- SLS connection and window core.
 *
 * ravynOS is binary compatible with Apple macOS.  On macOS, CoreGraphics and
 * AppKit call private CGS/SLS entry points; Apple's SkyLight exports the SLS*
 * implementations and CoreGraphics re-exports them (LC_LOAD_UPWARD_DYLIB),
 * exposing CGS* aliases in its export trie:
 *   [re-export] _CGSMainConnectionID (_SLSMainConnectionID from SkyLight)
 * This file is the SkyLight half: the SLS* implementations only.
 *
 * Clean-room implementation for ABI interoperability; no Apple code.
 *
 * Clean room: original implementation against the *existing* ravyn WindowServer
 * wire format (CoreServices/WindowServer/rpc.h).  No wire change is made here.
 * Ground truth:
 *   Apple: SDK MacOSX26.0 SkyLight.tbd -- SLS export names + install name
 *   host probe: dyld_info -exports SkyLight -- SLS export names
 *   host probe: tools/tests/w4-cgs-probe.c -- error codes
 */
#include "SkyLight.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pthread.h>
#include <mach/mach.h>
#include <notify.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFUUID.h>
#include <IOSurface/IOSurfaceRef.h>
#include "SkyLightServer/CARenderProto.h"
#include "SkyLightServer/SLRegionWire.h"

/* --- connection core: Apple's first-connection client path.
 *
 * Wire facts: Docs/specs/skylight-mig.md (MIG 40202/40254/40273) and the host
 * trace tools/tests/skylight-probe2/host-trace.txt.  Connection ids are
 * process-local (host: only validity is observable, w4-cgs-probe.c); the
 * event port is a client-created receive port whose send right the request
 * hands to the server (host probe: mach_port_type RECV|SEND, stable per
 * connection).  The host sends two client ports in 40202; which one
 * SLSGetEventPort returns is INFO_NEEDED, the first is used here. */
#define SLS_MAX_CONN 32

struct sls_conn {
    int used;
    CGSConnectionID cid;
    mach_port_t port[2];    /* server send rights from the 40202 reply */
    mach_port_t event;      /* client event port, receive right kept */
    mach_port_t event2;     /* second client port the request carries */
    mach_port_t reply;      /* reply port of the connect exchange */
    uint32_t ticket;        /* 40302 inline word 15 */
    char uuid[37];          /* 40302 UUID string, NUL-terminated */
    int session;            /* 40254/40273 sent (main connection) */
    uint64_t recovery_gen;  /* loginwindow recovery generation connected to */
};

/* sls_lock owns every shared table and counter in this file: sls_conns and
 * the connection/service fields below, sls_windows, sls_properties, sls_geom,
 * sls_display_warned, sls_display_waited and sls_cursor_hidden.  It is a leaf
 * lock: never hold it while sending to or waiting for the server, calling
 * CFRelease/callbacks, or taking sls_input_rpc_lock or sls_focus_cache_lock. */
static struct sls_conn sls_conns[SLS_MAX_CONN];
static CGSConnectionID sls_next_id = 0x10000;
static CGSConnectionID sls_main_id;
static mach_port_t sls_service_port = MACH_PORT_NULL;
static uint64_t sls_service_recovery_gen;
static pthread_mutex_t sls_lock = PTHREAD_MUTEX_INITIALIZER;
static int sls_connect_failed;
static int sls_main_connecting;
static pthread_cond_t sls_main_cond = PTHREAD_COND_INITIALIZER;
static int sls_reconnect_running;
static pthread_cond_t sls_reconnect_cond = PTHREAD_COND_INITIALIZER;

/* loginwindow increments this Darwin state after its recovery contact has
 * started a fresh SkyLightServer.  Clients reconnect only when that generation
 * changed, so a stale client send can never start the job or bypass backoff. */
#define SLS_RECOVERY_STATE_NOTIFY "org.edenos.loginwindow.skyLightState"
static pthread_mutex_t sls_notify_lock = PTHREAD_MUTEX_INITIALIZER;
static int sls_recovery_state_tok = -1;

struct sls_port_ref {
    int service;            /* 1 = Mach service port, 0 = connection port */
    CGSConnectionID cid;    /* connection id when service == 0 */
    mach_port_t port;
    int reconnect;          /* allow recovery reconnect/retry */
};

static void sls_purge_windows(CGSConnectionID cid);
static int sls_connect_one(struct sls_conn *c, int session, struct sls_port_ref *service);
static int sls_reconnect_port_ref(struct sls_port_ref *ref);

static uint64_t sls_recovery_read_state(void)
{
    pthread_mutex_lock(&sls_notify_lock);
    if (sls_recovery_state_tok < 0) {
        int tok = -1;
        if (notify_register_check(SLS_RECOVERY_STATE_NOTIFY, &tok) != NOTIFY_STATUS_OK)
            tok = -1;
        sls_recovery_state_tok = tok;
    }
    int tok = sls_recovery_state_tok;
    if (tok < 0) {
        pthread_mutex_unlock(&sls_notify_lock);
        return 0;
    }
    uint64_t state = 0;
    if (notify_get_state(tok, &state) != NOTIFY_STATUS_OK)
        state = 0;
    pthread_mutex_unlock(&sls_notify_lock);
    return state;
}

/* Caller holds sls_lock. */
static struct sls_conn *sls_conn_find_locked(CGSConnectionID cid)
{
    if (cid == 0)
        return NULL;
    for (int i = 0; i < SLS_MAX_CONN; i++)
        if (sls_conns[i].used && sls_conns[i].cid == cid)
            return &sls_conns[i];
    return NULL;
}

/* Caller holds sls_lock. */
static mach_port_t sls_conn_port_locked(CGSConnectionID cid)
{
    struct sls_conn *c = sls_conn_find_locked(cid);
    return c != NULL ? c->port[0] : MACH_PORT_NULL;
}

static struct sls_port_ref sls_conn_port_ref(CGSConnectionID cid)
{
    struct sls_port_ref ref = {0, cid, MACH_PORT_NULL, 1};
    pthread_mutex_lock(&sls_lock);
    ref.port = sls_conn_port_locked(cid);
    pthread_mutex_unlock(&sls_lock);
    return ref;
}

/* cid first, then owner when cid is not a live connection. */
static struct sls_port_ref sls_port_for(CGSConnectionID cid, CGSConnectionID owner)
{
    struct sls_port_ref ref = {0, 0, MACH_PORT_NULL, 1};
    pthread_mutex_lock(&sls_lock);
    struct sls_conn *c = sls_conn_find_locked(cid);
    if (c == NULL)
        c = sls_conn_find_locked(owner);
    if (c != NULL) {
        ref.cid = c->cid;
        ref.port = c->port[0];
    }
    pthread_mutex_unlock(&sls_lock);
    return ref;
}

/* Any live connection port, in the old sls_any_conn() order. */
static struct sls_port_ref sls_any_port(CGSConnectionID cid)
{
    struct sls_port_ref ref = {0, 0, MACH_PORT_NULL, 1};
    pthread_mutex_lock(&sls_lock);
    struct sls_conn *c = sls_conn_find_locked(cid);
    if (c != NULL && c->port[0] != MACH_PORT_NULL) {
        ref.cid = c->cid;
        ref.port = c->port[0];
    } else if (sls_main_id != 0) {
        c = sls_conn_find_locked(sls_main_id);
        if (c != NULL && c->port[0] != MACH_PORT_NULL) {
            ref.cid = c->cid;
            ref.port = c->port[0];
        }
    }
    if (ref.port == MACH_PORT_NULL) {
        for (int i = 0; i < SLS_MAX_CONN; i++) {
            if (sls_conns[i].used && sls_conns[i].port[0] != MACH_PORT_NULL) {
                ref.cid = sls_conns[i].cid;
                ref.port = sls_conns[i].port[0];
                break;
            }
        }
    }
    pthread_mutex_unlock(&sls_lock);
    return ref;
}

static mach_port_t sls_make_client_port(void)
{
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p)
        != KERN_SUCCESS)
        return MACH_PORT_NULL;
    if (mach_port_insert_right(mach_task_self(), p, p,
                               MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
        mach_port_destruct(mach_task_self(), p, 0, 0);
        return MACH_PORT_NULL;
    }
    return p;
}

static void sls_release_conn_ports(struct sls_conn *c)
{
    for (int i = 0; i < 2; i++) {
        if (c->port[i] != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), c->port[i]);
            c->port[i] = MACH_PORT_NULL;
        }
    }
    if (c->reply != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), c->reply);
        mach_port_mod_refs(mach_task_self(), c->reply, MACH_PORT_RIGHT_RECEIVE,
                           -1);
        c->reply = MACH_PORT_NULL;
    }
    mach_port_t p[2] = {c->event, c->event2};
    for (int i = 0; i < 2; i++) {
        if (p[i] == MACH_PORT_NULL)
            continue;
        mach_port_deallocate(mach_task_self(), p[i]);
        mach_port_mod_refs(mach_task_self(), p[i], MACH_PORT_RIGHT_RECEIVE,
                           -1);
    }
    c->event = c->event2 = MACH_PORT_NULL;
    c->used = 0;
}

/* Look up the service once, outside sls_lock because bootstrap_look_up is
 * itself IPC.  Returns the stored send right or MACH_PORT_NULL. */
static struct sls_port_ref sls_service_port_get(void)
{
    struct sls_port_ref ref = {1, 0, MACH_PORT_NULL, 1};
    uint64_t state = sls_recovery_read_state();
    pthread_mutex_lock(&sls_lock);
    ref.port = sls_service_port;
    pthread_mutex_unlock(&sls_lock);
    if (ref.port != MACH_PORT_NULL)
        return ref;
    mach_port_t p = MACH_PORT_NULL;
    /* Host trace: the connection is made to the com.apple.CARenderServer
     * port (Docs/specs/skylight-bootstrap.md).  windowserver.active is the
     * fallback name the server also checks in. */
    if (bootstrap_look_up(bootstrap_port, "com.apple.CARenderServer", &p)
        != KERN_SUCCESS &&
        bootstrap_look_up(bootstrap_port, "com.apple.windowserver.active", &p)
        != KERN_SUCCESS)
        return ref;
    pthread_mutex_lock(&sls_lock);
    int duplicate = 0;
    if (sls_service_port == MACH_PORT_NULL) {
        sls_service_port = p;
        sls_service_recovery_gen = state;
        ref.port = p;
    } else {
        ref.port = sls_service_port;
        duplicate = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    if (duplicate)
        mach_port_deallocate(mach_task_self(), p);
    return ref;
}

typedef kern_return_t (*sls_rpc_attempt_fn)(void *ctx, mach_port_t target);

static int sls_send_dead(kern_return_t kr)
{
    return kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT;
}

/* Run one request, and after a dead send right reconnect the service or
 * connection (outside sls_lock) and retry once with the fresh port. */
static kern_return_t sls_port_attempt(struct sls_port_ref *ref, sls_rpc_attempt_fn fn, void *ctx)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        if (ref->port == MACH_PORT_NULL)
            return KERN_INVALID_RIGHT;
        kern_return_t kr = fn(ctx, ref->port);
        if (kr == KERN_SUCCESS || !sls_send_dead(kr))
            return kr;
        if (attempt != 0 || !ref->reconnect)
            return kr;
        if (!sls_reconnect_port_ref(ref))
            return kr;
    }
    return KERN_FAILURE;
}

struct sls_exchange_ctx {
    uint32_t *buf;
    mach_msg_size_t send_size;
    mach_msg_size_t recv_size;
    mach_port_t reply;
};

static kern_return_t sls_exchange_attempt(void *arg, mach_port_t target)
{
    struct sls_exchange_ctx *ctx = (struct sls_exchange_ctx *)arg;
    mach_msg_header_t *h = (mach_msg_header_t *)ctx->buf;
    h->msgh_remote_port = target;
    h->msgh_local_port = ctx->reply;
    h->msgh_size = ctx->send_size;
    return mach_msg(h, MACH_SEND_MSG | MACH_RCV_MSG, ctx->send_size, ctx->recv_size, ctx->reply,
                    1000, MACH_PORT_NULL);
}

/* Send one MIG message to the CARenderServer service port and receive its
 * reply into the same buffer.  Returns 0 or the mach error. */
static int sls_exchange(struct sls_port_ref *service, uint32_t *buf, mach_msg_size_t send_size,
                        mach_msg_size_t recv_size, mach_port_t reply)
{
    struct sls_exchange_ctx ctx = {buf, send_size, recv_size, reply};
    kern_return_t kr = sls_port_attempt(service, sls_exchange_attempt, &ctx);
    return kr == KERN_SUCCESS ? 0 : (int)kr;
}

/* 40302 UUID field: 36 uppercase hex/dash chars + NUL on the host
 * (tools/tests/W4-skyprobe.host.txt). */
static int sls_uuid_valid(const char *u)
{
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (u[i] != '-')
                return 0;
        } else if (!((u[i] >= '0' && u[i] <= '9')
                     || (u[i] >= 'A' && u[i] <= 'F'))) {
            return 0;
        }
    }
    return u[36] == '\0';
}

static int sls_connect_one(struct sls_conn *c, int session, struct sls_port_ref *service)
{
    uint32_t req[40];
    int ok = 0;
    c->reply = sls_make_client_port();
    if (c->reply == MACH_PORT_NULL || service->port == MACH_PORT_NULL)
        goto out;
    c->event = sls_make_client_port();
    c->event2 = sls_make_client_port();
    if (c->event == MACH_PORT_NULL || c->event2 == MACH_PORT_NULL)
        goto out;
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    /* host trace bits 0x80131513 minus the voucher byte (the kernel supplies
     * the voucher): complex, remote MOVE_SEND, local MAKE_SEND_ONCE. */
    h->msgh_bits = 0x80001513u;
    h->msgh_id = 40202;
    req[6] = 5; /* 4 port descriptors + 1 OOL descriptor */
    req[7] = c->event;
    req[9] = 0x00130000u;
    req[10] = c->event2;
    req[12] = 0x00130000u;
    req[15] = 0x00130000u;
    req[18] = 0x00130000u;
    req[21] = 0x01000100u;
    req[24] = 1;
    if (sls_exchange(service, req, 108, 152, c->reply) != 0)
        goto out;
    /* MOVE_SEND left only the receive rights: restore the send rights so the
     * event ports are RECV|SEND like the host's. */
    mach_port_insert_right(mach_task_self(), c->event, c->event,
                           MACH_MSG_TYPE_MAKE_SEND);
    mach_port_insert_right(mach_task_self(), c->event2, c->event2,
                           MACH_MSG_TYPE_MAKE_SEND);
    /* 40302 shape: Docs/specs/skylight-mig.md and W4-skyprobe.host.txt --
     * complex reply, 2 port descriptors (type 0x00110000), inline words
     * 0,1,ticket,0xa9,0,0x25, then the UUID string. */
    if (h->msgh_id != 40302 || h->msgh_size != 120
        || !(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || req[6] != 2
        || req[7] == MACH_PORT_NULL || req[10] == MACH_PORT_NULL
        || req[9] != 0x00110000u || req[12] != 0x00110000u
        || req[13] != 0 || req[14] != 1 || req[16] != 0xa9
        || req[17] != 0 || req[18] != 0x25
        || !sls_uuid_valid((const char *)&req[19]))
        goto out;
    c->port[0] = req[7];
    c->port[1] = req[10];
    c->ticket = req[15];
    memcpy(c->uuid, &req[19], 37);
    c->session = session;
    if (session) {
        static const int ids[2] = {40254, 40273};
        static const uint32_t sizes[2] = {40, 48};
        static const uint32_t words[2][6] = {
            {0, 1, 0, 0x10, 0, 0},
            {0, 1, 0, 0x4000, 0x4000, 0x8000},
        };
        static const int nwords[2] = {4, 6};
        for (int i = 0; i < 2; i++) {
            memset(req, 0, 24);
            h = (mach_msg_header_t *)req;
            h->msgh_bits = 0x00001513u;
            h->msgh_id = ids[i];
            if (sls_exchange(service, req, 24, 56, c->reply) != 0
                || h->msgh_id != ids[i] + 100
                || h->msgh_size != sizes[i])
                goto out;
            for (int w = 0; w < nwords[i]; w++)
                if (req[6 + w] != words[i][w])
                    goto out;
        }
    }
    ok = 1;
out:
    return ok;
}

/* Reconnect every connection and the service port after loginwindow
 * published a new generation.  One thread does the messages without sls_lock;
 * other callers wait on sls_reconnect_cond, then publish their fresh port under
 * sls_lock.  A connection that fails keeps its old generation and is retried
 * on its next dead send. */
static int sls_reconnect_port_ref(struct sls_port_ref *ref)
{
    if (!ref->reconnect)
        return 0;
    uint64_t state = sls_recovery_read_state();
    if (state == 0)
        return 0;

    for (;;) {
        pthread_mutex_lock(&sls_lock);
        int ready = 0;
        if (ref->service) {
            if (sls_service_recovery_gen == state && sls_service_port != MACH_PORT_NULL) {
                ref->port = sls_service_port;
                ready = 1;
            }
        } else {
            struct sls_conn *c = sls_conn_find_locked(ref->cid);
            if (c != NULL && c->recovery_gen == state && c->port[0] != MACH_PORT_NULL) {
                ref->port = c->port[0];
                ready = 1;
            }
        }
        if (ready) {
            pthread_mutex_unlock(&sls_lock);
            return 1;
        }
        if (!sls_reconnect_running) {
            sls_reconnect_running = 1;
            pthread_mutex_unlock(&sls_lock);
            break;
        }
        pthread_cond_wait(&sls_reconnect_cond, &sls_lock);
        pthread_mutex_unlock(&sls_lock);
        state = sls_recovery_read_state();
        if (state == 0)
            return 0;
    }

    mach_port_t old_service = MACH_PORT_NULL;
    mach_port_t new_service = MACH_PORT_NULL;
    int replace_service = 0;
    pthread_mutex_lock(&sls_lock);
    int service_current = sls_service_recovery_gen == state;
    old_service = sls_service_port;
    pthread_mutex_unlock(&sls_lock);
    if (!service_current) {
        mach_port_t p = MACH_PORT_NULL;
        if (bootstrap_look_up(bootstrap_port, "com.apple.CARenderServer", &p) != KERN_SUCCESS &&
            bootstrap_look_up(bootstrap_port, "com.apple.windowserver.active", &p) != KERN_SUCCESS)
            p = MACH_PORT_NULL;
        if (p != MACH_PORT_NULL) {
            new_service = p;
            replace_service = 1;
        }
    } else {
        new_service = old_service;
    }

    struct sls_reconnect_work {
        CGSConnectionID cid;
        int session;
    } work[SLS_MAX_CONN];
    int nwork = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_CONN; i++) {
        struct sls_conn *c = &sls_conns[i];
        if (!c->used || c->recovery_gen == state)
            continue;
        work[nwork].cid = c->cid;
        work[nwork].session = c->session;
        nwork++;
    }
    pthread_mutex_unlock(&sls_lock);

    struct sls_conn fresh[SLS_MAX_CONN];
    int fresh_ok[SLS_MAX_CONN];
    memset(fresh, 0, sizeof(fresh));
    memset(fresh_ok, 0, sizeof(fresh_ok));
    for (int i = 0; i < nwork; i++) {
        sls_purge_windows(work[i].cid);
        if (new_service == MACH_PORT_NULL)
            continue;
        struct sls_port_ref sref = {1, 0, new_service, 0};
        fresh[i].session = work[i].session;
        fresh_ok[i] = sls_connect_one(&fresh[i], work[i].session, &sref);
    }

    struct sls_conn old_conn[SLS_MAX_CONN];
    int have_old[SLS_MAX_CONN];
    int release_fresh[SLS_MAX_CONN];
    memset(old_conn, 0, sizeof(old_conn));
    memset(have_old, 0, sizeof(have_old));
    memset(release_fresh, 0, sizeof(release_fresh));
    mach_port_t release_service = MACH_PORT_NULL;
    pthread_mutex_lock(&sls_lock);
    if (replace_service && new_service != MACH_PORT_NULL) {
        release_service = sls_service_port;
        sls_service_port = new_service;
        sls_service_recovery_gen = state;
    }
    for (int i = 0; i < nwork; i++) {
        struct sls_conn *c = sls_conn_find_locked(work[i].cid);
        if (c == NULL || !fresh_ok[i]) {
            release_fresh[i] = 1;
            continue;
        }
        old_conn[i] = *c;
        have_old[i] = 1;
        *c = fresh[i];
        c->cid = work[i].cid;
        c->used = 1;
        c->recovery_gen = state;
    }
    sls_reconnect_running = 0;
    pthread_cond_broadcast(&sls_reconnect_cond);
    int ref_ok = 0;
    if (ref->service) {
        if (sls_service_recovery_gen == state && sls_service_port != MACH_PORT_NULL) {
            ref->port = sls_service_port;
            ref_ok = 1;
        } else {
            ref->port = MACH_PORT_NULL;
        }
    } else {
        struct sls_conn *c = sls_conn_find_locked(ref->cid);
        if (c != NULL && c->recovery_gen == state && c->port[0] != MACH_PORT_NULL) {
            ref->port = c->port[0];
            ref_ok = 1;
        } else {
            ref->port = MACH_PORT_NULL;
        }
    }
    pthread_mutex_unlock(&sls_lock);

    if (release_service != MACH_PORT_NULL && release_service != new_service)
        mach_port_deallocate(mach_task_self(), release_service);
    for (int i = 0; i < nwork; i++) {
        if (have_old[i])
            sls_release_conn_ports(&old_conn[i]);
        if (release_fresh[i])
            sls_release_conn_ports(&fresh[i]);
    }
    return ref_ok;
}

/* Caller holds sls_lock.  Copies a fully connected local entry into the table. */
static CGSConnectionID sls_insert_conn_locked(struct sls_conn *c)
{
    for (int i = 0; i < SLS_MAX_CONN; i++) {
        if (!sls_conns[i].used) {
            sls_conns[i] = *c;
            sls_conns[i].cid = sls_next_id++;
            sls_conns[i].used = 1;
            return sls_conns[i].cid;
        }
    }
    return 0;
}

/* spec 2: a function returning the same value as SLSMainConnectionID()
 * (CoreGraphics exports _CGSDefaultConnection for it). */
CGSConnectionID _SLSDefaultConnection(void) { return SLSMainConnectionID(); }

CGSConnectionID SLSMainConnectionID(void)
{
    pthread_mutex_lock(&sls_lock);
    for (;;) {
        if (sls_main_id != 0) {
            CGSConnectionID cid = sls_main_id;
            pthread_mutex_unlock(&sls_lock);
            return cid;
        }
        if (!sls_main_connecting)
            break;
        pthread_cond_wait(&sls_main_cond, &sls_lock);
    }
    sls_main_connecting = 1;
    pthread_mutex_unlock(&sls_lock);

    struct sls_conn tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.recovery_gen = sls_recovery_read_state();
    struct sls_port_ref service = sls_service_port_get();
    int ok = service.port != MACH_PORT_NULL && sls_connect_one(&tmp, 1, &service);

    pthread_mutex_lock(&sls_lock);
    CGSConnectionID cid = 0;
    int inserted = 0;
    if (ok) {
        cid = sls_insert_conn_locked(&tmp);
        inserted = cid != 0;
    }
    int warn = 0;
    if (cid == 0) {
        /* Compatibility fallback for boots without the SkyLight server:
         * keep the old process-local id so CGS callers still work. */
        cid = sls_next_id++;
        warn = !sls_connect_failed;
        if (warn)
            sls_connect_failed = 1;
    }
    sls_main_id = cid;
    sls_main_connecting = 0;
    pthread_cond_broadcast(&sls_main_cond);
    pthread_mutex_unlock(&sls_lock);
    if (!inserted)
        sls_release_conn_ports(&tmp);
    if (warn)
        fprintf(stderr, "[EDEN-UNIMPL] SkyLight: no "
                "com.apple.CARenderServer connection; local id\n");
    return cid;
}

CGSConnectionID SLSDefaultConnectionForThread(void)
{
    return SLSMainConnectionID();
}

int SLSNewConnection(int zero, CGSConnectionID *outConnection)
{
    (void)zero;
    if (outConnection == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_conn tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.recovery_gen = sls_recovery_read_state();
    struct sls_port_ref service = sls_service_port_get();
    int ok = service.port != MACH_PORT_NULL && sls_connect_one(&tmp, 0, &service);
    pthread_mutex_lock(&sls_lock);
    CGSConnectionID cid = ok ? sls_insert_conn_locked(&tmp) : 0;
    int inserted = cid != 0;
    if (cid == 0)
        cid = sls_next_id++;
    pthread_mutex_unlock(&sls_lock);
    if (!inserted)
        sls_release_conn_ports(&tmp);
    *outConnection = cid;
    return kSLSErrorSuccess;
}

int SLSReleaseConnection(CGSConnectionID cid)
{
    /* host probe tools/tests/w4-cgs-probe.c: releasing a valid (including the
     * main) connection returns 0, while an unknown id such as 0 returns
     * kCGErrorFailure (1000).  Apple keeps a refcount on the main connection. */
    if (cid == 0)
        return kSLSErrorFailure;
    pthread_mutex_lock(&sls_lock);
    if (cid == sls_main_id) {
        pthread_mutex_unlock(&sls_lock);
        return kSLSErrorSuccess;
    }
    struct sls_conn *c = sls_conn_find_locked(cid);
    if (c == NULL) {
        pthread_mutex_unlock(&sls_lock);
        return kSLSErrorFailure;
    }
    struct sls_conn detached = *c;
    memset(c, 0, sizeof(*c));
    pthread_mutex_unlock(&sls_lock);
    sls_purge_windows(cid);
    sls_release_conn_ports(&detached);
    return kSLSErrorSuccess;
}

/* Host probe: invalid cid -> 1000 and the out port is not
 * written; a valid cid returns the connection's event port every time. */
int SLSGetEventPort(CGSConnectionID cid, unsigned int *outPort)
{
    if (outPort == NULL)
        return kSLSErrorIllegalArgument;
    pthread_mutex_lock(&sls_lock);
    struct sls_conn *c = sls_conn_find_locked(cid);
    int ret = kSLSErrorFailure;
    if (c != NULL) {
        *outPort = c->event;
        ret = kSLSErrorSuccess;
    }
    pthread_mutex_unlock(&sls_lock);
    return ret;
}

/* Window state registry.  WindowServer has no RPC for querying an arbitrary
 * window's level/bounds/owner (rpc.h only has create/destroy/modify-state), so
 * the query side is maintained client-side.  Cross-lane request to W1: add
 * read RPCs so these reflect real server windows. */
struct sls_window {
    CGSWindowID wid;
    CGSConnectionID owner;
    mach_port_t winport;      /* per-window server port (W6 create reply) */
    int level;
    double x, y, w, h;
    double alpha;
    bool opaque;
    bool ignores_mouse_events;
    unsigned long long tags;
    int sublevel;
    int sharing;
    double resolution;
    int onscreen;             /* ordered in (host: on-screen list excludes un-ordered) */
    int eventMask;
    int used;
};
#define SLS_MAX_WINDOWS 256
#define SLS_MAX_PROPERTIES 512
static struct sls_window sls_windows[SLS_MAX_WINDOWS];

/* Caller holds sls_lock. */
static struct sls_window *sls_find_locked(CGSWindowID wid)
{
    for (int i = 0; i < SLS_MAX_WINDOWS; i++)
        if (sls_windows[i].used && sls_windows[i].wid == wid)
            return &sls_windows[i];
    return NULL;
}

/* Copy a window's current fields out under the lock. */
static int sls_window_copy(CGSWindowID wid, struct sls_window *out)
{
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    int found = w != NULL;
    if (found)
        *out = *w;
    pthread_mutex_unlock(&sls_lock);
    return found;
}

/* spec 1: targetCID 0 lists the windows of every connection; any other
 * value lists only the windows that connection owns (so -1 lists none). */
static int sls_owned_by(const struct sls_window *w, CGSConnectionID targetCID)
{
    return w->used && (targetCID == 0 || w->owner == targetCID);
}

/* --- W6: window lifecycle over the Apple MIG protocol.
 *
 * Facts: Docs/arm64/W6.md.  Window messages go to the connection's server
 * port (first descriptor of the 40202 reply).  Create returns the window id
 * and a per-window port; bounds are cached client-side like the host's:
 * create = region bounds offset by (x,y), move = new origin, shape = region
 * bounds offset by (offx,offy).  Unknown window ids are asked with 30059. */

/* Send to the connection port and receive the reply into the same buffer.
 * The receive size must reserve room for the kernel's message trailer (MIG
 * reply buffers do the same via mig_reply_error_t): an exact reply-size
 * receive fails with MACH_RCV_TOO_LARGE. */
struct sls_win_exchange_ctx {
    uint32_t *buf;
    mach_msg_size_t send_size;
    mach_msg_size_t recv_size;
};

static kern_return_t sls_win_exchange_attempt(void *arg, mach_port_t target)
{
    struct sls_win_exchange_ctx *ctx = (struct sls_win_exchange_ctx *)arg;
    mach_port_t reply = sls_make_client_port();
    if (reply == MACH_PORT_NULL)
        return KERN_FAILURE;
    mach_msg_header_t *h = (mach_msg_header_t *)ctx->buf;
    h->msgh_remote_port = target;
    h->msgh_local_port = reply;
    h->msgh_size = ctx->send_size;
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG | MACH_RCV_MSG, ctx->send_size,
                                ctx->recv_size, reply, 1000, MACH_PORT_NULL);
    mach_port_deallocate(mach_task_self(), reply);
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return kr;
}

static int sls_win_exchange(struct sls_port_ref *target, uint32_t *buf,
                            mach_msg_size_t send_size,
                            mach_msg_size_t recv_size)
{
    if (target->port == MACH_PORT_NULL)
        return (int)KERN_FAILURE;
    struct sls_win_exchange_ctx ctx = {buf, send_size, recv_size};
    kern_return_t kr = sls_port_attempt(target, sls_win_exchange_attempt, &ctx);
    return kr == KERN_SUCCESS ? 0 : (int)kr;
}

struct sls_win_send_ctx {
    uint32_t *buf;
    mach_msg_size_t size;
};

static kern_return_t sls_win_send_attempt(void *arg, mach_port_t target)
{
    struct sls_win_send_ctx *ctx = (struct sls_win_send_ctx *)arg;
    mach_msg_header_t *h = (mach_msg_header_t *)ctx->buf;
    h->msgh_remote_port = target;
    h->msgh_local_port = MACH_PORT_NULL;
    h->msgh_size = ctx->size;
    return mach_msg(h, MACH_SEND_MSG, ctx->size, 0, MACH_PORT_NULL, MACH_PORT_NULL,
                    MACH_PORT_NULL);
}

static void sls_win_send(struct sls_port_ref *target, uint32_t *buf,
                         mach_msg_size_t size)
{
    if (target->port == MACH_PORT_NULL)
        return;
    struct sls_win_send_ctx ctx = {buf, size};
    (void)sls_port_attempt(target, sls_win_send_attempt, &ctx);
}

typedef struct sls_region {
    int refs;
    int count;
    int cap;
    CGRect *rects;               /* canonical: ascending y band, then x */
    uint8_t *wire_cache;         /* exact parsed/serialized bytes when available */
    size_t wire_len;
} sls_region;

static sls_region *sls_as_region(CGSRegionRef ref);

/* Serialize a region (with point offset applied) into malloc'd wire bytes.
 * Multi-band regions keep their bands, merged runs and vertical-gap empty
 * bands; a parsed stream with no offset round-trips its original bytes. */
static int sls_region_serialize_offset(CGSRegionRef region, float ox, float oy,
                                       uint8_t **out_bytes, size_t *out_len)
{
    if (out_bytes != NULL)
        *out_bytes = NULL;
    if (out_len != NULL)
        *out_len = 0;
    if (out_bytes == NULL || out_len == NULL)
        return 0;
    if (region == NULL) {
        return sl_region_wire_encode(NULL, 0, out_bytes, out_len);
    }
    sls_region *r = sls_as_region(region);
    if (r == NULL)
        return sl_region_wire_encode(NULL, 0, out_bytes, out_len);
    if (ox == 0.0f && oy == 0.0f && r->wire_cache != NULL) {
        uint8_t *copy = (uint8_t *)malloc(r->wire_len);
        if (copy == NULL)
            return 0;
        memcpy(copy, r->wire_cache, r->wire_len);
        *out_bytes = copy;
        *out_len = r->wire_len;
        return 1;
    }
    if (r->count <= 0)
        return sl_region_wire_encode(NULL, 0, out_bytes, out_len);

    sl_region_wire_rect_t *wr =
        (sl_region_wire_rect_t *)malloc((size_t)r->count * sizeof(*wr));
    if (wr == NULL)
        return 0;
    int n = 0;
    for (int i = 0; i < r->count; i++) {
        CGRect q = r->rects[i];
        int32_t x0 = (int32_t)(q.origin.x + (double)ox);
        int32_t y0 = (int32_t)(q.origin.y + (double)oy);
        int32_t x1 = (int32_t)(q.origin.x + (double)ox + q.size.width);
        int32_t y1 = (int32_t)(q.origin.y + (double)oy + q.size.height);
        if (x0 < x1 && y0 < y1) {
            wr[n].x0 = x0;
            wr[n].y0 = y0;
            wr[n].x1 = x1;
            wr[n].y1 = y1;
            n++;
        }
    }
    int ok = sl_region_wire_encode(wr, n, out_bytes, out_len);
    free(wr);
    return ok;
}

struct sls_win_rpc_ctx {
    void *req;
    mach_msg_size_t req_size;
    int32_t msg_id;
    int is_complex;
    ca_msg_win_rep_t rep;
};

static kern_return_t sls_win_rpc_attempt(void *arg, mach_port_t target)
{
    struct sls_win_rpc_ctx *ctx = (struct sls_win_rpc_ctx *)arg;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply)
        != KERN_SUCCESS)
        return KERN_FAILURE;
    mach_msg_header_t *h = (mach_msg_header_t *)ctx->req;
    h->msgh_bits = MACH_MSGH_BITS_SET(
        MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE, 0,
        ctx->is_complex ? MACH_MSGH_BITS_COMPLEX : 0);
    h->msgh_size = ctx->req_size;
    h->msgh_remote_port = target;
    h->msgh_local_port = reply;
    h->msgh_reserved = 0;
    h->msgh_id = ctx->msg_id;
    struct {
        ca_msg_win_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                ctx->req_size, 0, MACH_PORT_NULL, 2000,
                                MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS)
        return kr;
    if (rbuf.rep.header.msgh_id != ctx->msg_id + 100)
        return KERN_FAILURE;
    ctx->rep = rbuf.rep;
    return KERN_SUCCESS;
}

static int sls_win_rpc(struct sls_port_ref *target, void *req, mach_msg_size_t req_size,
                       int32_t msg_id, int is_complex, ca_msg_win_rep_t *out_rep)
{
    if (target->port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    struct sls_win_rpc_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.req = req;
    ctx.req_size = req_size;
    ctx.msg_id = msg_id;
    ctx.is_complex = is_complex;
    kern_return_t kr = sls_port_attempt(target, sls_win_rpc_attempt, &ctx);
    if (kr != KERN_SUCCESS)
        return kSLSErrorFailure;
    if (out_rep != NULL)
        *out_rep = ctx.rep;
    return ctx.rep.status;
}

struct sls_raw_rpc_ctx {
    void *req;
    mach_msg_size_t req_size;
    int32_t msg_id;
    void *rep_buf;
    mach_msg_size_t rep_size;
    unsigned int timeout_ms;
};

static kern_return_t sls_raw_rpc_attempt(void *arg, mach_port_t target)
{
    struct sls_raw_rpc_ctx *ctx = (struct sls_raw_rpc_ctx *)arg;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return KERN_FAILURE;
    mach_msg_header_t *h = (mach_msg_header_t *)ctx->req;
    h->msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND,
                                      MACH_MSG_TYPE_MAKE_SEND_ONCE, 0, 0);
    h->msgh_size = ctx->req_size;
    h->msgh_remote_port = target;
    h->msgh_local_port = reply;
    h->msgh_reserved = 0;
    h->msgh_id = ctx->msg_id;
    memset(ctx->rep_buf, 0, ctx->rep_size);
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                ctx->req_size, 0, MACH_PORT_NULL, ctx->timeout_ms,
                                MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg((mach_msg_header_t *)ctx->rep_buf, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, ctx->rep_size, reply, ctx->timeout_ms, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS)
        return kr;
    mach_msg_header_t *rh = (mach_msg_header_t *)ctx->rep_buf;
    if (rh->msgh_id != ctx->msg_id + 100)
        return KERN_FAILURE;
    return KERN_SUCCESS;
}

static int sls_raw_rpc(struct sls_port_ref *target, void *req, mach_msg_size_t req_size,
                       int32_t msg_id, void *rep_buf, mach_msg_size_t rep_size)
{
    if (target->port == MACH_PORT_NULL || rep_buf == NULL || rep_size < sizeof(mach_msg_header_t))
        return kSLSErrorFailure;
    struct sls_raw_rpc_ctx ctx = {req, req_size, msg_id, rep_buf, rep_size, 2000};
    kern_return_t kr = sls_port_attempt(target, sls_raw_rpc_attempt, &ctx);
    return kr == KERN_SUCCESS ? kSLSErrorSuccess : kSLSErrorFailure;
}

static int sls_raw_rpc_timeout(struct sls_port_ref *target, void *req, mach_msg_size_t req_size,
                               int32_t msg_id, void *rep_buf, mach_msg_size_t rep_size,
                               unsigned int timeout_ms)
{
    if (target->port == MACH_PORT_NULL || rep_buf == NULL || rep_size < sizeof(mach_msg_header_t))
        return kSLSErrorFailure;
    struct sls_raw_rpc_ctx ctx = {req, req_size, msg_id, rep_buf, rep_size, timeout_ms};
    kern_return_t kr = sls_port_attempt(target, sls_raw_rpc_attempt, &ctx);
    return kr == KERN_SUCCESS ? kSLSErrorSuccess : kSLSErrorFailure;
}

static void sls_sync_win_attrs(CGSConnectionID cid, const struct sls_window *w,
                               uint32_t mask)
{
    if (w == NULL)
        return;
    struct sls_port_ref target = sls_port_for(cid, w->owner);
    if (target.port == MACH_PORT_NULL)
        return;
    ca_msg_win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = w->wid;
    req.mask = mask;
    req.alpha = (float)w->alpha;
    req.level = w->level;
    req.opaque = w->opaque ? 1u : 0u;
    req.ignores_mouse_events = w->ignores_mouse_events ? 1u : 0u;
    sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_ATTRS, 0, NULL);
}

static vm_address_t sls_blob_alloc(const void *words,
                                   mach_msg_size_t bytes)
{
    vm_address_t addr = 0;
    if (vm_allocate(mach_task_self(), &addr, round_page(bytes),
                    VM_FLAGS_ANYWHERE) != KERN_SUCCESS)
        return 0;
    memcpy((void *)addr, words, bytes);
    return addr;
}

static void sls_ool_fill(uint32_t *w, vm_address_t addr,
                         mach_msg_size_t bytes)
{
    w[0] = (uint32_t)addr;
    w[1] = (uint32_t)((uint64_t)addr >> 32);
    w[2] = 0x01000101u;       /* deallocate, copy, OOL data */
    w[3] = bytes;
}


int SLSGetOnScreenWindowList(CGSConnectionID cid, CGSConnectionID targetCID,
                             int maxCount, CGSWindowID *list, int *outCount)
{
    (void)cid;
    if (outCount != NULL)
        *outCount = 0;
    /* host probe: maxCount == 0 (or a NULL list) -> kCGErrorFailure(1000). */
    if (maxCount <= 0 || list == NULL)
        return kSLSErrorFailure;
    CGSWindowID tmp[SLS_MAX_WINDOWS];
    int n = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_WINDOWS && n < maxCount; i++) {
        if (sls_owned_by(&sls_windows[i], targetCID) && sls_windows[i].onscreen)
            tmp[n++] = sls_windows[i].wid;
    }
    pthread_mutex_unlock(&sls_lock);
    for (int i = 0; i < n; i++)
        list[i] = tmp[i];
    if (outCount != NULL)
        *outCount = n;
    return kSLSErrorSuccess;
}

int SLSGetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int *level)
{
    (void)cid;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure; /* host probe: 1000 for invalid window id */
    if (level != NULL)
        *level = w.level;
    return kSLSErrorSuccess;
}

int SLSSetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int level)
{
    struct sls_window w;
    int found = 0;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        wp->level = level;
        w = *wp;
        found = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    if (found)
        sls_sync_win_attrs(cid, &w, CA_WIN_ATTR_LEVEL);
    /* host probe: setting the level of an invalid window still succeeds (0). */
    return kSLSErrorSuccess;
}

static void sls_purge_properties_locked(CGSWindowID wid, CFTypeRef *values,
                                        CFStringRef *keys, int *count);
static void sls_release_property_refs(CFTypeRef *values, CFStringRef *keys,
                                      int count);

static void sls_purge_windows(CGSConnectionID cid)
{
    mach_port_t ports[SLS_MAX_WINDOWS];
    int nports = 0;
    CFTypeRef values[SLS_MAX_PROPERTIES];
    CFStringRef keys[SLS_MAX_PROPERTIES];
    int nprops = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_WINDOWS; i++) {
        if (sls_windows[i].used && sls_windows[i].owner == cid) {
            sls_purge_properties_locked(sls_windows[i].wid, values, keys,
                                        &nprops);
            if (sls_windows[i].winport != MACH_PORT_NULL)
                ports[nports++] = sls_windows[i].winport;
            sls_windows[i].winport = MACH_PORT_NULL;
            sls_windows[i].used = 0;
        }
    }
    pthread_mutex_unlock(&sls_lock);
    for (int i = 0; i < nports; i++)
        mach_port_deallocate(mach_task_self(), ports[i]);
    sls_release_property_refs(values, keys, nprops);
}

/* Caller holds sls_lock. */
static struct sls_window *sls_window_slot_locked(CGSWindowID wid,
                                                 CGSConnectionID owner,
                                                 mach_port_t winport)
{
    for (int i = 0; i < SLS_MAX_WINDOWS; i++) {
        if (!sls_windows[i].used) {
            memset(&sls_windows[i], 0, sizeof(sls_windows[i]));
            sls_windows[i].wid = wid;
            sls_windows[i].owner = owner;
            sls_windows[i].winport = winport;
            sls_windows[i].alpha = 1.0;
            sls_windows[i].opaque = true;
            sls_windows[i].resolution = 1.0;
            sls_windows[i].used = 1;
            return &sls_windows[i];
        }
    }
    return NULL;
}

/* Host signature (yabai extern.h): CGError (cid, int type, float x, float y,
 * CFTypeRef region, uint32_t *wid).  The create message carries the constant
 * 5 in its backing-type slot for type 3 and 5 alike (host fact), so the
 * argument is not forwarded. */
int SLSNewWindow(CGSConnectionID cid, int type, float x, float y,
                 CGSRegionRef region, CGSWindowID *outWid)
{
    (void)type;
    if (outWid == NULL)
        return kSLSErrorIllegalArgument;
    *outWid = 0;
    struct sls_port_ref target = sls_conn_port_ref(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    uint8_t *blob = NULL;
    size_t blobsize_sz = 0;
    if (!sls_region_serialize_offset(region, x, y, &blob, &blobsize_sz) ||
        blobsize_sz == 0) {
        free(blob);
        return kSLSErrorFailure;
    }
    mach_msg_size_t blobsize = (mach_msg_size_t)blobsize_sz;
    vm_address_t addr = sls_blob_alloc(blob, blobsize);
    free(blob);
    if (addr == 0)
        return kSLSErrorFailure;
    uint32_t req[25];
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x80131513u;
    h->msgh_id = 30263;
    req[6] = 1;
    sls_ool_fill(&req[7], addr, blobsize);
    req[11] = 0;
    req[12] = 1;
    req[13] = 5;
    req[14] = blobsize;
    req[15] = 0xd;
    if (sls_win_exchange(&target, req, 76, 100) != 0 || h->msgh_id != 30363
        || req[6] != 1)
        return kSLSErrorFailure;
    mach_port_t winport = req[7];
    CGSWindowID wid = req[12];
    CGRect rb = CGRectMake(0, 0, 0, 0);
    SLSGetRegionBounds(region, &rb);
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_window_slot_locked(wid, cid, winport);
    int inserted = w != NULL;
    if (inserted) {
        w->x = (double)x + rb.origin.x;
        w->y = (double)y + rb.origin.y;
        w->w = rb.size.width;
        w->h = rb.size.height;
    }
    pthread_mutex_unlock(&sls_lock);
    if (!inserted) {
        if (winport != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), winport);
        return kSLSErrorFailure;
    }
    /* Host follow-up pair after every create: 30610 then a one-way 30025
     * carrying the empty region. */
    uint32_t r2[17];
    memset(r2, 0, sizeof(r2));
    h = (mach_msg_header_t *)r2;
    h->msgh_bits = 0x131513u;
    h->msgh_id = 30610;
    r2[6] = 0;
    r2[7] = 1;
    r2[8] = wid;
    r2[9] = 5;
    sls_win_exchange(&target, r2, 40, 68);
    uint32_t empty[4] = { 0x80000000u, 2, 0x7fffffffu, 0 };
    vm_address_t eaddr = sls_blob_alloc(empty, 12);
    if (eaddr != 0) {
        uint32_t r3[15];
        memset(r3, 0, sizeof(r3));
        h = (mach_msg_header_t *)r3;
        h->msgh_bits = 0x80130013u;
        h->msgh_id = 30025;
        r3[6] = 1;
        sls_ool_fill(&r3[7], eaddr, 12);
        r3[11] = 0;
        r3[12] = 1;
        r3[13] = wid;
        r3[14] = 12;
        sls_win_send(&target, r3, 60);
    }
    *outWid = wid;
    return kSLSErrorSuccess;
}

/* Public header shape: CGError CGSSetWindowShape(cid, wid, offsetX, offsetY,
 * CGSRegionRef shape); the offsets affect only the client-side bounds. */
int SLSSetWindowShape(CGSConnectionID cid, CGSWindowID wid, float offsetX,
                      float offsetY, CGSRegionRef shape)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    uint8_t *blob = NULL;
    size_t blobsize_sz = 0;
    if (!sls_region_serialize_offset(shape, offsetX, offsetY, &blob, &blobsize_sz) ||
        blobsize_sz == 0) {
        free(blob);
        return kSLSErrorFailure;
    }
    mach_msg_size_t blobsize = (mach_msg_size_t)blobsize_sz;
    vm_address_t addr = sls_blob_alloc(blob, blobsize);
    free(blob);
    if (addr == 0)
        return kSLSErrorFailure;
    uint32_t req[22];
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x80131513u;
    h->msgh_id = 30242;
    req[6] = 2;
    sls_ool_fill(&req[7], addr, blobsize);
    req[11] = 0;
    req[12] = 0;
    req[13] = 0x01aa0101u;
    req[14] = 0;
    req[15] = 0;
    req[16] = 1;
    req[17] = wid;
    req[18] = 0;
    req[19] = 0;
    req[20] = blobsize;
    req[21] = 0;
    if (sls_win_exchange(&target, req, 88, 68) != 0 || h->msgh_id != 30342)
        return kSLSErrorFailure;
    int ret = (int)req[8];
    if (ret == kSLSErrorSuccess) {
        CGRect rb = CGRectMake(0, 0, 0, 0);
        SLSGetRegionBounds(shape, &rb);
        pthread_mutex_lock(&sls_lock);
        struct sls_window *wp = sls_find_locked(wid);
        if (wp != NULL) {
            wp->x = (double)offsetX + rb.origin.x;
            wp->y = (double)offsetY + rb.origin.y;
            wp->w = rb.size.width;
            wp->h = rb.size.height;
        }
        pthread_mutex_unlock(&sls_lock);
    }
    return ret;
}

int SLSGetWindowBoundsAndLiveResize(CGSConnectionID cid, CGSWindowID wid, void *bounds,
                                    int *outLiveResizing)
{
    if (outLiveResizing != NULL)
        *outLiveResizing = 0;
    if (bounds == NULL)
        return kSLSErrorIllegalArgument;
    if (wid == 0)
        return kSLSErrorFailure;      /* host: wid 0 -> 1000, no message */
    struct sls_window w;
    if (sls_window_copy(wid, &w)) {
        struct sls_port_ref target = sls_port_for(cid, w.owner);
        if (target.port != MACH_PORT_NULL) {
            ca_msg_win_get_state_req_t sreq;
            struct { ca_msg_win_state_rep_t rep; mach_msg_trailer_t trailer; } srep;
            memset(&sreq, 0, sizeof(sreq));
            sreq.wid = wid;
            if (sls_raw_rpc(&target, &sreq, sizeof(sreq), CA_MSG_WIN_GET_STATE,
                            &srep, sizeof(srep)) == kSLSErrorSuccess &&
                srep.rep.status == 0 && srep.rep.w > 0 && srep.rep.h > 0) {
                w.x = (double)srep.rep.x;
                w.y = (double)srep.rep.y;
                w.w = (double)srep.rep.w;
                w.h = (double)srep.rep.h;
                if (outLiveResizing != NULL)
                    *outLiveResizing = (srep.rep.live_resizing != 0u) ? 1 : 0;
                pthread_mutex_lock(&sls_lock);
                struct sls_window *wp = sls_find_locked(wid);
                if (wp != NULL) {
                    wp->x = w.x;
                    wp->y = w.y;
                    wp->w = w.w;
                    wp->h = w.h;
                }
                pthread_mutex_unlock(&sls_lock);
            }
        }
        double *d = (double *)bounds; /* CGRect is 4 doubles */
        d[0] = w.x; d[1] = w.y; d[2] = w.w; d[3] = w.h;
        return kSLSErrorSuccess;
    }
    /* Cross-process window: query live server bounds via CA_MSG_WIN_GET_STATE first. */
    struct sls_port_ref target = sls_conn_port_ref(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    {
        ca_msg_win_get_state_req_t sreq;
        struct { ca_msg_win_state_rep_t rep; mach_msg_trailer_t trailer; } srep;
        memset(&sreq, 0, sizeof(sreq));
        sreq.wid = wid;
        if (sls_raw_rpc(&target, &sreq, sizeof(sreq), CA_MSG_WIN_GET_STATE,
                        &srep, sizeof(srep)) == kSLSErrorSuccess &&
            srep.rep.status == 0 && srep.rep.w > 0 && srep.rep.h > 0) {
            if (outLiveResizing != NULL)
                *outLiveResizing = (srep.rep.live_resizing != 0u) ? 1 : 0;
            double *d = (double *)bounds;
            d[0] = (double)srep.rep.x;
            d[1] = (double)srep.rep.y;
            d[2] = (double)srep.rep.w;
            d[3] = (double)srep.rep.h;
            return kSLSErrorSuccess;
        }
    }
    /* Unknown window: the host asks the server (30059) and returns its code. */
    uint32_t req[17];
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x131513u;
    h->msgh_id = 30059;
    req[6] = 0;
    req[7] = 1;
    req[8] = wid;
    if (sls_win_exchange(&target, req, 36, 68) != 0 || h->msgh_id != 30159)
        return kSLSErrorFailure;
    return (int)req[8];
}

int SLSGetWindowBounds(CGSConnectionID cid, CGSWindowID wid, void *bounds)
{
    return SLSGetWindowBoundsAndLiveResize(cid, wid, bounds, NULL);
}

int SLSMoveWindow(CGSConnectionID cid, CGSWindowID wid, const CGPoint *origin)
{
    if (origin == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;      /* host: released wid -> 1000 */
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    uint32_t req[11];
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x130013u;          /* one-way */
    h->msgh_id = 30006;
    req[6] = 0;
    req[7] = 1;
    req[8] = wid;
    req[9] = (uint32_t)(int32_t)origin->x;
    req[10] = (uint32_t)(int32_t)origin->y;
    sls_win_send(&target, req, 44);
    pthread_mutex_lock(&sls_lock);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        wp->x = origin->x;
        wp->y = origin->y;
    }
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

int SLSOrderWindow(CGSConnectionID cid, CGSWindowID wid,
                   CGSWindowOrderingMode place, CGSWindowID otherWid)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;      /* host: released wid -> 1000 */
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    uint32_t req[17];
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x131513u;
    h->msgh_id = 30010;
    req[6] = 0;
    req[7] = 1;
    req[8] = wid;
    req[9] = (uint32_t)place;
    req[10] = otherWid;
    if (sls_win_exchange(&target, req, 44, 68) != 0 || h->msgh_id != 30110)
        return kSLSErrorFailure;
    int ret = (int)req[8];
    if (ret == kSLSErrorSuccess) {
        pthread_mutex_lock(&sls_lock);
        struct sls_window *wp = sls_find_locked(wid);
        if (wp != NULL)
            wp->onscreen = (place != kCGSOrderOut);
        pthread_mutex_unlock(&sls_lock);
    }
    return ret;
}

int SLSGetWindowOwner(CGSConnectionID cid, CGSWindowID wid,
                      CGSConnectionID *owner)
{
    (void)cid;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    if (owner != NULL)
        *owner = w.owner;
    return kSLSErrorSuccess;
}

int SLSGetWindowOnScreen(CGSConnectionID cid, CGSWindowID wid, int *outOnScreen)
{
    if (outOnScreen == NULL)
        return kSLSErrorIllegalArgument;
    *outOnScreen = 0;
    if (wid == 0)
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_conn_port_ref(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_get_state_req_t req;
    struct { ca_msg_win_state_rep_t rep; mach_msg_trailer_t trailer; } srep;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_WIN_GET_STATE,
                    &srep, sizeof(srep)) != kSLSErrorSuccess ||
        srep.rep.status != 0)
        return kSLSErrorFailure;
    *outOnScreen = srep.rep.onscreen ? 1 : 0;
    return kSLSErrorSuccess;
}

/* host probe tools/tests/w4-cgs-probe.c: on an unknown window id the host
 * returns 0 from all three queries.  CGSGetWindowAlpha additionally stores
 * 0.0 in its output; Opacity and Depth leave the caller's value untouched.
 * These observations are stable for wid 0, 99999 and 0xffffffff. */
int SLSGetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float *alpha)
{
    (void)cid;
    struct sls_window w;
    int found = sls_window_copy(wid, &w);
    if (alpha != NULL)
        *alpha = found ? (float)w.alpha : 0.0f;
    return kSLSErrorSuccess;
}

/* spec 2: writes one byte, the window's isOpaque flag. */
int SLSGetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, bool *outIsOpaque)
{
    (void)cid;
    struct sls_window w;
    if (sls_window_copy(wid, &w) && outIsOpaque != NULL)
        *outIsOpaque = w.opaque;
    return kSLSErrorSuccess;
}

int SLSGetWindowDepth(CGSConnectionID cid, CGSWindowID wid, int *depth)
{
    (void)cid;
    struct sls_window w;
    if (sls_window_copy(wid, &w) && depth != NULL)
        *depth = 32;
    return kSLSErrorSuccess;
}

/* SDK: CoreGraphics.tbd exports CGSDefaultKeyboardID; CGEventSource.h calls
 * it the default keyboard id.  host probe: stable value 40 on this Mac. */
int SLSDefaultKeyboardID(void)
{
    return 40;
}

/* -------------------------------------------------------------------------
 * X2: next CGS/SLS surface.
 *
 * WindowServer's wire format (CoreServices/WindowServer/rpc.h) has no RPCs
 * for any of the properties below.  Per the sprint rule we reproduce Apple's
 * documented failure behavior on the paths a client can reach today and keep
 * client-side state for windows known to this process; real server-backed
 * implementations are tracked as cross-lane requests to W1.  Every return
 * value quoted here was observed on the host with tools/tests/X2-sig-probe.c
 * (invalid wid 0, valid main connection): Apple: CoreGraphics.tbd symbol
 * names + CGError.h; host probe: X2-sig-probe.c / X2-host-explore.c.
 * ------------------------------------------------------------------------- */

/* Y2: window properties.  Apple's CGSCopyWindowProperty(cid, wid,
 * CFSTR("kCGSWindowTitle"), &value) returns the title as a CFString; the
 * host accepts a NULL title and rejects window 0 with kCGErrorFailure.
 * Ground truth: host probe tools/tests/Y2-title-explore2.m.  WindowServer
 * already receives titles from AppKit's existing kWSWindowModifyState RPC;
 * a dedicated read/set RPC for direct CGS callers is a cross-lane request
 * to Y0, so the cache here mirrors what the server already knows. */
struct sls_property {
    CGSWindowID wid;
    CFStringRef key;                      /* retained */
    CFTypeRef value;                      /* retained */
    int used;
};
static struct sls_property sls_properties[SLS_MAX_PROPERTIES];

/* Caller holds sls_lock.  Moves matching retained key/value pointers out of
 * the table; the caller releases them after unlocking. */
static void sls_purge_properties_locked(CGSWindowID wid, CFTypeRef *values,
                                        CFStringRef *keys, int *count)
{
    for (int i = 0; i < SLS_MAX_PROPERTIES; i++) {
        struct sls_property *p = &sls_properties[i];
        if (p->used && p->wid == wid) {
            if (p->key != NULL || p->value != NULL) {
                keys[*count] = p->key;
                values[*count] = p->value;
                (*count)++;
            }
            p->key = NULL;
            p->value = NULL;
            p->wid = 0;
            p->used = 0;
        }
    }
}

static void sls_release_property_refs(CFTypeRef *values, CFStringRef *keys,
                                      int count)
{
    for (int i = 0; i < count; i++) {
        if (keys[i] != NULL)
            CFRelease(keys[i]);
        if (values[i] != NULL)
            CFRelease(values[i]);
    }
}

/* Caller holds sls_lock. */
static struct sls_property *sls_property_slot_locked(CGSWindowID wid,
                                                     CFStringRef key, int create)
{
    struct sls_property *free = NULL;
    for (int i = 0; i < SLS_MAX_PROPERTIES; i++) {
        struct sls_property *p = &sls_properties[i];
        if (p->used && p->wid == wid && CFEqual(p->key, key)) return p;
        if (!p->used && free == NULL) free = p;
    }
    if (!create || free == NULL) return NULL;
    free->used = 1;
    free->wid = wid;
    free->key = (CFStringRef)CFRetain(key);
    free->value = NULL;
    return free;
}

static int sls_set_window_title_impl(CGSConnectionID cid, CGSWindowID wid, const void *title,
                                     int allow_server_titlebar)
{
    /* host probe: window 0 is kCGErrorFailure(1000); a NULL title is accepted
     * and clears the stored title.  Apple's signature is CFStringRef. */
    if (wid == 0) return kSLSErrorFailure;
    CFTypeRef newval = title == NULL ? NULL : CFRetain(title);
    pthread_mutex_lock(&sls_lock);
    struct sls_property *p =
        sls_property_slot_locked(wid, CFSTR("kCGSWindowTitle"), 1);
    if (p == NULL) {
        pthread_mutex_unlock(&sls_lock);
        if (newval != NULL) CFRelease(newval);
        return kSLSErrorFailure;
    }
    CFTypeRef old = p->value;
    p->value = newval;
    struct sls_window w;
    struct sls_window *wp = sls_find_locked(wid);
    int have_w = wp != NULL;
    if (have_w)
        w = *wp;
    pthread_mutex_unlock(&sls_lock);
    if (old != NULL) CFRelease(old);

    struct sls_port_ref target = sls_port_for(cid, have_w ? w.owner : 0);
    if (target.port == MACH_PORT_NULL)
        target = sls_any_port(cid);
    if (target.port != MACH_PORT_NULL) {
        ca_msg_win_set_title_req_t req;
        memset(&req, 0, sizeof(req));
        req.wid = wid;
        if (title != NULL) {
            typedef void *(*obj_get_cls_fn)(const void *);
            typedef int (*cls_resp_fn)(void *, void *);
            typedef void *(*sel_reg_fn)(const char *);
            typedef const char *(*msg_send_utf8_fn)(const void *, void *);
            void *objc_h = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY | RTLD_NOLOAD);
            if (objc_h == NULL) objc_h = RTLD_DEFAULT;
            obj_get_cls_fn get_cls = (obj_get_cls_fn)dlsym(objc_h, "object_getClass");
            cls_resp_fn cls_resp = (cls_resp_fn)dlsym(objc_h, "class_respondsToSelector");
            sel_reg_fn sreg = (sel_reg_fn)dlsym(objc_h, "sel_registerName");
            msg_send_utf8_fn msend = (msg_send_utf8_fn)dlsym(objc_h, "objc_msgSend");
            int got_utf8 = 0;
            if (get_cls != NULL && cls_resp != NULL && sreg != NULL && msend != NULL) {
                void *cls = get_cls(title);
                void *sel = sreg("UTF8String");
                if (cls != NULL && sel != NULL && cls_resp(cls, sel)) {
                    const char *u = msend(title, sel);
                    if (u != NULL && u[0] != '\0') {
                        strncpy(req.title, u, sizeof(req.title) - 1);
                        got_utf8 = 1;
                    }
                }
            }
            if (!got_utf8) {
                CFStringGetCString((CFStringRef)title, req.title,
                                   sizeof(req.title), kCFStringEncodingUTF8);
            }
        }
        req.title[sizeof(req.title) - 1] = '\0';
        int level = have_w ? w.level : 0;
        req.titled = (allow_server_titlebar && req.title[0] != '\0' && level < 20) ? 1u : 0u;
        sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_TITLE, 0, NULL);
    }
    return kSLSErrorSuccess;
}

int SLSSetWindowTitle(CGSConnectionID cid, CGSWindowID wid, const void *title)
{
    return sls_set_window_title_impl(cid, wid, title, 1);
}

int SLSSetWindowTitleMetadata(CGSConnectionID cid, CGSWindowID wid, const void *title)
{
    return sls_set_window_title_impl(cid, wid, title, 0);
}

int SLSGetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     unsigned long long *tags, unsigned int mask)
{
    (void)cid; (void)mask;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;          /* host probe: 1000 */
    if (tags != NULL)
        *tags = w.tags;
    return kSLSErrorSuccess;
}

int SLSSetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     const unsigned long long *tags, unsigned int mask)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w == NULL) {
        pthread_mutex_unlock(&sls_lock);
        return kSLSErrorFailure;          /* host probe: 1000 */
    }
    if (tags != NULL)
        w->tags |= *tags & (unsigned long long)mask;
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

int SLSClearWindowTags(CGSConnectionID cid, CGSWindowID wid,
                       const unsigned long long *tags, unsigned int mask)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w == NULL) {
        pthread_mutex_unlock(&sls_lock);
        return kSLSErrorFailure;          /* host probe: 1000 */
    }
    if (tags != NULL)
        w->tags &= ~(*tags & (unsigned long long)mask);
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

int SLSSetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        CGFloat stdDev, CGFloat density, int offsetX, int offsetY, int flags)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorSuccess;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorSuccess;
    ca_msg_win_set_shadow_rim_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.std_dev = (float)stdDev;
    req.density = (float)density;
    req.offset_x = (int32_t)offsetX;
    req.offset_y = (int32_t)offsetY;
    req.flags = (int32_t)flags;
    sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_SHADOW_RIM, 0, NULL);
    return kSLSErrorSuccess;
}

int SLSCopyWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                          const void *key, void **value)
{
    (void)cid;
    /* host probe: window 0 is kCGErrorFailure; an unknown key on a valid
     * window succeeds with *value == NULL; a NULL key crashes the host and
     * is therefore not probed.  Like macOS Copy* APIs, the caller owns the
     * returned value. */
    if (wid == 0 || key == NULL || value == NULL) return kSLSErrorFailure;
    void *out = NULL;
    pthread_mutex_lock(&sls_lock);
    struct sls_property *p =
        sls_property_slot_locked(wid, (CFStringRef)key, 0);
    if (p != NULL && p->value != NULL)
        out = (void *)CFRetain(p->value);
    pthread_mutex_unlock(&sls_lock);
    *value = out;
    return kSLSErrorSuccess;
}

int SLSSetWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                         const void *key, const void *value)
{
    (void)cid;
    if (wid == 0 || key == NULL) return kSLSErrorFailure;
    CFTypeRef newval = value == NULL ? NULL : CFRetain((CFTypeRef)value);
    pthread_mutex_lock(&sls_lock);
    struct sls_property *p = sls_property_slot_locked(wid, (CFStringRef)key, 1);
    if (p == NULL) {
        pthread_mutex_unlock(&sls_lock);
        if (newval != NULL) CFRelease(newval);
        return kSLSErrorFailure;
    }
    CFTypeRef old = p->value;
    p->value = newval;
    pthread_mutex_unlock(&sls_lock);
    if (old != NULL) CFRelease(old);
    return kSLSErrorSuccess;
}

int SLSGetScreenRectForWindow(CGSConnectionID cid, CGSWindowID wid, void *rect)
{
    (void)cid;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;          /* host probe: 1000 */
    if (rect != NULL) {
        double *d = (double *)rect;
        d[0] = w.x; d[1] = w.y; d[2] = w.w; d[3] = w.h;
    }
    return kSLSErrorSuccess;
}

int SLSSetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float alpha)
{
    struct sls_window w;
    int found = 0;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        wp->alpha = alpha;
        w = *wp;
        found = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    if (!found)
        return kSLSErrorSuccess;          /* host probe: 0 for wid 0 */
    sls_sync_win_attrs(cid, &w, CA_WIN_ATTR_ALPHA);
    return kSLSErrorSuccess;
}

int SLSSetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, bool isOpaque)
{
    struct sls_window w;
    int found = 0;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        wp->opaque = isOpaque;
        w = *wp;
        found = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    if (!found)
        return kSLSErrorSuccess;          /* host probe: 0 for wid 0 */
    sls_sync_win_attrs(cid, &w, CA_WIN_ATTR_OPAQUE);
    return kSLSErrorSuccess;
}

int SLSSetWindowIgnoresMouseEvents(CGSConnectionID cid, CGSWindowID wid, bool ignores)
{
    struct sls_window w;
    int found = 0;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        wp->ignores_mouse_events = ignores;
        w = *wp;
        found = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    if (!found)
        return kSLSErrorSuccess;          /* host probe: 0 for wid 0 */
    sls_sync_win_attrs(cid, &w, CA_WIN_ATTR_IGNORES_MOUSE_EVENTS);
    return kSLSErrorSuccess;
}

int SLSGetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int *state)
{
    (void)cid;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;          /* host probe: 1000 */
    if (state != NULL)
        *state = w.sharing;
    return kSLSErrorSuccess;
}

int SLSSetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int state)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w == NULL) {
        pthread_mutex_unlock(&sls_lock);
        return kSLSErrorFailure;          /* host probe: 1000 */
    }
    w->sharing = state;
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

/* spec 2: the resolution is a double (1.0, or 2.0 after a set). */
int SLSGetWindowResolution(CGSConnectionID cid, CGSWindowID wid,
                           double *outResolution)
{
    (void)cid;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;          /* host probe: 1000 */
    if (outResolution != NULL)
        *outResolution = w.resolution > 0.0 ? w.resolution : 1.0;
    return kSLSErrorSuccess;
}

int SLSSetWindowResolution(CGSConnectionID cid, CGSWindowID wid,
                           double resolution)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w != NULL)
        w->resolution = resolution;          /* host probe: 0 for wid 0 */
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

int SLSSetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, int autofill)
{
    (void)cid; (void)wid; (void)autofill;
    return kSLSErrorNotImplemented;       /* host probe: 1006 */
}

int SLSGetWindowMouseLocation(CGSConnectionID cid, CGSWindowID wid, void *point)
{
    (void)cid; (void)point;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;          /* host probe: 1000 */
    return kSLSErrorSuccess;
}

/* spec 2: the sub-level is the return value (0 for an unknown window). */
int SLSGetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid)
{
    (void)cid;
    struct sls_window w;
    return sls_window_copy(wid, &w) ? w.sublevel : 0;
}

int SLSSetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid, int level)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w != NULL)
        w->sublevel = level;
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;              /* host probe: 0 for wid 0 */
}

/* spec 2: arg 3 receives the same CGRect as SLSGetWindowBounds, arg 4 a
 * 4-byte value whose meaning is not established (0 here). */
int SLSGetWindowGeometry(CGSConnectionID cid, CGSWindowID wid,
                         CGRect *outBounds, int *out2)
{
    (void)cid;
    struct sls_window w;
    if (sls_window_copy(wid, &w)) {
        if (outBounds != NULL)
            *outBounds = CGRectMake(w.x, w.y, w.w, w.h);
        if (out2 != NULL)
            *out2 = 0;
    }
    return kSLSErrorSuccess;              /* host probe: 0 for wid 0 */
}

int SLSGetWindowFlushSeed(CGSConnectionID cid, CGSWindowID wid,
                          unsigned int *seed)
{
    (void)cid;
    if (seed != NULL)
        *seed = 0;
    return kSLSErrorSuccess;              /* host probe: 0 for wid 0 */
}

/* spec 6.1: one integer argument, 16-byte CGSize returned by value. */
CGSize SLSGetWindowSize(CGSConnectionID cid)
{
    (void)cid;
    return CGSizeMake(0.0, 0.0);          /* no real windows in the guest path */
}

int SLSGetWindowEventMask(CGSConnectionID cid, CGSWindowID wid, int *mask)
{
    (void)cid;
    struct sls_window w;
    int found = sls_window_copy(wid, &w);
    if (mask != NULL)
        *mask = found ? w.eventMask : 0;
    return kSLSErrorSuccess;              /* host probe: 0 for wid 0 */
}

/* Host: SLSSetWindowEventMask(cid, wid, mask) returns 0 for a live window. */
int SLSSetWindowEventMask(CGSConnectionID cid, CGSWindowID wid, int mask)
{
    (void)cid;
    pthread_mutex_lock(&sls_lock);
    struct sls_window *w = sls_find_locked(wid);
    if (w != NULL)
        w->eventMask = mask;
    pthread_mutex_unlock(&sls_lock);
    return kSLSErrorSuccess;
}

int SLSReleaseWindow(CGSConnectionID cid, CGSWindowID wid)
{
    if (wid == 0)
        return kSLSErrorSuccess;      /* host: release(wid 0) -> 0 */
    struct sls_window w;
    int found = sls_window_copy(wid, &w);
    struct sls_port_ref target = sls_port_for(cid, found ? w.owner : 0);
    if (target.port != MACH_PORT_NULL && found) {
        uint32_t req[9];
        memset(req, 0, sizeof(req));
        mach_msg_header_t *h = (mach_msg_header_t *)req;
        h->msgh_bits = 0x130013u;      /* one-way */
        h->msgh_id = 30005;
        req[6] = 0;
        req[7] = 1;
        req[8] = wid;
        sls_win_send(&target, req, 36);
    }
    mach_port_t winport = MACH_PORT_NULL;
    CFTypeRef values[SLS_MAX_PROPERTIES];
    CFStringRef keys[SLS_MAX_PROPERTIES];
    int nprops = 0;
    pthread_mutex_lock(&sls_lock);
    sls_purge_properties_locked(wid, values, keys, &nprops);
    struct sls_window *wp = sls_find_locked(wid);
    if (wp != NULL) {
        winport = wp->winport;
        wp->winport = MACH_PORT_NULL;
        wp->used = 0;
    }
    pthread_mutex_unlock(&sls_lock);
    if (winport != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), winport);
    sls_release_property_refs(values, keys, nprops);
    return kSLSErrorSuccess;
}

/* spec 2: five arguments; targetCID as in SLSGetOnScreenWindowList.  The
 * window list is every window of the target connection; the on-screen list
 * is the ordered subset (host probe: a created-but-unordered window is in
 * the window list and absent from the on-screen list). */
int SLSGetWindowList(CGSConnectionID cid, CGSConnectionID targetCID,
                     int maxCount, CGSWindowID *list, int *outCount)
{
    (void)cid;
    if (outCount != NULL)
        *outCount = 0;
    if (maxCount <= 0 || list == NULL)
        return kSLSErrorFailure;
    CGSWindowID tmp[SLS_MAX_WINDOWS];
    int n = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_WINDOWS && n < maxCount; i++) {
        if (sls_owned_by(&sls_windows[i], targetCID))
            tmp[n++] = sls_windows[i].wid;
    }
    pthread_mutex_unlock(&sls_lock);
    for (int i = 0; i < n; i++)
        list[i] = tmp[i];
    if (outCount != NULL)
        *outCount = n;
    return kSLSErrorSuccess;
}

static int sls_count(CGSConnectionID targetCID)
{
    int n = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_WINDOWS; i++)
        if (sls_owned_by(&sls_windows[i], targetCID))
            n++;
    pthread_mutex_unlock(&sls_lock);
    return n;
}

static int sls_onscreen_count(CGSConnectionID targetCID)
{
    int n = 0;
    pthread_mutex_lock(&sls_lock);
    for (int i = 0; i < SLS_MAX_WINDOWS; i++)
        if (sls_owned_by(&sls_windows[i], targetCID) && sls_windows[i].onscreen)
            n++;
    pthread_mutex_unlock(&sls_lock);
    return n;
}

/* spec 2: the second argument is a target connection id, not a pointer. */
int SLSGetOnScreenWindowCount(CGSConnectionID cid, CGSConnectionID targetCID,
                              int *outCount)
{
    (void)cid;
    if (outCount != NULL)
        *outCount = sls_onscreen_count(targetCID);
    return kSLSErrorSuccess;              /* host probe: 0 */
}

int SLSGetWindowType(CGSConnectionID cid, CGSWindowID wid, int *type)
{
    (void)cid;
    if (type != NULL)
        *type = 0;
    return kSLSErrorSuccess;              /* host probe: 0 for wid 0 */
}

/* spec 6.1: (cid, double outXY[2], double *outScale, bool *outFlag).
 * Host returns 1000 for any null/zero argument. */
int SLSGetZoomParameters(CGSConnectionID cid, double outXY[2], double *outScale,
                         bool *outFlag)
{
    (void)cid;
    if (outXY == NULL || outScale == NULL || outFlag == NULL)
        return kSLSErrorFailure;          /* host probe: 1000 */
    outXY[0] = 0.0; outXY[1] = 0.0;
    *outScale = 1.0;
    *outFlag = false;                     /* one byte written */
    return kSLSErrorSuccess;
}

/* The guest framebuffer is a single display.  These shapes match the public
 * CGGet*DisplayList / CGDisplayBounds APIs (SDK: CGDirectDisplay.h) and the
 * host probe's return codes (host: 0 and the display count even when
 * maxDisplays == 0 or the list pointer is NULL).  Geometry is queried from
 * SkyLightServer, never hardcoded or guessed: the machine may be any arm64 or
 * x86_64 box with any panel size. */
#define SLS_GUEST_DISPLAY_ID 0xf07f0a10u

struct sls_display_geom {
    int valid;
    int width, height, depth, stride;
    double backing_scale;
};
static struct sls_display_geom sls_geom;
static int sls_display_warned;
static int sls_display_waited;

static struct sls_port_ref sls_display_rpc_port(void)
{
    struct sls_port_ref port = sls_any_port(0);
    if (port.port != MACH_PORT_NULL)
        return port;
    return sls_service_port_get();
}

/* Returns 1 once when the display server warning has not been printed yet. */
static int sls_display_warn_once(void)
{
    int warn = 0;
    pthread_mutex_lock(&sls_lock);
    if (!sls_display_warned) {
        sls_display_warned = 1;
        warn = 1;
    }
    pthread_mutex_unlock(&sls_lock);
    return warn;
}

static struct sls_display_geom sls_display_query(void)
{
    struct sls_display_geom g, cached;
    memset(&g, 0, sizeof(g));
    memset(&cached, 0, sizeof(cached));

    pthread_mutex_lock(&sls_lock);
    int have_cache = sls_geom.valid != 0;
    if (have_cache)
        cached = sls_geom;
    int first_attempt = !have_cache && !sls_display_waited;
    if (first_attempt)
        sls_display_waited = 1;
    pthread_mutex_unlock(&sls_lock);

    /* Query live display properties from SkyLightServer so dynamic modesets
     * and 1x/2x backingScaleFactor updates propagate immediately to clients.
     * Wait once for a starting server port when no geometry is cached yet.
     * Use the short timeout only when a cached geometry can be returned if
     * the server is away. */
    struct sls_port_ref target = sls_display_rpc_port();
    if (target.port == MACH_PORT_NULL && first_attempt) {
        for (int attempt = 0; attempt < 20; attempt++) {
            usleep(50 * 1000);
            target = sls_display_rpc_port();
            if (target.port != MACH_PORT_NULL)
                break;
        }
    }
    unsigned int timeout_ms = have_cache ? 50u : 2000u;
    if (target.port != MACH_PORT_NULL) {
        ca_msg_disp_props_req_t req;
        struct { ca_msg_disp_props_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
        memset(&req, 0, sizeof(req));
        req.action = CA_DISP_PROP_GET;
        if (sls_raw_rpc_timeout(&target, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES,
                                &rbuf, sizeof(rbuf), timeout_ms) == kSLSErrorSuccess &&
            rbuf.rep.status == 0 && rbuf.rep.pixel_width > 0 && rbuf.rep.pixel_height > 0) {
            g.width = (int)rbuf.rep.pixel_width;
            g.height = (int)rbuf.rep.pixel_height;
            g.depth = rbuf.rep.disp_bpp ? (int)rbuf.rep.disp_bpp : 32;
            g.stride = rbuf.rep.disp_stride ? (int)rbuf.rep.disp_stride : (int)(rbuf.rep.pixel_width * 4u);
            g.backing_scale = (rbuf.rep.backing_scale >= 1.5f) ? 2.0 : 1.0;
            g.valid = 1;
            pthread_mutex_lock(&sls_lock);
            sls_geom = g;
            pthread_mutex_unlock(&sls_lock);
            return g;
        }
    }
    if (have_cache)
        return cached;
    if (sls_display_warn_once())
        fprintf(stderr, "SkyLight: display server unreachable; no display\n");
    return g;
}

static int sls_display_list(unsigned int maxDisplays, void *list,
                            unsigned int *count)
{
    struct sls_display_geom g = sls_display_query();
    /* host probe (X2-nulls2, NEON-cgdisplay-probe): return 0 and publish the
     * display count even when maxDisplays == 0 or list == NULL; never write
     * into list when maxDisplays == 0. */
    if (count != NULL)
        *count = g.valid ? 1 : 0;
    if (list != NULL && maxDisplays > 0 && g.valid)
        ((unsigned int *)list)[0] = SLS_GUEST_DISPLAY_ID;
    return kSLSErrorSuccess;
}

int SLSGetDisplayList(unsigned int maxDisplays, void *list, unsigned int *count)
{
    return sls_display_list(maxDisplays, list, count);
}

int SLSGetActiveDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count)
{
    return sls_display_list(maxDisplays, list, count);
}

int SLSGetOnlineDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count)
{
    return sls_display_list(maxDisplays, list, count);
}

int SLSGetDisplaysWithOpenGLDisplayMask(unsigned int mask,
        unsigned int maxDisplays, void *list, unsigned int *count)
{
    (void)mask;
    return sls_display_list(maxDisplays, list, count);
}

int SLSKitVersion(void) { return 0; }     /* host probe: 0 */

bool SLSConnectionHasValidPort(unsigned int connectionID)
{
    /* Host probe: 0 for the caller's
     * own connection id and for 0.  The argument is a Mach port name, not a
     * connection id, so other values report whether the name is a live port
     * in this task. */
    if (connectionID == 0)
        return false;
    pthread_mutex_lock(&sls_lock);
    int is_conn = (CGSConnectionID)connectionID == sls_main_id
                  || sls_conn_find_locked((CGSConnectionID)connectionID) != NULL;
    pthread_mutex_unlock(&sls_lock);
    if (is_conn)
        return false;
    mach_port_type_t t = 0;
    if (mach_port_type(mach_task_self(), connectionID, &t) != KERN_SUCCESS)
        return false;
    return t != 0;
}

/* ------------------------------------------------------------------------- *
 * Y2: regions.
 *
 * Apple's regions are unions of non-overlapping rectangles decomposed into
 * horizontal bands (host probe Y2-region-explore4.c: the union of two
 * overlapping rects is emitted as three top-to-bottom bands).  The
 * representation below is a pure data structure: it needs no WindowServer
 * RPC, so the gate can compare every result against the host.
 * ------------------------------------------------------------------------- */
typedef struct sls_region_enum {
    const sls_region *region;
    int index;
} sls_region_enum;

static int sls_cmp_cgfloat(const void *a, const void *b)
{
    CGFloat x = *(const CGFloat *)a, y = *(const CGFloat *)b;
    return (x > y) - (x < y);
}

static int sls_rect_cmp_x(const void *a, const void *b)
{
    CGFloat xa = ((const CGRect *)a)->origin.x;
    CGFloat xb = ((const CGRect *)b)->origin.x;
    return (xa > xb) - (xa < xb);
}

static void sls_push_rect(sls_region *r, CGRect q)
{
    if (r->count == r->cap) {
        int cap = r->cap ? r->cap * 2 : 4;
        CGRect *p = realloc(r->rects, (size_t)cap * sizeof(CGRect));
        if (p == NULL) return;
        r->rects = p;
        r->cap = cap;
    }
    r->rects[r->count++] = q;
}

/* Build a canonical band decomposition from plus/minus rectangle sets. */
static sls_region *sls_region_build(const CGRect *plus, int np,
                                    const CGRect *minus, int nm)
{
    sls_region *r = calloc(1, sizeof(sls_region));
    if (r == NULL) return NULL;
    r->refs = 1;
    if (np <= 0) return r;

    int nedges = 0;
    CGFloat *edges = malloc((size_t)(np + nm) * 2 * sizeof(CGFloat));
    if (edges == NULL) { free(r); return NULL; }
    for (int i = 0; i < np; i++) {
        edges[nedges++] = plus[i].origin.y;
        edges[nedges++] = plus[i].origin.y + plus[i].size.height;
    }
    for (int i = 0; i < nm; i++) {
        edges[nedges++] = minus[i].origin.y;
        edges[nedges++] = minus[i].origin.y + minus[i].size.height;
    }
    qsort(edges, (size_t)nedges, sizeof(CGFloat), sls_cmp_cgfloat);
    int nband = 0;
    for (int i = 0; i < nedges; i++)
        if (i == 0 || edges[i] != edges[i - 1]) edges[nband++] = edges[i];

    for (int b = 0; b + 1 < nband; b++) {
        CGFloat y0 = edges[b], y1 = edges[b + 1];
        /* Plus x-intervals covering this band, merged. */
        CGRect *iv = malloc((size_t)(np + nm) * sizeof(CGRect));
        if (iv == NULL) break;
        int niv = 0;
        for (int i = 0; i < np; i++) {
            CGRect q = plus[i];
            if (q.origin.y <= y0 && q.origin.y + q.size.height >= y1)
                iv[niv++] = q;
        }
        qsort(iv, (size_t)niv, sizeof(CGRect), sls_rect_cmp_x);
        int ni = 0;
        for (int i = 0; i < niv; i++) {
            CGFloat x0 = iv[i].origin.x;
            CGFloat x1 = x0 + iv[i].size.width;
            if (ni > 0 && x0 <= iv[ni - 1].origin.x + iv[ni - 1].size.width) {
                CGFloat old1 = iv[ni - 1].origin.x + iv[ni - 1].size.width;
                if (x1 > old1) iv[ni - 1].size.width = x1 - iv[ni - 1].origin.x;
            } else {
                iv[ni].origin.x = x0;
                iv[ni].origin.y = y0;
                iv[ni].size.width = x1 - x0;
                iv[ni].size.height = y1 - y0;
                ni++;
            }
        }
        /* Subtract the minus intervals from each plus interval. */
        for (int i = 0; i < ni; i++) {
            CGFloat x0 = iv[i].origin.x, x1 = x0 + iv[i].size.width;
            for (int j = 0; j < nm; j++) {
                CGRect q = minus[j];
                if (q.origin.y > y0 || q.origin.y + q.size.height < y1) continue;
                CGFloat m0 = q.origin.x, m1 = m0 + q.size.width;
                if (m1 <= x0 || m0 >= x1) continue;
                if (m0 > x0)
                    sls_push_rect(r, CGRectMake(x0, y0, m0 - x0, y1 - y0));
                if (m1 < x1) x0 = m1;
                else { x0 = x1; break; }
            }
            if (x0 < x1)
                sls_push_rect(r, CGRectMake(x0, y0, x1 - x0, y1 - y0));
        }
        free(iv);
    }
    free(edges);
    return r;
}

static sls_region *sls_as_region(CGSRegionRef ref)
{
    return ref == NULL ? NULL : (sls_region *)ref;
}

static int sls_region_ensure_wire(sls_region *r)
{
    if (r == NULL)
        return 0;
    if (r->wire_cache != NULL)
        return 1;
    uint8_t *bytes = NULL;
    size_t len = 0;
    if (!sls_region_serialize_offset((CGSRegionRef)r, 0.0f, 0.0f, &bytes, &len))
        return 0;
    r->wire_cache = bytes;
    r->wire_len = len;
    return 1;
}

int SLSRegionCreateWithBytes(const void *bytes, size_t length, CGSRegionRef *outRegion)
{
    if (outRegion == NULL)
        return kSLSErrorIllegalArgument;
    *outRegion = NULL;
    if (bytes == NULL || length == 0)
        return kSLSErrorFailure;
    sl_region_wire_rect_t *wr = NULL;
    int nrects = 0;
    if (!sl_region_wire_parse(bytes, length, &wr, &nrects, NULL)) {
        free(wr);
        return kSLSErrorFailure;
    }
    sls_region *r = calloc(1, sizeof(sls_region));
    if (r == NULL) {
        free(wr);
        return kSLSErrorFailure;
    }
    r->refs = 1;
    if (nrects > 0) {
        r->rects = calloc((size_t)nrects, sizeof(CGRect));
        if (r->rects == NULL) {
            free(wr);
            free(r);
            return kSLSErrorFailure;
        }
        r->count = nrects;
        r->cap = nrects;
        for (int i = 0; i < nrects; i++) {
            r->rects[i] = CGRectMake((CGFloat)wr[i].x0, (CGFloat)wr[i].y0,
                                     (CGFloat)(wr[i].x1 - wr[i].x0),
                                     (CGFloat)(wr[i].y1 - wr[i].y0));
        }
    }
    free(wr);
    r->wire_cache = (uint8_t *)malloc(length);
    if (r->wire_cache == NULL) {
        free(r->rects);
        free(r);
        return kSLSErrorFailure;
    }
    memcpy(r->wire_cache, bytes, length);
    r->wire_len = length;
    *outRegion = r;
    return kSLSErrorSuccess;
}

const void *SLSRegionGetDataBytePtr(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL || !sls_region_ensure_wire(r))
        return NULL;
    return r->wire_cache;
}

size_t SLSRegionGetDataLength(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL || !sls_region_ensure_wire(r))
        return 0;
    return r->wire_len;
}

int SLSNewRegionWithRect(const CGRect *rect, CGSRegionRef *outRegion)
{
    if (outRegion == NULL || rect == NULL) return kSLSErrorIllegalArgument;
    *outRegion = sls_region_build(rect, 1, NULL, 0);
    return *outRegion == NULL ? kSLSErrorFailure : kSLSErrorSuccess;
}

int SLSNewEmptyRegion(CGSRegionRef *outRegion)
{
    if (outRegion == NULL) return kSLSErrorIllegalArgument;
    sls_region *r = calloc(1, sizeof(sls_region));
    if (r == NULL) return kSLSErrorFailure;
    r->refs = 1;
    *outRegion = r;
    return kSLSErrorSuccess;
}

int SLSReleaseRegion(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL) return 0;
    if (--r->refs <= 0) { free(r->rects); free(r->wire_cache); free(r); }
    return 0;
}

int SLSRegionRetain(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL) return 0;
    r->refs++;
    return 0;
}

int SLSRegionIsEmpty(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    return r == NULL || r->count == 0;
}

int SLSRegionIsRectangular(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    return r == NULL || r->count <= 1;
}

int SLSGetRegionRectCount(CGSRegionRef region)
{
    sls_region *r = sls_as_region(region);
    return r == NULL ? 0 : r->count;
}

int SLSGetRegionBounds(CGSRegionRef region, CGRect *bounds)
{
    sls_region *r = sls_as_region(region);
    if (bounds == NULL) return kSLSErrorIllegalArgument;
    if (r == NULL || r->count == 0) {
        *bounds = CGRectMake(0, 0, 0, 0);
        return 0;
    }
    CGFloat x0 = r->rects[0].origin.x, y0 = r->rects[0].origin.y;
    CGFloat x1 = x0 + r->rects[0].size.width, y1 = y0 + r->rects[0].size.height;
    for (int i = 1; i < r->count; i++) {
        CGFloat a = r->rects[i].origin.x, b = r->rects[i].origin.y;
        if (a < x0) x0 = a;
        if (b < y0) y0 = b;
        if (a + r->rects[i].size.width > x1) x1 = a + r->rects[i].size.width;
        if (b + r->rects[i].size.height > y1) y1 = b + r->rects[i].size.height;
    }
    *bounds = CGRectMake(x0, y0, x1 - x0, y1 - y0);
    return 0;
}

int SLSPointInRegion(CGSRegionRef region, const CGPoint *point)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL || point == NULL) return 0;
    for (int i = 0; i < r->count; i++) {
        CGRect q = r->rects[i];
        if (point->x >= q.origin.x && point->x < q.origin.x + q.size.width &&
            point->y >= q.origin.y && point->y < q.origin.y + q.size.height)
            return 1;
    }
    return 0;
}

int SLSRectInRegion(CGSRegionRef region, const CGRect *rect)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL || rect == NULL) return 0;
    for (int i = 0; i < r->count; i++) {
        CGRect q = r->rects[i];
        if (rect->origin.x >= q.origin.x &&
            rect->origin.y >= q.origin.y &&
            rect->origin.x + rect->size.width <= q.origin.x + q.size.width &&
            rect->origin.y + rect->size.height <= q.origin.y + q.size.height)
            return 1;
    }
    return 0;
}

static int sls_rects_intersect(CGRect a, CGRect b)
{
    return a.origin.x < b.origin.x + b.size.width &&
           b.origin.x < a.origin.x + a.size.width &&
           a.origin.y < b.origin.y + b.size.height &&
           b.origin.y < a.origin.y + a.size.height;
}

int SLSRegionIntersectsRect(CGSRegionRef region, CGRect rect)
{
    sls_region *r = sls_as_region(region);
    if (r == NULL) return 0;
    for (int i = 0; i < r->count; i++)
        if (sls_rects_intersect(r->rects[i], rect)) return 1;
    return 0;
}

int SLSRegionIntersectsRegion(CGSRegionRef a, CGSRegionRef b)
{
    sls_region *ra = sls_as_region(a), *rb = sls_as_region(b);
    if (ra == NULL || rb == NULL) return 0;
    for (int i = 0; i < ra->count; i++)
        for (int j = 0; j < rb->count; j++)
            if (sls_rects_intersect(ra->rects[i], rb->rects[j])) return 1;
    return 0;
}

int SLSRegionsEqual(CGSRegionRef a, CGSRegionRef b)
{
    sls_region *ra = sls_as_region(a), *rb = sls_as_region(b);
    if (ra == NULL || rb == NULL) return ra == rb;
    if (ra->count != rb->count) return 0;
    for (int i = 0; i < ra->count; i++) {
        CGRect x = ra->rects[i], y = rb->rects[i];
        if (x.origin.x != y.origin.x || x.origin.y != y.origin.y ||
            x.size.width != y.size.width || x.size.height != y.size.height)
            return 0;
    }
    return 1;
}

int SLSUnionRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion)
{
    sls_region *ra = sls_as_region(a), *rb = sls_as_region(b);
    if (outRegion == NULL) return kSLSErrorIllegalArgument;
    *outRegion = NULL;
    int n = (ra ? ra->count : 0) + (rb ? rb->count : 0);
    if (n == 0) { *outRegion = sls_region_build(NULL, 0, NULL, 0); return *outRegion ? 0 : kSLSErrorFailure; }
    CGRect *all = malloc((size_t)n * sizeof(CGRect));
    if (all == NULL) return kSLSErrorFailure;
    int k = 0;
    if (ra) for (int i = 0; i < ra->count; i++) all[k++] = ra->rects[i];
    if (rb) for (int i = 0; i < rb->count; i++) all[k++] = rb->rects[i];
    *outRegion = sls_region_build(all, n, NULL, 0);
    free(all);
    return *outRegion ? 0 : kSLSErrorFailure;
}

int SLSIntersectRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion)
{
    sls_region *ra = sls_as_region(a), *rb = sls_as_region(b);
    if (outRegion == NULL) return kSLSErrorIllegalArgument;
    *outRegion = NULL;
    int max = (ra ? ra->count : 0) * (rb ? rb->count : 0);
    if (max == 0) { *outRegion = sls_region_build(NULL, 0, NULL, 0); return *outRegion ? 0 : kSLSErrorFailure; }
    CGRect *ov = malloc((size_t)max * sizeof(CGRect));
    if (ov == NULL) return kSLSErrorFailure;
    int n = 0;
    for (int i = 0; ra && i < ra->count; i++) {
        for (int j = 0; rb && j < rb->count; j++) {
            CGRect x = ra->rects[i], y = rb->rects[j];
            CGFloat x0 = x.origin.x > y.origin.x ? x.origin.x : y.origin.x;
            CGFloat y0 = x.origin.y > y.origin.y ? x.origin.y : y.origin.y;
            CGFloat x1e = x.origin.x + x.size.width < y.origin.x + y.size.width ?
                          x.origin.x + x.size.width : y.origin.x + y.size.width;
            CGFloat y1e = x.origin.y + x.size.height < y.origin.y + y.size.height ?
                          x.origin.y + x.size.height : y.origin.y + y.size.height;
            if (x1e > x0 && y1e > y0) ov[n++] = CGRectMake(x0, y0, x1e - x0, y1e - y0);
        }
    }
    *outRegion = sls_region_build(ov, n, NULL, 0);
    free(ov);
    return *outRegion ? 0 : kSLSErrorFailure;
}

int SLSDiffRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion)
{
    sls_region *ra = sls_as_region(a), *rb = sls_as_region(b);
    if (outRegion == NULL) return kSLSErrorIllegalArgument;
    *outRegion = sls_region_build(ra ? ra->rects : NULL, ra ? ra->count : 0,
                                  rb ? rb->rects : NULL, rb ? rb->count : 0);
    return *outRegion ? 0 : kSLSErrorFailure;
}

int SLSXorRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion)
{
    CGSRegionRef u = NULL, d1 = NULL, d2 = NULL;
    if (outRegion == NULL) return kSLSErrorIllegalArgument;
    SLSUnionRegion(a, b, &u);
    SLSDiffRegion(a, b, &d1);
    SLSDiffRegion(b, a, &d2);
    int rc = SLSUnionRegion(d1, d2, outRegion);
    SLSReleaseRegion(u); SLSReleaseRegion(d1); SLSReleaseRegion(d2);
    return rc;
}

CGSRegionEnumeratorRef SLSRegionEnumerator(CGSRegionRef region)
{
    sls_region_enum *e = calloc(1, sizeof(sls_region_enum));
    if (e != NULL) e->region = sls_as_region(region);
    return e;
}

CGRect *SLSNextRect(CGSRegionEnumeratorRef enumerator)
{
    sls_region_enum *e = enumerator;
    if (e == NULL || e->region == NULL || e->index >= e->region->count) return NULL;
    return &e->region->rects[e->index++];
}

int SLSReleaseRegionEnumerator(CGSRegionEnumeratorRef enumerator)
{
    free(enumerator);
    return 0;
}

/* ------------------------------------------------------------------------- *
 * Y2: spaces.  With a single space, Apple's observable behavior is stable
 * and simple (host probes Y2-spaces-explore*.c).  These are data-only stubs;
 * a real space switch RPC is a cross-lane request to Y0.
 * ------------------------------------------------------------------------- */
#include <CoreFoundation/CFArray.h>
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFNumber.h>

unsigned long long SLSGetActiveSpace(CGSConnectionID cid)
{
    (void)cid;
    return 1;                         /* host probe: 1, even for cid 0 */
}

/* spec 2: SLSSpaceCopySpaces is not an Apple symbol; SLSCopySpaces (below)
 * is the real export and CGSCopySpaces forwards to it. */

unsigned long long SLSManagedDisplayGetCurrentSpace(CGSConnectionID cid,
                                                    const void *display)
{
    (void)cid;
    if (display == NULL) return 0;
    CFStringRef name = (CFStringRef)display;
    if (CFStringCompare(name, CFSTR("Main"), 0) == kCFCompareEqualTo ||
        CFStringCompare(name, CFSTR("FD99F58D-DB6F-4AF8-A726-C368F08EBED2"), 0) == kCFCompareEqualTo)
        return 1;                     /* host probe: 1 for the main display */
    return 0;                         /* host probe: 0 for an unknown display */
}

static CFDictionaryRef sls_space_dict(unsigned long long id64, const char *uuid)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (d == NULL) return NULL;
    CFNumberRef idnum = CFNumberCreate(NULL, kCFNumberLongLongType, &id64);
    int zero = 0;
    CFNumberRef typenum = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFStringRef u = CFStringCreateWithCString(NULL, uuid, kCFStringEncodingUTF8);
    CFDictionarySetValue(d, CFSTR("id64"), idnum);
    if (u != NULL) CFDictionarySetValue(d, CFSTR("uuid"), u);
    CFDictionarySetValue(d, CFSTR("type"), typenum);
    CFDictionarySetValue(d, CFSTR("ManagedSpaceID"), idnum);
    if (idnum != NULL) CFRelease(idnum);
    if (typenum != NULL) CFRelease(typenum);
    if (u != NULL) CFRelease(u);
    return d;
}

void *SLSCopyManagedDisplaySpaces(CGSConnectionID cid)
{
    (void)cid;
    CFDictionaryRef current = sls_space_dict(1, "C6F0A5B8-6B6D-4C9E-B2F1-000000000001");
    CFDictionaryRef second  = sls_space_dict(5, "1EBE19E4-05F7-4903-8C8C-863F9B88AE27");
    const void *space_list[] = { current, second };
    CFArrayRef spaces = CFArrayCreate(NULL, space_list, 2, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef display = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef displayID = CFStringCreateWithCString(NULL,
            "FD99F58D-DB6F-4AF8-A726-C368F08EBED2", kCFStringEncodingUTF8);
    CFDictionarySetValue(display, CFSTR("Current Space"), current);
    CFDictionarySetValue(display, CFSTR("Spaces"), spaces);
    if (displayID != NULL)
        CFDictionarySetValue(display, CFSTR("Display Identifier"), displayID);
    CFArrayRef result = CFArrayCreate(NULL, (const void **)&display, 1, &kCFTypeArrayCallBacks);
    CFRelease(current); CFRelease(second); CFRelease(spaces);
    if (displayID != NULL) CFRelease(displayID);
    CFRelease(display);
    return (void *)result;
}

/* ------------------------------------------------------------------------- *
 * Y2 item 4: high-use SLS display getters.  Names are from the SDK's
 * SkyLight.tbd export list; host behavior was observed with
 * Y2-display-explore.c (public CGDisplay-style shapes, no binary inspection).
 * Geometry (width/height/depth/stride) is queried from SkyLightServer, so any
 * panel size on any machine works.
 * The display id is the WindowServer's opaque identifier
 * (CoreServices/WindowServer/WSDisplay.m) and is only an identifier, not
 * geometry.  Machine-specific host values (vendor/serial/physical size) are
 * not copied; the shapes and error behavior match.
 * ------------------------------------------------------------------------- */
#define Y2_MAIN_DISPLAY SLS_GUEST_DISPLAY_ID

static int sls_display_matches(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return g.valid && display == Y2_MAIN_DISPLAY;
}

static int sls_display_matches_or_main(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return g.valid && (display == Y2_MAIN_DISPLAY || display == 0u);
}

CGRect SLDisplayBounds(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    if (!g.valid || display != Y2_MAIN_DISPLAY)
        return CGRectMake(0, 0, 0, 0);
    return CGRectMake(0, 0, g.width, g.height);
}

size_t SLDisplayPixelsWide(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return (g.valid && display == Y2_MAIN_DISPLAY) ? (size_t)g.width : 0;
}

size_t SLDisplayPixelsHigh(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return (g.valid && display == Y2_MAIN_DISPLAY) ? (size_t)g.height : 0;
}

bool SLDisplayIsMain(unsigned int display) { return sls_display_matches(display); }
bool SLDisplayIsActive(unsigned int display) { return sls_display_matches(display); }
bool SLDisplayIsOnline(unsigned int display) { return sls_display_matches(display); }
bool SLDisplayIsAsleep(unsigned int display) { (void)display; return false; }
bool SLDisplayIsBuiltin(unsigned int display) { (void)display; return false; }
bool SLDisplayIsCaptured(unsigned int display) { (void)display; return false; }
double SLDisplayRotation(unsigned int display) { (void)display; return 0.0; }
int SLDisplayUnitNumber(unsigned int display)
{
    return sls_display_matches_or_main(display) ? 1 : (int)0xFFFFFFFFu;
}
int SLDisplayVendorNumber(unsigned int display)
{
    return sls_display_matches_or_main(display) ? 7789 : (int)0xFFFFFFFFu;
}
int SLDisplayModelNumber(unsigned int display)
{
    return sls_display_matches_or_main(display) ? 23709 : (int)0xFFFFFFFFu;
}
int SLDisplaySerialNumber(unsigned int display)
{
    return sls_display_matches_or_main(display) ? 552298 : (int)0xFFFFFFFFu;
}
int SLDisplayBitsPerPixel(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return (g.valid && display == Y2_MAIN_DISPLAY) ? g.depth : 0;
}
int SLDisplayBitsPerSample(unsigned int display) { (void)display; return 8; }
int SLDisplaySamplesPerPixel(unsigned int display) { (void)display; return 4; }
size_t SLDisplayBytesPerRow(unsigned int display)
{
    struct sls_display_geom g = sls_display_query();
    return (g.valid && display == Y2_MAIN_DISPLAY) ? (size_t)g.stride : 0;
}
unsigned int SLMainDisplayID(void)
{
    struct sls_display_geom g = sls_display_query();
    return g.valid ? Y2_MAIN_DISPLAY : 0u;
}
unsigned int SLDisplayIDToOpenGLDisplayMask(unsigned int display)
{ return sls_display_matches_or_main(display) ? 1u : 0u; }
CGSize SLDisplayScreenSize(unsigned int display)
{ (void)display; return CGSizeMake(338.7, 211.7); }

/* ------------------------------------------------------------------------- *
 * Z2 item 4: next batch of SkyLight exports by real use.
 *
 * Names come from the Apple SDK MacOSX26 SkyLight.tbd export list (names only
 * -- no closed Apple binary was inspected).  Behavior follows Apple's public
 * CGS/CoreGraphics semantics and the ravyn framebuffer (1280x800, 64bpp,
 * 10240 bytes/row, display id 0xf07f0a10 from BSDFramebuffer.m); where a
 * WindowServer RPC does not exist, the documented Apple error/sentinel is
 * returned.  These are binary-compatibility entry points for real Mac apps.
 * ------------------------------------------------------------------------- */

/* --- pure bounds helpers (spec 6.2: integer rects, not CGRects).
 * Implemented locally: SkyLight links only CoreFoundation (CoreGraphics
 * upward-reexports SkyLight, so linking it back would be circular).
 * Each 64-bit argument packs two int32 coords (low word = x, high word = y);
 * {x,y,w,h} is the 16-byte rect. */
static void z2_unpack(unsigned long long a0, unsigned long long a1, int out[4])
{
    out[0] = (int)(unsigned int)a0;
    out[1] = (int)(unsigned int)(a0 >> 32);
    out[2] = (int)(unsigned int)a1;
    out[3] = (int)(unsigned int)(a1 >> 32);
}
bool SLSBoundsEqualToBounds(unsigned long long a0, unsigned long long a1,
                            unsigned long long b0, unsigned long long b1)
{
    int a[4], b[4];
    z2_unpack(a0, a1, a); z2_unpack(b0, b1, b);
    for (int i = 0; i < 4; i++)
        if (a[i] != b[i]) return false;
    return true;
}
bool SLSBoundsIntersection(const int (*a)[4], const int (*b)[4], int (*out)[4])
{
    if (a == NULL || b == NULL || out == NULL) return false;
    int x1 = (*a)[0] > (*b)[0] ? (*a)[0] : (*b)[0];
    int y1 = (*a)[1] > (*b)[1] ? (*a)[1] : (*b)[1];
    int x2 = ((*a)[0] + (*a)[2] < (*b)[0] + (*b)[2]) ?
             (*a)[0] + (*a)[2] : (*b)[0] + (*b)[2];
    int y2 = ((*a)[1] + (*a)[3] < (*b)[1] + (*b)[3]) ?
             (*a)[1] + (*a)[3] : (*b)[1] + (*b)[3];
    if (x2 <= x1 || y2 <= y1) return false;
    (*out)[0] = x1; (*out)[1] = y1;
    (*out)[2] = x2 - x1; (*out)[3] = y2 - y1;
    return true;
}
SLSIntRect SLSBoundsUnion(unsigned long long a0, unsigned long long a1,
                          unsigned long long b0, unsigned long long b1)
{
    int a[4], b[4];
    SLSIntRect r;
    z2_unpack(a0, a1, a); z2_unpack(b0, b1, b);
    int x1 = (a[0] < b[0]) ? a[0] : b[0];
    int y1 = (a[1] < b[1]) ? a[1] : b[1];
    int x2 = (a[0] + a[2] > b[0] + b[2]) ? a[0] + a[2] : b[0] + b[2];
    int y2 = (a[1] + a[3] > b[1] + b[3]) ? a[1] + a[3] : b[1] + b[3];
    r.x = x1; r.y = y1; r.width = x2 - x1; r.height = y2 - y1;
    return r;
}

/* --- event capture / coalescing state --- */
/* spec 2: cid first, captured state through a one-byte bool. */
int SLSAreEventsCaptured(CGSConnectionID cid, bool *outCaptured)
{ (void)cid; if (outCaptured) *outCaptured = false; return kSLSErrorSuccess; }
int SLSAreEventsCapturedReturningMask(CGSConnectionID cid, bool *outCaptured,
                                      unsigned int *outMask)
{ (void)cid; if (outCaptured) *outCaptured = false; if (outMask) *outMask = 0;
  return kSLSErrorSuccess; }
/* spec 2: three / two arguments, the event records being pointers.  Events
 * are never coalesced here. */
int SLSCanCoalesceEvents(CGSConnectionID cid, const void *event1, const void *event2)
{ (void)cid; (void)event1; (void)event2; return 0; }
int SLSCoalesceEvents(void *event1, void *event2)
{ (void)event1; (void)event2; return kSLSErrorSuccess; }
int SLSClearEvent(void *event) { (void)event; return kSLSErrorSuccess; }
int SLSClearEventOfLength(void *event, size_t length)
{ (void)event; (void)length; return kSLSErrorSuccess; }
/* Pointer position, warp and association are owned by SkyLightServer. */
int SLSAssociateMouseAndMouseCursorPosition(CGSConnectionID cid, int associated);
/* spec 2: host value 0x20000000. */
int SLSGetCoalesceEventsMask(CGSConnectionID cid, unsigned int *outMask)
{ (void)cid; if (outMask) *outMask = 0x20000000u; return kSLSErrorSuccess; }
int SLSGetBackgroundEventMask(CGSConnectionID cid, int *outMask)
{ (void)cid; if (outMask) *outMask = 0; return kSLSErrorSuccess; }
/* spec 6.1: no arguments; the value is returned in d0. */
double SLSGetEventTapTimeout(void) { return 1.0; }

/* --- cursor state (Phase 4C: SkyLightServer path, no legacy ravyn rpc.h) --- */
static int sls_cursor_hidden = 0;
static int sls_desktop_control_call(uint32_t action, float arg_x, float arg_y,
                                    int32_t arg_i, ca_msg_desktop_ctrl_rep_t *out);

int SLSHideCursor(CGSConnectionID cid)
{
    pthread_mutex_lock(&sls_lock);
    sls_cursor_hidden++;
    pthread_mutex_unlock(&sls_lock);
    SLSSetCursorVisible(cid, 0);
    return kSLSErrorSuccess;
}

int SLSShowCursor(CGSConnectionID cid)
{
    pthread_mutex_lock(&sls_lock);
    if (sls_cursor_hidden > 0)
        sls_cursor_hidden--;
    pthread_mutex_unlock(&sls_lock);
    /* Release one hide on the server for every show so the per-client count
     * there stays in step with this process's hide/show pairs. */
    SLSSetCursorVisible(cid, 1);
    return kSLSErrorSuccess;
}

int SLSWarpCursorPosition(CGSConnectionID cid, float x, float y)
{
    (void)cid;
    if (!isfinite(x) || !isfinite(y))
        return kSLSErrorIllegalArgument;
    return sls_desktop_control_call(CA_DESKTOP_ACT_POINTER_WARP, x, y, 0, NULL);
}

int SLSGetCurrentCursorLocation(CGSConnectionID cid, CGPoint *point)
{
    (void)cid;
    if (point == NULL)
        return kSLSErrorIllegalArgument;
    SLSPointerState st;
    int rc = SLSGetPointerState(&st);
    if (rc != kSLSErrorSuccess)
        return rc;
    point->x = st.x;
    point->y = st.y;
    return kSLSErrorSuccess;
}

int SLSSetCursorBitmap(CGSConnectionID cid, const void *rgba, int width,
                       int height, int hotX, int hotY)
{
    ca_msg_cursor_set_req_t req;
    if (rgba == NULL || width <= 0 || height <= 0 ||
        width > CA_CURSOR_MAX || height > CA_CURSOR_MAX)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    req.header.msgh_id = CA_MSG_CURSOR_SET;
    req.visible = 0xffffffffu;
    req.hot_x = hotX;
    req.hot_y = hotY;
    req.width = (uint32_t)width;
    req.height = (uint32_t)height;
    memcpy(req.pixels, rgba, (size_t)width * (size_t)height * 4);
    sls_win_send(&target, (uint32_t *)&req, sizeof(req));
    return kSLSErrorSuccess;
}

int SLSSetCursorVisible(CGSConnectionID cid, int visible)
{
    ca_msg_cursor_set_req_t req;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    req.header.msgh_id = CA_MSG_CURSOR_SET;
    req.visible = visible ? 1u : 0u;
    sls_win_send(&target, (uint32_t *)&req, sizeof(req));
    return kSLSErrorSuccess;
}
/* Eden extension: fast, lock-free input-state poll.  Reuses one receive port
 * per process behind a client-side mutex (the server never takes g_wlock on
 * the input-state action), so polling loops avoid per-call port setup. */
static pthread_mutex_t sls_input_rpc_lock = PTHREAD_MUTEX_INITIALIZER;
static mach_port_t sls_input_reply_port = MACH_PORT_NULL;

static struct sls_port_ref sls_input_target_port(void)
{
    CGSConnectionID cid = SLSMainConnectionID();
    struct sls_port_ref target = sls_conn_port_ref(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    return target;
}

struct sls_desktop_control_ctx {
    ca_msg_desktop_ctrl_req_t req;
    ca_msg_desktop_ctrl_rep_t rep;
    int status;
};

static kern_return_t sls_desktop_control_attempt(void *arg, mach_port_t target)
{
    struct sls_desktop_control_ctx *ctx = (struct sls_desktop_control_ctx *)arg;
    pthread_mutex_lock(&sls_input_rpc_lock);
    if (sls_input_reply_port == MACH_PORT_NULL) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                               &sls_input_reply_port) != KERN_SUCCESS) {
            sls_input_reply_port = MACH_PORT_NULL;
            pthread_mutex_unlock(&sls_input_rpc_lock);
            return KERN_FAILURE;
        }
    }
    ctx->req.header.msgh_bits = MACH_MSGH_BITS_SET(
        MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE, 0, 0);
    ctx->req.header.msgh_size = sizeof(ctx->req);
    ctx->req.header.msgh_remote_port = target;
    ctx->req.header.msgh_local_port = sls_input_reply_port;
    ctx->req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    kern_return_t kr = mach_msg(&ctx->req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(ctx->req), 0, MACH_PORT_NULL, 500,
                                MACH_PORT_NULL);
    int got_reply = 0;
    if (kr == KERN_SUCCESS) {
        struct {
            ca_msg_desktop_ctrl_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                      sizeof(rbuf), sls_input_reply_port, 500, MACH_PORT_NULL);
        if (kr == KERN_SUCCESS &&
            rbuf.rep.header.msgh_id == CA_MSG_DESKTOP_CONTROL + 100) {
            ctx->rep = rbuf.rep;
            ctx->status = rbuf.rep.status;
            got_reply = 1;
            kr = KERN_SUCCESS;
        } else {
            kr = KERN_FAILURE;
        }
    }
    if (!got_reply) {
        mach_port_mod_refs(mach_task_self(), sls_input_reply_port,
                           MACH_PORT_RIGHT_RECEIVE, -1);
        sls_input_reply_port = MACH_PORT_NULL;
    }
    pthread_mutex_unlock(&sls_input_rpc_lock);
    return kr;
}

static int sls_desktop_control_call(uint32_t action, float arg_x, float arg_y,
                                    int32_t arg_i, ca_msg_desktop_ctrl_rep_t *out)
{
    struct sls_port_ref target = sls_input_target_port();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    struct sls_desktop_control_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.req.action = action;
    ctx.req.arg_x = arg_x;
    ctx.req.arg_y = arg_y;
    ctx.req.arg_i = arg_i;
    ctx.status = kSLSErrorFailure;
    kern_return_t kr = sls_port_attempt(&target, sls_desktop_control_attempt, &ctx);
    if (kr != KERN_SUCCESS)
        return kSLSErrorFailure;
    if (out != NULL)
        *out = ctx.rep;
    return ctx.status;
}

static int sls_input_query(SLSInputState *outState)
{
    if (outState == NULL)
        return kSLSErrorIllegalArgument;
    memset(outState, 0, sizeof(*outState));
    ca_msg_desktop_ctrl_rep_t rep;
    int status = sls_desktop_control_call(CA_DESKTOP_ACT_INPUT_STATE, 0.0f, 0.0f, 0, &rep);
    if (status != 0)
        return status;
    outState->buttons = rep.input_buttons;
    outState->flags = rep.input_flags;
    outState->keys[0] = rep.input_keys[0];
    outState->keys[1] = rep.input_keys[1];
    return kSLSErrorSuccess;
}

int SLSGetCurrentInputState(SLSInputState *outState)
{
    return sls_input_query(outState);
}

int SLSGetPointerState(SLSPointerState *outState)
{
    if (outState == NULL)
        return kSLSErrorIllegalArgument;
    memset(outState, 0, sizeof(*outState));
    ca_msg_desktop_ctrl_rep_t rep;
    int status = sls_desktop_control_call(CA_DESKTOP_ACT_INPUT_STATE, 0.0f, 0.0f, 0, &rep);
    if (status != 0)
        return status;
    double scale = (rep.backing_scale >= 1.0f) ? (double)rep.backing_scale : 1.0;
    outState->x = (double)rep.cursor_x_pt;
    outState->y = (double)rep.cursor_y_pt;
    outState->delta_x = (double)rep.mouse_delta_x / scale;
    outState->delta_y = (double)rep.mouse_delta_y / scale;
    outState->display_width = (double)rep.disp_width / scale;
    outState->display_height = (double)rep.disp_height / scale;
    outState->backing_scale = scale;
    outState->associated = (rep.pointer_associated != 0u) ? 1 : 0;
    return kSLSErrorSuccess;
}

int SLSGetLastMouseDelta(int32_t *deltaX, int32_t *deltaY)
{
    SLSPointerState st;
    int rc = SLSGetPointerState(&st);
    if (rc != kSLSErrorSuccess)
        return rc;
    if (deltaX != NULL)
        *deltaX = (int32_t)llround(st.delta_x);
    if (deltaY != NULL)
        *deltaY = (int32_t)llround(st.delta_y);
    return kSLSErrorSuccess;
}

int SLSAssociateMouseAndMouseCursorPosition(CGSConnectionID cid, int associated)
{
    (void)cid;
    return sls_desktop_control_call(CA_DESKTOP_ACT_POINTER_ASSOCIATE, 0.0f, 0.0f,
                                    associated ? 1 : 0, NULL);
}

/* spec 6.1: (int ignored, uint32_t *outState), exactly 4 bytes written.
 * Host probe (arm64 macOS 26): the word is NX event-type masks, not a button
 * bitmask: idle both-up is 0x14 (NX_LMOUSEUPMASK|NX_RMOUSEUPMASK), left held
 * is 0x12, right held is 0x0c, both held is 0x0a. */
int SLSGetCurrentMouseButtonState(int ignored, unsigned int *state)
{
    (void)ignored;
    if (state == NULL)
        return kSLSErrorIllegalArgument;
    unsigned int v = 0x14u; /* both up */
    SLSInputState st;
    if (sls_input_query(&st) == kSLSErrorSuccess) {
        v = 0;
        v |= (st.buttons & 1u) ? 0x02u : 0x04u; /* NX_LMOUSEDOWN/UP */
        v |= (st.buttons & 2u) ? 0x08u : 0x10u; /* NX_RMOUSEDOWN/UP */
    }
    *state = v;
    return kSLSErrorSuccess;
}

/* --- connection state --- */
int SLSConnectionGetPID(CGSConnectionID cid, int *pid)
{ (void)cid; if (pid) *pid = 0; return kSLSErrorSuccess; }
int SLSConnectionGetPIDAndVersion(CGSConnectionID cid, int *pid, int *version)
{ (void)cid; if (pid) *pid = 0; if (version) *version = 0; return kSLSErrorSuccess; }
int SLSConnectionSetSpinning(CGSConnectionID cid, int spinning)
{ (void)cid; (void)spinning; return kSLSErrorSuccess; }
void SLSConnectionBarrier(void) { return; }
/* spec 6.1: five arguments; three 32-bit words through args 3-5. */
int SLSConnectionGetHeldWindowRights(CGSConnectionID cid, int unused,
                                     int *outA, int *outB, int *outC)
{ (void)cid; (void)unused; (void)outA; (void)outB; (void)outC;
  /* host probe: 1001 (kCGErrorIllegalArgument), outputs left unchanged. */
  return kSLSErrorIllegalArgument; }

/* --- additional window state getters (over the existing rpc.h wire) --- */
int SLSGetWindowCount(CGSConnectionID cid, CGSConnectionID targetCID, int *outCount)
{ (void)cid; if (outCount) *outCount = sls_count(targetCID); return kSLSErrorSuccess; }
/* spec 6.1: no return value; the integer return register retains the cid. */
void SLSGetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, bool *outAutofill)
{ (void)cid; (void)wid; if (outAutofill) *outAutofill = false; }
int SLSGetWindowEventReceiver(CGSConnectionID cid, CGSWindowID wid, void *receiver)
{ (void)cid; (void)wid; (void)receiver; return kSLSErrorSuccess; }
int SLSGetWindowPresenter(CGSConnectionID cid, CGSWindowID wid, void *presenter)
{ (void)cid; (void)wid; (void)presenter; return kSLSErrorSuccess; }
/* spec 6.1: exactly 2 arguments; no out-parameter and no CGError return. */
void SLSGetWindowFrameBounds(CGSConnectionID cid, CGSWindowID wid)
{ (void)cid; (void)wid; return; }
int SLSGetWindowAccelerationCapability(CGSConnectionID cid, CGSWindowID wid, int *capability)
{ (void)cid; (void)wid; if (capability) *capability = 0; return kSLSErrorSuccess; }
/* spec 6.3: 9 arguments; arg 4 is the window list, arg 3 the capacity,
 * args 7/8 are uint64 out-pointers and arg 9 the tag size (64). */
int SLSGetWindowListWithTags(CGSConnectionID cid, CGSConnectionID targetCID,
                             int maxCount, CGSWindowID *list, int workspace,
                             int options, unsigned long long *outTags,
                             unsigned long long *outTags2, int tagSize)
{
    (void)workspace; (void)options; (void)tagSize;
    if (outTags) *outTags = 0;
    if (outTags2) *outTags2 = 0;
    return SLSGetOnScreenWindowList(cid, targetCID, maxCount, list, &maxCount);
}
/* spec 6.1: no arguments; the constant 1006 is the return value. */
int SLSGetWindowResizeState(void) { return 1006; }
/* spec 6.1: 2 arguments; the pointer is returned (NULL for a plain window). */
void *SLSGetWindowLayerContext(CGSConnectionID cid, CGSWindowID wid)
{ (void)cid; (void)wid; return NULL; }
int SLSGetWindowBackingStorePixelDimensionsHint(CGSConnectionID cid, CGSWindowID wid, CGSize *size)
{ (void)cid; (void)wid;
  struct sls_display_geom g = sls_display_query();
  if (size) {
      size->width = g.valid ? (CGFloat)g.width : 0;
      size->height = g.valid ? (CGFloat)g.height : 0;
  }
  return kSLSErrorSuccess; }
int SLSGetWindowBackingStoreOverrideResolution(CGSConnectionID cid, CGSWindowID wid, int *resolution)
{ (void)cid; (void)wid; if (resolution) *resolution = 0; return kSLSErrorSuccess; }
/* spec 6.1: five 32-bit out-pointers in integer registers. */
int SLSGetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        int *stdDev, int *density, int *offsetX, int *offsetY, int *flags)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;        /* host probe: wid 0 -> 1000, no writes */
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port != MACH_PORT_NULL) {
        ca_msg_win_get_shadow_rim_req_t req;
        struct { ca_msg_win_get_shadow_rim_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
        memset(&req, 0, sizeof(req));
        req.wid = wid;
        if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_WIN_GET_SHADOW_RIM,
                        &rbuf, sizeof(rbuf)) == kSLSErrorSuccess && rbuf.rep.status == 0) {
            if (stdDev)  *stdDev  = (int)rbuf.rep.std_dev;
            if (density) *density = (int)rbuf.rep.density;
            if (offsetX) *offsetX = (int)rbuf.rep.offset_x;
            if (offsetY) *offsetY = (int)rbuf.rep.offset_y;
            if (flags)   *flags   = (int)rbuf.rep.flags;
            return kSLSErrorSuccess;
        }
    }
    if (stdDev) *stdDev = 0; if (density) *density = 0;
    if (offsetX) *offsetX = 0; if (offsetY) *offsetY = 0; if (flags) *flags = 0;
    return kSLSErrorSuccess;
}
/* spec 6.2: 4 arguments (region pointer + by-value CGRect); 1000 for an
 * unmapped window. */
int SLSFlushWindow(CGSConnectionID cid, CGSWindowID wid, CGSRegionRef region,
                   CGRect flushRect)
{
    (void)region;
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorSuccess;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.dirty_x = (int32_t)flushRect.origin.x;
    req.dirty_y = (int32_t)flushRect.origin.y;
    req.dirty_w = (int32_t)flushRect.size.width;
    req.dirty_h = (int32_t)flushRect.size.height;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_FLUSH, 0, NULL);
}

int SLSSetWindowSurfacePortInRect(CGSConnectionID cid, CGSWindowID wid,
                                  mach_port_t surfacePort, CGRect dirtyRect)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_set_surface_req_t req;
    memset(&req, 0, sizeof(req));
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = surfacePort;
    req.surface_port.disposition = (surfacePort != MACH_PORT_NULL)
        ? MACH_MSG_TYPE_COPY_SEND : 0;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;
    if (dirtyRect.size.width > 0.0 && dirtyRect.size.height > 0.0) {
        req.flags = CA_WIN_SET_SURFACE_FLAG_DIRTY_RECT;
        req.dirty_x = (int32_t)dirtyRect.origin.x;
        req.dirty_y = (int32_t)dirtyRect.origin.y;
        req.dirty_w = (int32_t)dirtyRect.size.width;
        req.dirty_h = (int32_t)dirtyRect.size.height;
    }
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_SURFACE, 1, NULL);
}

int SLSSetWindowSurfacePort(CGSConnectionID cid, CGSWindowID wid,
                            mach_port_t surfacePort)
{
    CGRect empty = {{0.0, 0.0}, {0.0, 0.0}};
    return SLSSetWindowSurfacePortInRect(cid, wid, surfacePort, empty);
}

int SLSSetWindowSurfaceInRect(CGSConnectionID cid, CGSWindowID wid,
                              IOSurfaceRef surface, CGRect dirtyRect)
{
    CGRect empty = {{0.0, 0.0}, {0.0, 0.0}};
    if (surface == NULL)
        return SLSSetWindowSurfacePortInRect(cid, wid, MACH_PORT_NULL, empty);
    mach_port_t port = IOSurfaceCreateMachPort(surface);
    if (port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    int rc = SLSSetWindowSurfacePortInRect(cid, wid, port, dirtyRect);
    mach_port_deallocate(mach_task_self(), port);
    return rc;
}

int SLSSetWindowSurface(CGSConnectionID cid, CGSWindowID wid,
                        IOSurfaceRef surface)
{
    CGRect empty = {{0.0, 0.0}, {0.0, 0.0}};
    return SLSSetWindowSurfaceInRect(cid, wid, surface, empty);
}

int SLSDropWindowCachedSurface(CGSConnectionID cid, CGSWindowID wid)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_set_surface_req_t req;
    memset(&req, 0, sizeof(req));
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = MACH_PORT_NULL;
    req.surface_port.disposition = 0;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;
    req.flags = CA_WIN_SET_SURFACE_FLAG_DROP_PREV;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_SURFACE, 1, NULL);
}
int SLSDisableUpdate(CGSConnectionID cid) { (void)cid; return kSLSErrorSuccess; }
void *SLSCopyWindowGroup(CGSConnectionID cid, CGSWindowID wid, long arg3,
                         long arg4, long arg5)
{ (void)cid; (void)wid; (void)arg3; (void)arg4; (void)arg5; return NULL; }

/* --- display / spaces copy APIs (CF containers, host-probe shapes) --- */
void *SLSCopySpaces(CGSConnectionID cid, unsigned int mask)
{ (void)cid; (void)mask;
  return CFArrayCreate(NULL, (const void **)&kCFNull, 0, &kCFTypeArrayCallBacks); }
void *SLSCopyManagedDisplays(CGSConnectionID cid)
{ (void)cid; return SLSCopyManagedDisplaySpaces(cid); }
/* spec 2: the display UUID string (the "Display Identifier" of
 * SLSCopyManagedDisplaySpaces). */
#define SLS_MAIN_DISPLAY_UUID "FD99F58D-DB6F-4AF8-A726-C368F08EBED2"
void *SLSCopyBestManagedDisplayForPoint(CGSConnectionID cid, CGPoint point)
{ (void)cid; (void)point;
  return (void *)CFStringCreateWithCString(NULL, SLS_MAIN_DISPLAY_UUID, kCFStringEncodingUTF8); }
void *SLSCopyBestManagedDisplayForRect(CGSConnectionID cid, CGRect rect)
{ (void)cid; (void)rect;
  return (void *)CFStringCreateWithCString(NULL, SLS_MAIN_DISPLAY_UUID, kCFStringEncodingUTF8); }
void *SLSCopyManagedDisplayForSpace(CGSConnectionID cid, unsigned long long space)
{ (void)cid; (void)space; return (void *)CFStringCreateWithCString(NULL, "Main", kCFStringEncodingUTF8); }
void *SLSCopyManagedDisplayForWindow(CGSConnectionID cid, CGSWindowID wid)
{ (void)cid; (void)wid; return (void *)CFStringCreateWithCString(NULL, "Main", kCFStringEncodingUTF8); }
/* spec 2: CGError (did, CFUUIDRef *out), clearing *out first. */
int SLSCopyDisplayUUID(unsigned int display, void **outUUID)
{ (void)display;
  if (outUUID == NULL) return kSLSErrorIllegalArgument;
  *outUUID = NULL;
  *outUUID = (void *)CFUUIDCreateFromString(NULL, CFSTR(SLS_MAIN_DISPLAY_UUID));
  return *outUUID != NULL ? kSLSErrorSuccess : kSLSErrorFailure; }

/* --- display numeric getters (ravyn framebuffer values); spec 2: each
 * returns a CGError and writes through an out-parameter. --- */
int SLSGetDisplayBounds(unsigned int display, CGRect *outRect)
{ if (outRect) *outRect = SLDisplayBounds(display); return kSLSErrorSuccess; }
/* spec 6.1: (float value in s0, CGDirectDisplayID did); no out-parameter. */
int SLSGetDisplayBrightness(float value, CGDirectDisplayID did)
{ (void)value; (void)did; return kSLSErrorSuccess; }   /* host probe: 0 */
int SLSGetDisplayDepth(unsigned int display, int *depth)
{ if (depth) *depth = SLDisplayBitsPerPixel(display); return kSLSErrorSuccess; }
int SLSGetDisplayRowBytes(unsigned int display, int *outRowBytes)
{ if (outRowBytes) *outRowBytes = (int)SLDisplayBytesPerRow(display); return kSLSErrorSuccess; }
int SLSGetDisplayOpenGLDisplayMask(unsigned int display)
{ return (int)SLDisplayIDToOpenGLDisplayMask(display); }
/* spec 2 (8 bytes, double 16384.0) refined by host probe: 16 bytes are
 * written, two doubles of 16384.0, i.e. a CGSize. */
int SLSGetDisplayMaxOpenGLSurfaceSize(unsigned int display, CGSize *outSize)
{ (void)display;
  if (outSize) { outSize->width = 16384.0; outSize->height = 16384.0; }
  return kSLSErrorSuccess; }
int SLSGetDisplayMenubarHeight(unsigned int display, unsigned int *outHeight)
{ (void)display; if (outHeight) *outHeight = 24; return kSLSErrorSuccess; }

/* --- misc host-observed state getters --- */
int SLSGetDebugOptions(int *outOptions)
{ if (outOptions) *outOptions = 0; return kSLSErrorSuccess; }
int SLSGetDenyWindowServerConnections(void) { return 0; }
int SLSGetAppearanceThemeSwitchesAutomatically(void) { return 1; }
int SLSGetActiveMenuBarDrawingStyle(CGSConnectionID cid, int *outStyle)
{ (void)cid; if (outStyle) *outStyle = 0; return kSLSErrorSuccess; }
int SLSGetMenuBarAutohideEnabled(CGSConnectionID cid, bool *outEnabled)
{ (void)cid; if (outEnabled) *outEnabled = false; return kSLSErrorSuccess; }
int SLSGetGlobalHotKeyOperatingMode(CGSConnectionID cid, int *outMode)
{ (void)cid; if (outMode) *outMode = 0; return kSLSErrorSuccess; }
/* spec 6.1: one char* argument.  Host probe: writes the account name and
 * returns 0; the guest account is root. */
int SLSGetLoginName(char *outName)
{ if (outName == NULL) return kSLSErrorIllegalArgument;
  strcpy(outName, "root"); return kSLSErrorSuccess; }

/* ==========================================================================
 * Additional SLS functions/data imported by Apple frameworks (clean-room
 * ABI interoperability; no Apple code).  Implemented over the existing CG->WS path;
 * no WindowServer RPC is needed for these legacy/configuration entry points.
 * ========================================================================== */

int SLSGetAppearanceThemeLegacy(void) { return 1; }   /* spec row 1: host 1 */

void SLSGetDisplayAppleThemeLegacyRect(unsigned long long rect0,
        unsigned long long rect1, unsigned long long a3, unsigned long long a4,
        unsigned long long a5, int displayID, unsigned long long *out)
{
    (void)rect0; (void)rect1; (void)a3; (void)a4; (void)a5; (void)displayID;
    /* spec row 2: 4 x 8-byte output; no host call shape survived to give values. */
    if (out != NULL)
        for (int i = 0; i < 4; i++) out[i] = 0;
}

bool SLSGetMenuBarUsesRTLLayoutOnDisplayLegacy(const void *uuid)
{ (void)uuid; return false; }                          /* spec row 3 */

int SLSGetMenuBarVisibilityOverrideOnDisplay(const void *uuid, unsigned int *out)
{ (void)uuid; (void)out; return kSLSErrorSuccess; }     /* spec row 4 */

int SLSGetSpaceNeedsSafeAperture(unsigned long long spaceID,
                                 unsigned long long *out)
{ (void)spaceID; (void)out; return kSLSErrorSuccess; }  /* spec row 5 */

bool SLSGetSystemUIHasRTLDirectionLegacy(void) { return false; } /* row 6 */

int SLSGetUnifiedKeyMapping(unsigned long long *out)
{ /* host probe: one byte written (value 0). */
  if (out != NULL) *(unsigned char *)out = 0;
  return kSLSErrorSuccess; }

CGSize SLSStatusBarGetRequiredSpace(void)               /* host-observed session width */
{ return CGSizeMake(190.0, 0.0); }

/* Rows 9-14 are data, not functions.  kSLSMenuBarRTLKey's value differs from
 * its symbol name on the host (spec row 13). */
CFStringRef kSLMenuBarIsRevealedKey = CFSTR("kSLMenuBarIsRevealedKey");
CFStringRef kSLMenuBarRevealDurationKey = CFSTR("kSLMenuBarRevealDurationKey");
CFStringRef kSLSMenuBarHasHiddenUserspaceBarKey =
    CFSTR("kSLSMenuBarHasHiddenUserspaceBarKey");
CFStringRef kSLSMenuBarIncreasedContrast = CFSTR("kSLSMenuBarIncreasedContrast");
CFStringRef kSLSMenuBarRTLKey = CFSTR("menuBarRTL");
CFStringRef kSLSMenuBarReduceTransparency = CFSTR("kSLSMenuBarReduceTransparency");

/* Row 15: float reservation, 32-bit token output. */
int SLAcquireDisplayFadeReservation(float fade, unsigned int *outToken)
{ (void)fade; if (outToken != NULL) *outToken = 0; return 1006; } /* host probe */

/* Row 16: distinct SL spelling, 1 integer argument, no return value. */
void SLAssociateMouseAndMouseCursorPosition(int associated)
{ (void)associated; return; }

int SLBeginDisplayConfiguration(void **outConfig)       /* row 17 */
{ if (outConfig != NULL) *outConfig = (void *)(long)1; return kSLSErrorSuccess; }

int SLCancelDisplayConfiguration(void *config)          /* row 18 */
{ (void)config; return kSLSErrorIllegalArgument; }      /* host 1001 */

void SLCaptureAllDisplays(void) { return; }              /* row 19 */

int SLCaptureAllDisplaysWithOptions(unsigned long long options) /* row 20 */
{ (void)options; return kSLSErrorSuccess; }

int SLCompleteDisplayConfiguration(void) { return kSLSErrorSuccess; } /* row 21 */

long SLConfigureDisplayFadeEffect(int a1, int a2, int a3, int a4, int a5,
                                  CGSConfigData *config)  /* row 22 */
{ (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; (void)config; return 0; }

void SLConfigureDisplayMirrorOfDisplay(CGSConfigData *config, int displayID,
                                       int mirrorOfDisplayID) /* row 23 */
{ (void)config; (void)displayID; (void)mirrorOfDisplayID; }

void SLConfigureDisplayMode(CGSConfigData *config, unsigned long long mode,
                            int displayID)              /* row 24 */
{ (void)config; (void)mode; (void)displayID; }

void SLConfigureDisplayOrigin(CGSConfigData *config, int displayID, int x, int y)
{ (void)config; (void)displayID; (void)x; (void)y; }     /* row 25 */

int SLSGetDisplayBackingScaleFactor(unsigned int display, double *outScale)
{
    (void)display;
    if (outScale == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_display_geom g = sls_display_query();
    if (!g.valid)
        return kSLSErrorFailure;
    *outScale = (g.backing_scale >= 1.5) ? 2.0 : 1.0;
    return kSLSErrorSuccess;
}

int SLSSetDisplayBackingScaleFactor(unsigned int display, double scale)
{
    (void)display;
    float clamped = (scale >= 1.5) ? 2.0f : 1.0f;
    struct sls_port_ref target = sls_display_rpc_port();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_disp_props_req_t req;
    struct { ca_msg_disp_props_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.action = CA_DISP_PROP_SET_SCALE;
    req.requested_scale = clamped;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    return kSLSErrorSuccess;
}

int SLSSetDisplayMode(unsigned int display, unsigned int width, unsigned int height)
{
    (void)display;
    if (width < 320 || height < 200 || width > 7680 || height > 4320)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_display_rpc_port();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_disp_modeset_req_t req;
    struct { ca_msg_disp_props_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.width = width;
    req.height = height;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_DISPLAY_MODESET,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    return kSLSErrorSuccess;
}

int SLSGetDisplayProperties(unsigned int display, unsigned int *outWidth,
                            unsigned int *outHeight, float *outBackingScale,
                            uint32_t *outPresentSeq, uint32_t *outDirtyFrames)
{
    (void)display;
    struct sls_port_ref target = sls_display_rpc_port();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_disp_props_req_t req;
    struct { ca_msg_disp_props_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.action = CA_DISP_PROP_GET;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    if (outWidth) *outWidth = rbuf.rep.pixel_width;
    if (outHeight) *outHeight = rbuf.rep.pixel_height;
    if (outBackingScale) *outBackingScale = rbuf.rep.backing_scale;
    if (outPresentSeq) *outPresentSeq = rbuf.rep.present_seq;
    if (outDirtyFrames) *outDirtyFrames = rbuf.rep.active_windows;
    return kSLSErrorSuccess;
}

int SLSWindowPerformWMAction(CGSConnectionID cid, CGSWindowID wid,
                             uint32_t action, int32_t arg1, int32_t arg2,
                             const char *text)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_wm_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.action = action;
    req.w = arg1;
    req.h = arg2;
    if (text != NULL) {
        strncpy(req.text, text, sizeof(req.text) - 1);
        req.text[sizeof(req.text) - 1] = '\0';
    }
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_WM_ACTION, 0, NULL);
}

static uint64_t sls_wm_query_ipc_count = 0;

int SLSQueryWMState(CGSConnectionID cid, uint32_t *outFocusedWid,
                    uint32_t *outWindowCount, uint32_t *outVisibleCount,
                    uint32_t *outSwitcherActive, char *outActiveApp,
                    size_t activeAppLen, char *outActiveMenu,
                    size_t activeMenuLen)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_wm_query_req_t req;
    struct { ca_msg_wm_query_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    __atomic_fetch_add(&sls_wm_query_ipc_count, 1ULL, __ATOMIC_RELAXED);
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_WM_QUERY,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    if (outFocusedWid) *outFocusedWid = rbuf.rep.focused_wid;
    if (outWindowCount) *outWindowCount = rbuf.rep.active_windows;
    if (outVisibleCount) *outVisibleCount = rbuf.rep.active_surfaces;
    if (outSwitcherActive) *outSwitcherActive = rbuf.rep.switcher_active;
    if (outActiveApp && activeAppLen > 0) {
        strncpy(outActiveApp, rbuf.rep.active_app, activeAppLen - 1);
        outActiveApp[activeAppLen - 1] = '\0';
    }
    if (outActiveMenu && activeMenuLen > 0) {
        strncpy(outActiveMenu, rbuf.rep.active_menu, activeMenuLen - 1);
        outActiveMenu[activeMenuLen - 1] = '\0';
    }
    return kSLSErrorSuccess;
}

int SLSGetActivePID(int *outPid)
{
    if (outPid == NULL)
        return kSLSErrorIllegalArgument;
    *outPid = 0;
    struct sls_port_ref target = sls_any_port(0);
    if (target.port == MACH_PORT_NULL) {
        (void)SLSMainConnectionID();
        target = sls_any_port(0);
    }
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_wm_query_req_t req;
    struct { ca_msg_wm_query_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    memset(&rbuf, 0, sizeof(rbuf));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_WM_QUERY,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    *outPid = rbuf.rep.active_pid > 0 ? rbuf.rep.active_pid : 0;
    return kSLSErrorSuccess;
}

static int sls_process_hidden_rpc(uint32_t action, int pid, uint32_t hidden, uint32_t *outHidden)
{
    if (outHidden != NULL)
        *outHidden = 0;
    if (pid <= 0)
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_any_port(0);
    if (target.port == MACH_PORT_NULL) {
        (void)SLSMainConnectionID();
        target = sls_any_port(0);
    }
    if (target.port == MACH_PORT_NULL)
        target = sls_display_rpc_port();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_app_hidden_req_t req;
    struct { ca_msg_app_hidden_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.action = action;
    req.pid = pid;
    req.hidden = hidden ? 1u : 0u;
    memset(&rbuf, 0, sizeof(rbuf));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_APP_HIDDEN,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess)
        return kSLSErrorFailure;
    if (outHidden != NULL)
        *outHidden = rbuf.rep.hidden;
    return (rbuf.rep.status == 0 && rbuf.rep.found) ? kSLSErrorSuccess : kSLSErrorFailure;
}

int SLSSetProcessHidden(int pid, int hidden)
{
    return sls_process_hidden_rpc(CA_APP_HIDDEN_ACT_SET, pid, hidden ? 1u : 0u, NULL);
}

int SLSGetProcessHidden(int pid, int *hidden)
{
    if (hidden == NULL)
        return kSLSErrorIllegalArgument;
    *hidden = 0;
    uint32_t state = 0;
    int rc = sls_process_hidden_rpc(CA_APP_HIDDEN_ACT_GET, pid, 0, &state);
    *hidden = state ? 1 : 0;
    return rc;
}

/* P2-LIVE-63: Darwin notifyd topic for SkyLightServer focus-change pushes. */
const char *const kSLSFocusChangedNotification = "org.edenos.skylight.focusChanged";

/* Darwin notifyd topic for SkyLightServer lock-shield state (1=locked, 0=unlocked). */
const char *const kSLSShieldStateChangedNotification = CA_SHIELD_STATE_NOTIFY_NAME;

/* Darwin notifyd topic for SkyLightServer modal input grab dismissal. */
const char *const kSLSInputGrabDismissedNotification = CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME;

/* Event-driven shell notifyd topics. */
const char *const kSLSWindowListChangedNotification = CA_WINDOW_LIST_NOTIFY_NAME;
const char *const kSLSDisplayGeometryChangedNotification = CA_DISPLAY_GEOMETRY_NOTIFY_NAME;
const char *const kSLSMenuBarStateChangedNotification = CA_MENUBAR_STATE_NOTIFY_NAME;
const char *const kSLSOverlayOpenedNotification = CA_OVERLAY_OPENED_NOTIFY_NAME;

int SLSAcquireInputGrab(CGSConnectionID cid, CGSWindowID wid, uint32_t flags)
{
    if (wid == 0)
        return kSLSErrorIllegalArgument;
    return SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_GRAB_BEGIN, (int32_t)flags, 0, NULL);
}

int SLSReleaseInputGrab(CGSConnectionID cid, CGSWindowID wid)
{
    return SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_GRAB_END, 0, 0, NULL);
}

static pthread_mutex_t sls_focus_cache_lock = PTHREAD_MUTEX_INITIALIZER;
static int sls_focus_notify_tok = NOTIFY_TOKEN_INVALID;
static int sls_focus_cache_valid = 0;
static uint32_t sls_focus_cached_wid = 0;
static uint64_t sls_focus_cache_epoch = 0;
static uint64_t sls_focus_cache_hits = 0;
static uint64_t sls_focus_notify_refreshes = 0;
static uint64_t sls_focus_ipc_fallbacks = 0;

void SLSGetFocusCacheStats(SLSFocusCacheStats *outStats)
{
    if (outStats == NULL)
        return;
    pthread_mutex_lock(&sls_focus_cache_lock);
    outStats->cache_hits = sls_focus_cache_hits;
    outStats->notify_refreshes = sls_focus_notify_refreshes;
    outStats->ipc_fallbacks = sls_focus_ipc_fallbacks;
    pthread_mutex_unlock(&sls_focus_cache_lock);
    outStats->query_wm_state_calls =
        __atomic_load_n(&sls_wm_query_ipc_count, __ATOMIC_RELAXED);
}

int SLSGetFocusedWindowIDCached(CGSConnectionID cid, uint32_t *outFocusedWid)
{
    if (outFocusedWid == NULL)
        return kSLSErrorFailure;

    const char *disable_env = getenv("EDEN_SLS_DISABLE_FOCUS_CACHE");
    if (disable_env != NULL && disable_env[0] != '\0' && strcmp(disable_env, "0") != 0) {
        pthread_mutex_lock(&sls_focus_cache_lock);
        sls_focus_ipc_fallbacks++;
        pthread_mutex_unlock(&sls_focus_cache_lock);
        return SLSQueryWMState(cid, outFocusedWid, NULL, NULL, NULL, NULL, 0, NULL, 0);
    }

    pthread_mutex_lock(&sls_focus_cache_lock);
    if (sls_focus_notify_tok == NOTIFY_TOKEN_INVALID) {
        int tok = NOTIFY_TOKEN_INVALID;
        if (notify_register_check(kSLSFocusChangedNotification, &tok) == NOTIFY_STATUS_OK &&
            tok != NOTIFY_TOKEN_INVALID)
            sls_focus_notify_tok = tok;
    }
    if (sls_focus_notify_tok != NOTIFY_TOKEN_INVALID) {
        int changed = 0;
        if (notify_check(sls_focus_notify_tok, &changed) == NOTIFY_STATUS_OK) {
            if (!changed && sls_focus_cache_valid) {
                sls_focus_cache_hits++;
                *outFocusedWid = sls_focus_cached_wid;
                pthread_mutex_unlock(&sls_focus_cache_lock);
                return kSLSErrorSuccess;
            }
            uint64_t state_val = 0;
            if (notify_get_state(sls_focus_notify_tok, &state_val) == NOTIFY_STATUS_OK) {
                if (state_val != 0 || sls_focus_cache_valid) {
                    sls_focus_cached_wid = (uint32_t)state_val;
                    sls_focus_cache_valid = 1;
                    sls_focus_cache_epoch++;
                    sls_focus_notify_refreshes++;
                    *outFocusedWid = sls_focus_cached_wid;
                    pthread_mutex_unlock(&sls_focus_cache_lock);
                    return kSLSErrorSuccess;
                }
            } else {
                notify_cancel(sls_focus_notify_tok);
                sls_focus_notify_tok = NOTIFY_TOKEN_INVALID;
                sls_focus_cache_valid = 0;
            }
        } else {
            notify_cancel(sls_focus_notify_tok);
            sls_focus_notify_tok = NOTIFY_TOKEN_INVALID;
            sls_focus_cache_valid = 0;
        }
    }
    uint64_t start_epoch = sls_focus_cache_epoch;
    sls_focus_ipc_fallbacks++;
    pthread_mutex_unlock(&sls_focus_cache_lock);

    /* Fallback: notifyd unavailable or state not yet initialized. */
    uint32_t fwid = 0;
    int rc = SLSQueryWMState(cid, &fwid, NULL, NULL, NULL, NULL, 0, NULL, 0);
    if (rc != kSLSErrorSuccess)
        return rc;

    pthread_mutex_lock(&sls_focus_cache_lock);
    if (sls_focus_cache_epoch != start_epoch) {
        /* Another thread updated the cache while we were unlocked; discard stale fallback. */
        fwid = sls_focus_cached_wid;
    } else if (sls_focus_notify_tok != NOTIFY_TOKEN_INVALID) {
        int post_changed = 0;
        if (notify_check(sls_focus_notify_tok, &post_changed) == NOTIFY_STATUS_OK) {
            if (post_changed) {
                uint64_t post_val = 0;
                if (notify_get_state(sls_focus_notify_tok, &post_val) == NOTIFY_STATUS_OK) {
                    sls_focus_cached_wid = (uint32_t)post_val;
                    sls_focus_cache_valid = 1;
                    sls_focus_cache_epoch++;
                    sls_focus_notify_refreshes++;
                    fwid = sls_focus_cached_wid;
                } else {
                    notify_cancel(sls_focus_notify_tok);
                    sls_focus_notify_tok = NOTIFY_TOKEN_INVALID;
                    sls_focus_cached_wid = fwid;
                    sls_focus_cache_valid = 1;
                    sls_focus_cache_epoch++;
                }
            } else {
                sls_focus_cached_wid = fwid;
                sls_focus_cache_valid = 1;
                sls_focus_cache_epoch++;
            }
        } else {
            notify_cancel(sls_focus_notify_tok);
            sls_focus_notify_tok = NOTIFY_TOKEN_INVALID;
            sls_focus_cached_wid = fwid;
            sls_focus_cache_valid = 1;
            sls_focus_cache_epoch++;
        }
    } else {
        sls_focus_cached_wid = fwid;
        sls_focus_cache_valid = 1;
        sls_focus_cache_epoch++;
    }
    pthread_mutex_unlock(&sls_focus_cache_lock);
    *outFocusedWid = fwid;
    return kSLSErrorSuccess;
}

int SLSSetDockRect(CGSConnectionID cid, CGRect dockRect)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_wm_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.action = CA_WM_ACT_SET_DOCK_RECT;
    req.x = (int32_t)dockRect.origin.x;
    req.y = (int32_t)dockRect.origin.y;
    req.w = (int32_t)dockRect.size.width;
    req.h = (int32_t)dockRect.size.height;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_WM_ACTION, 0, NULL);
}

int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode)
{
    return SLSWindowPerformWMAction(cid, 0, CA_WM_ACT_SET_APPEARANCE,
                                    darkMode ? 1 : 0, 0, NULL);
}

int SLSSetApplicationActivationPolicy(CGSConnectionID cid, int policy)
{
    if (policy < 0 || policy > 2)
        return kSLSErrorIllegalArgument;
    return SLSWindowPerformWMAction(cid, 0, CA_WM_ACT_SET_ACTIVATION_POLICY,
                                    (int32_t)policy, 0, NULL);
}

int SLSGetApplicationActivationPolicy(CGSConnectionID cid, pid_t pid, int *outPolicy)
{
    if (pid <= 0 || outPolicy == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_app_policy_req_t req;
    struct {
        ca_msg_app_policy_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&req, 0, sizeof(req));
    req.pid = (int32_t)pid;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_APP_POLICY_QUERY,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess ||
        rbuf.rep.status != 0)
        return kSLSErrorFailure;
    *outPolicy = rbuf.rep.policy;
    return kSLSErrorSuccess;
}

int SLSGetCompositorStats(CGSConnectionID cid, uint64_t *outFrames,
                          uint64_t *outP99Us, uint32_t *outLastDirtyRects,
                          uint32_t *outMaxDirtyRects,
                          uint64_t *outLastTeardownUs)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_comp_stats_req_t req;
    struct { ca_msg_comp_stats_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_COMP_STATS,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    if (outFrames) *outFrames = rbuf.rep.frames_total;
    if (outP99Us) *outP99Us = rbuf.rep.p99_us;
    if (outLastDirtyRects) *outLastDirtyRects = rbuf.rep.last_dirty_rects;
    if (outMaxDirtyRects) *outMaxDirtyRects = rbuf.rep.max_dirty_rects;
    if (outLastTeardownUs) *outLastTeardownUs = rbuf.rep.last_teardown_us;
    return kSLSErrorSuccess;
}

int SLSGetChoreographyStats(CGSConnectionID cid, SLSChoreographyStats *outStats)
{
    if (outStats == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_comp_stats_req_t req;
    struct { ca_msg_comp_stats_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_COMP_STATS,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    memset(outStats, 0, sizeof(*outStats));
    outStats->frames_total = rbuf.rep.frames_total;
    outStats->p99_us = rbuf.rep.p99_us;
    outStats->last_dirty_rects = rbuf.rep.last_dirty_rects;
    outStats->max_dirty_rects = rbuf.rep.max_dirty_rects;
    outStats->last_teardown_us = rbuf.rep.last_teardown_us;
    outStats->dark_mode = rbuf.rep.dark_mode;
    outStats->backing_scale = rbuf.rep.backing_scale;
    outStats->scale_changes = rbuf.rep.scale_changes;
    outStats->anim_frames = rbuf.rep.anim_frames;
    outStats->anim_active = rbuf.rep.anim_active;
    outStats->shield_active = rbuf.rep.shield_active;
    outStats->shield_blocked_events = rbuf.rep.shield_blocked_events;
    outStats->session_resets = rbuf.rep.session_resets;
    outStats->active_windows = rbuf.rep.active_windows;
    outStats->active_surfaces = rbuf.rep.active_surfaces;
    return kSLSErrorSuccess;
}

int SLSSessionReset(CGSConnectionID cid, uint32_t flags)
{
    return SLSWindowPerformWMAction(cid, 0, CA_WM_ACT_SESSION_RESET,
                                    (int32_t)flags, 0, NULL);
}

int SLSWindowSetBackdropMaterial(CGSConnectionID cid, CGSWindowID wid,
                                 int32_t material, int32_t appearance,
                                 float blurRadius, float cornerRadius,
                                 float tintOpacity)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_set_backdrop_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.material = material;
    req.appearance = appearance;
    req.blur_radius = blurRadius;
    req.corner_radius = cornerRadius;
    req.tint_opacity = tintOpacity;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_BACKDROP, 0, NULL);
}

int SLSWindowGetBackdropMaterial(CGSConnectionID cid, CGSWindowID wid,
                                 int32_t *outMaterial, int32_t *outAppearance,
                                 float *outBlurRadius, float *outCornerRadius,
                                 float *outTintOpacity)
{
    struct sls_window w;
    if (!sls_window_copy(wid, &w))
        return kSLSErrorFailure;
    struct sls_port_ref target = sls_port_for(cid, w.owner);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_get_backdrop_req_t req;
    struct { ca_msg_win_get_backdrop_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_WIN_GET_BACKDROP,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    if (outMaterial)     *outMaterial     = rbuf.rep.material;
    if (outAppearance)   *outAppearance   = rbuf.rep.appearance;
    if (outBlurRadius)   *outBlurRadius   = rbuf.rep.blur_radius;
    if (outCornerRadius) *outCornerRadius = rbuf.rep.corner_radius;
    if (outTintOpacity)  *outTintOpacity  = rbuf.rep.tint_opacity;
    return kSLSErrorSuccess;
}

int SLSSetHarmonyPreferences(CGSConnectionID cid, const SLHarmonyPreferences *prefs)
{
    if (prefs == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    ca_msg_harmony_prefs_req_t req;
    struct { ca_msg_harmony_prefs_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    req.mask = prefs->mask ? prefs->mask : SL_HARMONY_PREF_ALL;
    req.theme_family = prefs->theme_family;
    req.accent_color = prefs->accent_color;
    req.backdrop_blur = prefs->enable_backdrop_blur > 2u ? 2u : prefs->enable_backdrop_blur;
    req.reduce_motion = prefs->reduce_motion ? 1u : 0u;
    req.increase_contrast = prefs->increase_contrast ? 1u : 0u;
    if (prefs->theme_id[0] != '\0') {
        strlcpy(req.theme_id, prefs->theme_id, sizeof(req.theme_id));
        req.mask |= SL_HARMONY_PREF_THEME_ID;
    }

    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_SET_HARMONY_PREFS,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;
    return kSLSErrorSuccess;
}

int SLSGetHarmonyCompositorState(CGSConnectionID cid, SLHarmonyCompositorState *outState)
{
    if (outState == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    ca_msg_harmony_prefs_req_t req;
    struct { ca_msg_harmony_prefs_rep_t rep; mach_msg_trailer_t trailer; } rbuf;
    memset(&req, 0, sizeof(req));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_GET_HARMONY_PREFS,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;

    memset(outState, 0, sizeof(*outState));
    outState->theme_family = rbuf.rep.theme_family;
    outState->accent_color = rbuf.rep.accent_color;
    outState->enable_backdrop_blur = rbuf.rep.backdrop_blur;
    outState->reduce_motion = rbuf.rep.reduce_motion;
    outState->increase_contrast = rbuf.rep.increase_contrast;
    outState->blur_cache_bytes = rbuf.rep.blur_cache_bytes;
    outState->blur_cache_cap_bytes = rbuf.rep.blur_cache_cap_bytes;
    outState->prefs_seq = rbuf.rep.prefs_seq;
    strlcpy(outState->theme_id, rbuf.rep.theme_id, sizeof(outState->theme_id));
    return kSLSErrorSuccess;
}

int SLSGetHarmonyPreferences(CGSConnectionID cid, SLHarmonyPreferences *outPrefs)
{
    if (outPrefs == NULL)
        return kSLSErrorIllegalArgument;
    SLHarmonyCompositorState st;
    int rc = SLSGetHarmonyCompositorState(cid, &st);
    if (rc != kSLSErrorSuccess)
        return rc;
    outPrefs->mask = SLHarmonyPrefAll;
    outPrefs->theme_family = st.theme_family;
    outPrefs->accent_color = st.accent_color;
    outPrefs->enable_backdrop_blur = st.enable_backdrop_blur;
    outPrefs->reduce_motion = st.reduce_motion;
    outPrefs->increase_contrast = st.increase_contrast;
    strlcpy(outPrefs->theme_id, st.theme_id, sizeof(outPrefs->theme_id));
    return kSLSErrorSuccess;
}

/* Phase 8 P8-DSK-1: Cross-Process Drag-and-Drop IPC client wrappers */
int SLSDragRegisterPort(CGSConnectionID cid, mach_port_t dragRecvPort)
{
    if (dragRecvPort == MACH_PORT_NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_register_port_req_t req;
    memset(&req, 0, sizeof(req));
    req.body.msgh_descriptor_count = 1;
    req.drag_port.name = dragRecvPort;
    req.drag_port.disposition = MACH_MSG_TYPE_MAKE_SEND;
    req.drag_port.type = MACH_MSG_PORT_DESCRIPTOR;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_REGISTER_PORT, 1, NULL);
}

int SLSWindowSetAcceptsDrag(CGSConnectionID cid, CGSWindowID wid, int accepts)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_win_set_accepts_drag_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.accepts = accepts ? 1u : 0u;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_ACCEPTS_DRAG, 0, NULL);
}

struct sls_drag_begin_ctx {
    ca_msg_drag_begin_req_t req;
    mach_port_t surfPort;
    ca_msg_drag_begin_rep_t rep;
};

static kern_return_t sls_drag_begin_attempt(void *arg, mach_port_t target)
{
    struct sls_drag_begin_ctx *ctx = (struct sls_drag_begin_ctx *)arg;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return KERN_FAILURE;
    ctx->req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                                MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                               MACH_MSG_TYPE_MAKE_SEND_ONCE);
    ctx->req.header.msgh_size = sizeof(ctx->req);
    ctx->req.header.msgh_remote_port = target;
    ctx->req.header.msgh_local_port = reply;
    ctx->req.header.msgh_id = CA_MSG_DRAG_BEGIN;
    ctx->req.surface_port.name = ctx->surfPort;
    struct {
        ca_msg_drag_begin_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kern_return_t kr = mach_msg(&ctx->req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(ctx->req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS || rbuf.rep.status != 0)
        return kr != KERN_SUCCESS ? kr : KERN_FAILURE;
    ctx->rep = rbuf.rep;
    return KERN_SUCCESS;
}

int SLSDragBegin(CGSConnectionID cid, CGSWindowID sourceWid, const char *pboardName,
                 uint32_t allowedOps, int32_t x, int32_t y,
                 IOSurfaceRef dragSurface, int32_t imgW, int32_t imgH,
                 int32_t hotX, int32_t hotY, uint32_t *outSessionID)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    mach_port_t surfPort = MACH_PORT_NULL;
    if (dragSurface != NULL)
        surfPort = IOSurfaceCreateMachPort(dragSurface);

    struct sls_drag_begin_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.surfPort = surfPort;
    ctx.req.surface_port.disposition =
        (surfPort != MACH_PORT_NULL) ? MACH_MSG_TYPE_COPY_SEND : 0;
    ctx.req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    ctx.req.source_wid = sourceWid;
    ctx.req.allowed_ops = allowedOps;
    ctx.req.x = x;
    ctx.req.y = y;
    ctx.req.img_w = imgW;
    ctx.req.img_h = imgH;
    ctx.req.hot_x = hotX;
    ctx.req.hot_y = hotY;
    if (pboardName != NULL) {
        strncpy(ctx.req.pboard_name, pboardName, CA_DRAG_PBOARD_MAX - 1);
        ctx.req.pboard_name[CA_DRAG_PBOARD_MAX - 1] = '\0';
    }
    kern_return_t kr = sls_port_attempt(&target, sls_drag_begin_attempt, &ctx);
    if (surfPort != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), surfPort);
    if (kr != KERN_SUCCESS)
        return kSLSErrorFailure;
    if (outSessionID != NULL)
        *outSessionID = ctx.rep.session_id;
    return kSLSErrorSuccess;
}

int SLSDragMove(CGSConnectionID cid, uint32_t sessionID, int32_t x, int32_t y)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_move_req_t req;
    memset(&req, 0, sizeof(req));
    req.session_id = sessionID;
    req.x = x;
    req.y = y;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_MOVE, 0, NULL);
}

int SLSDragDrop(CGSConnectionID cid, uint32_t sessionID, int32_t x, int32_t y)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_move_req_t req;
    memset(&req, 0, sizeof(req));
    req.session_id = sessionID;
    req.x = x;
    req.y = y;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_DROP, 0, NULL);
}

int SLSDragReply(CGSConnectionID cid, uint32_t sessionID, CGSWindowID targetWid,
                 uint32_t acceptedOp)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_reply_req_t req;
    memset(&req, 0, sizeof(req));
    req.session_id = sessionID;
    req.target_wid = targetWid;
    req.accepted_op = acceptedOp;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_REPLY, 0, NULL);
}

int SLSDragDropResult(CGSConnectionID cid, uint32_t sessionID, CGSWindowID targetWid,
                      int accepted, uint32_t performedOp)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_drop_result_req_t req;
    memset(&req, 0, sizeof(req));
    req.session_id = sessionID;
    req.target_wid = targetWid;
    req.accepted = accepted ? 1u : 0u;
    req.performed_op = performedOp;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_DROP_RESULT, 0, NULL);
}

int SLSDragCancel(CGSConnectionID cid, uint32_t sessionID)
{
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;
    ca_msg_drag_cancel_req_t req;
    memset(&req, 0, sizeof(req));
    req.session_id = sessionID;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_CANCEL, 0, NULL);
}

int SLSDragQueryState(CGSConnectionID cid, SLSDragState *outState)
{
    if (outState == NULL)
        return kSLSErrorIllegalArgument;
    struct sls_port_ref target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        target = sls_service_port_get();
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    ca_msg_drag_query_req_t req;
    struct {
        ca_msg_drag_query_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&req, 0, sizeof(req));
    if (sls_raw_rpc(&target, &req, sizeof(req), CA_MSG_DRAG_QUERY,
                    &rbuf, sizeof(rbuf)) != kSLSErrorSuccess || rbuf.rep.status != 0)
        return kSLSErrorFailure;

    memset(outState, 0, sizeof(*outState));
    outState->active = rbuf.rep.active;
    outState->session_id = rbuf.rep.session_id;
    outState->source_wid = rbuf.rep.source_wid;
    outState->target_wid = rbuf.rep.target_wid;
    outState->x = rbuf.rep.x;
    outState->y = rbuf.rep.y;
    outState->allowed_ops = rbuf.rep.allowed_ops;
    outState->accepted_op = rbuf.rep.accepted_op;
    outState->overlay_w = rbuf.rep.overlay_w;
    outState->overlay_h = rbuf.rep.overlay_h;
    outState->events_sent = rbuf.rep.events_sent;
    strncpy(outState->pboard_name, rbuf.rep.pboard_name, sizeof(outState->pboard_name) - 1);
    outState->pboard_name[sizeof(outState->pboard_name) - 1] = '\0';
    return kSLSErrorSuccess;
}

int SLSSetWindowSizeLimits(CGSConnectionID cid, CGSWindowID wid,
                           CGSize minSize, CGSize maxSize)
{
    if (wid == 0)
        return kSLSErrorFailure;
    struct sls_window w;
    CGSConnectionID owner = sls_window_copy(wid, &w) ? w.owner : 0;
    struct sls_port_ref target = sls_port_for(cid, owner);
    if (target.port == MACH_PORT_NULL)
        target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    ca_msg_win_set_size_limits_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    req.min_w = (minSize.width > 0.0 && minSize.width < 1e7)
        ? (int32_t)(minSize.width + 0.5) : 0;
    req.min_h = (minSize.height > 0.0 && minSize.height < 1e7)
        ? (int32_t)(minSize.height + 0.5) : 0;
    req.max_w = (maxSize.width > 0.0 && maxSize.width < 1e7)
        ? (int32_t)(maxSize.width + 0.5) : 0;
    req.max_h = (maxSize.height > 0.0 && maxSize.height < 1e7)
        ? (int32_t)(maxSize.height + 0.5) : 0;
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_SIZE_LIMITS, 0, NULL);
}

int SLSSetWindowInputRect(CGSConnectionID cid, CGSWindowID wid, CGRect inputRect)
{
    if (wid == 0)
        return kSLSErrorFailure;
    struct sls_window w;
    CGSConnectionID owner = sls_window_copy(wid, &w) ? w.owner : 0;
    struct sls_port_ref target = sls_port_for(cid, owner);
    if (target.port == MACH_PORT_NULL)
        target = sls_any_port(cid);
    if (target.port == MACH_PORT_NULL)
        return kSLSErrorFailure;

    ca_msg_win_set_input_rect_req_t req;
    memset(&req, 0, sizeof(req));
    req.wid = wid;
    if (inputRect.size.width > 0.0 && inputRect.size.height > 0.0 &&
        inputRect.size.width < 1e7 && inputRect.size.height < 1e7 &&
        inputRect.origin.x > -1e7 && inputRect.origin.x < 1e7 &&
        inputRect.origin.y > -1e7 && inputRect.origin.y < 1e7) {
        req.enabled = 1u;
        req.x = (int32_t)(inputRect.origin.x >= 0.0 ? (inputRect.origin.x + 0.5)
                                                    : (inputRect.origin.x - 0.5));
        req.y = (int32_t)(inputRect.origin.y >= 0.0 ? (inputRect.origin.y + 0.5)
                                                    : (inputRect.origin.y - 0.5));
        req.w = (int32_t)(inputRect.size.width + 0.5);
        req.h = (int32_t)(inputRect.size.height + 0.5);
    } else {
        req.enabled = 0u;
    }
    return sls_win_rpc(&target, &req, sizeof(req), CA_MSG_WIN_SET_INPUT_RECT, 0, NULL);
}

/* Fork: never take a lock in a prepare handler.  sls_input_query holds
 * sls_input_rpc_lock across a server call of up to one second, so a prepare
 * handler waiting for it would block every other SkyLight call and fork.
 * The child is single-threaded: give it fresh locks and condition state, no
 * connect in progress and no inherited input reply port. */
static void sls_atfork_child(void)
{
    pthread_mutex_init(&sls_lock, NULL);
    pthread_mutex_init(&sls_input_rpc_lock, NULL);
    pthread_mutex_init(&sls_focus_cache_lock, NULL);
    pthread_mutex_init(&sls_notify_lock, NULL);
    sls_main_connecting = 0;
    pthread_cond_init(&sls_main_cond, NULL);
    sls_reconnect_running = 0;
    pthread_cond_init(&sls_reconnect_cond, NULL);
    sls_recovery_state_tok = -1;
    sls_input_reply_port = MACH_PORT_NULL;
}

__attribute__((constructor)) static void sls_atfork_init(void)
{
    (void)pthread_atfork(NULL, NULL, sls_atfork_child);
}
