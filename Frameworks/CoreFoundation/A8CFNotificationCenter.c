/*
 * A8CFNotificationCenter.c -- CFNotificationCenter for ravynOS / EdenOS.
 *
 * Clean-room implementation from the public CFNotificationCenter.h
 * interface and host-observed behaviour.
 * - Local center: delivers synchronously on the posting thread; an
 *   observer matches when its name is NULL or equal and its object is NULL
 *   or pointer-identical; callbacks run with the registry unlocked.
 * - Distributed center: delegates to F16CFDistClient.c (distnoted XPC,
 *   lane F16).
 * - Darwin notify center: backed by notifyd via libsystem_notify
 *   (notify_register_dispatch / notify_post / notify_cancel), delivering
 *   callbacks asynchronously on the main CFRunLoop in kCFRunLoopCommonModes
 *   with object=NULL and userInfo=NULL.
 */

#include "CFInternal.h"
#include <CoreFoundation/CFNotificationCenter.h>
#include <CoreFoundation/CFRunLoop.h>
#include <dispatch/dispatch.h>
#include <notify.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t id;
    const void *observer;
    CFNotificationCallback callback;
    CFStringRef name;
    const void *object;
    CFNotificationSuspensionBehavior suspension;
} __CFNCObserver;

struct __CFNotificationCenter {
    CFRuntimeBase base;
    CFLock_t lock;
    __CFNCObserver *observers;
    CFIndex count;
    CFIndex capacity;
    uint64_t next_id;
    Boolean darwin;
    Boolean distributed;
};

/* Lane F16: distributed center delegates to the distnoted XPC client. */
extern void F16CFDistAddObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationCallback callback, CFStringRef name, const void *object,
    CFIndex suspensionBehavior);
extern void F16CFDistRemoveObserver(const void *observer, CFStringRef name, const void *object);
extern void F16CFDistRemoveEveryObserver(const void *observer);
extern void F16CFDistPost(CFStringRef name, const void *object, CFDictionaryRef userInfo,
    CFOptionFlags options);

/* -------------------------------------------------------------------------
 * Darwin Notify Center (backed by notifyd + main CFRunLoop source)
 * ------------------------------------------------------------------------- */

typedef struct {
    uint64_t id;
    const void *observer;
    CFNotificationCallback callback;
    CFStringRef name; /* retained, non-NULL */
} __CFDarwinObserver;

typedef struct {
    CFStringRef name; /* retained, non-NULL */
    int token;        /* NOTIFY_TOKEN_INVALID until registered */
    CFIndex refcount; /* number of active observers on this name */
} __CFDarwinTopic;

typedef struct {
    uint64_t id;
    const void *observer;
    CFNotificationCallback callback;
} __CFDarwinSnapshot;

static pthread_mutex_t g_darwin_lock = PTHREAD_MUTEX_INITIALIZER;
static dispatch_queue_t g_darwin_queue = NULL;
static CFRunLoopSourceRef g_darwin_source = NULL;
static __CFDarwinObserver *g_darwin_obs = NULL;
static CFIndex g_darwin_obs_count = 0;
static CFIndex g_darwin_obs_cap = 0;
static uint64_t g_darwin_next_id = 1;
static __CFDarwinTopic *g_darwin_topics = NULL;
static CFIndex g_darwin_topic_count = 0;
static CFIndex g_darwin_topic_cap = 0;
static CFStringRef *g_darwin_pending = NULL;
static CFIndex g_darwin_pending_count = 0;
static CFIndex g_darwin_pending_cap = 0;

static char *__CFDarwinCopyUTF8(CFStringRef str) {
    if (!str) return NULL;
    CFIndex max_len = CFStringGetMaximumSizeForEncoding(
        CFStringGetLength(str), kCFStringEncodingUTF8) + 1;
    if (max_len <= 0) return NULL;
    char *buf = (char *)malloc((size_t)max_len);
    if (!buf) return NULL;
    if (!CFStringGetCString(str, buf, max_len, kCFStringEncodingUTF8)) {
        free(buf);
        return NULL;
    }
    return buf;
}

static Boolean __CFDarwinObserverAliveLocked(uint64_t obs_id) {
    for (CFIndex i = 0; i < g_darwin_obs_count; i++) {
        if (g_darwin_obs[i].id == obs_id) return true;
    }
    return false;
}

static void __CFDarwinRunLoopPerform(void *info) {
    CFNotificationCenterRef center = (CFNotificationCenterRef)info;
    CFStringRef *pending = NULL;
    CFIndex pcount = 0;

    pthread_mutex_lock(&g_darwin_lock);
    pending = g_darwin_pending;
    pcount = g_darwin_pending_count;
    g_darwin_pending = NULL;
    g_darwin_pending_count = 0;
    g_darwin_pending_cap = 0;
    pthread_mutex_unlock(&g_darwin_lock);

    for (CFIndex p = 0; p < pcount; p++) {
        CFStringRef name = pending[p];
        __CFDarwinSnapshot *snap = NULL;
        CFIndex scount = 0;
        CFIndex scap = 0;

        pthread_mutex_lock(&g_darwin_lock);
        for (CFIndex i = 0; i < g_darwin_obs_count; i++) {
            if (!CFEqual(g_darwin_obs[i].name, name)) continue;
            if (scount == scap) {
                CFIndex ncap = scap ? scap * 2 : 8;
                __CFDarwinSnapshot *ns = (__CFDarwinSnapshot *)realloc(
                    snap, (size_t)ncap * sizeof(__CFDarwinSnapshot));
                if (!ns) break;
                snap = ns;
                scap = ncap;
            }
            snap[scount].id = g_darwin_obs[i].id;
            snap[scount].observer = g_darwin_obs[i].observer;
            snap[scount].callback = g_darwin_obs[i].callback;
            scount++;
        }
        pthread_mutex_unlock(&g_darwin_lock);

        for (CFIndex i = 0; i < scount; i++) {
            pthread_mutex_lock(&g_darwin_lock);
            Boolean alive = __CFDarwinObserverAliveLocked(snap[i].id);
            pthread_mutex_unlock(&g_darwin_lock);
            if (alive && snap[i].callback) {
                snap[i].callback(center, (void *)snap[i].observer, name, NULL, NULL);
            }
        }

        free(snap);
        CFRelease(name);
    }

    free(pending);
}

static void __CFDarwinEnsureRuntime(CFNotificationCenterRef center) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        g_darwin_queue = dispatch_queue_create("com.apple.CFNotificationCenter.Darwin",
            DISPATCH_QUEUE_SERIAL);
        CFRunLoopSourceContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.info = (void *)center;
        ctx.perform = __CFDarwinRunLoopPerform;
        g_darwin_source = CFRunLoopSourceCreate(kCFAllocatorSystemDefault, 0, &ctx);
        if (g_darwin_source) {
            CFRunLoopAddSource(CFRunLoopGetMain(), g_darwin_source, kCFRunLoopCommonModes);
        }
    });
}

static void __CFDarwinOnNotify(int fired_tok) {
    Boolean should_signal = false;

    pthread_mutex_lock(&g_darwin_lock);
    for (CFIndex i = 0; i < g_darwin_topic_count; i++) {
        if (g_darwin_topics[i].token == fired_tok && fired_tok != NOTIFY_TOKEN_INVALID) {
            if (g_darwin_pending_count == g_darwin_pending_cap) {
                CFIndex ncap = g_darwin_pending_cap ? g_darwin_pending_cap * 2 : 8;
                CFStringRef *np = (CFStringRef *)realloc(
                    g_darwin_pending, (size_t)ncap * sizeof(CFStringRef));
                if (!np) break;
                g_darwin_pending = np;
                g_darwin_pending_cap = ncap;
            }
            g_darwin_pending[g_darwin_pending_count++] =
                (CFStringRef)CFRetain(g_darwin_topics[i].name);
            should_signal = (g_darwin_source != NULL);
            break;
        }
    }
    pthread_mutex_unlock(&g_darwin_lock);

    if (should_signal) {
        CFRunLoopSourceSignal(g_darwin_source);
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
}

static void __CFDarwinAddObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationCallback callback, CFStringRef name) {
    if (!callback || !name) return;

    char *utf8 = __CFDarwinCopyUTF8(name);
    if (!utf8) return;

    __CFDarwinEnsureRuntime(center);

    Boolean need_register = false;
    pthread_mutex_lock(&g_darwin_lock);

    if (g_darwin_obs_count == g_darwin_obs_cap) {
        CFIndex ncap = g_darwin_obs_cap ? g_darwin_obs_cap * 2 : 8;
        __CFDarwinObserver *no = (__CFDarwinObserver *)realloc(
            g_darwin_obs, (size_t)ncap * sizeof(__CFDarwinObserver));
        if (!no) {
            pthread_mutex_unlock(&g_darwin_lock);
            free(utf8);
            return;
        }
        g_darwin_obs = no;
        g_darwin_obs_cap = ncap;
    }

    CFIndex topic_idx = -1;
    for (CFIndex i = 0; i < g_darwin_topic_count; i++) {
        if (CFEqual(g_darwin_topics[i].name, name)) {
            topic_idx = i;
            break;
        }
    }
    if (topic_idx >= 0) {
        g_darwin_topics[topic_idx].refcount++;
    } else {
        if (g_darwin_topic_count == g_darwin_topic_cap) {
            CFIndex ncap = g_darwin_topic_cap ? g_darwin_topic_cap * 2 : 8;
            __CFDarwinTopic *nt = (__CFDarwinTopic *)realloc(
                g_darwin_topics, (size_t)ncap * sizeof(__CFDarwinTopic));
            if (!nt) {
                pthread_mutex_unlock(&g_darwin_lock);
                free(utf8);
                return;
            }
            g_darwin_topics = nt;
            g_darwin_topic_cap = ncap;
        }
        __CFDarwinTopic *t = &g_darwin_topics[g_darwin_topic_count++];
        t->name = (CFStringRef)CFRetain(name);
        t->token = NOTIFY_TOKEN_INVALID;
        t->refcount = 1;
        need_register = true;
    }

    __CFDarwinObserver *entry = &g_darwin_obs[g_darwin_obs_count++];
    entry->id = g_darwin_next_id++;
    entry->observer = observer;
    entry->callback = callback;
    entry->name = (CFStringRef)CFRetain(name);

    pthread_mutex_unlock(&g_darwin_lock);

    if (need_register && g_darwin_queue) {
        int tok = NOTIFY_TOKEN_INVALID;
        uint32_t st = notify_register_dispatch(utf8, &tok, g_darwin_queue, ^(int fired_tok) {
            __CFDarwinOnNotify(fired_tok);
        });
        if (st == NOTIFY_STATUS_OK && tok != NOTIFY_TOKEN_INVALID) {
            int orphan_tok = tok;
            pthread_mutex_lock(&g_darwin_lock);
            for (CFIndex i = 0; i < g_darwin_topic_count; i++) {
                if (CFEqual(g_darwin_topics[i].name, name) &&
                    g_darwin_topics[i].token == NOTIFY_TOKEN_INVALID) {
                    g_darwin_topics[i].token = tok;
                    orphan_tok = NOTIFY_TOKEN_INVALID;
                    break;
                }
            }
            pthread_mutex_unlock(&g_darwin_lock);
            if (orphan_tok != NOTIFY_TOKEN_INVALID) {
                (void)notify_cancel(orphan_tok);
            }
        }
    }

    free(utf8);
}

static void __CFDarwinRemoveObserver(const void *observer, CFNotificationName name) {
    int *cancel_tokens = NULL;
    CFIndex cancel_count = 0;
    CFIndex cancel_cap = 0;

    pthread_mutex_lock(&g_darwin_lock);
    CFIndex out = 0;
    for (CFIndex i = 0; i < g_darwin_obs_count; i++) {
        __CFDarwinObserver *entry = &g_darwin_obs[i];
        Boolean match = (entry->observer == observer);
        if (match && name) {
            match = CFEqual(entry->name, name);
        }
        if (match) {
            for (CFIndex t = 0; t < g_darwin_topic_count; t++) {
                if (CFEqual(g_darwin_topics[t].name, entry->name)) {
                    g_darwin_topics[t].refcount--;
                    if (g_darwin_topics[t].refcount <= 0) {
                        if (g_darwin_topics[t].token != NOTIFY_TOKEN_INVALID) {
                            if (cancel_count == cancel_cap) {
                                CFIndex ncap = cancel_cap ? cancel_cap * 2 : 8;
                                int *nt = (int *)realloc(cancel_tokens, (size_t)ncap * sizeof(int));
                                if (nt) {
                                    cancel_tokens = nt;
                                    cancel_cap = ncap;
                                }
                            }
                            if (cancel_count < cancel_cap) {
                                cancel_tokens[cancel_count++] = g_darwin_topics[t].token;
                            }
                        }
                        CFRelease(g_darwin_topics[t].name);
                        g_darwin_topics[t] = g_darwin_topics[g_darwin_topic_count - 1];
                        g_darwin_topic_count--;
                    }
                    break;
                }
            }
            CFRelease(entry->name);
        } else {
            if (out != i) {
                g_darwin_obs[out] = *entry;
            }
            out++;
        }
    }
    g_darwin_obs_count = out;
    pthread_mutex_unlock(&g_darwin_lock);

    for (CFIndex i = 0; i < cancel_count; i++) {
        (void)notify_cancel(cancel_tokens[i]);
    }
    free(cancel_tokens);
}

static void __CFDarwinPost(CFNotificationName name) {
    if (!name) return;
    char *utf8 = __CFDarwinCopyUTF8(name);
    if (!utf8) return;
    (void)notify_post(utf8);
    free(utf8);
}

/* -------------------------------------------------------------------------
 * CFNotificationCenter Runtime & Dispatch
 * ------------------------------------------------------------------------- */

static CFTypeID __kCFNotificationCenterTypeID = _kCFRuntimeNotATypeID;

static void __CFNCDeallocate(CFTypeRef cf) {
    CFNotificationCenterRef center = (CFNotificationCenterRef)cf;
    for (CFIndex i = 0; i < center->count; i++) {
        if (center->observers[i].name) CFRelease(center->observers[i].name);
    }
    free(center->observers);
}

static const CFRuntimeClass __CFNotificationCenterClass = {
    0,
    "__CFNotificationCenter",
    NULL,
    NULL,
    __CFNCDeallocate,
    NULL,
    NULL,
    NULL,
    NULL,
};

CFTypeID CFNotificationCenterGetTypeID(void) {
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{
        __kCFNotificationCenterTypeID = _CFRuntimeRegisterClass(&__CFNotificationCenterClass);
    });
    return __kCFNotificationCenterTypeID;
}

static CFNotificationCenterRef __CFNCCreate(Boolean darwin, Boolean distributed) {
    CFIndex size = sizeof(struct __CFNotificationCenter) - sizeof(CFRuntimeBase);
    CFNotificationCenterRef center = (CFNotificationCenterRef)_CFRuntimeCreateInstance(
        kCFAllocatorSystemDefault, CFNotificationCenterGetTypeID(), size, NULL);
    center->lock = CFLockInit;
    center->darwin = darwin;
    center->distributed = distributed;
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetLocalCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(false, false); });
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetDistributedCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(false, true); });
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetDarwinNotifyCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(true, false); });
    return center;
}

static Boolean __CFNCMatches(__CFNCObserver *entry, CFStringRef name, const void *object) {
    if (entry->name && (!name || !CFEqual(entry->name, name))) return false;
    if (entry->object && entry->object != object) return false;
    return true;
}

void CFNotificationCenterAddObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationCallback callback, CFStringRef name, const void *object,
    CFNotificationSuspensionBehavior suspensionBehavior) {
    if (!center) return;
    if (center->distributed) {
        F16CFDistAddObserver(center, observer, callback, name, object, suspensionBehavior);
        return;
    }
    if (center->darwin) {
        __CFDarwinAddObserver(center, observer, callback, name);
        return;
    }
    __CFLock(&center->lock);
    if (center->count == center->capacity) {
        CFIndex capacity = center->capacity ? center->capacity * 2 : 8;
        center->observers = realloc(center->observers, capacity * sizeof(__CFNCObserver));
        center->capacity = capacity;
    }
    __CFNCObserver *entry = &center->observers[center->count++];
    entry->id = ++center->next_id;
    entry->observer = observer;
    entry->callback = callback;
    entry->name = name ? (CFStringRef)CFRetain(name) : NULL;
    entry->object = object;
    entry->suspension = suspensionBehavior;
    __CFUnlock(&center->lock);
}

void CFNotificationCenterRemoveObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationName name, const void *object) {
    if (!center) return;
    if (center->distributed) {
        F16CFDistRemoveObserver(observer, name, object);
        return;
    }
    if (center->darwin) {
        __CFDarwinRemoveObserver(observer, name);
        return;
    }
    __CFLock(&center->lock);
    CFIndex out = 0;
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        Boolean match = entry->observer == observer;
        if (match && name) match = entry->name && CFEqual(entry->name, name);
        if (match && object) match = entry->object == object;
        if (match) {
            if (entry->name) CFRelease(entry->name);
        } else if (out != i) {
            center->observers[out++] = *entry;
        } else {
            out++;
        }
    }
    center->count = out;
    __CFUnlock(&center->lock);
}

void CFNotificationCenterRemoveEveryObserver(CFNotificationCenterRef center, const void *observer) {
    if (!center) return;
    if (center->distributed) {
        F16CFDistRemoveEveryObserver(observer);
        return;
    }
    if (center->darwin) {
        __CFDarwinRemoveObserver(observer, NULL);
        return;
    }
    __CFLock(&center->lock);
    CFIndex out = 0;
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        if (entry->observer == observer) {
            if (entry->name) CFRelease(entry->name);
        } else if (out != i) {
            center->observers[out++] = *entry;
        } else {
            out++;
        }
    }
    center->count = out;
    __CFUnlock(&center->lock);
}

static void __CFNCPost(CFNotificationCenterRef center, CFStringRef name, const void *object,
    CFDictionaryRef userInfo) {
    __CFNCObserver *snapshot = NULL;
    CFIndex count = 0;
    __CFLock(&center->lock);
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        if (!__CFNCMatches(entry, name, object)) continue;
        snapshot = realloc(snapshot, (count + 1) * sizeof(__CFNCObserver));
        snapshot[count] = *entry;
        if (snapshot[count].name) CFRetain(snapshot[count].name);
        count++;
    }
    __CFUnlock(&center->lock);
    for (CFIndex i = 0; i < count; i++) {
        __CFNCObserver *entry = &snapshot[i];
        Boolean alive = false;
        __CFLock(&center->lock);
        for (CFIndex j = 0; j < center->count; j++) {
            if (center->observers[j].id == entry->id) {
                alive = true;
                break;
            }
        }
        __CFUnlock(&center->lock);
        if (alive && entry->callback) {
            entry->callback(center, (void *)entry->observer, name, object, userInfo);
        }
    }
    for (CFIndex i = 0; i < count; i++) {
        if (snapshot[i].name) CFRelease(snapshot[i].name);
    }
    free(snapshot);
}

void CFNotificationCenterPostNotification(CFNotificationCenterRef center, CFNotificationName name,
    const void *object, CFDictionaryRef userInfo, Boolean deliverImmediately) {
    if (!center) return;
    if (center->distributed) {
        F16CFDistPost(name, object, userInfo,
            deliverImmediately ? kCFNotificationDeliverImmediately : 0);
        return;
    }
    if (center->darwin) {
        __CFDarwinPost(name);
        return;
    }
    __CFNCPost(center, name, object, userInfo);
}

void CFNotificationCenterPostNotificationWithOptions(CFNotificationCenterRef center,
    CFNotificationName name, const void *object, CFDictionaryRef userInfo, CFOptionFlags options) {
    if (!center) return;
    if (center->distributed) {
        F16CFDistPost(name, object, userInfo, options);
        return;
    }
    if (center->darwin) {
        __CFDarwinPost(name);
        return;
    }
    __CFNCPost(center, name, object, userInfo);
}
