/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * main.c -- EdenOS /System/Library/CoreServices/usernoted daemon.
 *
 * Services:
 *   - com.apple.usernoted.client   (XPC Mach service for UserNotifications & NSUserNotification)
 *   - com.apple.UNCUserNotification (raw Mach port for CoreFoundation CFUserNotification)
 *   - com.edenos.focus.dnd         (notifyd state key for Do Not Disturb / Focus)
 */

#include "store.h"
#include "usernoted_proto.h"

#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <notify.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <xpc/xpc.h>

static double now_epoch_sec(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
}

typedef struct {
    xpc_connection_t conn;
    char *bundle_id;
} un_peer_t;

typedef struct {
    un_store_t *store;
    pthread_mutex_t peers_mu;
    un_peer_t *peers;
    size_t peer_count;
    size_t peer_cap;
    pthread_mutex_t timer_mu;
    dispatch_source_t timer;
    bool timer_armed;
    uint64_t timer_wakeups;
    int dnd_notify_token;
    bool dnd_active;
} un_daemon_t;

static un_daemon_t g_un;

/* Re-arm the one-shot pending-promotion timer to the earliest pending fire_at,
 * or disarm it with DISPATCH_TIME_FOREVER when no pending rows exist.
 * Serialized by g_un.timer_mu so concurrent XPC handlers and timer fires
 * cannot race on stale fire_at values. */
static void rearm_pending_timer(void) {
    pthread_mutex_lock(&g_un.timer_mu);
    if (g_un.timer) {
        double next_fire_at = 0.0;
        bool has_next = un_store_next_fire_at(g_un.store, &next_fire_at);
        uint64_t delay_ns = un_timer_compute_delay_ns(has_next, next_fire_at, now_epoch_sec());
        if (delay_ns == UN_TIMER_DISARMED) {
            dispatch_source_set_timer(g_un.timer, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
            g_un.timer_armed = false;
        } else {
            uint64_t leeway_ns = (delay_ns > 20 * NSEC_PER_MSEC) ? (10 * NSEC_PER_MSEC) : 0;
            dispatch_source_set_timer(g_un.timer,
                                      dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ns),
                                      DISPATCH_TIME_FOREVER, leeway_ns);
            g_un.timer_armed = true;
        }
    }
    pthread_mutex_unlock(&g_un.timer_mu);
}

static void sync_dnd_notifyd(bool enabled) {
    if (g_un.dnd_notify_token >= 0) {
        notify_set_state(g_un.dnd_notify_token, enabled ? 1ULL : 0ULL);
        notify_post(USERNOTED_DND_NOTIFY_KEY);
    }
}

static void register_peer(xpc_connection_t conn, const char *bundle_id) {
    if (!conn)
        return;
    pthread_mutex_lock(&g_un.peers_mu);
    for (size_t i = 0; i < g_un.peer_count; i++) {
        if (g_un.peers[i].conn == conn) {
            if (bundle_id && *bundle_id) {
                free(g_un.peers[i].bundle_id);
                g_un.peers[i].bundle_id = strdup(bundle_id);
            }
            pthread_mutex_unlock(&g_un.peers_mu);
            return;
        }
    }
    if (g_un.peer_count == g_un.peer_cap) {
        size_t ncap = g_un.peer_cap ? g_un.peer_cap * 2 : 16;
        un_peer_t *np = (un_peer_t *)realloc(g_un.peers, ncap * sizeof(*np));
        if (!np) {
            pthread_mutex_unlock(&g_un.peers_mu);
            return;
        }
        g_un.peers = np;
        g_un.peer_cap = ncap;
    }
    xpc_retain(conn);
    g_un.peers[g_un.peer_count].conn = conn;
    g_un.peers[g_un.peer_count].bundle_id = strdup(bundle_id ? bundle_id : "");
    g_un.peer_count++;
    pthread_mutex_unlock(&g_un.peers_mu);
}

static void unregister_peer(xpc_connection_t conn) {
    if (!conn)
        return;
    xpc_connection_t rel = NULL;
    pthread_mutex_lock(&g_un.peers_mu);
    for (size_t i = 0; i < g_un.peer_count; i++) {
        if (g_un.peers[i].conn == conn) {
            rel = g_un.peers[i].conn;
            free(g_un.peers[i].bundle_id);
            g_un.peers[i] = g_un.peers[g_un.peer_count - 1];
            g_un.peer_count--;
            break;
        }
    }
    pthread_mutex_unlock(&g_un.peers_mu);
    if (rel)
        xpc_release(rel);
}

static void populate_action_event(xpc_object_t ev, const un_delivered_rec_t *rec,
                                  const char *action_id, const char *user_text) {
    xpc_dictionary_set_string(ev, "type", "action_response");
    xpc_dictionary_set_string(ev, "id", rec->id ? rec->id : "");
    xpc_dictionary_set_string(ev, "bundle_id", rec->bundle_id ? rec->bundle_id : "");
    xpc_dictionary_set_string(ev, "title", rec->title ? rec->title : "");
    xpc_dictionary_set_string(ev, "subtitle", rec->subtitle ? rec->subtitle : "");
    xpc_dictionary_set_string(ev, "body", rec->body ? rec->body : "");
    xpc_dictionary_set_string(ev, "category_id", rec->category_id ? rec->category_id : "");
    xpc_dictionary_set_string(ev, "thread_id", rec->thread_id ? rec->thread_id : "");
    xpc_dictionary_set_double(ev, "delivered_at", rec->delivered_at);
    xpc_dictionary_set_string(ev, "action_id", action_id ? action_id : "");
    if (user_text) {
        xpc_dictionary_set_string(ev, "user_text", user_text);
    }
}

static size_t push_action_response(const un_delivered_rec_t *rec, const char *action_id,
                                   const char *user_text, xpc_connection_t skip_peer) {
    xpc_object_t ev = xpc_dictionary_create(NULL, NULL, 0);
    populate_action_event(ev, rec, action_id, user_text);

    size_t sent = 0;
    pthread_mutex_lock(&g_un.peers_mu);
    for (size_t i = 0; i < g_un.peer_count; i++) {
        if (skip_peer && g_un.peers[i].conn == skip_peer)
            continue;
        if (!rec->bundle_id || !*rec->bundle_id ||
            (g_un.peers[i].bundle_id && strcmp(g_un.peers[i].bundle_id, rec->bundle_id) == 0)) {
            xpc_connection_send_message(g_un.peers[i].conn, ev);
            sent++;
        }
    }
    pthread_mutex_unlock(&g_un.peers_mu);
    xpc_release(ev);
    return sent;
}

static void handle_xpc_message(xpc_connection_t peer, xpc_object_t msg) {
    const char *op = xpc_dictionary_get_string(msg, "op");
    xpc_object_t reply = xpc_dictionary_create_reply(msg);
    if (!op) {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", false);
            xpc_dictionary_set_string(reply, "error", "missing op");
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
        }
        return;
    }

    if (strcmp(op, "ping") == 0) {
        if (reply) {
            pthread_mutex_lock(&g_un.timer_mu);
            bool armed = g_un.timer_armed;
            pthread_mutex_unlock(&g_un.timer_mu);
            uint64_t wakeups = __atomic_load_n(&g_un.timer_wakeups, __ATOMIC_RELAXED);
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_dictionary_set_int64(reply, "pid", (int64_t)getpid());
            xpc_dictionary_set_string(reply, "db", un_store_path(g_un.store));
            xpc_dictionary_set_bool(reply, "dnd", g_un.dnd_active);
            xpc_dictionary_set_uint64(reply, "timer_wakeups", wakeups);
            xpc_dictionary_set_bool(reply, "timer_armed", armed);
        }
    } else if (strcmp(op, "register_client") == 0) {
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        register_peer(peer, bid ? bid : "");
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
        }
    } else if (strcmp(op, "get_auth") == 0) {
        /* FREEDOM policy: always authorized without blocking prompts */
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_dictionary_set_int64(reply, "status", UN_AUTH_AUTHORIZED);
            xpc_dictionary_set_int64(reply, "alert", 2);
            xpc_dictionary_set_int64(reply, "sound", 2);
            xpc_dictionary_set_int64(reply, "badge", 2);
        }
    } else if (strcmp(op, "get_dnd") == 0) {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_dictionary_set_bool(reply, "dnd", g_un.dnd_active);
        }
    } else if (strcmp(op, "set_dnd") == 0) {
        bool enabled = xpc_dictionary_get_bool(msg, "enabled");
        g_un.dnd_active = enabled;
        bool ok = un_store_set_dnd(g_un.store, enabled);
        sync_dnd_notifyd(enabled);
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_dictionary_set_bool(reply, "dnd", g_un.dnd_active);
        }
    } else if (strcmp(op, "add_request") == 0) {
        const char *id = xpc_dictionary_get_string(msg, "id");
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        const char *title = xpc_dictionary_get_string(msg, "title");
        const char *subtitle = xpc_dictionary_get_string(msg, "subtitle");
        const char *body = xpc_dictionary_get_string(msg, "body");
        const char *cat = xpc_dictionary_get_string(msg, "category_id");
        const char *thread = xpc_dictionary_get_string(msg, "thread_id");
        const char *sound = xpc_dictionary_get_string(msg, "sound");
        int64_t badge = xpc_dictionary_get_int64(msg, "badge");
        int64_t trig_type = xpc_dictionary_get_int64(msg, "trigger_type");
        double fire_at = xpc_dictionary_get_double(msg, "fire_at");
        double interval = xpc_dictionary_get_double(msg, "interval");
        bool repeats = xpc_dictionary_get_bool(msg, "repeats");
        size_t ulen = 0;
        const uint8_t *ubytes = (const uint8_t *)xpc_dictionary_get_data(msg, "user_info", &ulen);

        double now = now_epoch_sec();
        char gen_id[64];
        if (!id || !*id) {
            snprintf(gen_id, sizeof(gen_id), "un-%lld-%u", (long long)(now * 1000.0),
                     (unsigned)arc4random());
            id = gen_id;
        }
        if (!bid || !*bid)
            bid = "com.edenos.unknown";

        bool deliver_now = (trig_type == UN_TRIGGER_IMMEDIATE || fire_at <= now);
        bool ok = false;
        if (deliver_now) {
            un_delivered_rec_t rec;
            memset(&rec, 0, sizeof(rec));
            rec.id = (char *)id;
            rec.bundle_id = (char *)bid;
            rec.thread_id = (char *)(thread ? thread : "");
            rec.category_id = (char *)(cat ? cat : "");
            rec.title = (char *)(title ? title : "");
            rec.subtitle = (char *)(subtitle ? subtitle : "");
            rec.body = (char *)(body ? body : "");
            rec.sound = (char *)(sound ? sound : "");
            rec.user_info = (uint8_t *)ubytes;
            rec.user_info_len = ulen;
            rec.badge = badge;
            rec.delivered_at = now;
            rec.dnd_suppressed = g_un.dnd_active ? 1 : 0;
            ok = un_store_insert_delivered(g_un.store, &rec);
        } else {
            un_pending_rec_t rec;
            memset(&rec, 0, sizeof(rec));
            rec.id = (char *)id;
            rec.bundle_id = (char *)bid;
            rec.thread_id = (char *)(thread ? thread : "");
            rec.category_id = (char *)(cat ? cat : "");
            rec.title = (char *)(title ? title : "");
            rec.subtitle = (char *)(subtitle ? subtitle : "");
            rec.body = (char *)(body ? body : "");
            rec.sound = (char *)(sound ? sound : "");
            rec.user_info = (uint8_t *)ubytes;
            rec.user_info_len = ulen;
            rec.badge = badge;
            rec.trigger_type = (int32_t)trig_type;
            rec.fire_at = fire_at;
            rec.interval_sec = interval;
            rec.repeats = repeats ? 1 : 0;
            ok = un_store_insert_pending(g_un.store, &rec);
            if (ok)
                rearm_pending_timer();
        }
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_dictionary_set_string(reply, "id", id);
            xpc_dictionary_set_bool(reply, "delivered", deliver_now);
            xpc_dictionary_set_bool(reply, "dnd_suppressed", deliver_now && g_un.dnd_active);
        }
    } else if (strcmp(op, "get_delivered") == 0) {
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        un_delivered_rec_t *recs = NULL;
        size_t count = 0;
        bool ok = un_store_get_delivered(g_un.store, bid, &recs, &count);
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_object_t arr = xpc_array_create(NULL, 0);
            for (size_t i = 0; i < count; i++) {
                xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
                xpc_dictionary_set_string(d, "id", recs[i].id);
                xpc_dictionary_set_string(d, "bundle_id", recs[i].bundle_id);
                xpc_dictionary_set_string(d, "thread_id", recs[i].thread_id);
                xpc_dictionary_set_string(d, "category_id", recs[i].category_id);
                xpc_dictionary_set_string(d, "title", recs[i].title);
                xpc_dictionary_set_string(d, "subtitle", recs[i].subtitle);
                xpc_dictionary_set_string(d, "body", recs[i].body);
                xpc_dictionary_set_string(d, "sound", recs[i].sound);
                xpc_dictionary_set_int64(d, "badge", recs[i].badge);
                xpc_dictionary_set_double(d, "delivered_at", recs[i].delivered_at);
                xpc_dictionary_set_bool(d, "dnd_suppressed", recs[i].dnd_suppressed != 0);
                if (recs[i].user_info && recs[i].user_info_len > 0) {
                    xpc_dictionary_set_data(d, "user_info", recs[i].user_info,
                                            recs[i].user_info_len);
                }
                xpc_array_append_value(arr, d);
                xpc_release(d);
            }
            xpc_dictionary_set_value(reply, "items", arr);
            xpc_release(arr);
        }
        un_delivered_list_free(recs, count);
    } else if (strcmp(op, "get_pending") == 0) {
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        un_pending_rec_t *recs = NULL;
        size_t count = 0;
        bool ok = un_store_get_pending(g_un.store, bid, &recs, &count);
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_object_t arr = xpc_array_create(NULL, 0);
            for (size_t i = 0; i < count; i++) {
                xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
                xpc_dictionary_set_string(d, "id", recs[i].id);
                xpc_dictionary_set_string(d, "bundle_id", recs[i].bundle_id);
                xpc_dictionary_set_string(d, "thread_id", recs[i].thread_id);
                xpc_dictionary_set_string(d, "category_id", recs[i].category_id);
                xpc_dictionary_set_string(d, "title", recs[i].title);
                xpc_dictionary_set_string(d, "subtitle", recs[i].subtitle);
                xpc_dictionary_set_string(d, "body", recs[i].body);
                xpc_dictionary_set_string(d, "sound", recs[i].sound);
                xpc_dictionary_set_int64(d, "badge", recs[i].badge);
                xpc_dictionary_set_int64(d, "trigger_type", recs[i].trigger_type);
                xpc_dictionary_set_double(d, "fire_at", recs[i].fire_at);
                xpc_dictionary_set_double(d, "interval", recs[i].interval_sec);
                xpc_dictionary_set_bool(d, "repeats", recs[i].repeats != 0);
                if (recs[i].user_info && recs[i].user_info_len > 0) {
                    xpc_dictionary_set_data(d, "user_info", recs[i].user_info,
                                            recs[i].user_info_len);
                }
                xpc_array_append_value(arr, d);
                xpc_release(d);
            }
            xpc_dictionary_set_value(reply, "items", arr);
            xpc_release(arr);
        }
        un_pending_list_free(recs, count);
    } else if (strcmp(op, "remove_delivered") == 0 || strcmp(op, "remove_pending") == 0) {
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        xpc_object_t ids_arr = xpc_dictionary_get_value(msg, "ids");
        const char **ids = NULL;
        size_t id_count = 0;
        if (ids_arr && xpc_get_type(ids_arr) == XPC_TYPE_ARRAY) {
            id_count = xpc_array_get_count(ids_arr);
            if (id_count > 0) {
                ids = (const char **)calloc(id_count, sizeof(const char *));
                for (size_t i = 0; i < id_count; i++) {
                    ids[i] = xpc_array_get_string(ids_arr, i);
                }
            }
        }
        bool is_delivered = (strcmp(op, "remove_delivered") == 0);
        bool ok = is_delivered ? un_store_remove_delivered(g_un.store, bid, ids, id_count)
                               : un_store_remove_pending(g_un.store, bid, ids, id_count);
        if (!is_delivered && ok)
            rearm_pending_timer();
        free(ids);
        if (reply)
            xpc_dictionary_set_bool(reply, "ok", ok);
    } else if (strcmp(op, "trigger_action") == 0) {
        const char *bid = xpc_dictionary_get_string(msg, "bundle_id");
        const char *id = xpc_dictionary_get_string(msg, "id");
        const char *action_id = xpc_dictionary_get_string(msg, "action_id");
        const char *user_text = xpc_dictionary_get_string(msg, "user_text");
        un_delivered_rec_t rec;
        size_t sent = 0;
        bool found = un_store_find_delivered(g_un.store, bid, id, &rec);
        if (found) {
            sent = push_action_response(&rec, action_id, user_text, peer);
            if (reply) {
                populate_action_event(reply, &rec, action_id, user_text);
            }
            un_delivered_free(&rec);
        }
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", found);
            xpc_dictionary_set_uint64(reply, "delivered_to", (uint64_t)sent);
        }
    } else {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", false);
            xpc_dictionary_set_string(reply, "error", "unknown op");
        }
    }

    if (reply) {
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
    }
}

/* Lightweight XML plist string extractor for CFUserNotification payloads */
static void extract_xml_string(const char *xml, const char *key, char *out, size_t out_sz) {
    out[0] = '\0';
    if (!xml || !key || out_sz == 0)
        return;
    char needle[128];
    snprintf(needle, sizeof(needle), "<key>%s</key>", key);
    const char *p = strstr(xml, needle);
    if (!p)
        return;
    p += strlen(needle);
    const char *s = strstr(p, "<string>");
    if (!s)
        return;
    s += 8;
    const char *e = strstr(s, "</string>");
    if (!e || e < s)
        return;
    size_t len = (size_t)(e - s);
    if (len >= out_sz)
        len = out_sz - 1;
    memcpy(out, s, len);
    out[len] = '\0';
}

/* Raw Mach server thread for com.apple.UNCUserNotification (CFUserNotification.c:109) */
static void *unc_mach_thread(void *arg) {
    mach_port_t unc_port = (mach_port_t)(uintptr_t)arg;
    const size_t buf_sz = 65536;
    uint8_t *buf = (uint8_t *)malloc(buf_sz);
    if (!buf)
        return NULL;

    for (;;) {
        mach_msg_header_t *hdr = (mach_msg_header_t *)buf;
        memset(hdr, 0, sizeof(*hdr));
        kern_return_t kr = mach_msg(hdr, MACH_RCV_MSG | MACH_RCV_LARGE, 0, (mach_msg_size_t)buf_sz,
                                    unc_port, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (kr == MACH_RCV_PORT_DIED || kr == MACH_RCV_INVALID_NAME)
                break;
            continue;
        }

        mach_port_t reply_port = hdr->msgh_remote_port;
        size_t payload_off = sizeof(mach_msg_base_t);
        size_t payload_len = (hdr->msgh_size > payload_off) ? (hdr->msgh_size - payload_off) : 0;

        char *xml = NULL;
        if (payload_len > 0) {
            xml = (char *)malloc(payload_len + 1);
            if (xml) {
                memcpy(xml, buf + payload_off, payload_len);
                xml[payload_len] = '\0';
            }
        }

        char header[256] = {0};
        char message[1024] = {0};
        char source[256] = {0};
        if (xml) {
            extract_xml_string(xml, "AlertHeader", header, sizeof(header));
            extract_xml_string(xml, "AlertMessage", message, sizeof(message));
            extract_xml_string(xml, "AlertSource", source, sizeof(source));
        }

        double now = now_epoch_sec();
        char id_buf[64];
        snprintf(id_buf, sizeof(id_buf), "cfun-%lld-%u", (long long)(now * 1000.0),
                 (unsigned)arc4random());

        un_delivered_rec_t rec;
        memset(&rec, 0, sizeof(rec));
        rec.id = id_buf;
        rec.bundle_id = source[0] ? source : (char *)"com.apple.CFUserNotification";
        rec.title = header[0] ? header : (char *)"System Alert";
        rec.body = message;
        rec.category_id = (char *)"CFUserNotification";
        rec.delivered_at = now;
        rec.dnd_suppressed = g_un.dnd_active ? 1 : 0;
        un_store_insert_delivered(g_un.store, &rec);
        free(xml);

        /* Reply immediately with default response (kCFUserNotificationDefaultResponse = 0)
         * so synchronous CFUserNotificationReceiveResponse / DisplayAlert callers never block. */
        if (reply_port != MACH_PORT_NULL) {
            mach_msg_base_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = reply_port;
            rep.header.msgh_local_port = MACH_PORT_NULL;
            rep.header.msgh_id = 0;
            rep.body.msgh_descriptor_count = 0;
            mach_msg(&rep.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0, MACH_PORT_NULL,
                     100, MACH_PORT_NULL);
        }
    }

    free(buf);
    return NULL;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    memset(&g_un, 0, sizeof(g_un));
    pthread_mutex_init(&g_un.peers_mu, NULL);
    pthread_mutex_init(&g_un.timer_mu, NULL);
    g_un.dnd_notify_token = -1;

    const char *db_path = getenv("EDEN_USERNOTED_DB");
    if (!db_path || !*db_path)
        db_path = USERNOTED_DEFAULT_DB_PATH;

    g_un.store = un_store_open(db_path);
    if (!g_un.store) {
        /* Fallback to /tmp if /var/db is not writable */
        g_un.store = un_store_open("/tmp/eden-usernoted.db");
    }
    if (!g_un.store) {
        fprintf(stderr, "usernoted: failed to open SQLite store\n");
        return 1;
    }

    g_un.dnd_active = un_store_get_dnd(g_un.store);
    if (notify_register_check(USERNOTED_DND_NOTIFY_KEY, &g_un.dnd_notify_token) ==
        NOTIFY_STATUS_OK) {
        sync_dnd_notifyd(g_un.dnd_active);
    }

    /* Check in for com.apple.UNCUserNotification (CFUserNotification raw Mach port) */
    mach_port_t unc_port = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_check_in(bootstrap_port, USERNOTED_UNC_SERVICE, &unc_port);
    if (kr == KERN_SUCCESS && unc_port != MACH_PORT_NULL) {
        pthread_t unc_th;
        if (pthread_create(&unc_th, NULL, unc_mach_thread, (void *)(uintptr_t)unc_port) == 0) {
            pthread_detach(unc_th);
        }
    } else {
        fprintf(stderr, "usernoted: warning: bootstrap_check_in(%s) kr=%d\n", USERNOTED_UNC_SERVICE,
                (int)kr);
    }

    dispatch_queue_t q =
        dispatch_queue_create("com.apple.usernoted.service", DISPATCH_QUEUE_CONCURRENT);
    xpc_connection_t listener = xpc_connection_create_mach_service(
        USERNOTED_XPC_SERVICE, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "usernoted: failed to bind %s\n", USERNOTED_XPC_SERVICE);
        un_store_close(g_un.store);
        return 1;
    }

    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t peer = (xpc_connection_t)event;
        xpc_connection_set_target_queue(peer, q);
        xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
            xpc_type_t t = xpc_get_type(msg);
            if (t == XPC_TYPE_DICTIONARY) {
                handle_xpc_message(peer, msg);
            } else if (t == XPC_TYPE_ERROR) {
                unregister_peer(peer);
            }
        });
        xpc_connection_resume(peer);
    });

    /* Demand-driven one-shot timer armed only to earliest pending fire_at
     * (disarmed with DISPATCH_TIME_FOREVER when no pending rows exist). */
    dispatch_queue_t timer_q =
        dispatch_queue_create("com.apple.usernoted.timer", DISPATCH_QUEUE_SERIAL);
    g_un.timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, timer_q);
    dispatch_source_set_event_handler(g_un.timer, ^{
        __atomic_fetch_add(&g_un.timer_wakeups, 1ULL, __ATOMIC_RELAXED);
        un_store_promote_due(g_un.store, now_epoch_sec(), g_un.dnd_active);
        rearm_pending_timer();
    });
    /* Arm once at startup for any persisted pending rows across daemon restart. */
    rearm_pending_timer();
    dispatch_resume(g_un.timer);

    signal(SIGTERM, SIG_IGN);
    dispatch_source_t term =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(term, ^{
        if (g_un.timer)
            dispatch_source_cancel(g_un.timer);
        xpc_connection_cancel(listener);
        un_store_close(g_un.store);
        exit(0);
    });
    dispatch_resume(term);

    xpc_connection_resume(listener);
    fprintf(stderr, "usernoted: listening on %s + %s (db=%s dnd=%d)\n", USERNOTED_XPC_SERVICE,
            USERNOTED_UNC_SERVICE, un_store_path(g_un.store), g_un.dnd_active ? 1 : 0);
    dispatch_main();
    return 0;
}
