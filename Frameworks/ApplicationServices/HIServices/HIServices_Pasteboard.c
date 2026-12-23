/* SPDX-License-Identifier: MPL-2.0 */
#include "HIServices.h"

#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ============================================================================
 * Pasteboard Manager (HIServices/Pasteboard.h ABI)
 * ============================================================================ */

enum {
    kHiPbClientSettableFlavorFlags =
        (kPasteboardFlavorSenderOnly | kPasteboardFlavorSenderTranslated |
         kPasteboardFlavorNotSaved | kPasteboardFlavorRequestOnly)
};

struct hi_pb_flavor {
    CFStringRef type;
    CFDataRef data;
    PasteboardFlavorFlags flags;
};

struct hi_pb_item {
    PasteboardItemID id;
    struct hi_pb_flavor *flavors;
    size_t flavor_count;
    size_t flavor_cap;
};

struct hi_pasteboard_store {
    CFStringRef name;
    uint64_t generation;
    struct OpaquePasteboardRef *owner;
    CFURLRef paste_location;
    struct hi_pb_item *items;
    size_t item_count;
    size_t item_cap;
    struct hi_pasteboard_store *next;
};

struct OpaquePasteboardRef {
    CFRuntimeBase base;
    struct hi_pasteboard_store *store;
    uint64_t synced_generation;
};

static CFTypeID g_pb_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_pb_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t g_pb_lock = PTHREAD_MUTEX_INITIALIZER;
static struct hi_pasteboard_store *g_pb_named_stores = NULL;
static uint64_t g_pb_unique_seq = 0;

static void hi_pb_clear_items_locked(struct hi_pasteboard_store *store) {
    if (!store) {
        return;
    }
    for (size_t i = 0; i < store->item_count; i++) {
        struct hi_pb_item *item = &store->items[i];
        for (size_t j = 0; j < item->flavor_count; j++) {
            if (item->flavors[j].type) {
                CFRelease(item->flavors[j].type);
            }
            if (item->flavors[j].data) {
                CFRelease(item->flavors[j].data);
            }
        }
        free(item->flavors);
        item->flavors = NULL;
        item->flavor_count = 0;
        item->flavor_cap = 0;
    }
    free(store->items);
    store->items = NULL;
    store->item_count = 0;
    store->item_cap = 0;
}

static Boolean hi_pb_is_valid(PasteboardRef inPasteboard) {
    return (inPasteboard != NULL && CFGetTypeID(inPasteboard) == PasteboardGetTypeID() &&
            inPasteboard->store != NULL);
}

static struct hi_pb_item *hi_pb_find_item_locked(struct hi_pasteboard_store *store,
                                                 PasteboardItemID inItem) {
    for (size_t i = 0; i < store->item_count; i++) {
        if (store->items[i].id == inItem) {
            return &store->items[i];
        }
    }
    return NULL;
}

static struct hi_pb_flavor *hi_pb_find_flavor_locked(struct hi_pb_item *item,
                                                     CFStringRef inFlavorType) {
    for (size_t i = 0; i < item->flavor_count; i++) {
        if (item->flavors[i].type && CFEqual(item->flavors[i].type, inFlavorType)) {
            return &item->flavors[i];
        }
    }
    return NULL;
}

static void hi_pb_finalize(CFTypeRef cf) {
    struct OpaquePasteboardRef *pb = (struct OpaquePasteboardRef *)(uintptr_t)cf;
    pthread_mutex_lock(&g_pb_lock);
    if (pb->store && pb->store->owner == pb) {
        pb->store->owner = NULL;
    }
    pb->store = NULL;
    pthread_mutex_unlock(&g_pb_lock);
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
    if (!s->name) {
        free(s);
        return NULL;
    }
    s->generation = 1;
    s->owner = NULL;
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
    pb->store = NULL;
    pb->synced_generation = 0;

    pthread_mutex_lock(&g_pb_lock);
    CFStringRef target_name = inName;
    CFStringRef generated_name = NULL;
    if (target_name == NULL) {
        char buf[96];
        g_pb_unique_seq++;
        int n = snprintf(buf, sizeof(buf), "com.apple.pasteboard.unique-%d-%llu", (int)getpid(),
                         (unsigned long long)g_pb_unique_seq);
        if (n <= 0 || (size_t)n >= sizeof(buf)) {
            pthread_mutex_unlock(&g_pb_lock);
            CFRelease(pb);
            return -108;
        }
        generated_name =
            CFStringCreateWithCString(kCFAllocatorDefault, buf, kCFStringEncodingUTF8);
        if (!generated_name) {
            pthread_mutex_unlock(&g_pb_lock);
            CFRelease(pb);
            return -108;
        }
        target_name = generated_name;
    }

    struct hi_pasteboard_store *store = hi_pb_find_or_create_named_locked(target_name);
    if (generated_name) {
        CFRelease(generated_name);
    }
    if (!store) {
        pthread_mutex_unlock(&g_pb_lock);
        CFRelease(pb);
        return -108;
    }
    pb->store = store;
    pb->synced_generation = store->generation;
    pthread_mutex_unlock(&g_pb_lock);

    *outPasteboard = (PasteboardRef)pb;
    return noErr;
}

OSStatus PasteboardCopyName(PasteboardRef inPasteboard, CFStringRef *outName) {
    if (!hi_pb_is_valid(inPasteboard) || !outName) {
        return paramErr;
    }
    *outName = NULL;
    pthread_mutex_lock(&g_pb_lock);
    if (!inPasteboard->store->name) {
        pthread_mutex_unlock(&g_pb_lock);
        return paramErr;
    }
    CFStringRef copy = CFStringCreateCopy(kCFAllocatorDefault, inPasteboard->store->name);
    pthread_mutex_unlock(&g_pb_lock);
    if (!copy) {
        return -108;
    }
    *outName = copy;
    return noErr;
}

OSStatus PasteboardClear(PasteboardRef inPasteboard) {
    if (!hi_pb_is_valid(inPasteboard)) {
        return paramErr;
    }
    pthread_mutex_lock(&g_pb_lock);
    struct hi_pasteboard_store *store = inPasteboard->store;
    hi_pb_clear_items_locked(store);
    if (store->paste_location) {
        CFRelease(store->paste_location);
        store->paste_location = NULL;
    }
    store->owner = inPasteboard;
    store->generation++;
    inPasteboard->synced_generation = store->generation;
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

PasteboardSyncFlags PasteboardSynchronize(PasteboardRef inPasteboard) {
    if (!hi_pb_is_valid(inPasteboard)) {
        return 0;
    }
    PasteboardSyncFlags flags = 0;
    pthread_mutex_lock(&g_pb_lock);
    struct hi_pasteboard_store *store = inPasteboard->store;
    if (inPasteboard->synced_generation != store->generation) {
        flags |= kPasteboardModified;
        inPasteboard->synced_generation = store->generation;
    }
    if (store->owner == inPasteboard) {
        flags |= kPasteboardClientIsOwner;
    }
    pthread_mutex_unlock(&g_pb_lock);
    return flags;
}

OSStatus PasteboardGetItemCount(PasteboardRef inPasteboard, ItemCount *outItemCount) {
    if (!hi_pb_is_valid(inPasteboard) || !outItemCount) {
        return paramErr;
    }
    pthread_mutex_lock(&g_pb_lock);
    *outItemCount = (ItemCount)inPasteboard->store->item_count;
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardGetItemIdentifier(PasteboardRef inPasteboard, CFIndex inIndex,
                                     PasteboardItemID *outItem) {
    if (!hi_pb_is_valid(inPasteboard) || !outItem) {
        return paramErr;
    }
    *outItem = NULL;
    pthread_mutex_lock(&g_pb_lock);
    struct hi_pasteboard_store *store = inPasteboard->store;
    if (inIndex < 1 || (size_t)inIndex > store->item_count) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardIndexErr;
    }
    *outItem = store->items[(size_t)inIndex - 1].id;
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardPutItemFlavor(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                 CFStringRef inFlavorType, CFDataRef inData,
                                 PasteboardFlavorFlags inFlags) {
    if (!hi_pb_is_valid(inPasteboard) || !inFlavorType) {
        return paramErr;
    }
    if (!inData) {
        return noPasteboardPromiseKeeperErr;
    }

    pthread_mutex_lock(&g_pb_lock);
    struct hi_pasteboard_store *store = inPasteboard->store;
    if (store->owner != inPasteboard) {
        pthread_mutex_unlock(&g_pb_lock);
        return notPasteboardOwnerErr;
    }

    struct hi_pb_item *item = hi_pb_find_item_locked(store, inItem);
    if (item) {
        if (hi_pb_find_flavor_locked(item, inFlavorType) != NULL) {
            pthread_mutex_unlock(&g_pb_lock);
            return duplicatePasteboardFlavorErr;
        }
    } else {
        if (store->item_count == store->item_cap) {
            size_t new_cap = (store->item_cap == 0) ? 4 : store->item_cap * 2;
            if (new_cap < store->item_cap || new_cap > SIZE_MAX / sizeof(struct hi_pb_item)) {
                pthread_mutex_unlock(&g_pb_lock);
                return -108;
            }
            struct hi_pb_item *grown =
                (struct hi_pb_item *)realloc(store->items, new_cap * sizeof(struct hi_pb_item));
            if (!grown) {
                pthread_mutex_unlock(&g_pb_lock);
                return -108;
            }
            store->items = grown;
            store->item_cap = new_cap;
        }
        item = &store->items[store->item_count];
        memset(item, 0, sizeof(*item));
        item->id = inItem;
        store->item_count++;
    }

    if (item->flavor_count == item->flavor_cap) {
        size_t new_cap = (item->flavor_cap == 0) ? 4 : item->flavor_cap * 2;
        if (new_cap < item->flavor_cap || new_cap > SIZE_MAX / sizeof(struct hi_pb_flavor)) {
            pthread_mutex_unlock(&g_pb_lock);
            return -108;
        }
        struct hi_pb_flavor *grown =
            (struct hi_pb_flavor *)realloc(item->flavors, new_cap * sizeof(struct hi_pb_flavor));
        if (!grown) {
            pthread_mutex_unlock(&g_pb_lock);
            return -108;
        }
        item->flavors = grown;
        item->flavor_cap = new_cap;
    }

    CFStringRef type_copy = CFStringCreateCopy(kCFAllocatorDefault, inFlavorType);
    CFDataRef data_copy = CFDataCreateCopy(kCFAllocatorDefault, inData);
    if (!type_copy || !data_copy) {
        if (type_copy) {
            CFRelease(type_copy);
        }
        if (data_copy) {
            CFRelease(data_copy);
        }
        pthread_mutex_unlock(&g_pb_lock);
        return -108;
    }

    struct hi_pb_flavor *flv = &item->flavors[item->flavor_count++];
    flv->type = type_copy;
    flv->data = data_copy;
    flv->flags = (inFlags & (PasteboardFlavorFlags)kHiPbClientSettableFlavorFlags);

    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardCopyItemFlavors(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                   CFArrayRef *outFlavorTypes) {
    if (!hi_pb_is_valid(inPasteboard) || !outFlavorTypes) {
        return paramErr;
    }
    *outFlavorTypes = NULL;

    pthread_mutex_lock(&g_pb_lock);
    struct hi_pasteboard_store *store = inPasteboard->store;
    struct hi_pb_item *item = hi_pb_find_item_locked(store, inItem);
    if (!item) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardItemErr;
    }

    CFMutableArrayRef arr =
        CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)item->flavor_count, &kCFTypeArrayCallBacks);
    if (!arr) {
        pthread_mutex_unlock(&g_pb_lock);
        return -108;
    }
    for (size_t i = 0; i < item->flavor_count; i++) {
        struct hi_pb_flavor *flv = &item->flavors[i];
        if ((flv->flags & kPasteboardFlavorRequestOnly) != 0 && store->owner != inPasteboard) {
            continue;
        }
        if (flv->type) {
            CFArrayAppendValue(arr, flv->type);
        }
    }
    pthread_mutex_unlock(&g_pb_lock);

    *outFlavorTypes = arr;
    return noErr;
}

OSStatus PasteboardGetItemFlavorFlags(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                      CFStringRef inFlavorType,
                                      PasteboardFlavorFlags *outFlags) {
    if (!hi_pb_is_valid(inPasteboard) || !inFlavorType || !outFlags) {
        return paramErr;
    }
    *outFlags = 0;

    pthread_mutex_lock(&g_pb_lock);
    struct hi_pb_item *item = hi_pb_find_item_locked(inPasteboard->store, inItem);
    if (!item) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardItemErr;
    }
    struct hi_pb_flavor *flv = hi_pb_find_flavor_locked(item, inFlavorType);
    if (!flv) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardFlavorErr;
    }
    *outFlags = flv->flags;
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardCopyItemFlavorData(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                      CFStringRef inFlavorType, CFDataRef *outData) {
    if (!hi_pb_is_valid(inPasteboard) || !inFlavorType || !outData) {
        return paramErr;
    }
    *outData = NULL;

    pthread_mutex_lock(&g_pb_lock);
    struct hi_pb_item *item = hi_pb_find_item_locked(inPasteboard->store, inItem);
    if (!item) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardItemErr;
    }
    struct hi_pb_flavor *flv = hi_pb_find_flavor_locked(item, inFlavorType);
    if (!flv || !flv->data) {
        pthread_mutex_unlock(&g_pb_lock);
        return badPasteboardFlavorErr;
    }
    CFDataRef copy = (CFDataRef)CFRetain(flv->data);
    pthread_mutex_unlock(&g_pb_lock);

    *outData = copy;
    return noErr;
}

OSStatus PasteboardSetPasteLocation(PasteboardRef inPasteboard, CFURLRef inPasteLocation) {
    if (!hi_pb_is_valid(inPasteboard) || !inPasteLocation) {
        return paramErr;
    }
    pthread_mutex_lock(&g_pb_lock);
    if (inPasteboard->store->paste_location) {
        CFRelease(inPasteboard->store->paste_location);
        inPasteboard->store->paste_location = NULL;
    }
    inPasteboard->store->paste_location = (CFURLRef)CFRetain(inPasteLocation);
    pthread_mutex_unlock(&g_pb_lock);
    return noErr;
}

OSStatus PasteboardCopyPasteLocation(PasteboardRef inPasteboard, CFURLRef *outPasteLocation) {
    if (!hi_pb_is_valid(inPasteboard) || !outPasteLocation) {
        return paramErr;
    }
    *outPasteLocation = NULL;
    pthread_mutex_lock(&g_pb_lock);
    if (inPasteboard->store->paste_location) {
        *outPasteLocation = (CFURLRef)CFRetain(inPasteboard->store->paste_location);
        pthread_mutex_unlock(&g_pb_lock);
        return noErr;
    }
    OSStatus err =
        (inPasteboard->store->item_count == 0) ? badPasteboardIndexErr : badPasteboardFlavorErr;
    pthread_mutex_unlock(&g_pb_lock);
    return err;
}
