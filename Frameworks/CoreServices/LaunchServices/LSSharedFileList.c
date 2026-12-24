/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LSSharedFileList — real CF-retained login-items / shared file list
 * implementation matching macOS CoreServices/SharedFileList ABI.
 */

#include "LaunchServices.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    kSFLParamErr = -50
};

/* CoreFoundation CFRuntime ABI (matches CoreFoundation/CFRuntime.h) */
typedef struct {
    uintptr_t _cfisa;
    uint8_t _cfinfo[4];
} ls_cf_runtime_base_t;

typedef struct {
    CFIndex version;
    const char *className;
    void (*init)(CFTypeRef);
    CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef);
    void (*finalize)(CFTypeRef);
    Boolean (*equal)(CFTypeRef, CFTypeRef);
    CFHashCode (*hash)(CFTypeRef);
    CFStringRef (*copyFormattingDesc)(CFTypeRef, CFDictionaryRef);
    CFStringRef (*copyDebugDesc)(CFTypeRef);
    void (*reclaim)(CFTypeRef);
    uint32_t (*refcount)(intptr_t, CFTypeRef);
    uintptr_t requiredAlignment;
} ls_cf_runtime_class_t;

extern CFTypeID _CFRuntimeRegisterClass(const ls_cf_runtime_class_t *cls);
extern const void *_CFRuntimeCreateInstance(CFAllocatorRef allocator,
                                            CFTypeID typeID,
                                            CFIndex extraBytes,
                                            unsigned char *category);

/* Exported ABI constants matching macOS SharedFileList.framework */
CFStringRef kLSSharedFileListSessionLoginItems =
    CFSTR("com.apple.LSSharedFileList.SessionLoginItems");
CFStringRef kLSSharedFileListLoginItemHidden =
    CFSTR("com.apple.loginitem.HideOnLaunch");
LSSharedFileListItemRef kLSSharedFileListItemBeforeFirst =
    (LSSharedFileListItemRef)(uintptr_t)0x1;
LSSharedFileListItemRef kLSSharedFileListItemLast =
    (LSSharedFileListItemRef)(uintptr_t)0x2;

struct OpaqueLSSharedFileListRef {
    ls_cf_runtime_base_t base;
    CFStringRef listType;
};

struct OpaqueLSSharedFileListItemRef {
    ls_cf_runtime_base_t base;
    uint32_t itemID;
    CFURLRef url;
    CFStringRef displayName;
    CFMutableDictionaryRef properties;
};

typedef struct sfl_store_entry {
    CFStringRef listType;
    CFMutableArrayRef items;
    UInt32 seed;
} sfl_store_entry_t;

static pthread_once_t g_sfl_once = PTHREAD_ONCE_INIT;
static CFTypeID g_sfl_list_type_id = 0;
static CFTypeID g_sfl_item_type_id = 0;

static pthread_mutex_t g_sfl_mu = PTHREAD_MUTEX_INITIALIZER;
static sfl_store_entry_t *g_sfl_stores = NULL;
static size_t g_sfl_store_count = 0;
static size_t g_sfl_store_cap = 0;
static uint32_t g_sfl_next_item_id = 1;

static void sfl_list_finalize(CFTypeRef cf) {
    LSSharedFileListRef list = (LSSharedFileListRef)cf;
    if (list->listType) {
        CFRelease(list->listType);
        list->listType = NULL;
    }
}

static void sfl_item_finalize(CFTypeRef cf) {
    LSSharedFileListItemRef item = (LSSharedFileListItemRef)cf;
    if (item->url) {
        CFRelease(item->url);
        item->url = NULL;
    }
    if (item->displayName) {
        CFRelease(item->displayName);
        item->displayName = NULL;
    }
    if (item->properties) {
        CFRelease(item->properties);
        item->properties = NULL;
    }
}

static void sfl_register_classes(void) {
    static const ls_cf_runtime_class_t kListClass = {
        0,
        "LSSharedFileList",
        NULL,
        NULL,
        sfl_list_finalize,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        0
    };
    static const ls_cf_runtime_class_t kItemClass = {
        0,
        "LSSharedFileListItem",
        NULL,
        NULL,
        sfl_item_finalize,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        0
    };
    g_sfl_list_type_id = _CFRuntimeRegisterClass(&kListClass);
    g_sfl_item_type_id = _CFRuntimeRegisterClass(&kItemClass);
}

static int sfl_is_sentinel(LSSharedFileListItemRef item) {
    return item == NULL ||
           item == kLSSharedFileListItemBeforeFirst ||
           item == kLSSharedFileListItemLast;
}

static sfl_store_entry_t *sfl_get_store_locked(CFStringRef listType) {
    for (size_t i = 0; i < g_sfl_store_count; i++) {
        if (CFEqual(g_sfl_stores[i].listType, listType)) {
            return &g_sfl_stores[i];
        }
    }
    if (g_sfl_store_count == g_sfl_store_cap) {
        size_t ncap = g_sfl_store_cap ? g_sfl_store_cap * 2 : 8;
        sfl_store_entry_t *grown = (sfl_store_entry_t *)realloc(
            g_sfl_stores, ncap * sizeof(*grown));
        if (!grown) return NULL;
        g_sfl_stores = grown;
        g_sfl_store_cap = ncap;
    }
    CFMutableArrayRef arr = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    sfl_store_entry_t *e = &g_sfl_stores[g_sfl_store_count++];
    e->listType = CFStringCreateCopy(kCFAllocatorDefault, listType);
    e->items = arr;
    e->seed = 1;
    return e;
}

typedef struct {
    CFMutableDictionaryRef dst;
} dict_copy_ctx_t;

static void dict_copy_applier(const void *key, const void *value, void *context) {
    dict_copy_ctx_t *ctx = (dict_copy_ctx_t *)context;
    if (key && value) {
        CFDictionarySetValue(ctx->dst, key, value);
    }
}

static void sfl_apply_properties(LSSharedFileListItemRef item,
                                 CFDictionaryRef toSet,
                                 CFArrayRef toClear) {
    if (!item->properties) {
        item->properties = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks);
    }
    if (!item->properties) return;
    if (toSet) {
        dict_copy_ctx_t ctx = { item->properties };
        CFDictionaryApplyFunction(toSet, dict_copy_applier, &ctx);
    }
    if (toClear) {
        CFIndex n = CFArrayGetCount(toClear);
        for (CFIndex i = 0; i < n; i++) {
            const void *k = CFArrayGetValueAtIndex(toClear, i);
            if (k) CFDictionaryRemoveValue(item->properties, k);
        }
    }
}

LSSharedFileListRef LSSharedFileListCreate(CFAllocatorRef inAllocator,
                                           CFStringRef inListType,
                                           CFTypeRef listOptions) {
    (void)listOptions;
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (!inListType || CFGetTypeID(inListType) != CFStringGetTypeID()) {
        return NULL;
    }
    CFIndex extra = (CFIndex)(sizeof(struct OpaqueLSSharedFileListRef) -
                              sizeof(ls_cf_runtime_base_t));
    LSSharedFileListRef list = (LSSharedFileListRef)_CFRuntimeCreateInstance(
        inAllocator ? inAllocator : kCFAllocatorDefault,
        g_sfl_list_type_id, extra, NULL);
    if (!list) return NULL;
    list->listType = CFStringCreateCopy(kCFAllocatorDefault, inListType);
    if (!list->listType) {
        CFRelease(list);
        return NULL;
    }

    pthread_mutex_lock(&g_sfl_mu);
    (void)sfl_get_store_locked(list->listType);
    pthread_mutex_unlock(&g_sfl_mu);
    return list;
}

CFArrayRef LSSharedFileListCopySnapshot(LSSharedFileListRef inList,
                                        UInt32 *outSnapshotSeed) {
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (!inList || CFGetTypeID(inList) != g_sfl_list_type_id) return NULL;
    pthread_mutex_lock(&g_sfl_mu);
    sfl_store_entry_t *store = sfl_get_store_locked(inList->listType);
    if (!store) {
        pthread_mutex_unlock(&g_sfl_mu);
        return NULL;
    }
    if (outSnapshotSeed) {
        *outSnapshotSeed = store->seed;
    }
    CFArrayRef snap = CFArrayCreateCopy(kCFAllocatorDefault, store->items);
    pthread_mutex_unlock(&g_sfl_mu);
    return snap;
}

LSSharedFileListItemRef LSSharedFileListInsertItemURL(
    LSSharedFileListRef inList,
    LSSharedFileListItemRef insertAfterThisItem,
    CFStringRef inDisplayName,
    void *inIconRef,
    CFURLRef inURL,
    CFDictionaryRef inPropertiesToSet,
    CFArrayRef inPropertiesToClear) {
    (void)inIconRef;
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (!inList || CFGetTypeID(inList) != g_sfl_list_type_id || !inURL) return NULL;

    pthread_mutex_lock(&g_sfl_mu);
    sfl_store_entry_t *store = sfl_get_store_locked(inList->listType);
    if (!store) {
        pthread_mutex_unlock(&g_sfl_mu);
        return NULL;
    }

    /* Check if an item with an equal URL already exists; if so, update & move it. */
    LSSharedFileListItemRef item = NULL;
    CFIndex existingIdx = -1;
    CFIndex count = CFArrayGetCount(store->items);
    for (CFIndex i = 0; i < count; i++) {
        LSSharedFileListItemRef cur =
            (LSSharedFileListItemRef)CFArrayGetValueAtIndex(store->items, i);
        if (cur && cur->url && CFEqual(cur->url, inURL)) {
            item = (LSSharedFileListItemRef)CFRetain(cur);
            existingIdx = i;
            break;
        }
    }

    if (item) {
        if (inDisplayName) {
            if (item->displayName) CFRelease(item->displayName);
            item->displayName = CFStringCreateCopy(kCFAllocatorDefault, inDisplayName);
        }
        sfl_apply_properties(item, inPropertiesToSet, inPropertiesToClear);
        CFArrayRemoveValueAtIndex(store->items, existingIdx);
    } else {
        CFIndex extra = (CFIndex)(sizeof(struct OpaqueLSSharedFileListItemRef) -
                                  sizeof(ls_cf_runtime_base_t));
        item = (LSSharedFileListItemRef)_CFRuntimeCreateInstance(
            kCFAllocatorDefault, g_sfl_item_type_id, extra, NULL);
        if (!item) {
            pthread_mutex_unlock(&g_sfl_mu);
            return NULL;
        }
        item->itemID = g_sfl_next_item_id++;
        item->url = (CFURLRef)CFRetain(inURL);
        item->displayName = inDisplayName
            ? CFStringCreateCopy(kCFAllocatorDefault, inDisplayName)
            : NULL;
        item->properties = NULL;
        sfl_apply_properties(item, inPropertiesToSet, inPropertiesToClear);
    }

    CFIndex newCount = CFArrayGetCount(store->items);
    CFIndex insertIdx = newCount;
    if (insertAfterThisItem == kLSSharedFileListItemBeforeFirst) {
        insertIdx = 0;
    } else if (!sfl_is_sentinel(insertAfterThisItem)) {
        for (CFIndex i = 0; i < newCount; i++) {
            LSSharedFileListItemRef cur =
                (LSSharedFileListItemRef)CFArrayGetValueAtIndex(store->items, i);
            if (cur == insertAfterThisItem ||
                (cur && cur->itemID == insertAfterThisItem->itemID)) {
                insertIdx = i + 1;
                break;
            }
        }
    }

    CFArrayInsertValueAtIndex(store->items, insertIdx, item);
    store->seed++;
    pthread_mutex_unlock(&g_sfl_mu);
    return item; /* caller owns +1 retained reference */
}

CFURLRef LSSharedFileListItemCopyResolvedURL(
    LSSharedFileListItemRef inItem,
    LSSharedFileListResolutionFlags inFlags,
    CFErrorRef *outError) {
    (void)inFlags;
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (outError) *outError = NULL;
    if (sfl_is_sentinel(inItem) || CFGetTypeID(inItem) != g_sfl_item_type_id) {
        if (outError) {
            *outError = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus,
                                      (CFIndex)kSFLParamErr, NULL);
        }
        return NULL;
    }
    pthread_mutex_lock(&g_sfl_mu);
    CFURLRef result = inItem->url ? (CFURLRef)CFRetain(inItem->url) : NULL;
    pthread_mutex_unlock(&g_sfl_mu);
    if (!result && outError) {
        *outError = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus,
                                  (CFIndex)kSFLParamErr, NULL);
    }
    return result;
}

OSStatus LSSharedFileListItemRemove(LSSharedFileListRef inList,
                                    LSSharedFileListItemRef inItem) {
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (!inList || CFGetTypeID(inList) != g_sfl_list_type_id ||
        sfl_is_sentinel(inItem) || CFGetTypeID(inItem) != g_sfl_item_type_id) {
        return kSFLParamErr;
    }
    pthread_mutex_lock(&g_sfl_mu);
    sfl_store_entry_t *store = sfl_get_store_locked(inList->listType);
    if (!store) {
        pthread_mutex_unlock(&g_sfl_mu);
        return kSFLParamErr;
    }
    CFIndex count = CFArrayGetCount(store->items);
    for (CFIndex i = 0; i < count; i++) {
        LSSharedFileListItemRef cur =
            (LSSharedFileListItemRef)CFArrayGetValueAtIndex(store->items, i);
        if (cur == inItem || (cur && cur->itemID == inItem->itemID)) {
            CFArrayRemoveValueAtIndex(store->items, i);
            store->seed++;
            pthread_mutex_unlock(&g_sfl_mu);
            return 0;
        }
    }
    pthread_mutex_unlock(&g_sfl_mu);
    return kSFLParamErr;
}

CFTypeRef LSSharedFileListItemCopyProperty(LSSharedFileListItemRef inItem,
                                           CFStringRef inPropertyName) {
    pthread_once(&g_sfl_once, sfl_register_classes);
    if (sfl_is_sentinel(inItem) || CFGetTypeID(inItem) != g_sfl_item_type_id || !inPropertyName) {
        return NULL;
    }
    pthread_mutex_lock(&g_sfl_mu);
    CFTypeRef result = NULL;
    if (inItem->properties) {
        const void *val = CFDictionaryGetValue(inItem->properties, inPropertyName);
        if (val) {
            result = CFRetain(val);
        }
    }
    pthread_mutex_unlock(&g_sfl_mu);
    return result;
}
