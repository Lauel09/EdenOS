/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room CoreMediaIO.framework implementation for EdenOS.
 */

#include "Headers/CMIOHardware.h"

#include <Block.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CMIO_MAX_LISTENERS 64

typedef struct cmio_proc_listener {
    bool in_use;
    CMIOObjectID object_id;
    CMIOObjectPropertyAddress address;
    CMIOObjectPropertyListenerProc proc;
    void *client_data;
} cmio_proc_listener_t;

typedef struct cmio_block_listener {
    bool in_use;
    CMIOObjectID object_id;
    CMIOObjectPropertyAddress address;
    dispatch_queue_t queue;
    CMIOObjectPropertyListenerBlock block;
} cmio_block_listener_t;

static pthread_mutex_t g_cmio_lock = PTHREAD_MUTEX_INITIALIZER;
static UInt32 g_allow_screen_capture = 0;
static UInt32 g_allow_wireless_screen_capture = 0;
static UInt32 g_sleeping_allowed = 1;
static UInt32 g_unloading_allowed = 1;
static cmio_proc_listener_t g_proc_listeners[CMIO_MAX_LISTENERS];
static cmio_block_listener_t g_block_listeners[CMIO_MAX_LISTENERS];

static bool cmio_scope_valid(CMIOObjectPropertyScope scope) {
    return scope == kCMIOObjectPropertyScopeGlobal ||
           scope == kCMIOObjectPropertyScopeWildcard;
}

static bool cmio_element_valid(CMIOObjectPropertyElement element) {
    return element == kCMIOObjectPropertyElementMain ||
           element == kCMIOObjectPropertyElementWildcard;
}

static bool cmio_address_matches(const CMIOObjectPropertyAddress *registered,
                                 const CMIOObjectPropertyAddress *changed) {
    if (registered->mSelector != kCMIOObjectPropertySelectorWildcard &&
        registered->mSelector != changed->mSelector) {
        return false;
    }
    if (registered->mScope != kCMIOObjectPropertyScopeWildcard &&
        registered->mScope != changed->mScope) {
        return false;
    }
    if (registered->mElement != kCMIOObjectPropertyElementWildcard &&
        registered->mElement != changed->mElement) {
        return false;
    }
    return true;
}

static bool cmio_system_property_info(const CMIOObjectPropertyAddress *address,
                                      UInt32 *out_size,
                                      Boolean *out_settable) {
    if (!address || !cmio_scope_valid(address->mScope) ||
        !cmio_element_valid(address->mElement)) {
        return false;
    }

    switch (address->mSelector) {
    case kCMIOObjectPropertyClass:
    case kCMIOObjectPropertyOwner:
    case kCMIOHardwarePropertyDefaultInputDevice:
    case kCMIOHardwarePropertyDefaultOutputDevice:
    case kCMIOHardwarePropertyProcessIsMain:
    case kCMIOHardwarePropertyProcessIsMaster:
    case kCMIOHardwarePropertyIsInitingOrExiting:
    case kCMIOHardwarePropertyUserSessionIsActiveOrHeadless:
    case kCMIOHardwarePropertySuspendedBySystem:
        *out_size = (UInt32)sizeof(UInt32);
        *out_settable = false;
        return true;

    case kCMIOObjectPropertyOwnedObjects:
    case kCMIOHardwarePropertyDevices:
        *out_size = 0;
        *out_settable = false;
        return true;

    case kCMIOHardwarePropertySleepingIsAllowed:
    case kCMIOHardwarePropertyUnloadingIsAllowed:
    case kCMIOHardwarePropertyAllowScreenCaptureDevices:
    case kCMIOHardwarePropertyAllowWirelessScreenCaptureDevices:
        *out_size = (UInt32)sizeof(UInt32);
        *out_settable = true;
        return true;

    default:
        return false;
    }
}

static void cmio_notify_listeners(CMIOObjectID object_id,
                                  const CMIOObjectPropertyAddress *changed) {
    cmio_proc_listener_t proc_snap[CMIO_MAX_LISTENERS];
    cmio_block_listener_t block_snap[CMIO_MAX_LISTENERS];
    size_t proc_count = 0;
    size_t block_count = 0;

    pthread_mutex_lock(&g_cmio_lock);
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (g_proc_listeners[i].in_use &&
            g_proc_listeners[i].object_id == object_id &&
            cmio_address_matches(&g_proc_listeners[i].address, changed)) {
            proc_snap[proc_count++] = g_proc_listeners[i];
        }
        if (g_block_listeners[i].in_use &&
            g_block_listeners[i].object_id == object_id &&
            cmio_address_matches(&g_block_listeners[i].address, changed)) {
            block_snap[block_count] = g_block_listeners[i];
            block_snap[block_count].block = Block_copy(g_block_listeners[i].block);
            if (block_snap[block_count].queue != NULL) {
                dispatch_retain(block_snap[block_count].queue);
            }
            block_count++;
        }
    }
    pthread_mutex_unlock(&g_cmio_lock);

    for (size_t i = 0; i < proc_count; i++) {
        proc_snap[i].proc(object_id, 1, changed, proc_snap[i].client_data);
    }

    for (size_t i = 0; i < block_count; i++) {
        CMIOObjectPropertyAddress addr_copy = *changed;
        CMIOObjectPropertyListenerBlock blk = block_snap[i].block;
        dispatch_queue_t q = block_snap[i].queue;
        dispatch_queue_t target =
            q != NULL ? q : dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        dispatch_async(target, ^{
            blk(1, &addr_copy);
            Block_release(blk);
        });
        if (q != NULL) {
            dispatch_release(q);
        }
    }
}

void CMIOObjectShow(CMIOObjectID objectID) {
    if (objectID == kCMIOObjectSystemObject) {
        fprintf(stderr, "CMIOObject %u: class='asys' (CMIOSystemObject)\n",
                (unsigned)objectID);
    } else {
        fprintf(stderr, "CMIOObject %u: unknown\n", (unsigned)objectID);
    }
}

Boolean CMIOObjectHasProperty(CMIOObjectID objectID,
                              const CMIOObjectPropertyAddress *address) {
    UInt32 size = 0;
    Boolean settable = false;

    if (objectID != kCMIOObjectSystemObject || address == NULL) {
        return false;
    }
    return cmio_system_property_info(address, &size, &settable) ? true : false;
}

OSStatus CMIOObjectIsPropertySettable(CMIOObjectID objectID,
                                      const CMIOObjectPropertyAddress *address,
                                      Boolean *isSettable) {
    UInt32 size = 0;
    Boolean settable = false;

    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || isSettable == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }
    if (!cmio_system_property_info(address, &size, &settable)) {
        return kCMIOHardwareUnknownPropertyError;
    }
    *isSettable = settable;
    return kCMIOHardwareNoError;
}

OSStatus CMIOObjectGetPropertyDataSize(CMIOObjectID objectID,
                                       const CMIOObjectPropertyAddress *address,
                                       UInt32 qualifierDataSize,
                                       const void *qualifierData,
                                       UInt32 *dataSize) {
    UInt32 size = 0;
    Boolean settable = false;

    (void)qualifierDataSize;
    (void)qualifierData;

    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || dataSize == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }
    if (!cmio_system_property_info(address, &size, &settable)) {
        return kCMIOHardwareUnknownPropertyError;
    }
    *dataSize = size;
    return kCMIOHardwareNoError;
}

OSStatus CMIOObjectGetPropertyData(CMIOObjectID objectID,
                                   const CMIOObjectPropertyAddress *address,
                                   UInt32 qualifierDataSize,
                                   const void *qualifierData,
                                   UInt32 dataSize,
                                   UInt32 *dataUsed,
                                   void *data) {
    UInt32 req_size = 0;
    Boolean settable = false;
    UInt32 value = 0;

    (void)qualifierDataSize;
    (void)qualifierData;

    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || dataUsed == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }
    if (!cmio_system_property_info(address, &req_size, &settable)) {
        return kCMIOHardwareUnknownPropertyError;
    }

    if (req_size == 0) {
        *dataUsed = 0;
        return kCMIOHardwareNoError;
    }

    if (dataSize < req_size || data == NULL) {
        *dataUsed = 0;
        return kCMIOHardwareBadPropertySizeError;
    }

    pthread_mutex_lock(&g_cmio_lock);
    switch (address->mSelector) {
    case kCMIOObjectPropertyClass:
        value = kCMIOSystemObjectClassID;
        break;
    case kCMIOObjectPropertyOwner:
    case kCMIOHardwarePropertyDefaultInputDevice:
    case kCMIOHardwarePropertyDefaultOutputDevice:
        value = kCMIOObjectUnknown;
        break;
    case kCMIOHardwarePropertyProcessIsMain:
    case kCMIOHardwarePropertyProcessIsMaster:
    case kCMIOHardwarePropertyUserSessionIsActiveOrHeadless:
        value = 1;
        break;
    case kCMIOHardwarePropertyIsInitingOrExiting:
    case kCMIOHardwarePropertySuspendedBySystem:
        value = 0;
        break;
    case kCMIOHardwarePropertySleepingIsAllowed:
        value = g_sleeping_allowed;
        break;
    case kCMIOHardwarePropertyUnloadingIsAllowed:
        value = g_unloading_allowed;
        break;
    case kCMIOHardwarePropertyAllowScreenCaptureDevices:
        value = g_allow_screen_capture;
        break;
    case kCMIOHardwarePropertyAllowWirelessScreenCaptureDevices:
        value = g_allow_wireless_screen_capture;
        break;
    default:
        pthread_mutex_unlock(&g_cmio_lock);
        return kCMIOHardwareUnknownPropertyError;
    }
    pthread_mutex_unlock(&g_cmio_lock);

    memcpy(data, &value, sizeof(value));
    *dataUsed = (UInt32)sizeof(value);
    return kCMIOHardwareNoError;
}

OSStatus CMIOObjectSetPropertyData(CMIOObjectID objectID,
                                   const CMIOObjectPropertyAddress *address,
                                   UInt32 qualifierDataSize,
                                   const void *qualifierData,
                                   UInt32 dataSize,
                                   const void *data) {
    UInt32 req_size = 0;
    Boolean settable = false;
    UInt32 raw_val = 0;
    UInt32 norm_val = 0;
    bool changed = false;

    (void)qualifierDataSize;
    (void)qualifierData;

    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }
    if (!cmio_system_property_info(address, &req_size, &settable)) {
        return kCMIOHardwareUnknownPropertyError;
    }
    if (!settable) {
        return kCMIOHardwareIllegalOperationError;
    }
    if (dataSize != sizeof(UInt32) || data == NULL) {
        return kCMIOHardwareBadPropertySizeError;
    }

    memcpy(&raw_val, data, sizeof(raw_val));
    norm_val = raw_val ? 1U : 0U;

    pthread_mutex_lock(&g_cmio_lock);
    switch (address->mSelector) {
    case kCMIOHardwarePropertyAllowScreenCaptureDevices:
        changed = (g_allow_screen_capture != norm_val);
        g_allow_screen_capture = norm_val;
        break;
    case kCMIOHardwarePropertyAllowWirelessScreenCaptureDevices:
        changed = (g_allow_wireless_screen_capture != norm_val);
        g_allow_wireless_screen_capture = norm_val;
        break;
    case kCMIOHardwarePropertySleepingIsAllowed:
        changed = (g_sleeping_allowed != norm_val);
        g_sleeping_allowed = norm_val;
        break;
    case kCMIOHardwarePropertyUnloadingIsAllowed:
        changed = (g_unloading_allowed != norm_val);
        g_unloading_allowed = norm_val;
        break;
    default:
        pthread_mutex_unlock(&g_cmio_lock);
        return kCMIOHardwareUnknownPropertyError;
    }
    pthread_mutex_unlock(&g_cmio_lock);

    if (changed) {
        CMIOObjectPropertyAddress notify_addr = {
            address->mSelector,
            kCMIOObjectPropertyScopeGlobal,
            kCMIOObjectPropertyElementMain
        };
        cmio_notify_listeners(objectID, &notify_addr);
    }

    return kCMIOHardwareNoError;
}

OSStatus CMIOObjectAddPropertyListener(CMIOObjectID objectID,
                                       const CMIOObjectPropertyAddress *address,
                                       CMIOObjectPropertyListenerProc listener,
                                       void *clientData) {
    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || listener == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }

    pthread_mutex_lock(&g_cmio_lock);
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (g_proc_listeners[i].in_use &&
            g_proc_listeners[i].object_id == objectID &&
            g_proc_listeners[i].address.mSelector == address->mSelector &&
            g_proc_listeners[i].address.mScope == address->mScope &&
            g_proc_listeners[i].address.mElement == address->mElement &&
            g_proc_listeners[i].proc == listener &&
            g_proc_listeners[i].client_data == clientData) {
            pthread_mutex_unlock(&g_cmio_lock);
            return kCMIOHardwareNoError;
        }
    }
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (!g_proc_listeners[i].in_use) {
            g_proc_listeners[i].in_use = true;
            g_proc_listeners[i].object_id = objectID;
            g_proc_listeners[i].address = *address;
            g_proc_listeners[i].proc = listener;
            g_proc_listeners[i].client_data = clientData;
            pthread_mutex_unlock(&g_cmio_lock);
            return kCMIOHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_cmio_lock);
    return kCMIOHardwareUnspecifiedError;
}

OSStatus CMIOObjectRemovePropertyListener(CMIOObjectID objectID,
                                          const CMIOObjectPropertyAddress *address,
                                          CMIOObjectPropertyListenerProc listener,
                                          void *clientData) {
    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || listener == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }

    pthread_mutex_lock(&g_cmio_lock);
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (g_proc_listeners[i].in_use &&
            g_proc_listeners[i].object_id == objectID &&
            g_proc_listeners[i].address.mSelector == address->mSelector &&
            g_proc_listeners[i].address.mScope == address->mScope &&
            g_proc_listeners[i].address.mElement == address->mElement &&
            g_proc_listeners[i].proc == listener &&
            g_proc_listeners[i].client_data == clientData) {
            g_proc_listeners[i].in_use = false;
            g_proc_listeners[i].proc = NULL;
            g_proc_listeners[i].client_data = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&g_cmio_lock);
    return kCMIOHardwareNoError;
}

OSStatus CMIOObjectAddPropertyListenerBlock(CMIOObjectID objectID,
                                            const CMIOObjectPropertyAddress *address,
                                            dispatch_queue_t dispatchQueue,
                                            CMIOObjectPropertyListenerBlock listener) {
    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || listener == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }

    pthread_mutex_lock(&g_cmio_lock);
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (g_block_listeners[i].in_use &&
            g_block_listeners[i].object_id == objectID &&
            g_block_listeners[i].address.mSelector == address->mSelector &&
            g_block_listeners[i].address.mScope == address->mScope &&
            g_block_listeners[i].address.mElement == address->mElement &&
            g_block_listeners[i].queue == dispatchQueue &&
            g_block_listeners[i].block == listener) {
            pthread_mutex_unlock(&g_cmio_lock);
            return kCMIOHardwareNoError;
        }
    }
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (!g_block_listeners[i].in_use) {
            g_block_listeners[i].in_use = true;
            g_block_listeners[i].object_id = objectID;
            g_block_listeners[i].address = *address;
            g_block_listeners[i].queue = dispatchQueue;
            if (dispatchQueue != NULL) {
                dispatch_retain(dispatchQueue);
            }
            g_block_listeners[i].block = Block_copy(listener);
            pthread_mutex_unlock(&g_cmio_lock);
            return kCMIOHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_cmio_lock);
    return kCMIOHardwareUnspecifiedError;
}

OSStatus CMIOObjectRemovePropertyListenerBlock(CMIOObjectID objectID,
                                               const CMIOObjectPropertyAddress *address,
                                               dispatch_queue_t dispatchQueue,
                                               CMIOObjectPropertyListenerBlock listener) {
    CMIOObjectPropertyListenerBlock old_block = NULL;
    dispatch_queue_t old_queue = NULL;

    if (objectID != kCMIOObjectSystemObject) {
        return kCMIOHardwareBadObjectError;
    }
    if (address == NULL || listener == NULL) {
        return kCMIOHardwareIllegalOperationError;
    }

    pthread_mutex_lock(&g_cmio_lock);
    for (size_t i = 0; i < CMIO_MAX_LISTENERS; i++) {
        if (g_block_listeners[i].in_use &&
            g_block_listeners[i].object_id == objectID &&
            g_block_listeners[i].address.mSelector == address->mSelector &&
            g_block_listeners[i].address.mScope == address->mScope &&
            g_block_listeners[i].address.mElement == address->mElement &&
            g_block_listeners[i].queue == dispatchQueue &&
            g_block_listeners[i].block == listener) {
            g_block_listeners[i].in_use = false;
            old_block = g_block_listeners[i].block;
            old_queue = g_block_listeners[i].queue;
            g_block_listeners[i].block = NULL;
            g_block_listeners[i].queue = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&g_cmio_lock);

    if (old_block != NULL) {
        Block_release(old_block);
    }
    if (old_queue != NULL) {
        dispatch_release(old_queue);
    }
    return kCMIOHardwareNoError;
}
