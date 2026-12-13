/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room /usr/libexec/pboard Mach/XPC daemon for EdenOS.
 * Service: com.apple.pasteboard.1
 */

#include "store.h"

#include <dispatch/dispatch.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xpc/xpc.h>

#define PBOARD_MACH_SERVICE "com.apple.pasteboard.1"

typedef struct {
    uint64_t peer_id;
    xpc_connection_t conn;
} pb_peer_entry_t;

typedef struct {
    pthread_mutex_t mu;
    uint64_t next_peer_id;
    pb_peer_entry_t *peers;
    size_t peer_count;
    size_t peer_cap;
    pb_store_t *store;
} pb_daemon_t;

static pb_daemon_t g_daemon;

static uint64_t daemon_register_peer(pb_daemon_t *d, xpc_connection_t conn) {
    pthread_mutex_lock(&d->mu);
    uint64_t pid = d->next_peer_id++;
    if (d->peer_count == d->peer_cap) {
        size_t ncap = d->peer_cap ? d->peer_cap * 2u : 16u;
        pb_peer_entry_t *np = (pb_peer_entry_t *)realloc(d->peers, ncap * sizeof(*np));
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

static void daemon_unregister_peer(pb_daemon_t *d, uint64_t peer_id) {
    xpc_connection_t to_release = NULL;
    pthread_mutex_lock(&d->mu);
    for (size_t i = 0; i < d->peer_count; i++) {
        if (d->peers[i].peer_id == peer_id) {
            to_release = d->peers[i].conn;
            if (i + 1u < d->peer_count) {
                d->peers[i] = d->peers[d->peer_count - 1u];
            }
            d->peer_count--;
            break;
        }
    }
    pthread_mutex_unlock(&d->mu);

    pb_store_peer_disconnected(d->store, peer_id);
    if (to_release) {
        xpc_release(to_release);
    }
}

static xpc_connection_t daemon_retain_peer_conn(pb_daemon_t *d, uint64_t peer_id) {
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

/*
 * Bidirectional XPC promise resolver: asks the owning peer to materialize a
 * promised flavor synchronously over its XPC connection.
 */
static pb_status_t xpc_promise_resolver(const char *pb_name, uint64_t item_id,
                                        const char *uti, uint64_t owner_peer_id,
                                        uint8_t **out_data, size_t *out_len,
                                        void *ctx) {
    pb_daemon_t *d = (pb_daemon_t *)ctx;
    xpc_connection_t owner_conn = daemon_retain_peer_conn(d, owner_peer_id);
    if (!owner_conn) {
        return PB_ERR_PROMISE_FAILED;
    }

    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "promise_request");
    xpc_dictionary_set_string(req, "name", pb_name);
    xpc_dictionary_set_uint64(req, "item_id", item_id);
    xpc_dictionary_set_string(req, "uti", uti);

    xpc_object_t reply = xpc_connection_send_message_with_reply_sync(owner_conn, req);
    xpc_release(req);
    xpc_release(owner_conn);

    if (!reply || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
        if (reply) xpc_release(reply);
        return PB_ERR_PROMISE_FAILED;
    }

    int64_t st = xpc_dictionary_get_int64(reply, "status");
    size_t dlen = 0u;
    const void *bytes = xpc_dictionary_get_data(reply, "data", &dlen);
    if (st != PB_OK || (!bytes && dlen > 0u)) {
        xpc_release(reply);
        return PB_ERR_PROMISE_FAILED;
    }

    uint8_t *copy = (uint8_t *)malloc(dlen ? dlen : 1u);
    if (!copy) {
        xpc_release(reply);
        return PB_ERR_NO_MEM;
    }
    if (dlen > 0u) {
        memcpy(copy, bytes, dlen);
    }
    xpc_release(reply);
    *out_data = copy;
    *out_len = dlen;
    return PB_OK;
}

static void handle_peer_message(pb_daemon_t *d, xpc_connection_t peer,
                                uint64_t peer_id, xpc_object_t msg) {
    xpc_object_t reply = xpc_dictionary_create_reply(msg);
    if (!reply) return;

    const char *op = xpc_dictionary_get_string(msg, "op");
    if (!op) {
        xpc_dictionary_set_int64(reply, "status", PB_ERR_INVALID_ARG);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }

    const char *name = xpc_dictionary_get_string(msg, "name");
    pb_status_t st = PB_ERR_INVALID_ARG;

    if (strcmp(op, "open") == 0) {
        char out_name[128];
        uint64_t gen = 0u;
        st = pb_store_open(d->store, name, peer_id, out_name, sizeof(out_name), &gen);
        if (st == PB_OK) {
            xpc_dictionary_set_string(reply, "name", out_name);
            xpc_dictionary_set_uint64(reply, "change_count", gen);
        }
    } else if (strcmp(op, "release_unique") == 0) {
        st = pb_store_release_unique(d->store, name, peer_id);
    } else if (strcmp(op, "sync") == 0) {
        uint64_t known = xpc_dictionary_get_uint64(msg, "known_gen");
        uint64_t gen = 0u;
        uint32_t sflags = 0u;
        st = pb_store_sync(d->store, name, peer_id, known, &gen, &sflags);
        if (st == PB_OK) {
            xpc_dictionary_set_uint64(reply, "change_count", gen);
            xpc_dictionary_set_uint64(reply, "sync_flags", sflags);
        }
    } else if (strcmp(op, "clear") == 0) {
        uint64_t gen = 0u;
        st = pb_store_clear(d->store, name, peer_id, &gen);
        if (st == PB_OK) {
            xpc_dictionary_set_uint64(reply, "change_count", gen);
        }
    } else if (strcmp(op, "put_flavor") == 0) {
        uint64_t item_id = xpc_dictionary_get_uint64(msg, "item_id");
        const char *uti = xpc_dictionary_get_string(msg, "uti");
        uint32_t flags = (uint32_t)xpc_dictionary_get_uint64(msg, "flags");
        size_t dlen = 0u;
        const uint8_t *bytes = (const uint8_t *)xpc_dictionary_get_data(msg, "data", &dlen);
        st = pb_store_put_flavor(d->store, name, peer_id, item_id, uti, bytes, dlen, flags);
    } else if (strcmp(op, "get_item_count") == 0) {
        uint32_t count = 0u;
        st = pb_store_get_item_count(d->store, name, &count);
        if (st == PB_OK) {
            xpc_dictionary_set_uint64(reply, "count", count);
        }
    } else if (strcmp(op, "get_item_id") == 0) {
        uint32_t idx = (uint32_t)xpc_dictionary_get_uint64(msg, "index");
        uint64_t item_id = 0u;
        st = pb_store_get_item_id(d->store, name, idx, &item_id);
        if (st == PB_OK) {
            xpc_dictionary_set_uint64(reply, "item_id", item_id);
        }
    } else if (strcmp(op, "copy_flavors") == 0) {
        uint64_t item_id = xpc_dictionary_get_uint64(msg, "item_id");
        char **utis = NULL;
        uint32_t count = 0u;
        st = pb_store_copy_flavors(d->store, name, peer_id, item_id, &utis, &count);
        if (st == PB_OK) {
            xpc_object_t arr = xpc_array_create(NULL, 0);
            for (uint32_t i = 0; i < count; i++) {
                xpc_array_set_string(arr, XPC_ARRAY_APPEND, utis[i]);
            }
            xpc_dictionary_set_value(reply, "flavors", arr);
            xpc_release(arr);
            pb_store_free_string_list(utis, count);
        }
    } else if (strcmp(op, "get_flavor_flags") == 0) {
        uint64_t item_id = xpc_dictionary_get_uint64(msg, "item_id");
        const char *uti = xpc_dictionary_get_string(msg, "uti");
        uint32_t flags = 0u;
        st = pb_store_get_flavor_flags(d->store, name, peer_id, item_id, uti, &flags);
        if (st == PB_OK) {
            xpc_dictionary_set_uint64(reply, "flags", flags);
        }
    } else if (strcmp(op, "get_flavor_data") == 0) {
        uint64_t item_id = xpc_dictionary_get_uint64(msg, "item_id");
        const char *uti = xpc_dictionary_get_string(msg, "uti");
        uint8_t *data = NULL;
        size_t dlen = 0u;
        uint32_t flags = 0u;
        st = pb_store_get_flavor_data(d->store, name, peer_id, item_id, uti,
                                      &data, &dlen, &flags);
        if (st == PB_OK) {
            xpc_dictionary_set_data(reply, "data", data ? data : (const uint8_t *)"", dlen);
            xpc_dictionary_set_uint64(reply, "flags", flags);
            free(data);
        }
    }

    xpc_dictionary_set_int64(reply, "status", st);
    xpc_connection_send_message(peer, reply);
    xpc_release(reply);
}

int main(void) {
    memset(&g_daemon, 0, sizeof(g_daemon));
    if (pthread_mutex_init(&g_daemon.mu, NULL) != 0) {
        return 1;
    }
    g_daemon.next_peer_id = 1u;

    pb_store_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.promise_resolver = xpc_promise_resolver;
    cfg.promise_ctx = &g_daemon;
    g_daemon.store = pb_store_create(&cfg);
    if (!g_daemon.store) {
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("com.apple.pboard.service",
                                               DISPATCH_QUEUE_CONCURRENT);
    xpc_connection_t listener = xpc_connection_create_mach_service(
        PBOARD_MACH_SERVICE, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "pboard: failed to bind Mach service %s\n",
                PBOARD_MACH_SERVICE);
        pb_store_destroy(g_daemon.store);
        return 1;
    }

    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) != XPC_TYPE_CONNECTION) {
            return;
        }
        xpc_connection_t peer = (xpc_connection_t)event;
        uint64_t peer_id = daemon_register_peer(&g_daemon, peer);
        if (peer_id == 0u) {
            xpc_connection_cancel(peer);
            return;
        }
        xpc_connection_set_target_queue(peer, q);
        xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
            xpc_type_t t = xpc_get_type(msg);
            if (t == XPC_TYPE_DICTIONARY) {
                handle_peer_message(&g_daemon, peer, peer_id, msg);
            } else if (t == XPC_TYPE_ERROR) {
                daemon_unregister_peer(&g_daemon, peer_id);
            }
        });
        xpc_connection_resume(peer);
    });

    signal(SIGTERM, SIG_IGN);
    dispatch_source_t term_src =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
                               dispatch_get_main_queue());
    dispatch_source_set_event_handler(term_src, ^{
        xpc_connection_cancel(listener);
        pb_store_destroy(g_daemon.store);
        exit(0);
    });
    dispatch_resume(term_src);

    xpc_connection_resume(listener);
    dispatch_main();
    return 0;
}
