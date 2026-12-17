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

static volatile sig_atomic_t g_stop = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static uint64_t extract_peer_id(const pb_mach_req_rcv_t *rcv) {
    if (rcv->trailer.msgh_trailer_size >= sizeof(mach_msg_audit_trailer_t)) {
        pid_t pid = (pid_t)rcv->trailer.msgh_audit.val[5];
        if (pid > 0) {
            return (uint64_t)pid;
        }
    }
    return rcv->msg.client_peer_id ? rcv->msg.client_peer_id : 1u;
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

int main(void) {
    g_oslog = os_log_create("com.apple.pboard", "pasteboard");
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    pb_store_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    pb_store_t *store = pb_store_create(&cfg);
    if (!store) {
        fprintf(stderr, "pboard: pb_store_create failed\n");
        PBOARD_LOG_ERROR("pb_store_create failed");
        return 1;
    }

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
        pb_mach_req_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kr = mach_msg(&rcv.msg.hdr,
                      MACH_RCV_MSG |
                      MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                      MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT),
                      0, sizeof(rcv), service_port,
                      MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (g_stop) break;
            fprintf(stderr, "pboard: mach_msg rcv error kr=%d\n", (int)kr);
            PBOARD_LOG_ERROR("mach_msg rcv error kr=%d", (int)kr);
            continue;
        }
        handle_request(store, &rcv);
    }

    pb_store_destroy(store);
    return 0;
}
