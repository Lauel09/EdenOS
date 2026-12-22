/* SPDX-License-Identifier: MPL-2.0 */
#include "HIServices.h"

#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Pasteboard Manager (HIServices/Pasteboard.h ABI)
 * ============================================================================ */

struct hi_pasteboard_store {
    CFStringRef name;
    uint64_t generation;
    Boolean is_owner;
    CFURLRef paste_location;
    struct hi_pasteboard_store *next;
};

struct OpaquePasteboardRef {
    CFRuntimeBase base;
    struct hi_pasteboard_store *store;
    Boolean owns_store;
    uint64_t synced_generation;
};

static CFTypeID g_pb_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_pb_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t g_pb_lock = PTHREAD_MUTEX_INITIALIZER;
static struct hi_pasteboard_store *g_pb_named_stores = NULL;

static void hi_pb_store_destroy(struct hi_pasteboard_store *store) {
    if (!store) {
        return;
    }
    if (store->name) {
        CFRelease(store->name);
    }
    if (store->paste_location) {
        CFRelease(store->paste_location);
    }
    free(store);
}

static void hi_pb_finalize(CFTypeRef cf) {
    struct OpaquePasteboardRef *pb = (struct OpaquePasteboardRef *)(uintptr_t)cf;
    if (pb->owns_store && pb->store) {
        hi_pb_store_destroy(pb->store);
    }
    pb->store = NULL;
    pb->owns_store = false;
}

static const CFRuntimeClass g_hi_pb_class = {
    .version = 0,
    .className = "Pasteboard",
    .finalize = hi_pb_finalize,
};

static void hi_pb_init_type(void) {
    g_pb_type_id = _CFRuntimeRegisterClass(&g_hi_pb_class);
}

CFTypeID PasteboardGetTypeID(void) {
    pthread_once(&g_pb_once, hi_pb_init_type);
    return g_pb_type_id;
}

static struct hi_pasteboard_store *hi_pb_find_or_create_named_locked(CFStringRef name) {
    for (struct hi_pasteboard_store *cur = g_pb_named_stores; cur != NULL; cur = cur->next) {
        if (cur->name && CFEqual(cur->name, name)) {
            return cur;
        }
    }
    struct hi_pasteboard_store *s =
        (struct hi_pasteboard_store *)calloc(1, sizeof(struct hi_pasteboard_store));
    if (!s) {
        return NULL;
    }
    s->name = CFStringCreateCopy(kCFAllocatorDefault, name);
    s->generation = 1;
    s->is_owner = false;
    s->paste_location = NULL;
    s->next = g_pb_named_stores;
    g_pb_named_stores = s;
    return s;
}

OSStatus PasteboardCreate(CFStringRef inName, PasteboardRef *outPasteboard) {
    if (!outPasteboard) {
        return paramErr;
    }
    *outPasteboard = NULL;

    CFTypeID tid = PasteboardGetTypeID();
    struct OpaquePasteboardRef *pb =
        (struct OpaquePasteboardRef *)(uintptr_t)_CFRuntimeCreateInstance(
            kCFAllocatorDefault, tid,
            sizeof(struct OpaquePasteboardRef) - sizeof(CFRuntimeBase), NULL);
    if (!pb) {
        return -108; /* memFullErr */
    }

    if (inName != NULL) {
        pthread_mutex_lock(&g_pb_lock);
        struct hi_pasteboard_store *store = hi_pb_find_or_create_named_locked(inName);
        if (!store) {
            pthread_mutex_unlock(&g_pb_lock);
            CFRelease(pb);
            return -108;
        }
        pb->store = store;
        pb->owns_store = false;
        pb->synced_generation = store->generation;
        pthread_mutex_unlock(&g_pb_lock);
    } else {
        struct hi_pasteboard_store *store =
            (struct hi_pasteboard_store *)calloc(1, sizeof(struct hi_pasteboard_store));
        if (!store) {
            CFRelease(pb);
            return -108;
        }
        store->generation = 1;
        store->is_owner = true;
        pb->store = store;
        pb->owns_store = true;
        pb->synced_generation = store->generation;
    }

    *outPasteboard = (PasteboardRef)pb;
    return noErr;
}

PasteboardSyncFlags PasteboardSynchronize(PasteboardRef inPasteboard) {
    if (!inPasteboard || CFGetTypeID(inPasteboard) != PasteboardGetTypeID() || !inPasteboard->store) {
        return 0;
    }
    PasteboardSyncFlags flags = 0;
    pthread_mutex_lock(&g_pb_lock);
    if (inPasteboard->synced_generation != inPasteboard->store->generation) {
        flags |= kPasteboardModified;
        inPasteboard->synced_generation = inPasteboard->store->generation;
    }
    if (inPasteboard->store->is_owner) {
        flags |= kPasteboardClientIsOwner;
    }
    pthread_mutex_unlock(&g_pb_lock);
    return flags;
}

OSStatus PasteboardSetPasteLocation(PasteboardRef inPasteboard, CFURLRef inPasteLocation) {
    if (!inPasteboard || CFGetTypeID(inPasteboard) != PasteboardGetTypeID() || !inPasteboard->store) {
        return paramErr;
    }
    pthread_mutex_lock(&g_pb_lock);
    if (inPasteboard->store->paste_location) {
        CFRelease(inPasteboard->store->paste_location);
        inPasteboard->store->paste_location = NULL;
    }
    if (inPasteLocation) {
        inPasteboard->store->paste_location = (CFURLRef)CFRetain(inPasteLocation);
    }
    inPasteboard->store->generation++;
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardCopyPasteLocation(PasteboardRef inPasteboard, CFURLRef *outPasteLocation) {
    if (!inPasteboard || CFGetTypeID(inPasteboard) != PasteboardGetTypeID() ||
        !inPasteboard->store || !outPasteLocation) {
        return paramErr;
    }
    *outPasteLocation = NULL;
    pthread_mutex_lock(&g_pb_lock);
    if (inPasteboard->store->paste_location) {
        *outPasteLocation = (CFURLRef)CFRetain(inPasteboard->store->paste_location);
        pthread_mutex_unlock(&g_pb_lock);
        return noErr;
    }
    pthread_mutex_unlock(&g_pb_lock);
    return badPasteboardFlavorErr;
}
