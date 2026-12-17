/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room /usr/sbin/distnoted Mach/XPC daemon & agent for EdenOS.
 * Services:
 *   agent  -> com.apple.distributed_notifications@Uv3
 *   daemon -> com.apple.distributed_notifications@1v3
 */

#include "broker.h"

#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/task.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xpc/xpc.h>

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define DISTNOTED_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define DISTNOTED_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define DISTNOTED_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

static void *dn_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            DISTNOTED_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    DISTNOTED_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void dn_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        DISTNOTED_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        DISTNOTED_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, dn_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        DISTNOTED_LOG("%s", copy);
        free(copy);
    }
}

#ifndef DN_SERVICE_AGENT
#define DN_SERVICE_AGENT  "com.apple.distributed_notifications@Uv3"
#endif
#ifndef DN_SERVICE_DAEMON
#define DN_SERVICE_DAEMON "com.apple.distributed_notifications@1v3"
#endif

typedef struct {
    uint64_t peer_id;
    xpc_connection_t conn;
} dn_xpc_peer_t;

typedef struct {
    pthread_mutex_t mu;
    uint64_t next_peer_id;
    dn_xpc_peer_t *peers;
    size_t peer_count;
    size_t peer_cap;
    dn_broker_t *broker;
} dn_daemon_t;

static dn_daemon_t g_dn;

static uint64_t register_peer(dn_daemon_t *d, xpc_connection_t conn) {
    pthread_mutex_lock(&d->mu);
    uint64_t pid = d->next_peer_id++;
    if (d->peer_count == d->peer_cap) {
        size_t ncap = d->peer_cap ? d->peer_cap * 2u : 16u;
        dn_xpc_peer_t *np = (dn_xpc_peer_t *)realloc(d->peers, ncap * sizeof(*np));
        if (!np) {
            pthread_mutex_unlock(&d->mu);
            return 0u;
        }
        d->peers = np;
        d->peer_cap = ncap;
    }
    xpc_retain(conn);
    d->peers[d->peer_count].peer_id = pid;
    d->peers[d->peer_count].conn = conn;
    d->peer_count++;
    pthread_mutex_unlock(&d->mu);
    return pid;
}

static void unregister_peer(dn_daemon_t *d, uint64_t peer_id) {
    xpc_connection_t rel = NULL;
    pthread_mutex_lock(&d->mu);
    for (size_t i = 0; i < d->peer_count; i++) {
        if (d->peers[i].peer_id == peer_id) {
            rel = d->peers[i].conn;
            if (i + 1u < d->peer_count) {
                d->peers[i] = d->peers[d->peer_count - 1u];
            }
            d->peer_count--;
            break;
        }
    }
    pthread_mutex_unlock(&d->mu);
    dn_broker_peer_disconnected(d->broker, peer_id);
    DISTNOTED_LOG_INFO("client disconnected peer_id=%llu", (unsigned long long)peer_id);
    if (rel) xpc_release(rel);
}

static xpc_connection_t retain_peer_conn(dn_daemon_t *d, uint64_t peer_id) {
    xpc_connection_t conn = NULL;
    pthread_mutex_lock(&d->mu);
    for (size_t i = 0; i < d->peer_count; i++) {
        if (d->peers[i].peer_id == peer_id) {
            conn = d->peers[i].conn;
            xpc_retain(conn);
            break;
        }
    }
    pthread_mutex_unlock(&d->mu);
    return conn;
}

static void xpc_deliver_notification(const dn_delivery_t *del, void *ctx) {
    dn_daemon_t *d = (dn_daemon_t *)ctx;
    xpc_connection_t conn = retain_peer_conn(d, del->peer_id);
    if (!conn) return;

    /* libxpc keeps the pointers given to xpc_dictionary_set_string/data and
     * the send runs later on the connection's send queue; the broker frees
     * del->* when this callback returns. Own copies, released after the
     * queued send by a barrier on the same queue. */
    char *name = del->name ? strdup(del->name) : NULL;
    char *object = del->object ? strdup(del->object) : NULL;
    void *userinfo = NULL;
    if (del->userinfo && del->userinfo_len > 0u) {
        userinfo = malloc(del->userinfo_len);
        if (userinfo) memcpy(userinfo, del->userinfo, del->userinfo_len);
    }

    xpc_object_t evt = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(evt, "op", "deliver");
    xpc_dictionary_set_uint64(evt, "token", del->token);
    if (name) {
        xpc_dictionary_set_string(evt, "name", name);
    }
    if (object) {
        xpc_dictionary_set_string(evt, "object", object);
    }
    if (userinfo) {
        xpc_dictionary_set_data(evt, "userinfo", userinfo, del->userinfo_len);
    }
    xpc_dictionary_set_uint64(evt, "options", del->post_options);

    xpc_connection_send_message(conn, evt);
    xpc_connection_send_barrier(conn, ^{
        free(name);
        free(object);
        free(userinfo);
    });
    xpc_release(evt);
    xpc_release(conn);
}

static void handle_message(dn_daemon_t *d, xpc_connection_t peer,
                           uint64_t peer_id, xpc_object_t msg) {
    xpc_object_t reply = xpc_dictionary_create_reply(msg);
    const char *op = xpc_dictionary_get_string(msg, "op");
    dn_status_t st = DN_ERR_INVALID_ARG;

    if (op && strcmp(op, "register") == 0) {
        const char *name = xpc_dictionary_get_string(msg, "name");
        const char *object = xpc_dictionary_get_string(msg, "object");
        dn_suspension_t beh =
            (dn_suspension_t)xpc_dictionary_get_uint64(msg, "suspension");
        if (beh == 0) beh = DN_SUSPEND_COALESCE;
        uint64_t tok = 0u;
        st = dn_broker_add_observer(d->broker, peer_id, name, object, beh, &tok);
        if (reply && st == DN_OK) {
            xpc_dictionary_set_uint64(reply, "token", tok);
        }
    } else if (op && strcmp(op, "unregister") == 0) {
        uint64_t tok = xpc_dictionary_get_uint64(msg, "token");
        if (tok != 0u) {
            st = dn_broker_remove_observer(d->broker, peer_id, tok);
        } else {
            const char *name = xpc_dictionary_get_string(msg, "name");
            const char *object = xpc_dictionary_get_string(msg, "object");
            uint32_t removed =
                dn_broker_remove_matching(d->broker, peer_id, name, object);
            st = DN_OK;
            if (reply) xpc_dictionary_set_uint64(reply, "removed", removed);
        }
    } else if (op && strcmp(op, "suspend") == 0) {
        bool susp = xpc_dictionary_get_bool(msg, "suspended");
        st = dn_broker_set_suspended(d->broker, peer_id, susp);
    } else if (op && strcmp(op, "post") == 0) {
        const char *name = xpc_dictionary_get_string(msg, "name");
        const char *object = xpc_dictionary_get_string(msg, "object");
        size_t ulen = 0u;
        const uint8_t *ubytes =
            (const uint8_t *)xpc_dictionary_get_data(msg, "userinfo", &ulen);
        uint32_t opts = (uint32_t)xpc_dictionary_get_uint64(msg, "options");
        uint32_t deliv = 0u, queued = 0u;
        st = dn_broker_post(d->broker, name, object, ubytes, ulen, opts,
                            &deliv, &queued);
        if (reply && st == DN_OK) {
            xpc_dictionary_set_uint64(reply, "delivered", deliv);
            xpc_dictionary_set_uint64(reply, "queued", queued);
        }
    }

    if (reply) {
        xpc_dictionary_set_int64(reply, "status", st);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
    }
}

int main(int argc, char **argv) {
    g_oslog = os_log_create("com.apple.distnoted", "broker");
    bool is_daemon = (argc > 1 && strcmp(argv[1], "daemon") == 0);
    const char *service = is_daemon ? DN_SERVICE_DAEMON : DN_SERVICE_AGENT;

    memset(&g_dn, 0, sizeof(g_dn));
    if (pthread_mutex_init(&g_dn.mu, NULL) != 0) return 1;
    g_dn.next_peer_id = 1u;

    dn_broker_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.deliver_cb = xpc_deliver_notification;
    cfg.deliver_ctx = &g_dn;
    g_dn.broker = dn_broker_create(&cfg);
    if (!g_dn.broker) return 1;

    dispatch_queue_t q = dispatch_queue_create("com.apple.distnoted.service",
                                               DISPATCH_QUEUE_CONCURRENT);
    xpc_connection_t listener = xpc_connection_create_mach_service(
        service, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "distnoted: failed to bind %s\n", service);
        DISTNOTED_LOG_ERROR("failed to bind Mach service %s", service);
        dn_broker_destroy(g_dn.broker);
        return 1;
    }

    void (^accept_handler)(xpc_object_t) = ^(xpc_object_t event) {
        if (xpc_get_type(event) != XPC_TYPE_CONNECTION) return;
        xpc_connection_t peer = (xpc_connection_t)event;
        uint64_t peer_id = register_peer(&g_dn, peer);
        if (peer_id == 0u) {
            DISTNOTED_LOG_ERROR("failed to register peer on %s", service);
            xpc_connection_cancel(peer);
            return;
        }
        DISTNOTED_LOG_INFO("client connected peer_id=%llu service=%s",
                           (unsigned long long)peer_id, service);
        xpc_connection_set_target_queue(peer, q);
        xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
            xpc_type_t t = xpc_get_type(msg);
            if (t == XPC_TYPE_DICTIONARY) {
                handle_message(&g_dn, peer, peer_id, msg);
            } else if (t == XPC_TYPE_ERROR) {
                unregister_peer(&g_dn, peer_id);
            }
        });
        xpc_connection_resume(peer);
    };

    xpc_connection_set_event_handler(listener, accept_handler);

    xpc_connection_t agent_listener = NULL;
    if (strcmp(service, DN_SERVICE_DAEMON) == 0) {
        agent_listener = xpc_connection_create_mach_service(
            DN_SERVICE_AGENT, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
        if (agent_listener) {
            xpc_connection_set_event_handler(agent_listener, accept_handler);
            xpc_connection_resume(agent_listener);
        }
    }

    signal(SIGTERM, SIG_IGN);
    dispatch_source_t term =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
                               dispatch_get_main_queue());
    dispatch_source_set_event_handler(term, ^{
        xpc_connection_cancel(listener);
        if (agent_listener) xpc_connection_cancel(agent_listener);
        dn_broker_destroy(g_dn.broker);
        exit(0);
    });
    dispatch_resume(term);

    xpc_connection_resume(listener);
    fprintf(stderr, "distnoted: listening on %s\n", service);
    {
        char ready_msg[256];
        snprintf(ready_msg, sizeof(ready_msg),
                 "distnoted listening service=%s", service);
        dn_emit_ready_oslog(ready_msg);
    }
    dispatch_main();
    return 0;
}
