/* SPDX-License-Identifier: MPL-2.0 */
#include "CoreServices.h"
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(AEDesc) == 12, "AEDesc must be 12 bytes (mac68k packed)");
_Static_assert(offsetof(AEDesc, dataHandle) == 4, "AEDesc.dataHandle must be at offset 4");
_Static_assert(sizeof(AppleEvent) == 12, "AppleEvent must be 12 bytes");
_Static_assert(sizeof(AESendMode) == 4, "AESendMode must be 4 bytes");
_Static_assert(sizeof(AESendPriority) == 2, "AESendPriority must be 2 bytes");
_Static_assert(sizeof(DescType) == 4, "DescType must be 4 bytes");
_Static_assert(sizeof(AEKeyword) == 4, "AEKeyword must be 4 bytes");

/*
 * In-process AEDesc / AERecord / AppleEvent storage layout.
 * AEDataStorage is a Handle (char **).
 * - Raw descriptors (AECreateDesc, AEGetParamDesc) point *dataHandle to an
 *   eden_ae_blob_t (magic 'EDAB') carrying the exact byte length and payload.
 * - Records and AppleEvents (AECreateAppleEvent, AEStreamClose) point
 *   *dataHandle to an eden_ae_record_t (magic 'EDAE') holding key/value params.
 */
#define EDEN_AE_RECORD_MAGIC 0x45444145U /* 'EDAE' */
#define EDEN_AE_BLOB_MAGIC   0x45444142U /* 'EDAB' */

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint8_t data[];
} eden_ae_blob_t;

typedef struct {
    AEKeyword keyword;
    DescType type;
    uint32_t dataSize;
    uint8_t *data;
} eden_ae_param_t;

typedef struct {
    uint32_t magic;
    uint32_t count;
    uint32_t capacity;
    eden_ae_param_t *params;
    AEEventClass eventClass;
    AEEventID eventID;
    AEReturnID returnID;
    AETransactionID transactionID;
    DescType targetType;
    uint32_t targetSize;
    uint8_t *targetData;
} eden_ae_record_t;

struct OpaqueAEStreamRef {
    AppleEvent event;
    OSStatus err;
};

static OSErr ae_alloc_blob(DescType typeCode, const void *dataPtr, Size dataSize, AEDesc *result) {
    if (result == NULL || dataSize < 0) {
        return (OSErr)paramErr;
    }
    if (dataSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }

    AEDataStorage handle = (AEDataStorage)malloc(sizeof(AEDataStorageType));
    if (handle == NULL) {
        return -108; /* memFullErr */
    }

    eden_ae_blob_t *blob = (eden_ae_blob_t *)malloc(sizeof(eden_ae_blob_t) + (size_t)dataSize);
    if (blob == NULL) {
        free(handle);
        return -108;
    }

    blob->magic = EDEN_AE_BLOB_MAGIC;
    blob->size = (uint32_t)dataSize;
    if (dataSize > 0) {
        memcpy(blob->data, dataPtr, (size_t)dataSize);
    }

    *handle = (AEDataStorageType)blob;
    result->descriptorType = typeCode;
    result->dataHandle = handle;
    return (OSErr)noErr;
}

static eden_ae_record_t *ae_get_record(const AppleEvent *ev) {
    if (ev == NULL || ev->dataHandle == NULL) {
        return NULL;
    }
    if (ev->descriptorType != typeAppleEvent && ev->descriptorType != typeAERecord) {
        return NULL;
    }
    void *storagePtr = *(void **)ev->dataHandle;
    if (storagePtr == NULL) {
        return NULL;
    }
    eden_ae_record_t *rec = (eden_ae_record_t *)storagePtr;
    if (rec->magic != EDEN_AE_RECORD_MAGIC) {
        return NULL;
    }
    return rec;
}

OSErr AECreateDesc(DescType typeCode, const void *dataPtr, Size dataSize, AEDesc *result) {
    if (result == NULL) {
        return (OSErr)paramErr;
    }
    result->descriptorType = typeNull;
    result->dataHandle = NULL;
    if (typeCode == typeNull && dataSize == 0) {
        return (OSErr)noErr;
    }
    return ae_alloc_blob(typeCode, dataPtr, dataSize, result);
}

OSErr AEDisposeDesc(AEDesc *theAEDesc) {
    if (theAEDesc == NULL) {
        return (OSErr)noErr;
    }
    if (theAEDesc->dataHandle != NULL) {
        void *storagePtr = *(void **)theAEDesc->dataHandle;
        if (storagePtr != NULL) {
            uint32_t magic = *(const uint32_t *)storagePtr;
            if (magic == EDEN_AE_RECORD_MAGIC) {
                eden_ae_record_t *rec = (eden_ae_record_t *)storagePtr;
                if (rec->params != NULL) {
                    for (uint32_t i = 0; i < rec->count; i++) {
                        free(rec->params[i].data);
                    }
                    free(rec->params);
                }
                free(rec->targetData);
                free(rec);
            } else {
                /* Covers eden_ae_blob_t ('EDAB') and any raw heap allocation. */
                free(storagePtr);
            }
        }
        free(theAEDesc->dataHandle);
    }
    theAEDesc->descriptorType = typeNull;
    theAEDesc->dataHandle = NULL;
    return (OSErr)noErr;
}

Size AEGetDescDataSize(const AEDesc *theAEDesc) {
    if (theAEDesc == NULL || theAEDesc->descriptorType == typeNull ||
        theAEDesc->dataHandle == NULL) {
        return 0;
    }
    const void *storagePtr = *(const void *const *)theAEDesc->dataHandle;
    if (storagePtr == NULL) {
        return 0;
    }
    uint32_t magic = *(const uint32_t *)storagePtr;
    if (magic == EDEN_AE_BLOB_MAGIC) {
        const eden_ae_blob_t *blob = (const eden_ae_blob_t *)storagePtr;
        return (Size)blob->size;
    }
    return 0;
}

OSErr AEGetDescData(const AEDesc *theAEDesc, void *dataPtr, Size maximumSize) {
    if (theAEDesc == NULL || maximumSize < 0) {
        return (OSErr)paramErr;
    }
    if (maximumSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }
    if (theAEDesc->descriptorType == typeNull || theAEDesc->dataHandle == NULL) {
        return (OSErr)noErr;
    }
    const void *storagePtr = *(const void *const *)theAEDesc->dataHandle;
    if (storagePtr == NULL) {
        return (OSErr)noErr;
    }
    uint32_t magic = *(const uint32_t *)storagePtr;
    if (magic == EDEN_AE_BLOB_MAGIC) {
        const eden_ae_blob_t *blob = (const eden_ae_blob_t *)storagePtr;
        Size copyLen = (Size)blob->size;
        if (copyLen > maximumSize) {
            copyLen = maximumSize;
        }
        if (copyLen > 0) {
            memcpy(dataPtr, blob->data, (size_t)copyLen);
        }
        return (OSErr)noErr;
    }
    return (OSErr)errAENotAEDesc;
}

OSErr AECreateAppleEvent(AEEventClass theAEEventClass,
                         AEEventID theAEEventID,
                         const AEAddressDesc *target,
                         AEReturnID returnID,
                         AETransactionID transactionID,
                         AppleEvent *result) {
    if (result == NULL) {
        return (OSErr)paramErr;
    }
    result->descriptorType = typeNull;
    result->dataHandle = NULL;

    AEDataStorage handle = (AEDataStorage)malloc(sizeof(AEDataStorageType));
    if (handle == NULL) {
        return -108;
    }

    eden_ae_record_t *rec = (eden_ae_record_t *)calloc(1, sizeof(eden_ae_record_t));
    if (rec == NULL) {
        free(handle);
        return -108;
    }

    rec->magic = EDEN_AE_RECORD_MAGIC;
    rec->eventClass = theAEEventClass;
    rec->eventID = theAEEventID;
    rec->returnID = returnID;
    rec->transactionID = transactionID;
    rec->targetType = typeNull;

    if (target != NULL && target->descriptorType != typeNull) {
        rec->targetType = target->descriptorType;
        Size tSize = AEGetDescDataSize(target);
        if (tSize > 0) {
            rec->targetData = (uint8_t *)malloc((size_t)tSize);
            if (rec->targetData == NULL) {
                free(rec);
                free(handle);
                return -108;
            }
            if (AEGetDescData(target, rec->targetData, tSize) == noErr) {
                rec->targetSize = (uint32_t)tSize;
            }
        }
    }

    *handle = (AEDataStorageType)rec;
    result->descriptorType = typeAppleEvent;
    result->dataHandle = handle;
    return (OSErr)noErr;
}

OSErr AEPutParamPtr(AppleEvent *theAppleEvent,
                    AEKeyword theAEKeyword,
                    DescType typeCode,
                    const void *dataPtr,
                    Size dataSize) {
    if (theAppleEvent == NULL || dataSize < 0) {
        return (OSErr)paramErr;
    }
    if (dataSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }

    eden_ae_record_t *rec = ae_get_record(theAppleEvent);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }

    uint8_t *copy = NULL;
    if (dataSize > 0) {
        copy = (uint8_t *)malloc((size_t)dataSize);
        if (copy == NULL) {
            return -108;
        }
        memcpy(copy, dataPtr, (size_t)dataSize);
    }

    for (uint32_t i = 0; i < rec->count; i++) {
        if (rec->params[i].keyword == theAEKeyword) {
            free(rec->params[i].data);
            rec->params[i].type = typeCode;
            rec->params[i].dataSize = (uint32_t)dataSize;
            rec->params[i].data = copy;
            return (OSErr)noErr;
        }
    }

    if (rec->count >= rec->capacity) {
        uint32_t newCap = rec->capacity ? rec->capacity * 2 : 8;
        eden_ae_param_t *grown =
            (eden_ae_param_t *)realloc(rec->params, (size_t)newCap * sizeof(eden_ae_param_t));
        if (grown == NULL) {
            free(copy);
            return -108;
        }
        rec->params = grown;
        rec->capacity = newCap;
    }

    eden_ae_param_t *slot = &rec->params[rec->count++];
    slot->keyword = theAEKeyword;
    slot->type = typeCode;
    slot->dataSize = (uint32_t)dataSize;
    slot->data = copy;
    return (OSErr)noErr;
}

OSErr AEPutParamDesc(AppleEvent *theAppleEvent, AEKeyword theAEKeyword, const AEDesc *theAEDesc) {
    if (theAppleEvent == NULL || theAEDesc == NULL) {
        return (OSErr)paramErr;
    }
    if (ae_get_record(theAppleEvent) == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    if (theAEDesc->descriptorType == typeNull || theAEDesc->dataHandle == NULL) {
        return AEPutParamPtr(theAppleEvent, theAEKeyword, theAEDesc->descriptorType, NULL, 0);
    }
    const void *storagePtr = *(const void *const *)theAEDesc->dataHandle;
    if (storagePtr == NULL) {
        return AEPutParamPtr(theAppleEvent, theAEKeyword, theAEDesc->descriptorType, NULL, 0);
    }
    uint32_t magic = *(const uint32_t *)storagePtr;
    if (magic == EDEN_AE_BLOB_MAGIC) {
        const eden_ae_blob_t *blob = (const eden_ae_blob_t *)storagePtr;
        return AEPutParamPtr(theAppleEvent, theAEKeyword, theAEDesc->descriptorType, blob->data,
                             (Size)blob->size);
    }
    return (OSErr)errAENotAEDesc;
}

OSErr AEGetParamDesc(const AppleEvent *theAppleEvent,
                     AEKeyword theAEKeyword,
                     DescType desiredType,
                     AEDesc *result) {
    if (theAppleEvent == NULL || result == NULL) {
        return (OSErr)paramErr;
    }

    result->descriptorType = typeNull;
    result->dataHandle = NULL;

    eden_ae_record_t *rec = ae_get_record(theAppleEvent);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }

    for (uint32_t i = 0; i < rec->count; i++) {
        const eden_ae_param_t *p = &rec->params[i];
        if (p->keyword != theAEKeyword) {
            continue;
        }
        if (desiredType != typeWildCard && p->type != desiredType) {
            return (OSErr)errAEWrongDataType;
        }
        return ae_alloc_blob(p->type, p->data, (Size)p->dataSize, result);
    }

    return (OSErr)errAEDescNotFound;
}

OSErr AEGetParamPtr(const AppleEvent *theAppleEvent,
                    AEKeyword theAEKeyword,
                    DescType desiredType,
                    DescType *actualType,
                    void *dataPtr,
                    Size maximumSize,
                    Size *actualSize) {
    if (theAppleEvent == NULL || maximumSize < 0) {
        return (OSErr)paramErr;
    }
    if (maximumSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }

    eden_ae_record_t *rec = ae_get_record(theAppleEvent);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }

    for (uint32_t i = 0; i < rec->count; i++) {
        const eden_ae_param_t *p = &rec->params[i];
        if (p->keyword != theAEKeyword) {
            continue;
        }
        if (desiredType != typeWildCard && p->type != desiredType) {
            return (OSErr)errAEWrongDataType;
        }
        if (actualType != NULL) {
            *actualType = p->type;
        }
        if (actualSize != NULL) {
            *actualSize = (Size)p->dataSize;
        }
        Size copyLen = (Size)p->dataSize;
        if (copyLen > maximumSize) {
            copyLen = maximumSize;
        }
        if (copyLen > 0 && p->data != NULL) {
            memcpy(dataPtr, p->data, (size_t)copyLen);
        }
        return (OSErr)noErr;
    }

    return (OSErr)errAEDescNotFound;
}

/* =========================================================================
 * In-process Apple Event Handler Table
 * ========================================================================= */
typedef struct {
    AEEventClass eventClass;
    AEEventID eventID;
    AEEventHandlerUPP handler;
    SRefCon refcon;
    Boolean isSysHandler;
} eden_ae_handler_entry_t;

static pthread_mutex_t s_ae_handler_lock = PTHREAD_MUTEX_INITIALIZER;
static eden_ae_handler_entry_t *s_ae_handlers = NULL;
static uint32_t s_ae_handler_count = 0;
static uint32_t s_ae_handler_cap = 0;

OSErr AEInstallEventHandler(AEEventClass theAEEventClass,
                            AEEventID theAEEventID,
                            AEEventHandlerUPP handler,
                            SRefCon handlerRefcon,
                            Boolean isSysHandler) {
    if (handler == NULL) {
        return (OSErr)paramErr;
    }

    Boolean sys = isSysHandler ? 1 : 0;
    pthread_mutex_lock(&s_ae_handler_lock);

    for (uint32_t i = 0; i < s_ae_handler_count; i++) {
        if (s_ae_handlers[i].eventClass == theAEEventClass &&
            s_ae_handlers[i].eventID == theAEEventID && s_ae_handlers[i].isSysHandler == sys) {
            s_ae_handlers[i].handler = handler;
            s_ae_handlers[i].refcon = handlerRefcon;
            pthread_mutex_unlock(&s_ae_handler_lock);
            return (OSErr)noErr;
        }
    }

    if (s_ae_handler_count >= s_ae_handler_cap) {
        uint32_t newCap = s_ae_handler_cap ? s_ae_handler_cap * 2 : 16;
        eden_ae_handler_entry_t *grown = (eden_ae_handler_entry_t *)realloc(
            s_ae_handlers, (size_t)newCap * sizeof(eden_ae_handler_entry_t));
        if (grown == NULL) {
            pthread_mutex_unlock(&s_ae_handler_lock);
            return -108;
        }
        s_ae_handlers = grown;
        s_ae_handler_cap = newCap;
    }

    eden_ae_handler_entry_t *e = &s_ae_handlers[s_ae_handler_count++];
    e->eventClass = theAEEventClass;
    e->eventID = theAEEventID;
    e->handler = handler;
    e->refcon = handlerRefcon;
    e->isSysHandler = sys;

    pthread_mutex_unlock(&s_ae_handler_lock);
    return (OSErr)noErr;
}

OSErr AERemoveEventHandler(AEEventClass theAEEventClass,
                           AEEventID theAEEventID,
                           AEEventHandlerUPP handler,
                           Boolean isSysHandler) {
    Boolean sys = isSysHandler ? 1 : 0;
    pthread_mutex_lock(&s_ae_handler_lock);

    for (uint32_t i = 0; i < s_ae_handler_count; i++) {
        if (s_ae_handlers[i].eventClass == theAEEventClass &&
            s_ae_handlers[i].eventID == theAEEventID && s_ae_handlers[i].isSysHandler == sys &&
            (handler == NULL || s_ae_handlers[i].handler == handler)) {
            if (i + 1 < s_ae_handler_count) {
                s_ae_handlers[i] = s_ae_handlers[s_ae_handler_count - 1];
            }
            s_ae_handler_count--;
            pthread_mutex_unlock(&s_ae_handler_lock);
            return (OSErr)noErr;
        }
    }

    pthread_mutex_unlock(&s_ae_handler_lock);
    return (OSErr)errAEHandlerNotFound;
}

OSStatus AEDeterminePermissionToAutomateTarget(const AEAddressDesc *target,
                                               AEEventClass theAEEventClass,
                                               AEEventID theAEEventID,
                                               Boolean askUserIfNeeded) {
    (void)theAEEventClass;
    (void)theAEEventID;
    (void)askUserIfNeeded;

    if (target == NULL) {
        return paramErr;
    }
    /* FREEDOM: EdenOS permits user-initiated automation without TCC prompts or blocks. */
    return noErr;
}

/* =========================================================================
 * AEStream API (AEHelpers.h)
 * ========================================================================= */
AEStreamRef AEStreamCreateEvent(AEEventClass clazz,
                                AEEventID id,
                                DescType targetType,
                                const void *targetData,
                                Size targetLength,
                                SInt16 returnID,
                                SInt32 transactionID) {
    struct OpaqueAEStreamRef *stream =
        (struct OpaqueAEStreamRef *)calloc(1, sizeof(struct OpaqueAEStreamRef));
    if (stream == NULL) {
        return NULL;
    }

    AEAddressDesc target = {typeNull, NULL};
    const AEAddressDesc *targetPtr = NULL;
    if (targetType != typeNull && targetLength > 0 && targetData != NULL) {
        if (AECreateDesc(targetType, targetData, targetLength, &target) == noErr) {
            targetPtr = &target;
        }
    }

    OSErr rc = AECreateAppleEvent(clazz, id, targetPtr, returnID, transactionID, &stream->event);
    if (targetPtr != NULL) {
        (void)AEDisposeDesc(&target);
    }
    if (rc != noErr) {
        free(stream);
        return NULL;
    }

    stream->err = noErr;
    return stream;
}

OSStatus AEStreamWriteKeyDesc(AEStreamRef ref,
                              AEKeyword key,
                              DescType newType,
                              const void *data,
                              Size length) {
    if (ref == NULL) {
        return paramErr;
    }
    if (ref->err != noErr) {
        return ref->err;
    }
    OSErr rc = AEPutParamPtr(&ref->event, key, newType, data, length);
    if (rc != noErr) {
        ref->err = rc;
    }
    return (OSStatus)rc;
}

OSStatus AEStreamClose(AEStreamRef ref, AEDesc *desc) {
    if (ref == NULL) {
        return paramErr;
    }
    OSStatus status = ref->err;
    if (status == noErr && desc != NULL) {
        *desc = ref->event;
        ref->event.descriptorType = typeNull;
        ref->event.dataHandle = NULL;
    } else {
        (void)AEDisposeDesc(&ref->event);
        if (desc != NULL) {
            desc->descriptorType = typeNull;
            desc->dataHandle = NULL;
        }
    }
    free(ref);
    return status;
}

OSStatus AESendMessage(const AppleEvent *event,
                       AppleEvent *reply,
                       AESendMode sendMode,
                       long timeOutInTicks) {
    (void)sendMode;
    (void)timeOutInTicks;

    if (reply != NULL) {
        reply->descriptorType = typeNull;
        reply->dataHandle = NULL;
    }
    if (event == NULL) {
        return paramErr;
    }
    if (event->descriptorType != typeAppleEvent || event->dataHandle == NULL) {
        return errAENotAEDesc;
    }

    /* No Mach AppleEvents server/target process is registered in-process. */
    return procNotFound;
}
