/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * /usr/sbin/cfprefsd — EdenOS clean-room Darwin preferences daemon & agent.
 * Registers com.apple.cfprefsd.daemon (daemon mode) or
 * com.apple.cfprefsd.agent (agent mode) via XPC Mach services.
 */

#include "bplist.h"
#include "cfp_auth.h"
#include "store.h"

#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach/message.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <xpc/xpc.h>

extern void xpc_dictionary_get_audit_token(xpc_object_t dict, audit_token_t *token);
extern void xpc_connection_get_audit_token(xpc_connection_t conn, audit_token_t *token);

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define CFPREFSD_LOG(fmt, ...) _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define CFPREFSD_LOG_INFO(fmt, ...) _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define CFPREFSD_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

static void *ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            CFPREFSD_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    CFPREFSD_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        CFPREFSD_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        CFPREFSD_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        CFPREFSD_LOG("%s", copy);
        free(copy);
    }
}

static cfprefs_store_t g_store;
static bool g_daemon_mode = false;

static void detect_host_uuid(char *buf, size_t sz) {
    size_t len = sz;
    if (sysctlbyname("kern.uuid", buf, &len, NULL, 0) == 0 && len > 1 && buf[0] != '\0') {
        buf[sz - 1] = '\0';
        return;
    }
    /* Portable fallback if kern.uuid is absent during early bring-up */
    snprintf(buf, sz, "00000000-0000-0000-0000-000000000000");
}

/* Extract caller effective UID/GID strictly from the kernel-populated XPC
 * audit token (never from fields in the client message).
 * Darwin audit_token_t layout: val[1]=euid, val[2]=egid, val[5]=pid. */
static bool cfprefsd_caller_creds(xpc_connection_t peer, xpc_object_t req, uid_t *out_uid,
                                  gid_t *out_gid) {
    audit_token_t tok;
    memset(&tok, 0xFF, sizeof(tok));
    xpc_dictionary_get_audit_token(req, &tok);
    if (tok.val[1] == 0xFFFFFFFFu || tok.val[5] == 0u || tok.val[5] == 0xFFFFFFFFu) {
        memset(&tok, 0xFF, sizeof(tok));
        xpc_connection_get_audit_token(peer, &tok);
    }
    if (tok.val[1] == 0xFFFFFFFFu || tok.val[5] == 0u || tok.val[5] == 0xFFFFFFFFu) {
        return false;
    }
    if (out_uid)
        *out_uid = (uid_t)tok.val[1];
    if (out_gid)
        *out_gid = (gid_t)tok.val[2];
    return true;
}

static void handle_message(xpc_connection_t peer, xpc_object_t req) {
    if (xpc_get_type(req) != XPC_TYPE_DICTIONARY)
        return;

    xpc_object_t reply = xpc_dictionary_create_reply(req);
    if (!reply)
        return;

    int64_t op = xpc_dictionary_get_int64(req, "CFPreferencesOperation");
    const char *domain = xpc_dictionary_get_string(req, "CFPreferencesDomain");
    bool any_user = xpc_dictionary_get_bool(req, "CFPreferencesAnyUser");
    bool cur_host = xpc_dictionary_get_bool(req, "CFPreferencesCurrentHost");
    cfprefs_user_scope_t u_scope = any_user ? CFPREFS_USER_ANY : CFPREFS_USER_CURRENT;
    cfprefs_host_scope_t h_scope = cur_host ? CFPREFS_HOST_CURRENT : CFPREFS_HOST_ANY;

    cfprefs_env_t saved_env = g_store.env;
    bool need_creds = (u_scope == CFPREFS_USER_CURRENT || op == CFPREFS_OP_APP_VALUE ||
                       (u_scope == CFPREFS_USER_ANY && op == CFPREFS_OP_SET));
    uid_t caller_uid = 0;
    gid_t caller_gid = 0;
    if (need_creds && !cfprefsd_caller_creds(peer, req, &caller_uid, &caller_gid)) {
        CFPREFSD_LOG_ERROR("missing caller audit token for op=%lld", (long long)op);
        xpc_dictionary_set_int64(reply, "CFPreferencesError", -EPERM);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
    if (u_scope == CFPREFS_USER_ANY && op == CFPREFS_OP_SET &&
        !cfprefsd_request_allowed(op, true, caller_uid, caller_gid)) {
        CFPREFSD_LOG_ERROR("denied any-user write uid=%u op=%lld", (unsigned)caller_uid,
                           (long long)op);
        xpc_dictionary_set_int64(reply, "CFPreferencesError", -EPERM);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
    if (u_scope == CFPREFS_USER_CURRENT || op == CFPREFS_OP_APP_VALUE) {
        struct passwd *pw = getpwuid(caller_uid);
        if (!pw || !pw->pw_dir || pw->pw_dir[0] != '/') {
            CFPREFSD_LOG_ERROR("unknown caller uid=%u for op=%lld", (unsigned)caller_uid,
                               (long long)op);
            xpc_dictionary_set_int64(reply, "CFPreferencesError", -ENOENT);
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
            return;
        }
        g_store.env.home_dir = pw->pw_dir;
        g_store.env.username = (pw->pw_name && pw->pw_name[0]) ? pw->pw_name : saved_env.username;
        g_store.env.has_owner = true;
        g_store.env.owner_uid = caller_uid;
        g_store.env.owner_gid = pw->pw_gid;
    } else {
        g_store.env.has_owner = false;
    }

    switch (op) {
    case CFPREFS_OP_GET: {
        bp_node_t *dict = NULL;
        uint32_t slot = 0, gen = 0;
        int rc = cfprefs_store_get_domain(&g_store, domain, u_scope, h_scope, &dict, &slot, &gen);
        if (rc == 0) {
            uint8_t *buf = NULL;
            size_t len = 0;
            rc = bp_encode(dict, &buf, &len);
            bp_free(dict);
            if (rc == 0) {
                xpc_dictionary_set_data(reply, "CFPreferencesPayload", buf, len);
                xpc_dictionary_set_uint64(reply, "CFPreferencesShmemIndex", slot);
                xpc_dictionary_set_uint64(reply, "CFPreferencesGeneration", gen);
                free(buf);
            }
        }
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    case CFPREFS_OP_SET: {
        size_t plen = 0;
        const void *pdata = xpc_dictionary_get_data(req, "CFPreferencesPayload", &plen);
        bp_node_t *updates = NULL;
        int rc = 0;
        if (pdata && plen > 0) {
            rc = bp_decode((const uint8_t *)pdata, plen, &updates);
        }
        const char **del_keys = NULL;
        size_t del_count = 0;
        xpc_object_t del_arr = xpc_dictionary_get_value(req, "CFPreferencesDeleteKeys");
        if (rc == 0 && del_arr && xpc_get_type(del_arr) == XPC_TYPE_ARRAY) {
            del_count = xpc_array_get_count(del_arr);
            if (del_count > 0) {
                del_keys = calloc(del_count, sizeof(const char *));
                if (!del_keys) {
                    rc = -ENOMEM;
                } else {
                    for (size_t i = 0; i < del_count; i++) {
                        del_keys[i] = xpc_array_get_string(del_arr, i);
                    }
                }
            }
        }
        uint32_t slot = 0, gen = 0;
        if (rc == 0) {
            rc = cfprefs_store_apply_delta(&g_store, domain, u_scope, h_scope, updates, del_keys,
                                           del_count, &slot, &gen);
        }
        free(del_keys);
        bp_free(updates);
        if (rc == 0) {
            xpc_dictionary_set_uint64(reply, "CFPreferencesShmemIndex", slot);
            xpc_dictionary_set_uint64(reply, "CFPreferencesGeneration", gen);
        }
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    case CFPREFS_OP_SYNC: {
        uint32_t gen = 0;
        int rc = cfprefs_store_sync(&g_store, domain, u_scope, h_scope, &gen);
        if (rc == 0) {
            xpc_dictionary_set_uint64(reply, "CFPreferencesGeneration", gen);
        }
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    case CFPREFS_OP_COPY_KEY_LIST: {
        bp_node_t *dict = NULL;
        uint32_t slot = 0, gen = 0;
        int rc = cfprefs_store_get_domain(&g_store, domain, u_scope, h_scope, &dict, &slot, &gen);
        if (rc == 0 && dict && dict->type == BP_DICT) {
            xpc_object_t keys = xpc_array_create(NULL, 0);
            for (size_t i = 0; i < dict->u.dict.count; i++) {
                const bp_node_t *k = dict->u.dict.entries[i].key;
                if (k && k->type == BP_STRING) {
                    xpc_array_set_string(keys, XPC_ARRAY_APPEND, k->u.str.utf8);
                }
            }
            xpc_dictionary_set_value(reply, "CFPreferencesKeyList", keys);
            xpc_release(keys);
        }
        bp_free(dict);
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    case CFPREFS_OP_APP_VALUE: {
        const char *key = xpc_dictionary_get_string(req, "CFPreferencesKey");
        bp_node_t *val = NULL;
        int tier = -1;
        int rc = cfprefs_store_copy_app_value(&g_store, domain, key, &val, &tier);
        if (rc == 0 && val) {
            uint8_t *buf = NULL;
            size_t len = 0;
            rc = bp_encode(val, &buf, &len);
            bp_free(val);
            if (rc == 0) {
                xpc_dictionary_set_data(reply, "CFPreferencesPayload", buf, len);
                xpc_dictionary_set_int64(reply, "CFPreferencesTier", tier);
                free(buf);
            }
        }
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    case CFPREFS_OP_SHMEM_INFO: {
        bp_node_t *dict = NULL;
        uint32_t slot = 0, gen = 0;
        int rc = cfprefs_store_get_domain(&g_store, domain, u_scope, h_scope, &dict, &slot, &gen);
        bp_free(dict);
        if (rc == 0) {
            xpc_dictionary_set_string(reply, "CFPreferencesShmemPath", g_store.shmem.path);
            xpc_dictionary_set_uint64(reply, "CFPreferencesShmemIndex", slot);
            xpc_dictionary_set_uint64(reply, "CFPreferencesGeneration", gen);
        }
        xpc_dictionary_set_int64(reply, "CFPreferencesError", rc);
        break;
    }

    default:
        fprintf(stderr, "[EDEN-UNIMPL] cfprefsd pid=%d op=%lld\n", (int)getpid(), (long long)op);
        CFPREFSD_LOG_ERROR("unsupported op=%lld", (long long)op);
        xpc_dictionary_set_int64(reply, "CFPreferencesError", -ENOTSUP);
        break;
    }

    g_store.env = saved_env;
    xpc_connection_send_message(peer, reply);
    xpc_release(reply);
}

int main(int argc, char **argv) {
    g_oslog = os_log_create("com.apple.cfprefsd", "daemon");
    const char *mode = "agent";
    const char *root_prefix = "";
    const char *shmem_override = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "daemon") == 0 || strcmp(argv[i], "agent") == 0) {
            mode = argv[i];
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root_prefix = argv[++i];
        } else if (strcmp(argv[i], "--shmem") == 0 && i + 1 < argc) {
            shmem_override = argv[++i];
        }
    }

    g_daemon_mode = (strcmp(mode, "daemon") == 0);
    const char *service_name =
        g_daemon_mode ? "com.apple.cfprefsd.daemon" : "com.apple.cfprefsd.agent";

    struct passwd *pw = getpwuid(getuid());
    const char *home = getenv("HOME");
    if ((!home || !home[0]) && pw)
        home = pw->pw_dir;
    const char *username = (pw && pw->pw_name) ? pw->pw_name : "root";

    char host_uuid[64];
    detect_host_uuid(host_uuid, sizeof(host_uuid));

    cfprefs_env_t env = {
        .root_prefix = root_prefix,
        .home_dir = home ? home : "/var/root",
        .username = username,
        .host_uuid = host_uuid,
        .container_id = NULL,
    };

    char shmem_path[512];
    if (shmem_override) {
        snprintf(shmem_path, sizeof(shmem_path), "%s", shmem_override);
    } else if (g_daemon_mode) {
        snprintf(shmem_path, sizeof(shmem_path), "%s/var/run/cfprefsd.daemon.shmem", root_prefix);
    } else {
        snprintf(shmem_path, sizeof(shmem_path), "%s/tmp/cfprefsd.%u.shmem", root_prefix,
                 (unsigned)getuid());
    }

    int rc = cfprefs_store_init(&g_store, &env, shmem_path);
    if (rc != 0 && !shmem_override && g_daemon_mode) {
        snprintf(shmem_path, sizeof(shmem_path), "%s/tmp/cfprefsd.daemon.shmem", root_prefix);
        rc = cfprefs_store_init(&g_store, &env, shmem_path);
    }
    if (rc != 0) {
        fprintf(stderr, "cfprefsd: store init failed (%s): %s\n", shmem_path, strerror(-rc));
        CFPREFSD_LOG_ERROR("store init failed path=%s err=%s", shmem_path, strerror(-rc));
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("com.apple.cfprefsd.main", DISPATCH_QUEUE_SERIAL);
    void (^accept_handler)(xpc_object_t) = ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_CONNECTION) {
            xpc_connection_t peer = (xpc_connection_t)event;
            CFPREFSD_LOG_INFO("client connected service=%s", service_name);
            xpc_connection_set_target_queue(peer, q);
            xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
                xpc_type_t mt = xpc_get_type(msg);
                if (mt == XPC_TYPE_DICTIONARY) {
                    handle_message(peer, msg);
                } else if (mt == XPC_TYPE_ERROR) {
                    CFPREFSD_LOG_INFO("client disconnected service=%s", service_name);
                }
            });
            xpc_connection_resume(peer);
        }
    };

    xpc_connection_t listener =
        xpc_connection_create_mach_service(service_name, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "cfprefsd: failed to create Mach service %s\n", service_name);
        CFPREFSD_LOG_ERROR("failed to create Mach service %s", service_name);
        cfprefs_store_destroy(&g_store);
        return 1;
    }
    xpc_connection_set_event_handler(listener, accept_handler);

    xpc_connection_t agent_listener = NULL;
    if (g_daemon_mode) {
        agent_listener = xpc_connection_create_mach_service("com.apple.cfprefsd.agent", q,
                                                            XPC_CONNECTION_MACH_SERVICE_LISTENER);
        if (agent_listener) {
            xpc_connection_set_event_handler(agent_listener, accept_handler);
            xpc_connection_resume(agent_listener);
        }
    }

    signal(SIGPIPE, SIG_IGN);
    xpc_connection_resume(listener);
    fprintf(stderr, "cfprefsd: listening on %s\n", service_name);
    {
        char ready_msg[256];
        snprintf(ready_msg, sizeof(ready_msg), "cfprefsd listening service=%s mode=%s shmem=%s",
                 service_name, g_daemon_mode ? "daemon" : "agent", shmem_path);
        emit_ready_oslog(ready_msg);
    }
    dispatch_main();
    return 0;
}
