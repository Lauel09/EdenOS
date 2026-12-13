/*
 * F16CFDistClient.c -- distributed CFNotificationCenter XPC client (lane F16).
 *
 * Talks the Eden distnoted wire contract (Docs/specs/distnoted.md,
 * CoreServices/distnoted/main.c) to com.apple.distributed_notifications@Uv3:
 * register/unregister/suspend/post requests, "deliver" events carrying
 * token, name, object (string) and bplist00-encoded userInfo.
 * Called from A8CFNotificationCenter.c for the distributed center only;
 * the local center stays in-process.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFNotificationCenter.h>
#include <CoreFoundation/CFPropertyList.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/task.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <xpc/xpc.h>

extern kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
extern kern_return_t bootstrap_look_up_per_user(mach_port_t bp, const char *service_name, unsigned int target_user, mach_port_t *sp);
extern xpc_endpoint_t xpc_endpoint_create_bs_from_port(mach_port_t port);

#ifndef F16_DN_SERVICE
#define F16_DN_SERVICE "com.apple.distributed_notifications@Uv3"
#endif
#define F16_DN_BUFSZ 2048

typedef struct {
    const void *observer;
    CFNotificationCallback callback;
    CFNotificationCenterRef center;
    CFStringRef name;       /* retained, may be NULL */
    CFStringRef object;     /* retained CFString or NULL */
    uint64_t local_id;
    uint64_t token;         /* 0 until daemon reply */
} f16_dn_observer_t;

static pthread_mutex_t f16_dn_lock = PTHREAD_MUTEX_INITIALIZER;
static f16_dn_observer_t *f16_dn_obs = NULL;
static size_t f16_dn_count = 0, f16_dn_cap = 0;
static uint64_t f16_dn_next_local = 1;
static xpc_connection_t f16_dn_conn = NULL;
static dispatch_queue_t f16_dn_queue = NULL;
static int f16_dn_conn_failed_logged = 0;

static int f16_dn_utf8(CFStringRef s, char *buf, size_t sz) {
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) return 0;
    return CFStringGetCString(s, buf, (CFIndex)sz, kCFStringEncodingUTF8) ? 1 : 0;
}

/* libxpc keeps the caller's string/data pointers instead of copying them
 * (xpc_string_create/xpc_data_create store val.str/val.ptr as given), and the
 * actual send runs later on the connection's send queue. Own a heap copy per
 * message and release it from the reply handler so the queued send never
 * reads freed or reused memory. */
static char *f16_dn_utf8_dup(CFStringRef s) {
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) return NULL;
    CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s),
                                                 kCFStringEncodingUTF8) + 1;
    char *b = malloc((size_t)n);
    if (!b) return NULL;
    if (!CFStringGetCString(s, b, n, kCFStringEncodingUTF8)) {
        free(b);
        return NULL;
    }
    return b;
}

static CFStringRef f16_dn_object_string(const void *object) {
    if (!object) return NULL;
    if (CFGetTypeID((CFTypeRef)object) == CFStringGetTypeID())
        return (CFStringRef)CFRetain((CFTypeRef)object);
    fprintf(stderr, "[EDEN-UNIMPL] CFNotificationCenter distributed: non-string object ignored\n");
    return NULL;
}

static void f16_dn_handle_event(xpc_object_t event) {
    if (xpc_get_type(event) == XPC_TYPE_ERROR) {
        pthread_mutex_lock(&f16_dn_lock);
        if (!f16_dn_conn_failed_logged) {
            f16_dn_conn_failed_logged = 1;
            const char *desc = xpc_dictionary_get_string(event, XPC_ERROR_KEY_DESCRIPTION);
            fprintf(stderr, "F16CFDistClient: distnoted connection error (%s)\n",
                    desc ? desc : "invalid");
        }
        pthread_mutex_unlock(&f16_dn_lock);
        return;
    }
    if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) return;
    const char *op = xpc_dictionary_get_string(event, "op");
    if (!op || strcmp(op, "deliver") != 0) return;

    uint64_t token = xpc_dictionary_get_uint64(event, "token");
    const char *name_c = xpc_dictionary_get_string(event, "name");
    const char *obj_c = xpc_dictionary_get_string(event, "object");
    size_t ulen = 0;
    const uint8_t *ubytes = (const uint8_t *)xpc_dictionary_get_data(event, "userinfo", &ulen);

    CFNotificationCallback cb = NULL;
    const void *observer = NULL;
    CFNotificationCenterRef center = NULL;
    CFStringRef reg_name = NULL, reg_obj = NULL;
    pthread_mutex_lock(&f16_dn_lock);
    for (size_t i = 0; i < f16_dn_count; i++) {
        if (f16_dn_obs[i].token == token && token != 0) {
            cb = f16_dn_obs[i].callback;
            observer = f16_dn_obs[i].observer;
            center = f16_dn_obs[i].center;
            reg_name = f16_dn_obs[i].name;
            reg_obj = f16_dn_obs[i].object;
            if (reg_name) CFRetain((CFTypeRef)reg_name);
            if (reg_obj) CFRetain((CFTypeRef)reg_obj);
            break;
        }
    }
    pthread_mutex_unlock(&f16_dn_lock);
    if (!cb) return;

    CFStringRef name = name_c ? CFStringCreateWithCString(kCFAllocatorDefault, name_c, kCFStringEncodingUTF8)
                              : (CFStringRef)CFRetain((CFTypeRef)reg_name);
    CFStringRef obj = obj_c ? CFStringCreateWithCString(kCFAllocatorDefault, obj_c, kCFStringEncodingUTF8)
                            : (reg_obj ? (CFStringRef)CFRetain((CFTypeRef)reg_obj) : NULL);
    CFDictionaryRef userInfo = NULL;
    if (ubytes && ulen > 0) {
        CFDataRef data = CFDataCreate(kCFAllocatorDefault, ubytes, (CFIndex)ulen);
        if (data) {
            userInfo = (CFDictionaryRef)CFPropertyListCreateWithData(kCFAllocatorDefault, data,
                                                                     kCFPropertyListImmutable, NULL, NULL);
            CFRelease(data);
        }
    }
    cb(center, (void *)observer, name, obj, userInfo);
    if (userInfo) CFRelease((CFTypeRef)userInfo);
    if (obj) CFRelease((CFTypeRef)obj);
    if (name) CFRelease((CFTypeRef)name);
    if (reg_obj) CFRelease((CFTypeRef)reg_obj);
    if (reg_name) CFRelease((CFTypeRef)reg_name);
}

static int f16_dn_ensure_conn(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        dispatch_queue_t q = dispatch_queue_create("com.eden.distnoted.client", DISPATCH_QUEUE_SERIAL);
        f16_dn_queue = q;
        /* The @Uv3 agent service lives in the per-user bootstrap context:
         * plain look_up from a root/system process returns UNKNOWN_SERVICE
         * (1102) while look_up_per_user succeeds (guest serial, F16 r3).
         * Resolve plain first (host behavior), then per-user, and connect
         * from the resolved port via endpoint (libxpc SPI, host-verified). */
        mach_port_t bp = MACH_PORT_NULL, svc = MACH_PORT_NULL;
        xpc_connection_t conn = NULL;
        if (task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp) == KERN_SUCCESS) {
            if (bootstrap_look_up(bp, F16_DN_SERVICE, &svc) != KERN_SUCCESS)
                svc = MACH_PORT_NULL;
            if (svc == MACH_PORT_NULL &&
                bootstrap_look_up_per_user(bp, F16_DN_SERVICE, getuid(), &svc) != KERN_SUCCESS)
                svc = MACH_PORT_NULL;
        }
        if (svc != MACH_PORT_NULL) {
            /* The resolved service port name is the connection's remote port:
             * deallocating it here would invalidate the destination in this
             * task (observed: Connection interrupted, daemon never accepts).
             * Ownership transfers to the connection; singleton-lifetime leak
             * of one send ref is intentional. */
            xpc_endpoint_t ep = xpc_endpoint_create_bs_from_port(svc);
            if (ep) {
                conn = xpc_connection_create_from_endpoint(ep);
                xpc_release(ep);
            }
        }
        if (!conn)
            conn = xpc_connection_create_mach_service(F16_DN_SERVICE, q, 0);
        f16_dn_conn = conn;
        if (f16_dn_conn) {
            xpc_connection_set_target_queue(f16_dn_conn, q);
            xpc_connection_set_event_handler(f16_dn_conn, ^(xpc_object_t event) {
                f16_dn_handle_event(event);
            });
            xpc_connection_resume(f16_dn_conn);
        }
    });
    return f16_dn_conn != NULL;
}

void F16CFDistAddObserver(CFNotificationCenterRef center, const void *observer,
                          CFNotificationCallback callback, CFStringRef name,
                          const void *object, CFIndex suspensionBehavior) {
    CFStringRef objStr = f16_dn_object_string(object);
    uint64_t local_id;
    pthread_mutex_lock(&f16_dn_lock);
    if (f16_dn_count == f16_dn_cap) {
        size_t ncap = f16_dn_cap ? f16_dn_cap * 2 : 8;
        f16_dn_observer_t *np = realloc(f16_dn_obs, ncap * sizeof(*np));
        if (!np) { pthread_mutex_unlock(&f16_dn_lock); if (objStr) CFRelease((CFTypeRef)objStr); return; }
        f16_dn_obs = np; f16_dn_cap = ncap;
    }
    local_id = f16_dn_next_local++;
    f16_dn_observer_t *e = &f16_dn_obs[f16_dn_count++];
    e->observer = observer; e->callback = callback; e->center = center;
    e->name = name ? (CFStringRef)CFRetain((CFTypeRef)name) : NULL;
    e->object = objStr;
    e->local_id = local_id; e->token = 0;
    pthread_mutex_unlock(&f16_dn_lock);

    if (!f16_dn_ensure_conn()) {
        fprintf(stderr, "F16CFDistClient: cannot connect to %s\n", F16_DN_SERVICE);
        return;
    }
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "register");
    const char *nbuf = f16_dn_utf8_dup(name);
    if (nbuf) xpc_dictionary_set_string(msg, "name", nbuf);
    const char *obuf = f16_dn_utf8_dup(objStr);
    if (obuf) xpc_dictionary_set_string(msg, "object", obuf);
    xpc_dictionary_set_uint64(msg, "suspension", (uint64_t)suspensionBehavior);
    dispatch_queue_t q = f16_dn_queue;
    xpc_connection_send_message_with_reply(f16_dn_conn, msg, q, ^(xpc_object_t reply) {
        if (xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
            const char *d = xpc_dictionary_get_string(reply, XPC_ERROR_KEY_DESCRIPTION);
            fprintf(stderr, "F16CFDistClient: register reply error %s\n", d ? d : "?");
            free((void *)nbuf); free((void *)obuf);
            return;
        }
        free((void *)nbuf); free((void *)obuf);
        if (xpc_dictionary_get_int64(reply, "status") != 0) return;
        uint64_t tok = xpc_dictionary_get_uint64(reply, "token");
        pthread_mutex_lock(&f16_dn_lock);
        for (size_t i = 0; i < f16_dn_count; i++)
            if (f16_dn_obs[i].local_id == local_id) f16_dn_obs[i].token = tok;
        pthread_mutex_unlock(&f16_dn_lock);
    });
    xpc_release(msg);
}

static int f16_dn_matches(const f16_dn_observer_t *e, const void *observer,
                          CFStringRef name, CFStringRef objStr, const void *raw_object) {
    if (e->observer != observer) return 0;
    if (name) {
        if (!e->name || !CFEqual(e->name, name)) return 0;
    }
    if (raw_object) {
        if (objStr) {
            if (!e->object || !CFEqual(e->object, objStr)) return 0;
        } else if (e->object != raw_object) return 0;
    }
    return 1;
}

static void f16_dn_remove_matching(const void *observer, CFStringRef name, const void *object) {
    CFStringRef objStr = (object && CFGetTypeID((CFTypeRef)object) == CFStringGetTypeID())
                             ? (CFStringRef)object : NULL;
    typedef struct { uint64_t token; char name[F16_DN_BUFSZ]; char object[F16_DN_BUFSZ]; int has_name, has_obj; } dead_t;
    dead_t *dead = NULL;
    size_t ndead = 0, cap = 0;
    pthread_mutex_lock(&f16_dn_lock);
    size_t out = 0;
    for (size_t i = 0; i < f16_dn_count; i++) {
        f16_dn_observer_t *e = &f16_dn_obs[i];
        if (observer && f16_dn_matches(e, observer, name, objStr, object)) {
            if (ndead == cap) { cap = cap ? cap * 2 : 8; dead = realloc(dead, cap * sizeof(*dead)); }
            memset(&dead[ndead], 0, sizeof(dead[ndead]));
            dead[ndead].token = e->token;
            dead[ndead].has_name = f16_dn_utf8(e->name, dead[ndead].name, sizeof(dead[ndead].name));
            dead[ndead].has_obj = f16_dn_utf8(e->object, dead[ndead].object, sizeof(dead[ndead].object));
            ndead++;
            if (e->name) CFRelease((CFTypeRef)e->name);
            if (e->object) CFRelease((CFTypeRef)e->object);
        } else {
            if (out != i) f16_dn_obs[out] = *e;
            out++;
        }
    }
    f16_dn_count = out;
    pthread_mutex_unlock(&f16_dn_lock);

    if (ndead && f16_dn_conn) {
        for (size_t i = 0; i < ndead; i++) {
            xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
            xpc_dictionary_set_string(msg, "op", "unregister");
            if (dead[i].token) xpc_dictionary_set_uint64(msg, "token", dead[i].token);
            else {
                if (dead[i].has_name) xpc_dictionary_set_string(msg, "name", dead[i].name);
                if (dead[i].has_obj) xpc_dictionary_set_string(msg, "object", dead[i].object);
            }
            xpc_connection_send_message(f16_dn_conn, msg);
            xpc_release(msg);
        }
    }
    free(dead);
}

void F16CFDistRemoveObserver(const void *observer, CFStringRef name, const void *object) {
    f16_dn_remove_matching(observer, name, object);
}

void F16CFDistRemoveEveryObserver(const void *observer) {
    f16_dn_remove_matching(observer, NULL, NULL);
}

void F16CFDistPost(CFStringRef name, const void *object, CFDictionaryRef userInfo, CFOptionFlags options) {
    if (!f16_dn_ensure_conn()) {
        fprintf(stderr, "F16CFDistClient: cannot connect to %s\n", F16_DN_SERVICE);
        return;
    }
    xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(msg, "op", "post");
    const char *nbuf = f16_dn_utf8_dup(name);
    if (nbuf) xpc_dictionary_set_string(msg, "name", nbuf);
    CFStringRef objStr = f16_dn_object_string(object);
    const char *obuf = f16_dn_utf8_dup(objStr);
    if (obuf) xpc_dictionary_set_string(msg, "object", obuf);
    if (objStr) CFRelease((CFTypeRef)objStr);
    CFDataRef data = NULL;
    if (userInfo) {
        data = CFPropertyListCreateData(kCFAllocatorDefault, userInfo,
                                        kCFPropertyListBinaryFormat_v1_0, 0, NULL);
        if (data) {
            xpc_dictionary_set_data(msg, "userinfo",
                                    CFDataGetBytePtr(data), (size_t)CFDataGetLength(data));
        }
    }
    xpc_dictionary_set_uint64(msg, "options", (uint64_t)options);
    dispatch_queue_t q = f16_dn_queue;
    xpc_connection_send_message_with_reply(f16_dn_conn, msg, q, ^(xpc_object_t reply) {
        if (xpc_get_type(reply) == XPC_TYPE_DICTIONARY) {
            int64_t st = xpc_dictionary_get_int64(reply, "status");
            if (st != 0)
                fprintf(stderr, "F16CFDistClient: post status=%lld\n", (long long)st);
        } else {
            const char *d = xpc_dictionary_get_string(reply, XPC_ERROR_KEY_DESCRIPTION);
            fprintf(stderr, "F16CFDistClient: post reply error %s\n", d ? d : "?");
        }
        free((void *)nbuf); free((void *)obuf);
        if (data) CFRelease(data);
    });
    xpc_release(msg);
}
