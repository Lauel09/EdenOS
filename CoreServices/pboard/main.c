/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room /usr/libexec/pboard Mach Pasteboard LaunchDaemon for EdenOS.
 * Checks in via launchd bootstrap_check_in("com.apple.pasteboard.1") and
 * serves cross-process copy/paste of UTF-8 text and arbitrary UTI data with
 * changeCount tracking.
 */

#include "pboard_proto.h"
#include "store.h"

#include <mach/mach.h>
#include <mach/notify.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define PBOARD_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define PBOARD_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define PBOARD_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

static void *pb_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            PBOARD_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    PBOARD_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void pb_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        PBOARD_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        PBOARD_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, pb_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        PBOARD_LOG("%s", copy);
        free(copy);
    }
}

typedef struct {
    pb_mach_req_t msg;
    mach_msg_audit_trailer_t trailer;
} pb_mach_req_rcv_t;

typedef struct {
    pb_mach_reg_port_req_t msg;
    mach_msg_audit_trailer_t trailer;
} pb_mach_reg_port_rcv_t;

typedef union {
    mach_msg_header_t hdr;
    pb_mach_req_rcv_t req;
    pb_mach_reg_port_rcv_t reg;
    mach_dead_name_notification_t dead;
} pb_mach_any_rcv_t;

typedef struct {
    uint64_t peer_id;
    mach_port_t cb_port;
} pb_peer_cb_t;

static pthread_mutex_t g_peers_mu = PTHREAD_MUTEX_INITIALIZER;
static pb_peer_cb_t *g_peers = NULL;
static uint32_t g_peer_count = 0;
static uint32_t g_peer_cap = 0;
static mach_port_t g_dead_notify_port = MACH_PORT_NULL;
static pb_store_t *g_store = NULL;

static volatile sig_atomic_t g_stop = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static uint64_t extract_peer_id_from_trailer(const mach_msg_audit_trailer_t *tr,
                                             uint64_t fallback) {
    if (tr && tr->msgh_trailer_size >= sizeof(mach_msg_audit_trailer_t)) {
        pid_t pid = (pid_t)tr->msgh_audit.val[5];
        if (pid > 0) {
            return (uint64_t)pid;
        }
    }
    return fallback ? fallback : 1u;
}

static uint64_t extract_peer_id(const pb_mach_req_rcv_t *rcv) {
    return extract_peer_id_from_trailer(&rcv->trailer, rcv->msg.client_peer_id);
}

static void peer_cb_register(uint64_t peer_id, mach_port_t cb_port) {
    if (peer_id == 0u || cb_port == MACH_PORT_NULL) return;
    mach_port_t old_port = MACH_PORT_NULL;

    pthread_mutex_lock(&g_peers_mu);
    for (uint32_t i = 0; i < g_peer_count; i++) {
        if (g_peers[i].peer_id == peer_id) {
            old_port = g_peers[i].cb_port;
            g_peers[i].cb_port = cb_port;
            goto registered;
        }
    }
    if (g_peer_count == g_peer_cap) {
        uint32_t ncap = g_peer_cap ? g_peer_cap * 2u : 16u;
        pb_peer_cb_t *np = (pb_peer_cb_t *)realloc(g_peers, (size_t)ncap * sizeof(*np));
        if (!np) {
            pthread_mutex_unlock(&g_peers_mu);
            mach_port_deallocate(mach_task_self(), cb_port);
            return;
        }
        g_peers = np;
        g_peer_cap = ncap;
    }
    g_peers[g_peer_count].peer_id = peer_id;
    g_peers[g_peer_count].cb_port = cb_port;
    g_peer_count++;

registered:
    pthread_mutex_unlock(&g_peers_mu);

    if (old_port != MACH_PORT_NULL && old_port != cb_port) {
        mach_port_deallocate(mach_task_self(), old_port);
    }
    if (g_dead_notify_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        kern_return_t kr = mach_port_request_notification(
            mach_task_self(), cb_port, MACH_NOTIFY_DEAD_NAME, 0,
            g_dead_notify_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (kr == KERN_SUCCESS && prev != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), prev);
        }
    }
}

static mach_port_t peer_cb_retain(uint64_t peer_id) {
    mach_port_t port = MACH_PORT_NULL;
    pthread_mutex_lock(&g_peers_mu);
    for (uint32_t i = 0; i < g_peer_count; i++) {
        if (g_peers[i].peer_id == peer_id) {
            port = g_peers[i].cb_port;
            if (port != MACH_PORT_NULL) {
                if (mach_port_mod_refs(mach_task_self(), port,
                                       MACH_PORT_RIGHT_SEND, +1) != KERN_SUCCESS) {
                    port = MACH_PORT_NULL;
                }
            }
            break;
        }
    }
    pthread_mutex_unlock(&g_peers_mu);
    return port;
}

static void peer_cb_reap_dead_port(pb_store_t *store, mach_port_t dead_port) {
    if (dead_port == MACH_PORT_NULL) return;
    uint64_t reaped_peers[16];
    uint32_t reaped_n = 0;

    pthread_mutex_lock(&g_peers_mu);
    uint32_t i = 0;
    while (i < g_peer_count) {
        if (g_peers[i].cb_port == dead_port) {
            uint64_t pid = g_peers[i].peer_id;
            mach_port_deallocate(mach_task_self(), g_peers[i].cb_port);
            if (i + 1u < g_peer_count) {
                g_peers[i] = g_peers[g_peer_count - 1u];
            }
            g_peer_count--;
            if (reaped_n < 16u) {
                reaped_peers[reaped_n++] = pid;
            }
            continue;
        }
        i++;
    }
    pthread_mutex_unlock(&g_peers_mu);

    for (uint32_t k = 0; k < reaped_n; k++) {
        PBOARD_LOG_INFO("pasteboard dead-name reap peer=%llu port=%u",
                        (unsigned long long)reaped_peers[k], (unsigned)dead_port);
        pb_store_peer_disconnected(store, reaped_peers[k]);
    }
}

static pb_status_t pboard_promise_resolver(const char *pboard_name,
                                           uint64_t item_id,
                                           const char *uti,
                                           uint64_t owner_peer_id,
                                           uint8_t **out_data,
                                           size_t *out_len,
                                           void *ctx) {
    pb_store_t *store = ctx ? (pb_store_t *)ctx : g_store;
    if (!pboard_name || !uti || !out_data || !out_len || owner_peer_id == 0u) {
        return PB_ERR_PROMISE_FAILED;
    }
    *out_data = NULL;
    *out_len = 0;

    mach_port_t cb_port = peer_cb_retain(owner_peer_id);
    if (cb_port == MACH_PORT_NULL) {
        return PB_ERR_PROMISE_FAILED;
    }

    mach_port_t reply_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(),
                                          MACH_PORT_RIGHT_RECEIVE, &reply_port);
    if (kr != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), cb_port);
        return PB_ERR_NO_MEM;
    }

    pb_mach_cb_req_t req;
    memset(&req, 0, sizeof(req));
    req.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                       MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.hdr.msgh_size = sizeof(req);
    req.hdr.msgh_remote_port = cb_port;
    req.hdr.msgh_local_port = reply_port;
    req.hdr.msgh_id = PBOARD_MSG_ID_CB_REQ;
    req.item_id = item_id;
    snprintf(req.name, sizeof(req.name), "%s", pboard_name);
    snprintf(req.uti, sizeof(req.uti), "%s", uti);

    kr = mach_msg(&req.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                  sizeof(req), 0, MACH_PORT_NULL, 2500, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
        if (kr == MACH_SEND_INVALID_DEST) {
            peer_cb_reap_dead_port(store, cb_port);
        }
        mach_port_deallocate(mach_task_self(), cb_port);
        return PB_ERR_PROMISE_FAILED;
    }

    pb_mach_cb_rep_rcv_t rcv;
    memset(&rcv, 0, sizeof(rcv));
    kr = mach_msg(&rcv.msg.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rcv), reply_port, 2500, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply_port, MACH_PORT_RIGHT_RECEIVE, -1);
    mach_port_deallocate(mach_task_self(), cb_port);

    if (kr != KERN_SUCCESS) {
        return PB_ERR_PROMISE_FAILED;
    }
    if ((pb_status_t)rcv.msg.status != PB_OK) {
        if ((rcv.msg.hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
            rcv.msg.body.msgh_descriptor_count == 1 &&
            rcv.msg.ool.address != NULL && rcv.msg.ool.size > 0) {
            vm_deallocate(mach_task_self(), (vm_address_t)rcv.msg.ool.address,
                          rcv.msg.ool.size);
        }
        return PB_ERR_PROMISE_FAILED;
    }

    size_t sz = 0;
    if ((rcv.msg.hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
        rcv.msg.body.msgh_descriptor_count == 1 &&
        rcv.msg.ool.address != NULL && rcv.msg.ool.size > 0) {
        sz = rcv.msg.ool.size;
        uint8_t *copy = (uint8_t *)malloc(sz);
        if (!copy) {
            vm_deallocate(mach_task_self(), (vm_address_t)rcv.msg.ool.address, sz);
            return PB_ERR_NO_MEM;
        }
        memcpy(copy, rcv.msg.ool.address, sz);
        vm_deallocate(mach_task_self(), (vm_address_t)rcv.msg.ool.address, sz);
        *out_data = copy;
        *out_len = sz;
    } else {
        *out_data = NULL;
        *out_len = 0;
    }
    return PB_OK;
}

static void handle_reg_port(const pb_mach_reg_port_rcv_t *rcv) {
    const pb_mach_reg_port_req_t *req = &rcv->msg;
    mach_port_t reply_port = req->hdr.msgh_remote_port;
    uint64_t peer_id = extract_peer_id_from_trailer(&rcv->trailer, req->client_peer_id);
    pb_status_t st = PB_ERR_INVALID_ARG;

    if ((req->hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
        req->body.msgh_descriptor_count == 1 &&
        req->callback_port.type == MACH_MSG_PORT_DESCRIPTOR &&
        req->callback_port.name != MACH_PORT_NULL) {
        peer_cb_register(peer_id, req->callback_port.name);
        PBOARD_LOG_INFO("pasteboard registered promise port peer=%llu port=%u",
                        (unsigned long long)peer_id, (unsigned)req->callback_port.name);
        st = PB_OK;
    }

    if (reply_port != MACH_PORT_NULL) {
        pb_mach_rep_t rep;
        memset(&rep, 0, sizeof(rep));
        rep.hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                            MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
        rep.hdr.msgh_size = sizeof(rep);
        rep.hdr.msgh_remote_port = reply_port;
        rep.hdr.msgh_local_port = MACH_PORT_NULL;
        rep.hdr.msgh_id = PBOARD_MSG_ID_REP;
        rep.body.msgh_descriptor_count = 1;
        rep.ool.type = MACH_MSG_OOL_DESCRIPTOR;
        rep.status = (int32_t)st;
        (void)mach_msg(&rep.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                       sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    }
}

static void handle_request(pb_store_t *store, const pb_mach_req_rcv_t *rcv) {
    const pb_mach_req_t *req = &rcv->msg;
    mach_port_t reply_port = req->hdr.msgh_remote_port;
    uint64_t peer_id = extract_peer_id(rcv);

    const uint8_t *in_ool = NULL;
    size_t in_ool_len = 0;
    if ((req->hdr.msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
        req->body.msgh_descriptor_count == 1 &&
        req->ool.address != NULL && req->ool.size > 0) {
        in_ool = (const uint8_t *)req->ool.address;
        in_ool_len = req->ool.size;
    }

    pb_mach_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    uint8_t *out_buf = NULL;
    size_t out_len = 0;
    pb_status_t st = PB_ERR_INVALID_ARG;

    char name[PBOARD_NAME_MAX];
    char uti[PBOARD_UTI_MAX];
    memcpy(name, req->name, sizeof(name));
    name[sizeof(name) - 1] = '\0';
    memcpy(uti, req->uti, sizeof(uti));
    uti[sizeof(uti) - 1] = '\0';

    switch ((pb_op_t)req->op) {
    case PB_OP_PING:
        st = PB_OK;
        break;

    case PB_OP_OPEN: {
        uint64_t gen = 0;
        st = pb_store_open(store, name[0] ? name : NULL, peer_id,
                           rep.name, sizeof(rep.name), &gen);
        if (st == PB_OK) rep.change_count = gen;
        break;
    }

    case PB_OP_RELEASE_UNIQUE:
        st = pb_store_release_unique(store, name, peer_id);
        break;

    case PB_OP_SYNC: {
        uint64_t gen = 0;
        uint32_t sflags = 0;
        st = pb_store_sync(store, name, peer_id, req->known_gen, &gen, &sflags);
        if (st == PB_OK) {
            rep.change_count = gen;
            rep.flags = sflags;
        }
        break;
    }

    case PB_OP_CLEAR: {
        uint64_t gen = 0;
        st = pb_store_clear(store, name, peer_id, &gen);
        if (st == PB_OK) {
            rep.change_count = gen;
            PBOARD_LOG_INFO("pasteboard clear name=%s peer=%u gen=%llu",
                            name, (unsigned)peer_id, (unsigned long long)gen);
        }
        break;
    }

    case PB_OP_PUT_FLAVOR:
        st = pb_store_put_flavor(store, name, peer_id, req->item_id,
                                 uti, in_ool, in_ool_len, req->flags);
        if (st == PB_OK) {
            PBOARD_LOG_INFO("pasteboard put name=%s uti=%s len=%zu peer=%u",
                            name, uti, in_ool_len, (unsigned)peer_id);
        }
        break;

    case PB_OP_GET_ITEM_COUNT: {
        uint32_t cnt = 0;
        st = pb_store_get_item_count(store, name, &cnt);
        if (st == PB_OK) rep.u32_val = cnt;
        break;
    }

    case PB_OP_GET_ITEM_ID: {
        uint64_t iid = 0;
        st = pb_store_get_item_id(store, name, req->index, &iid);
        if (st == PB_OK) rep.item_id = iid;
        break;
    }

    case PB_OP_COPY_FLAVORS: {
        char **utis = NULL;
        uint32_t count = 0;
        st = pb_store_copy_flavors(store, name, peer_id, req->item_id,
                                   &utis, &count);
        if (st == PB_OK) {
            rep.u32_val = count;
            size_t total = 0;
            for (uint32_t i = 0; i < count; i++) {
                total += strlen(utis[i]) + 1;
            }
            if (total > 0) {
                out_buf = (uint8_t *)malloc(total);
                if (out_buf) {
                    size_t off = 0;
                    for (uint32_t i = 0; i < count; i++) {
                        size_t n = strlen(utis[i]) + 1;
                        memcpy(out_buf + off, utis[i], n);
                        off += n;
                    }
                    out_len = total;
                } else {
                    st = PB_ERR_NO_MEM;
                }
            }
            pb_store_free_string_list(utis, count);
        }
        break;
    }

    case PB_OP_GET_FLAVOR_FLAGS: {
        uint32_t flags = 0;
        st = pb_store_get_flavor_flags(store, name, peer_id, req->item_id,
                                       uti, &flags);
        if (st == PB_OK) rep.flags = flags;
        break;
    }

    case PB_OP_GET_FLAVOR_DATA: {
        uint32_t flags = 0;
        st = pb_store_get_flavor_data(store, name, peer_id, req->item_id,
                                      uti, &out_buf, &out_len, &flags);
        if (st == PB_OK) rep.flags = flags;
        break;
    }

    case PB_OP_SET_DROP_DESTINATION: {
        char url_buf[1024];
        url_buf[0] = '\0';
        if (in_ool && in_ool_len > 0) {
            size_t cp = in_ool_len < sizeof(url_buf) - 1 ? in_ool_len : sizeof(url_buf) - 1;
            memcpy(url_buf, in_ool, cp);
            url_buf[cp] = '\0';
        }
        st = pb_store_set_drop_destination(store, name, url_buf);
        break;
    }

    case PB_OP_GET_DROP_DESTINATION: {
        char url_buf[1024];
        st = pb_store_get_drop_destination(store, name, url_buf, sizeof(url_buf));
        if (st == PB_OK) {
            size_t n = strlen(url_buf);
            out_buf = (uint8_t *)malloc(n ? n : 1u);
            if (out_buf) {
                if (n > 0) memcpy(out_buf, url_buf, n);
                out_len = n;
            } else {
                st = PB_ERR_NO_MEM;
            }
        }
        break;
    }

    default:
        st = PB_ERR_INVALID_ARG;
        break;
    }

    if (in_ool != NULL) {
        vm_deallocate(mach_task_self(), (vm_address_t)in_ool, in_ool_len);
    }

    if (reply_port != MACH_PORT_NULL) {
        rep.hdr.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                            MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
        rep.hdr.msgh_size = sizeof(rep);
        rep.hdr.msgh_remote_port = reply_port;
        rep.hdr.msgh_local_port = MACH_PORT_NULL;
        rep.hdr.msgh_id = PBOARD_MSG_ID_REP;

        rep.body.msgh_descriptor_count = 1;
        rep.ool.address = (out_buf && out_len > 0) ? out_buf : NULL;
        rep.ool.size = (mach_msg_size_t)out_len;
        rep.ool.deallocate = FALSE;
        rep.ool.copy = MACH_MSG_VIRTUAL_COPY;
        rep.ool.type = MACH_MSG_OOL_DESCRIPTOR;

        rep.status = (int32_t)st;
        rep.data_len = (uint32_t)out_len;

        (void)mach_msg(&rep.hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                       sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    }

    free(out_buf);
}

typedef struct {
    pb_store_t *store;
    pb_mach_req_rcv_t rcv;
} pb_worker_arg_t;

static void *pb_worker_thread(void *arg) {
    pb_worker_arg_t *w = (pb_worker_arg_t *)arg;
    handle_request(w->store, &w->rcv);
    free(w);
    return NULL;
}

int main(void) {
    g_oslog = os_log_create("com.apple.pboard", "pasteboard");
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    pb_store_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.promise_resolver = pboard_promise_resolver;
    pb_store_t *store = pb_store_create(&cfg);
    if (!store) {
        fprintf(stderr, "pboard: pb_store_create failed\n");
        PBOARD_LOG_ERROR("pb_store_create failed");
        return 1;
    }
    g_store = store;

    mach_port_t service_port = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port, PBOARD_MACH_SERVICE,
                                          &service_port);
    if (kr != KERN_SUCCESS || service_port == MACH_PORT_NULL) {
        fprintf(stderr, "pboard: bootstrap_check_in(%s) failed kr=%d\n",
                PBOARD_MACH_SERVICE, (int)kr);
        PBOARD_LOG_ERROR("bootstrap_check_in(%s) failed kr=%d",
                         PBOARD_MACH_SERVICE, (int)kr);
        pb_store_destroy(store);
        return 1;
    }

    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                            &g_dead_notify_port);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "pboard: dead_notify_port alloc failed kr=%d\n", (int)kr);
        pb_store_destroy(store);
        return 1;
    }

    mach_port_t pset = MACH_PORT_NULL;
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &pset);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "pboard: port set alloc failed kr=%d\n", (int)kr);
        pb_store_destroy(store);
        return 1;
    }
    (void)mach_port_move_member(mach_task_self(), service_port, pset);
    (void)mach_port_move_member(mach_task_self(), g_dead_notify_port, pset);

    fprintf(stderr, "pboard: checked in %s port=%u\n",
            PBOARD_MACH_SERVICE, (unsigned)service_port);
    fflush(stderr);
    {
        char ready_msg[192];
        snprintf(ready_msg, sizeof(ready_msg),
                 "pboard ready service=%s port=%u",
                 PBOARD_MACH_SERVICE, (unsigned)service_port);
        pb_emit_ready_oslog(ready_msg);
    }

    while (!g_stop) {
        pb_mach_any_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kr = mach_msg(&rcv.hdr,
                      MACH_RCV_MSG |
                      MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                      MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT),
                      0, sizeof(rcv), pset,
                      MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (g_stop) break;
            fprintf(stderr, "pboard: mach_msg rcv error kr=%d\n", (int)kr);
            PBOARD_LOG_ERROR("mach_msg rcv error kr=%d", (int)kr);
            continue;
        }
        if (rcv.hdr.msgh_id == MACH_NOTIFY_DEAD_NAME) {
            mach_port_t dead_name = rcv.dead.not_port;
            peer_cb_reap_dead_port(store, dead_name);
            /* Release the +1 dead-name reference delivered by the notification */
            if (dead_name != MACH_PORT_NULL) {
                mach_port_deallocate(mach_task_self(), dead_name);
            }
            continue;
        }
        if (rcv.hdr.msgh_id == PBOARD_MSG_ID_REG_PORT) {
            handle_reg_port(&rcv.reg);
            continue;
        }
        if (rcv.hdr.msgh_id == PBOARD_MSG_ID_REQ &&
            rcv.req.msg.op == PB_OP_GET_FLAVOR_DATA) {
            pb_worker_arg_t *w = (pb_worker_arg_t *)malloc(sizeof(*w));
            if (w) {
                w->store = store;
                w->rcv = rcv.req;
                pthread_t th;
                if (pthread_create(&th, NULL, pb_worker_thread, w) == 0) {
                    pthread_detach(th);
                    continue;
                }
                free(w);
            }
        }
        handle_request(store, &rcv.req);
    }

    pb_store_destroy(store);
    return 0;
}
