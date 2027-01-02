/* SPDX-License-Identifier: MPL-2.0 */
#include "CoreServices.h"
#include "AEIPC.h"
#include <CoreFoundation/CFMessagePort.h>
#include <CoreFoundation/CFRunLoop.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef CFDataRef (*eden_ae_port_callout_ex)(CFMessagePortRef local, SInt32 msgid, CFDataRef data,
                                             void *info, void *trailer, uintptr_t unused);
extern CFMessagePortRef _CFMessagePortCreateLocalEx(CFAllocatorRef allocator, CFStringRef name,
                                                    Boolean perPID, uintptr_t unused,
                                                    eden_ae_port_callout_ex calloutEx,
                                                    CFMessagePortContext *context,
                                                    Boolean *shouldFreeInfo);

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

/* Current-process PSN lowLongOfPSN constant (Processes.h: kCurrentProcess = 2). */
#define EDEN_AE_CURRENT_PROCESS_PSN 2U

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint8_t data[];
} eden_ae_blob_t;

typedef struct eden_ae_record eden_ae_record_t;

typedef struct {
    AEKeyword keyword;
    DescType type;
    uint32_t dataSize;
    uint8_t *data;
    eden_ae_record_t *nestedRecord;
} eden_ae_param_t;

struct eden_ae_record {
    uint32_t magic;
    uint32_t count;
    uint32_t capacity;
    eden_ae_param_t *params;
    uint32_t attrCount;
    uint32_t attrCapacity;
    eden_ae_param_t *attrs;
    AEEventClass eventClass;
    AEEventID eventID;
    AEReturnID returnID;
    AETransactionID transactionID;
    DescType targetType;
    uint32_t targetSize;
    uint8_t *targetData;
};

struct OpaqueAEStreamRef {
    AppleEvent event;
    OSStatus err;
};

static void ae_free_record(eden_ae_record_t *rec) {
    if (rec == NULL) {
        return;
    }
    if (rec->params != NULL) {
        for (uint32_t i = 0; i < rec->count; i++) {
            free(rec->params[i].data);
            ae_free_record(rec->params[i].nestedRecord);
        }
        free(rec->params);
    }
    if (rec->attrs != NULL) {
        for (uint32_t i = 0; i < rec->attrCount; i++) {
            free(rec->attrs[i].data);
            ae_free_record(rec->attrs[i].nestedRecord);
        }
        free(rec->attrs);
    }
    free(rec->targetData);
    free(rec);
}

static eden_ae_record_t *ae_clone_record(const eden_ae_record_t *src) {
    if (src == NULL) {
        return NULL;
    }
    eden_ae_record_t *dst = (eden_ae_record_t *)calloc(1, sizeof(eden_ae_record_t));
    if (dst == NULL) {
        return NULL;
    }

    dst->magic = EDEN_AE_RECORD_MAGIC;
    dst->eventClass = src->eventClass;
    dst->eventID = src->eventID;
    dst->returnID = src->returnID;
    dst->transactionID = src->transactionID;
    dst->targetType = src->targetType;

    if (src->targetSize > 0 && src->targetData != NULL) {
        dst->targetData = (uint8_t *)malloc((size_t)src->targetSize);
        if (dst->targetData == NULL) {
            ae_free_record(dst);
            return NULL;
        }
        memcpy(dst->targetData, src->targetData, (size_t)src->targetSize);
        dst->targetSize = src->targetSize;
    }

    if (src->count > 0 && src->params != NULL) {
        dst->params = (eden_ae_param_t *)calloc((size_t)src->count, sizeof(eden_ae_param_t));
        if (dst->params == NULL) {
            ae_free_record(dst);
            return NULL;
        }
        dst->capacity = src->count;
        for (uint32_t i = 0; i < src->count; i++) {
            const eden_ae_param_t *sp = &src->params[i];
            eden_ae_param_t *dp = &dst->params[i];
            dp->keyword = sp->keyword;
            dp->type = sp->type;
            if (sp->nestedRecord != NULL) {
                dp->nestedRecord = ae_clone_record(sp->nestedRecord);
                if (dp->nestedRecord == NULL) {
                    dst->count = i;
                    ae_free_record(dst);
                    return NULL;
                }
            } else if (sp->dataSize > 0 && sp->data != NULL) {
                dp->data = (uint8_t *)malloc((size_t)sp->dataSize);
                if (dp->data == NULL) {
                    dst->count = i;
                    ae_free_record(dst);
                    return NULL;
                }
                memcpy(dp->data, sp->data, (size_t)sp->dataSize);
                dp->dataSize = sp->dataSize;
            }
            dst->count = i + 1;
        }
    }

    if (src->attrCount > 0 && src->attrs != NULL) {
        dst->attrs = (eden_ae_param_t *)calloc((size_t)src->attrCount, sizeof(eden_ae_param_t));
        if (dst->attrs == NULL) {
            ae_free_record(dst);
            return NULL;
        }
        dst->attrCapacity = src->attrCount;
        for (uint32_t i = 0; i < src->attrCount; i++) {
            const eden_ae_param_t *sp = &src->attrs[i];
            eden_ae_param_t *dp = &dst->attrs[i];
            dp->keyword = sp->keyword;
            dp->type = sp->type;
            if (sp->nestedRecord != NULL) {
                dp->nestedRecord = ae_clone_record(sp->nestedRecord);
                if (dp->nestedRecord == NULL) {
                    dst->attrCount = i;
                    ae_free_record(dst);
                    return NULL;
                }
            } else if (sp->dataSize > 0 && sp->data != NULL) {
                dp->data = (uint8_t *)malloc((size_t)sp->dataSize);
                if (dp->data == NULL) {
                    dst->attrCount = i;
                    ae_free_record(dst);
                    return NULL;
                }
                memcpy(dp->data, sp->data, (size_t)sp->dataSize);
                dp->dataSize = sp->dataSize;
            }
            dst->attrCount = i + 1;
        }
    }

    return dst;
}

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

static OSErr ae_alloc_record_desc(DescType typeCode, eden_ae_record_t *rec, AEDesc *result) {
    if (result == NULL || rec == NULL) {
        return (OSErr)paramErr;
    }
    AEDataStorage handle = (AEDataStorage)malloc(sizeof(AEDataStorageType));
    if (handle == NULL) {
        return -108;
    }
    *handle = (AEDataStorageType)rec;
    result->descriptorType = typeCode;
    result->dataHandle = handle;
    return (OSErr)noErr;
}

static eden_ae_record_t *ae_get_record(const AppleEvent *ev) {
    if (ev == NULL || ev->dataHandle == NULL) {
        return NULL;
    }
    if (ev->descriptorType != typeAppleEvent && ev->descriptorType != typeAERecord &&
        ev->descriptorType != typeAEList) {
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

static OSErr ae_coerce_scalar_or_text(DescType srcType,
                                      const uint8_t *srcData,
                                      uint32_t srcSize,
                                      DescType desiredType,
                                      DescType *outType,
                                      uint8_t *scalarBuf,
                                      const uint8_t **outPtr,
                                      uint32_t *outSize) {
    if (desiredType == typeWildCard || desiredType == srcType) {
        *outType = srcType;
        *outPtr = srcData;
        *outSize = srcSize;
        return (OSErr)noErr;
    }

    /* Text coercion: typeUTF8Text <-> typeChar */
    if ((srcType == typeUTF8Text && desiredType == typeChar) ||
        (srcType == typeChar && desiredType == typeUTF8Text)) {
        *outType = desiredType;
        *outPtr = srcData;
        *outSize = srcSize;
        return (OSErr)noErr;
    }

    /* typeSInt32 -> typeSInt64 / typeBoolean */
    if (srcType == typeSInt32 && srcSize == sizeof(int32_t) && srcData != NULL) {
        int32_t v32 = 0;
        memcpy(&v32, srcData, sizeof(v32));
        if (desiredType == typeSInt64) {
            int64_t v64 = (int64_t)v32;
            memcpy(scalarBuf, &v64, sizeof(v64));
            *outType = typeSInt64;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v64);
            return (OSErr)noErr;
        }
        if (desiredType == typeBoolean) {
            if (v32 != 0 && v32 != 1) {
                return (OSErr)errAECoercionFail;
            }
            Boolean vb = (Boolean)(v32 != 0 ? 1 : 0);
            memcpy(scalarBuf, &vb, sizeof(vb));
            *outType = typeBoolean;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(vb);
            return (OSErr)noErr;
        }
    }

    /* typeSInt64 -> typeSInt32 / typeBoolean */
    if (srcType == typeSInt64 && srcSize == sizeof(int64_t) && srcData != NULL) {
        int64_t v64 = 0;
        memcpy(&v64, srcData, sizeof(v64));
        if (desiredType == typeSInt32) {
            if (v64 < (int64_t)INT32_MIN || v64 > (int64_t)INT32_MAX) {
                return (OSErr)errAECoercionFail;
            }
            int32_t v32 = (int32_t)v64;
            memcpy(scalarBuf, &v32, sizeof(v32));
            *outType = typeSInt32;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v32);
            return (OSErr)noErr;
        }
        if (desiredType == typeBoolean) {
            if (v64 != 0 && v64 != 1) {
                return (OSErr)errAECoercionFail;
            }
            Boolean vb = (Boolean)(v64 != 0 ? 1 : 0);
            memcpy(scalarBuf, &vb, sizeof(vb));
            *outType = typeBoolean;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(vb);
            return (OSErr)noErr;
        }
    }

    /* typeBoolean -> typeSInt32 / typeSInt64 */
    if (srcType == typeBoolean && srcSize == sizeof(Boolean) && srcData != NULL) {
        Boolean vb = 0;
        memcpy(&vb, srcData, sizeof(vb));
        if (desiredType == typeSInt32) {
            int32_t v32 = vb ? 1 : 0;
            memcpy(scalarBuf, &v32, sizeof(v32));
            *outType = typeSInt32;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v32);
            return (OSErr)noErr;
        }
        if (desiredType == typeSInt64) {
            int64_t v64 = vb ? 1 : 0;
            memcpy(scalarBuf, &v64, sizeof(v64));
            *outType = typeSInt64;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v64);
            return (OSErr)noErr;
        }
    }

    /* typeTrue / typeFalse -> typeBoolean / typeSInt32 / typeSInt64 */
    if (srcType == typeTrue || srcType == typeFalse) {
        int bval = (srcType == typeTrue) ? 1 : 0;
        if (desiredType == typeBoolean) {
            Boolean vb = (Boolean)bval;
            memcpy(scalarBuf, &vb, sizeof(vb));
            *outType = typeBoolean;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(vb);
            return (OSErr)noErr;
        }
        if (desiredType == typeSInt32) {
            int32_t v32 = bval;
            memcpy(scalarBuf, &v32, sizeof(v32));
            *outType = typeSInt32;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v32);
            return (OSErr)noErr;
        }
        if (desiredType == typeSInt64) {
            int64_t v64 = bval;
            memcpy(scalarBuf, &v64, sizeof(v64));
            *outType = typeSInt64;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v64);
            return (OSErr)noErr;
        }
    }

    /* typeSInt16 -> typeSInt32 / typeSInt64 */
    if (srcType == typeSInt16 && srcSize == sizeof(int16_t) && srcData != NULL) {
        int16_t v16 = 0;
        memcpy(&v16, srcData, sizeof(v16));
        if (desiredType == typeSInt32) {
            int32_t v32 = (int32_t)v16;
            memcpy(scalarBuf, &v32, sizeof(v32));
            *outType = typeSInt32;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v32);
            return (OSErr)noErr;
        }
        if (desiredType == typeSInt64) {
            int64_t v64 = (int64_t)v16;
            memcpy(scalarBuf, &v64, sizeof(v64));
            *outType = typeSInt64;
            *outPtr = scalarBuf;
            *outSize = (uint32_t)sizeof(v64);
            return (OSErr)noErr;
        }
    }

    return (OSErr)errAECoercionFail;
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

void AEInitializeDesc(AEDesc *desc) {
    if (desc != NULL) {
        desc->descriptorType = typeNull;
        desc->dataHandle = NULL;
    }
}

OSErr AEDuplicateDesc(const AEDesc *theAEDesc, AEDesc *result) {
    if (theAEDesc == NULL || result == NULL) {
        return (OSErr)paramErr;
    }
    result->descriptorType = typeNull;
    result->dataHandle = NULL;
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
        return ae_alloc_blob(theAEDesc->descriptorType, blob->data,
                             (Size)blob->size, result);
    }
    if (magic == EDEN_AE_RECORD_MAGIC) {
        eden_ae_record_t *cloned = ae_clone_record((const eden_ae_record_t *)storagePtr);
        if (cloned == NULL) {
            return -108;
        }
        OSErr rc = ae_alloc_record_desc(theAEDesc->descriptorType, cloned, result);
        if (rc != noErr) {
            ae_free_record(cloned);
        }
        return rc;
    }
    return (OSErr)errAENotAEDesc;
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
                ae_free_record((eden_ae_record_t *)storagePtr);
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

static OSErr ae_put_param_slot(eden_ae_record_t *rec,
                               AEKeyword theAEKeyword,
                               DescType typeCode,
                               uint8_t *ownedData,
                               uint32_t dataSize,
                               eden_ae_record_t *ownedNested) {
    for (uint32_t i = 0; i < rec->count; i++) {
        if (rec->params[i].keyword == theAEKeyword) {
            free(rec->params[i].data);
            ae_free_record(rec->params[i].nestedRecord);
            rec->params[i].type = typeCode;
            rec->params[i].dataSize = dataSize;
            rec->params[i].data = ownedData;
            rec->params[i].nestedRecord = ownedNested;
            return (OSErr)noErr;
        }
    }

    if (rec->count >= rec->capacity) {
        uint32_t newCap = rec->capacity ? rec->capacity * 2 : 8;
        eden_ae_param_t *grown =
            (eden_ae_param_t *)realloc(rec->params, (size_t)newCap * sizeof(eden_ae_param_t));
        if (grown == NULL) {
            free(ownedData);
            ae_free_record(ownedNested);
            return -108;
        }
        rec->params = grown;
        rec->capacity = newCap;
    }

    eden_ae_param_t *slot = &rec->params[rec->count++];
    slot->keyword = theAEKeyword;
    slot->type = typeCode;
    slot->dataSize = dataSize;
    slot->data = ownedData;
    slot->nestedRecord = ownedNested;
    return (OSErr)noErr;
}

static OSErr ae_list_append_owned(eden_ae_record_t *rec, AEKeyword theAEKeyword, DescType typeCode,
                                  uint8_t *ownedData, uint32_t dataSize) {
    if (rec == NULL) {
        free(ownedData);
        return (OSErr)paramErr;
    }
    if (rec->count >= rec->capacity) {
        uint32_t newCap = rec->capacity ? rec->capacity * 2 : 8;
        eden_ae_param_t *grown =
            (eden_ae_param_t *)realloc(rec->params, (size_t)newCap * sizeof(eden_ae_param_t));
        if (grown == NULL) {
            free(ownedData);
            return -108;
        }
        rec->params = grown;
        rec->capacity = newCap;
    }
    eden_ae_param_t *slot = &rec->params[rec->count++];
    slot->keyword = theAEKeyword;
    slot->type = typeCode;
    slot->dataSize = dataSize;
    slot->data = ownedData;
    slot->nestedRecord = NULL;
    return (OSErr)noErr;
}

static OSErr ae_put_attr_slot(eden_ae_record_t *rec,
                              AEKeyword theAEKeyword,
                              DescType typeCode,
                              uint8_t *ownedData,
                              uint32_t dataSize,
                              eden_ae_record_t *ownedNested) {
    for (uint32_t i = 0; i < rec->attrCount; i++) {
        if (rec->attrs[i].keyword == theAEKeyword) {
            free(rec->attrs[i].data);
            ae_free_record(rec->attrs[i].nestedRecord);
            rec->attrs[i].type = typeCode;
            rec->attrs[i].dataSize = dataSize;
            rec->attrs[i].data = ownedData;
            rec->attrs[i].nestedRecord = ownedNested;
            return (OSErr)noErr;
        }
    }
    if (rec->attrCount >= rec->attrCapacity) {
        uint32_t newCap = rec->attrCapacity ? rec->attrCapacity * 2 : 4;
        eden_ae_param_t *grown = (eden_ae_param_t *)realloc(
            rec->attrs, (size_t)newCap * sizeof(eden_ae_param_t));
        if (grown == NULL) {
            free(ownedData);
            ae_free_record(ownedNested);
            return -108;
        }
        rec->attrs = grown;
        rec->attrCapacity = newCap;
    }
    eden_ae_param_t *slot = &rec->attrs[rec->attrCount++];
    slot->keyword = theAEKeyword;
    slot->type = typeCode;
    slot->dataSize = dataSize;
    slot->data = ownedData;
    slot->nestedRecord = ownedNested;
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

    return ae_put_param_slot(rec, theAEKeyword, typeCode, copy, (uint32_t)dataSize, NULL);
}

OSErr AEPutParamDesc(AppleEvent *theAppleEvent, AEKeyword theAEKeyword, const AEDesc *theAEDesc) {
    if (theAppleEvent == NULL || theAEDesc == NULL) {
        return (OSErr)paramErr;
    }
    eden_ae_record_t *rec = ae_get_record(theAppleEvent);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    if (theAEDesc->descriptorType == typeNull || theAEDesc->dataHandle == NULL) {
        return ae_put_param_slot(rec, theAEKeyword, theAEDesc->descriptorType, NULL, 0, NULL);
    }
    const void *storagePtr = *(const void *const *)theAEDesc->dataHandle;
    if (storagePtr == NULL) {
        return ae_put_param_slot(rec, theAEKeyword, theAEDesc->descriptorType, NULL, 0, NULL);
    }
    uint32_t magic = *(const uint32_t *)storagePtr;
    if (magic == EDEN_AE_BLOB_MAGIC) {
        const eden_ae_blob_t *blob = (const eden_ae_blob_t *)storagePtr;
        return AEPutParamPtr(theAppleEvent, theAEKeyword, theAEDesc->descriptorType, blob->data,
                             (Size)blob->size);
    }
    if (magic == EDEN_AE_RECORD_MAGIC) {
        eden_ae_record_t *cloned = ae_clone_record((const eden_ae_record_t *)storagePtr);
        if (cloned == NULL) {
            return -108;
        }
        return ae_put_param_slot(rec, theAEKeyword, theAEDesc->descriptorType, NULL, 0, cloned);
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
        if (p->nestedRecord != NULL) {
            if (desiredType != typeWildCard && p->type != desiredType) {
                return (OSErr)errAECoercionFail;
            }
            eden_ae_record_t *cloned = ae_clone_record(p->nestedRecord);
            if (cloned == NULL) {
                return -108;
            }
            OSErr rc = ae_alloc_record_desc(p->type, cloned, result);
            if (rc != noErr) {
                ae_free_record(cloned);
            }
            return rc;
        }
        if (p->type == typeNull && p->dataSize == 0) {
            if (desiredType != typeWildCard && desiredType != typeNull) {
                return (OSErr)errAECoercionFail;
            }
            result->descriptorType = typeNull;
            result->dataHandle = NULL;
            return (OSErr)noErr;
        }

        DescType outType = p->type;
        uint8_t scalarBuf[8];
        const uint8_t *outPtr = NULL;
        uint32_t outSize = 0;
        OSErr crc = ae_coerce_scalar_or_text(p->type, p->data, p->dataSize, desiredType, &outType,
                                             scalarBuf, &outPtr, &outSize);
        if (crc != noErr) {
            return crc;
        }
        return ae_alloc_blob(outType, outPtr, (Size)outSize, result);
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
        if (p->nestedRecord != NULL) {
            if (desiredType != typeWildCard && p->type != desiredType) {
                return (OSErr)errAECoercionFail;
            }
            if (actualType != NULL) {
                *actualType = p->type;
            }
            if (actualSize != NULL) {
                *actualSize = 0;
            }
            return (OSErr)noErr;
        }

        DescType outType = p->type;
        uint8_t scalarBuf[8];
        const uint8_t *outPtr = NULL;
        uint32_t outSize = 0;
        OSErr crc = ae_coerce_scalar_or_text(p->type, p->data, p->dataSize, desiredType, &outType,
                                             scalarBuf, &outPtr, &outSize);
        if (crc != noErr) {
            return crc;
        }
        if (actualType != NULL) {
            *actualType = outType;
        }
        if (actualSize != NULL) {
            *actualSize = (Size)outSize;
        }
        Size copyLen = (Size)outSize;
        if (copyLen > maximumSize) {
            copyLen = maximumSize;
        }
        if (copyLen > 0 && outPtr != NULL) {
            memcpy(dataPtr, outPtr, (size_t)copyLen);
        }
        return (OSErr)noErr;
    }

    return (OSErr)errAEDescNotFound;
}

OSErr AECountItems(const AEDescList *theAEDescList, long *theCount) {
    if (theAEDescList == NULL || theCount == NULL) {
        return (OSErr)paramErr;
    }
    *theCount = 0;
    eden_ae_record_t *rec = ae_get_record(theAEDescList);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    *theCount = (long)rec->count;
    return (OSErr)noErr;
}

static OSErr ae_get_nth_param(const AEDescList *list, long index,
                              eden_ae_param_t **outParam) {
    if (index < 1) {
        return (OSErr)errAEDescNotFound;
    }
    eden_ae_record_t *rec = ae_get_record(list);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    if ((unsigned long)index > rec->count) {
        return (OSErr)errAEDescNotFound;
    }
    *outParam = &rec->params[index - 1];
    return (OSErr)noErr;
}

OSErr AEGetNthPtr(const AEDescList *theAEDescList, long index, DescType desiredType,
                  AEKeyword *theAEKeyword, DescType *typeCode, void *dataPtr,
                  Size maximumSize, Size *actualSize) {
    if (theAEDescList == NULL || maximumSize < 0) {
        return (OSErr)paramErr;
    }
    if (maximumSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }
    eden_ae_param_t *p = NULL;
    OSErr rc = ae_get_nth_param(theAEDescList, index, &p);
    if (rc != noErr) {
        return rc;
    }
    if (theAEKeyword != NULL) {
        *theAEKeyword = p->keyword;
    }
    if (p->nestedRecord != NULL) {
        if (desiredType != typeWildCard && desiredType != p->type) {
            return (OSErr)errAECoercionFail;
        }
        if (typeCode != NULL) *typeCode = p->type;
        if (actualSize != NULL) *actualSize = 0;
        return (OSErr)noErr;
    }
    if (p->type == typeNull && p->dataSize == 0) {
        if (desiredType != typeWildCard && desiredType != typeNull) {
            return (OSErr)errAECoercionFail;
        }
        if (typeCode != NULL) *typeCode = typeNull;
        if (actualSize != NULL) *actualSize = 0;
        return (OSErr)noErr;
    }
    DescType outType = p->type;
    uint8_t scalarBuf[8];
    const uint8_t *outPtr = NULL;
    uint32_t outSize = 0;
    rc = ae_coerce_scalar_or_text(p->type, p->data, p->dataSize, desiredType,
                                  &outType, scalarBuf, &outPtr, &outSize);
    if (rc != noErr) {
        return rc;
    }
    if (typeCode != NULL) *typeCode = outType;
    if (actualSize != NULL) *actualSize = (Size)outSize;
    Size copyLen = (Size)outSize;
    if (copyLen > maximumSize) copyLen = maximumSize;
    if (copyLen > 0 && outPtr != NULL) {
        memcpy(dataPtr, outPtr, (size_t)copyLen);
    }
    return (OSErr)noErr;
}

OSErr AEGetNthDesc(const AEDescList *theAEDescList, long index, DescType desiredType,
                   AEKeyword *theAEKeyword, AEDesc *result) {
    if (theAEDescList == NULL || result == NULL) {
        return (OSErr)paramErr;
    }
    result->descriptorType = typeNull;
    result->dataHandle = NULL;
    eden_ae_param_t *p = NULL;
    OSErr rc = ae_get_nth_param(theAEDescList, index, &p);
    if (rc != noErr) {
        return rc;
    }
    if (theAEKeyword != NULL) {
        *theAEKeyword = p->keyword;
    }
    if (p->nestedRecord != NULL) {
        if (desiredType != typeWildCard && desiredType != p->type) {
            return (OSErr)errAECoercionFail;
        }
        eden_ae_record_t *cloned = ae_clone_record(p->nestedRecord);
        if (cloned == NULL) {
            return -108;
        }
        rc = ae_alloc_record_desc(p->type, cloned, result);
        if (rc != noErr) {
            ae_free_record(cloned);
        }
        return rc;
    }
    if (p->type == typeNull && p->dataSize == 0) {
        if (desiredType != typeWildCard && desiredType != typeNull) {
            return (OSErr)errAECoercionFail;
        }
        result->descriptorType = typeNull;
        result->dataHandle = NULL;
        return (OSErr)noErr;
    }
    DescType outType = p->type;
    uint8_t scalarBuf[8];
    const uint8_t *outPtr = NULL;
    uint32_t outSize = 0;
    rc = ae_coerce_scalar_or_text(p->type, p->data, p->dataSize, desiredType,
                                  &outType, scalarBuf, &outPtr, &outSize);
    if (rc != noErr) {
        return rc;
    }
    return ae_alloc_blob(outType, outPtr, (Size)outSize, result);
}

typedef struct ae_attr_view {
    DescType type;
    const uint8_t *data;
    uint32_t size;
    eden_ae_record_t *nested;
    uint8_t inlineData[8];
} ae_attr_view_t;

static bool ae_lookup_attribute(const AppleEvent *event, AEKeyword key,
                                ae_attr_view_t *view) {
    memset(view, 0, sizeof(*view));
    eden_ae_record_t *rec = ae_get_record(event);
    if (rec == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < rec->attrCount; i++) {
        if (rec->attrs[i].keyword == key) {
            view->type = rec->attrs[i].type;
            view->data = rec->attrs[i].data;
            view->size = rec->attrs[i].dataSize;
            view->nested = rec->attrs[i].nestedRecord;
            return true;
        }
    }
    switch (key) {
    case keyEventClassAttr:
        view->type = typeType;
        view->size = sizeof(AEEventClass);
        memcpy(view->inlineData, &rec->eventClass, sizeof(AEEventClass));
        view->data = view->inlineData;
        return true;
    case keyEventIDAttr:
        view->type = typeType;
        view->size = sizeof(AEEventID);
        memcpy(view->inlineData, &rec->eventID, sizeof(AEEventID));
        view->data = view->inlineData;
        return true;
    case keyReturnIDAttr:
        view->type = typeSInt16;
        view->size = sizeof(AEReturnID);
        memcpy(view->inlineData, &rec->returnID, sizeof(AEReturnID));
        view->data = view->inlineData;
        return true;
    case keyTransactionIDAttr:
        view->type = typeSInt32;
        view->size = sizeof(AETransactionID);
        memcpy(view->inlineData, &rec->transactionID, sizeof(AETransactionID));
        view->data = view->inlineData;
        return true;
    case keyAddressAttr:
    case keyOriginalAddressAttr:
        if (rec->targetType != typeNull && rec->targetData != NULL && rec->targetSize > 0) {
            view->type = rec->targetType;
            view->size = rec->targetSize;
            view->data = rec->targetData;
            return true;
        }
        return false;
    default:
        return false;
    }
}

OSErr AEGetAttributePtr(const AppleEvent *theAppleEvent, AEKeyword theAEKeyword,
                        DescType desiredType, DescType *typeCode, void *dataPtr,
                        Size maximumSize, Size *actualSize) {
    if (theAppleEvent == NULL || maximumSize < 0) {
        return (OSErr)paramErr;
    }
    if (maximumSize > 0 && dataPtr == NULL) {
        return (OSErr)paramErr;
    }
    if (ae_get_record(theAppleEvent) == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    ae_attr_view_t view;
    if (!ae_lookup_attribute(theAppleEvent, theAEKeyword, &view)) {
        return (OSErr)errAEDescNotFound;
    }
    if (view.nested != NULL) {
        if (desiredType != typeWildCard && desiredType != view.type) {
            return (OSErr)errAECoercionFail;
        }
        if (typeCode != NULL) *typeCode = view.type;
        if (actualSize != NULL) *actualSize = 0;
        return (OSErr)noErr;
    }
    if (view.type == typeNull && view.size == 0) {
        if (desiredType != typeWildCard && desiredType != typeNull) {
            return (OSErr)errAECoercionFail;
        }
        if (typeCode != NULL) *typeCode = typeNull;
        if (actualSize != NULL) *actualSize = 0;
        return (OSErr)noErr;
    }
    DescType outType = view.type;
    uint8_t scalarBuf[8];
    const uint8_t *outPtr = NULL;
    uint32_t outSize = 0;
    OSErr rc = ae_coerce_scalar_or_text(view.type, view.data, view.size,
                                        desiredType, &outType, scalarBuf,
                                        &outPtr, &outSize);
    if (rc != noErr) {
        return rc;
    }
    if (typeCode != NULL) *typeCode = outType;
    if (actualSize != NULL) *actualSize = (Size)outSize;
    Size copyLen = (Size)outSize;
    if (copyLen > maximumSize) copyLen = maximumSize;
    if (copyLen > 0 && outPtr != NULL) {
        memcpy(dataPtr, outPtr, (size_t)copyLen);
    }
    return (OSErr)noErr;
}

OSErr AEPutAttributePtr(AppleEvent *theAppleEvent, AEKeyword theAEKeyword,
                        DescType typeCode, const void *dataPtr, Size dataSize) {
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
    return ae_put_attr_slot(rec, theAEKeyword, typeCode, copy, (uint32_t)dataSize, NULL);
}

OSErr AEPutAttributeDesc(AppleEvent *theAppleEvent, AEKeyword theAEKeyword,
                         const AEDesc *theAEDesc) {
    if (theAppleEvent == NULL || theAEDesc == NULL) {
        return (OSErr)paramErr;
    }
    eden_ae_record_t *rec = ae_get_record(theAppleEvent);
    if (rec == NULL) {
        return (OSErr)errAENotAEDesc;
    }
    if (theAEDesc->descriptorType == typeNull || theAEDesc->dataHandle == NULL) {
        return ae_put_attr_slot(rec, theAEKeyword, theAEDesc->descriptorType,
                                NULL, 0, NULL);
    }
    const void *storagePtr = *(const void *const *)theAEDesc->dataHandle;
    if (storagePtr == NULL) {
        return ae_put_attr_slot(rec, theAEKeyword, theAEDesc->descriptorType,
                                NULL, 0, NULL);
    }
    uint32_t magic = *(const uint32_t *)storagePtr;
    if (magic == EDEN_AE_BLOB_MAGIC) {
        const eden_ae_blob_t *blob = (const eden_ae_blob_t *)storagePtr;
        uint8_t *copy = NULL;
        if (blob->size > 0) {
            copy = (uint8_t *)malloc((size_t)blob->size);
            if (copy == NULL) {
                return -108;
            }
            memcpy(copy, blob->data, (size_t)blob->size);
        }
        return ae_put_attr_slot(rec, theAEKeyword, theAEDesc->descriptorType,
                                copy, blob->size, NULL);
    }
    if (magic == EDEN_AE_RECORD_MAGIC) {
        eden_ae_record_t *cloned = ae_clone_record((const eden_ae_record_t *)storagePtr);
        if (cloned == NULL) {
            return -108;
        }
        return ae_put_attr_slot(rec, theAEKeyword, theAEDesc->descriptorType,
                                NULL, 0, cloned);
    }
    return (OSErr)errAENotAEDesc;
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

/* =========================================================================
 * Local inter-process Apple event delivery (Mach port per process)
 * ========================================================================= */

typedef struct eden_ae_pending_event {
    AEEventClass eventClass;
    AEEventID eventID;
    uint32_t count;
    char **urls;
    struct eden_ae_pending_event *next;
} eden_ae_pending_event_t;

static pthread_mutex_t s_ae_pending_lock = PTHREAD_MUTEX_INITIALIZER;
static eden_ae_pending_event_t *s_ae_pending_head = NULL;
static eden_ae_pending_event_t *s_ae_pending_tail = NULL;
static CFRunLoopSourceRef s_ae_dispatch_source = NULL;

static pthread_mutex_t s_ae_listener_lock = PTHREAD_MUTEX_INITIALIZER;
static int s_ae_listener_started = 0;
static CFMessagePortRef s_ae_local_port = NULL;
static CFRunLoopSourceRef s_ae_port_source = NULL;

static uint8_t *s_ae_early_payload = NULL;
static size_t s_ae_early_payload_len = 0;
static pthread_mutex_t s_ae_early_lock = PTHREAD_MUTEX_INITIALIZER;

/*
 * Cold LaunchServices queues one event on an unlinked temporary file whose fd
 * is inherited by the new process (EDEN_AE_QUEUE_ENV).  Read and close it as
 * soon as CoreServices loads, before the application can spawn children.  The
 * event stays in memory until the first AEInstallEventHandler call, so an app
 * that never installs a handler never receives it; the payload is released
 * automatically at process exit.
 */
__attribute__((constructor)) static void ae_consume_queue_fd_early(void) {
    const char *env = getenv(EDEN_AE_QUEUE_ENV);
    if (env == NULL || env[0] == '\0')
        return;
    char *end = NULL;
    errno = 0;
    long fd_value = strtol(env, &end, 10);
    (void)unsetenv(EDEN_AE_QUEUE_ENV);
    if (errno != 0 || end == env || *end != '\0' || fd_value < 0 || fd_value > INT_MAX)
        return;

    int fd = (int)fd_value;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (uint64_t)st.st_size > EDEN_AE_MAX_PAYLOAD) {
        close(fd);
        return;
    }
    size_t len = (size_t)st.st_size;
    uint8_t *buf = (uint8_t *)malloc(len);
    if (buf == NULL) {
        close(fd);
        return;
    }
    size_t got = 0;
    while (got < len) {
        ssize_t n = read(fd, buf + got, len - got);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        got += (size_t)n;
    }
    close(fd);
    if (got != len) {
        free(buf);
        return;
    }
    s_ae_early_payload = buf;
    s_ae_early_payload_len = len;
}

static void ae_pending_event_free(eden_ae_pending_event_t *ev) {
    if (ev == NULL)
        return;
    if (ev->urls != NULL) {
        for (uint32_t i = 0; i < ev->count; i++)
            free(ev->urls[i]);
        free(ev->urls);
    }
    free(ev);
}

static bool ae_parse_ipc_payload(const uint8_t *buf, size_t len,
                                 eden_ae_pending_event_t **out_event) {
    if (buf == NULL || out_event == NULL || len < sizeof(eden_ae_ipc_header_t))
        return false;
    eden_ae_ipc_header_t hdr;
    memcpy(&hdr, buf, sizeof(hdr));
    if (hdr.magic != EDEN_AE_MSG_MAGIC || hdr.version != EDEN_AE_MSG_VERSION || hdr.itemCount == 0)
        return false;
    size_t remaining = len - sizeof(hdr);
    if ((uint64_t)hdr.itemCount > (uint64_t)remaining / (sizeof(uint32_t) + 1))
        return false;

    size_t pos = sizeof(hdr);
    uint64_t total = 0;
    for (uint32_t i = 0; i < hdr.itemCount; i++) {
        if (remaining < sizeof(uint32_t))
            return false;
        uint32_t item_len = 0;
        memcpy(&item_len, buf + pos, sizeof(item_len));
        pos += sizeof(item_len);
        remaining -= sizeof(item_len);
        if (item_len == 0 || item_len > remaining)
            return false;
        if (memchr(buf + pos, '\0', item_len) != NULL)
            return false;
        pos += item_len;
        remaining -= item_len;
        total += item_len;
        if (total > UINT32_MAX)
            return false;
    }
    if (pos != len || total != hdr.totalBytes)
        return false;

    eden_ae_pending_event_t *ev = (eden_ae_pending_event_t *)calloc(1, sizeof(*ev));
    if (ev == NULL)
        return false;
    ev->eventClass = (AEEventClass)hdr.eventClass;
    ev->eventID = (AEEventID)hdr.eventID;
    ev->count = hdr.itemCount;
    ev->urls = (char **)calloc(ev->count, sizeof(*ev->urls));
    if (ev->urls == NULL) {
        ae_pending_event_free(ev);
        return false;
    }

    pos = sizeof(hdr);
    for (uint32_t i = 0; i < ev->count; i++) {
        uint32_t item_len = 0;
        memcpy(&item_len, buf + pos, sizeof(item_len));
        pos += sizeof(item_len);
        char *url = (char *)malloc((size_t)item_len + 1);
        if (url == NULL) {
            ev->count = i;
            ae_pending_event_free(ev);
            return false;
        }
        memcpy(url, buf + pos, item_len);
        url[item_len] = '\0';
        pos += item_len;
        ev->urls[i] = url;
    }
    *out_event = ev;
    return true;
}

static bool ae_enqueue_event(eden_ae_pending_event_t *ev) {
    bool has_source = false;
    pthread_mutex_lock(&s_ae_pending_lock);
    ev->next = NULL;
    if (s_ae_pending_tail != NULL) {
        s_ae_pending_tail->next = ev;
    } else {
        s_ae_pending_head = ev;
    }
    s_ae_pending_tail = ev;
    has_source = (s_ae_dispatch_source != NULL);
    CFRunLoopSourceRef source = s_ae_dispatch_source;
    pthread_mutex_unlock(&s_ae_pending_lock);
    if (has_source && source != NULL) {
        CFRunLoopSourceSignal(source);
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
    return has_source;
}

static void ae_dispatch_pending_event(const eden_ae_pending_event_t *ev) {
    ProcessSerialNumber psn = {0, EDEN_AE_CURRENT_PROCESS_PSN};
    AEAddressDesc target = {typeNull, NULL};
    if (AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &target) != noErr) {
        return;
    }
    AppleEvent apple_event = {typeNull, NULL};
    OSErr rc = AECreateAppleEvent(ev->eventClass, ev->eventID, &target, kAutoGenerateReturnID,
                                  kAnyTransactionID, &apple_event);
    (void)AEDisposeDesc(&target);
    if (rc != noErr)
        return;

    eden_ae_record_t *list = (eden_ae_record_t *)calloc(1, sizeof(*list));
    if (list != NULL) {
        list->magic = EDEN_AE_RECORD_MAGIC;
        for (uint32_t i = 0; i < ev->count; i++) {
            size_t len = strlen(ev->urls[i]);
            if (len == 0)
                continue;
            uint8_t *copy = (uint8_t *)malloc(len);
            if (copy == NULL)
                continue;
            memcpy(copy, ev->urls[i], len);
            if (ae_list_append_owned(list, '****', typeFileURL, copy, (uint32_t)len) != noErr)
                continue;
        }
        AEDesc list_desc = {typeNull, NULL};
        if (ae_alloc_record_desc(typeAEList, list, &list_desc) == noErr) {
            (void)AEPutParamDesc(&apple_event, keyDirectObject, &list_desc);
            (void)AEDisposeDesc(&list_desc);
        } else {
            ae_free_record(list);
        }
    }

    (void)AESendMessage(&apple_event, NULL, kAENoReply, kAEDefaultTimeout);
    (void)AEDisposeDesc(&apple_event);
}

static void ae_pending_source_perform(void *info) {
    (void)info;
    (void)_AEDrainPendingEvents();
}

Boolean _AEDrainPendingEvents(void) {
    Boolean dispatched = 0;
    for (;;) {
        pthread_mutex_lock(&s_ae_pending_lock);
        eden_ae_pending_event_t *ev = s_ae_pending_head;
        if (ev != NULL) {
            s_ae_pending_head = ev->next;
            if (s_ae_pending_head == NULL)
                s_ae_pending_tail = NULL;
        }
        pthread_mutex_unlock(&s_ae_pending_lock);
        if (ev == NULL)
            break;
        ae_dispatch_pending_event(ev);
        ae_pending_event_free(ev);
        dispatched = 1;
    }
    return dispatched;
}

static CFDataRef ae_port_callout(CFMessagePortRef local, SInt32 msgid, CFDataRef data, void *info,
                                 void *trailer, uintptr_t unused) {
    (void)local;
    (void)info;
    (void)unused;
    if (msgid != EDEN_AE_MSG_OPEN_DOCS || data == NULL || trailer == NULL)
        return NULL;

    /*
     * CFRunLoop receives with MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AV),
     * so the trailer contains the audit token.  Field indices come from
     * openbsm audit_token_to_au32(): val[1] is euid and val[5] is pid.
     */
    const mach_msg_audit_trailer_t *audit = (const mach_msg_audit_trailer_t *)trailer;
    if (audit->msgh_trailer_size < sizeof(mach_msg_audit_trailer_t))
        return NULL;
    uid_t sender_euid = (uid_t)audit->msgh_audit.val[1];
    pid_t sender_pid = (pid_t)audit->msgh_audit.val[5];
    if (sender_pid <= 0 || sender_euid != geteuid())
        return NULL;

    CFIndex data_len = CFDataGetLength(data);
    if (data_len <= 0 || (uint64_t)data_len > EDEN_AE_MAX_PAYLOAD)
        return NULL;
    eden_ae_pending_event_t *ev = NULL;
    if (!ae_parse_ipc_payload(CFDataGetBytePtr(data), (size_t)data_len, &ev))
        return NULL;
    if (!ae_enqueue_event(ev))
        ae_pending_event_free(ev);
    return NULL;
}

static OSErr ae_runtime_start(void) {
    pthread_mutex_lock(&s_ae_listener_lock);
    if (s_ae_listener_started) {
        pthread_mutex_unlock(&s_ae_listener_lock);
        return (OSErr)noErr;
    }

    CFStringRef name = CFSTR(EDEN_AE_SERVICE_NAME);
    CFMessagePortContext port_ctx;
    memset(&port_ctx, 0, sizeof(port_ctx));
    Boolean should_free = false;
    CFMessagePortRef local =
        _CFMessagePortCreateLocalEx(kCFAllocatorDefault, name, true, 0, ae_port_callout, &port_ctx,
                                    &should_free);
    if (local == NULL) {
        pthread_mutex_unlock(&s_ae_listener_lock);
        return (OSErr)errAEEventNotHandled;
    }

    CFRunLoopSourceContext dispatch_ctx;
    memset(&dispatch_ctx, 0, sizeof(dispatch_ctx));
    dispatch_ctx.version = 0;
    dispatch_ctx.perform = ae_pending_source_perform;
    CFRunLoopSourceRef dispatch_source =
        CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &dispatch_ctx);
    if (dispatch_source == NULL) {
        CFRelease(local);
        pthread_mutex_unlock(&s_ae_listener_lock);
        return (OSErr)errAEEventNotHandled;
    }

    CFRunLoopSourceRef port_source =
        CFMessagePortCreateRunLoopSource(kCFAllocatorDefault, local, 0);
    if (port_source == NULL) {
        CFRelease(dispatch_source);
        CFRelease(local);
        pthread_mutex_unlock(&s_ae_listener_lock);
        return (OSErr)errAEEventNotHandled;
    }

    CFRunLoopRef main_loop = CFRunLoopGetMain();
    pthread_mutex_lock(&s_ae_pending_lock);
    s_ae_dispatch_source = dispatch_source;
    pthread_mutex_unlock(&s_ae_pending_lock);
    s_ae_local_port = local;
    s_ae_port_source = port_source;
    s_ae_listener_started = 1;

    CFRunLoopAddSource(main_loop, dispatch_source, kCFRunLoopCommonModes);
    CFRunLoopAddSource(main_loop, port_source, kCFRunLoopCommonModes);
    CFRunLoopWakeUp(main_loop);
    pthread_mutex_unlock(&s_ae_listener_lock);
    return (OSErr)noErr;
}

static void ae_claim_early_payload(void) {
    pthread_mutex_lock(&s_ae_early_lock);
    uint8_t *payload = s_ae_early_payload;
    size_t payload_len = s_ae_early_payload_len;
    s_ae_early_payload = NULL;
    s_ae_early_payload_len = 0;
    pthread_mutex_unlock(&s_ae_early_lock);
    if (payload == NULL)
        return;
    eden_ae_pending_event_t *ev = NULL;
    if (ae_parse_ipc_payload(payload, payload_len, &ev)) {
        if (!ae_enqueue_event(ev))
            ae_pending_event_free(ev);
    }
    free(payload);
}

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
            OSErr runtime_rc = ae_runtime_start();
            if (runtime_rc != noErr)
                return runtime_rc;
            ae_claim_early_payload();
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
    OSErr runtime_rc = ae_runtime_start();
    if (runtime_rc != noErr)
        return runtime_rc;
    ae_claim_early_payload();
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
            s_ae_handlers[i].eventID == theAEEventID && s_ae_handlers[i].isSysHandler == sys) {
            if (handler == NULL || s_ae_handlers[i].handler == handler) {
                if (i + 1 < s_ae_handler_count) {
                    s_ae_handlers[i] = s_ae_handlers[s_ae_handler_count - 1];
                }
                s_ae_handler_count--;
            }
            pthread_mutex_unlock(&s_ae_handler_lock);
            return (OSErr)noErr;
        }
    }

    pthread_mutex_unlock(&s_ae_handler_lock);
    return (OSErr)errAEHandlerNotFound;
}

static int ae_find_handler_exact(AEEventClass cls,
                                 AEEventID eid,
                                 Boolean sys,
                                 AEEventHandlerUPP *outHandler,
                                 SRefCon *outRefcon) {
    for (uint32_t i = 0; i < s_ae_handler_count; i++) {
        if (s_ae_handlers[i].eventClass == cls && s_ae_handlers[i].eventID == eid &&
            s_ae_handlers[i].isSysHandler == sys) {
            *outHandler = s_ae_handlers[i].handler;
            *outRefcon = s_ae_handlers[i].refcon;
            return 1;
        }
    }
    return 0;
}

static int ae_lookup_handler(AEEventClass cls,
                             AEEventID eid,
                             AEEventHandlerUPP *outHandler,
                             SRefCon *outRefcon) {
    /*
     * macOS dispatch precedence: application handlers before system handlers,
     * and within each table: (class, id) -> (class, ****) -> (****, id) -> (****, ****).
     */
    const AEEventClass classes[4] = {cls, cls, typeWildCard, typeWildCard};
    const AEEventID ids[4] = {eid, typeWildCard, eid, typeWildCard};

    pthread_mutex_lock(&s_ae_handler_lock);
    for (int sysPass = 0; sysPass < 2; sysPass++) {
        Boolean sys = (Boolean)sysPass;
        for (int k = 0; k < 4; k++) {
            if (ae_find_handler_exact(classes[k], ids[k], sys, outHandler, outRefcon)) {
                pthread_mutex_unlock(&s_ae_handler_lock);
                return 1;
            }
        }
    }
    pthread_mutex_unlock(&s_ae_handler_lock);
    return 0;
}

static int ae_is_self_target(const eden_ae_record_t *rec) {
    if (rec == NULL || rec->targetData == NULL) {
        return 0;
    }
    if (rec->targetType == typeProcessSerialNumber && rec->targetSize == 8U) {
        uint32_t high = 0;
        uint32_t low = 0;
        memcpy(&high, rec->targetData, sizeof(high));
        memcpy(&low, rec->targetData + sizeof(high), sizeof(low));
        if (high == 0U && low == EDEN_AE_CURRENT_PROCESS_PSN) {
            return 1;
        }
        return 0;
    }
    if (rec->targetType == typeKernelProcessID && rec->targetSize == sizeof(pid_t)) {
        pid_t targetPid = 0;
        memcpy(&targetPid, rec->targetData, sizeof(targetPid));
        return targetPid == getpid() ? 1 : 0;
    }
    if (rec->targetType == typeApplicationBundleID && rec->targetSize > 0U) {
        CFBundleRef mainBundle = CFBundleGetMainBundle();
        if (mainBundle == NULL) {
            return 0;
        }
        CFStringRef bid = CFBundleGetIdentifier(mainBundle);
        if (bid == NULL) {
            return 0;
        }
        char buf[512];
        if (!CFStringGetCString(bid, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8)) {
            return 0;
        }
        size_t len = strlen(buf);
        if (len == (size_t)rec->targetSize && memcmp(buf, rec->targetData, len) == 0) {
            return 1;
        }
        return 0;
    }
    return 0;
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

typedef struct eden_ae_dispatch_ctx {
    const AppleEvent *event_key;
    AppleEvent *handler_reply;
    int suspended;
    int resumed;
    int resume_claimed;
    AppleEvent final_reply;
    int has_final_reply;
    OSStatus resume_status;
    int has_resume_status;
    struct eden_ae_dispatch_ctx *prev_thread;
    struct eden_ae_dispatch_ctx *next_suspended;
    struct eden_ae_dispatch_ctx *prev_suspended;
} eden_ae_dispatch_ctx_t;

static _Thread_local eden_ae_dispatch_ctx_t *t_ae_current_ctx = NULL;
static pthread_mutex_t s_ae_suspend_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_ae_suspend_cond = PTHREAD_COND_INITIALIZER;
static eden_ae_dispatch_ctx_t *s_ae_suspended_head = NULL;

static void ae_suspend_unlink_locked(eden_ae_dispatch_ctx_t *ctx) {
    if (ctx->prev_suspended != NULL) {
        ctx->prev_suspended->next_suspended = ctx->next_suspended;
    } else if (s_ae_suspended_head == ctx) {
        s_ae_suspended_head = ctx->next_suspended;
    }
    if (ctx->next_suspended != NULL) {
        ctx->next_suspended->prev_suspended = ctx->prev_suspended;
    }
    ctx->next_suspended = NULL;
    ctx->prev_suspended = NULL;
}

OSErr EdenAESuspendTheCurrentEvent(const AppleEvent *theAppleEvent) {
    if (theAppleEvent == NULL) {
        return (OSErr)paramErr;
    }
    if (theAppleEvent->descriptorType != typeAppleEvent) {
        return (OSErr)errAENotAEDesc;
    }
    eden_ae_dispatch_ctx_t *ctx = t_ae_current_ctx;
    if (ctx == NULL || ctx->event_key != theAppleEvent) {
        return (OSErr)errAEEventNotHandled;
    }
    if (ctx->suspended || ctx->resumed) {
        return (OSErr)errAEDescNotFound;
    }
    ctx->suspended = 1;
    pthread_mutex_lock(&s_ae_suspend_lock);
    ctx->prev_suspended = NULL;
    ctx->next_suspended = s_ae_suspended_head;
    if (s_ae_suspended_head != NULL) {
        s_ae_suspended_head->prev_suspended = ctx;
    }
    s_ae_suspended_head = ctx;
    pthread_cond_broadcast(&s_ae_suspend_cond);
    pthread_mutex_unlock(&s_ae_suspend_lock);
    return (OSErr)noErr;
}

OSErr EdenAEResumeTheCurrentEvent(const AppleEvent *theAppleEvent,
                                  const AppleEvent *reply,
                                  AEEventHandlerUPP dispatcher,
                                  SRefCon handlerRefcon) {
    if (theAppleEvent == NULL) {
        return (OSErr)paramErr;
    }
    if (theAppleEvent->descriptorType != typeAppleEvent) {
        return (OSErr)errAENotAEDesc;
    }
    eden_ae_dispatch_ctx_t *ctx = NULL;
    pthread_mutex_lock(&s_ae_suspend_lock);
    for (eden_ae_dispatch_ctx_t *it = s_ae_suspended_head; it != NULL;
         it = it->next_suspended) {
        if (it->event_key == theAppleEvent && it->suspended && !it->resume_claimed) {
            ctx = it;
            ctx->resume_claimed = 1;
            ae_suspend_unlink_locked(ctx);
            break;
        }
    }
    pthread_mutex_unlock(&s_ae_suspend_lock);
    if (ctx == NULL) {
        return (OSErr)errAEDescNotFound;
    }

    AppleEvent work_reply = {typeNull, NULL};
    if (reply != NULL) {
        (void)AEDuplicateDesc(reply, &work_reply);
    }
    intptr_t disp = (intptr_t)dispatcher;
    OSStatus status = noErr;
    if (disp == 0) {
        /* kAENoDispatch: the supplied reply (if any) is the final reply. */
    } else {
        if (work_reply.descriptorType == typeNull) {
            if (AECreateAppleEvent(typeAppleEvent, kAEAnswer, NULL, kAutoGenerateReturnID,
                                   kAnyTransactionID, &work_reply) != noErr) {
                work_reply.descriptorType = typeNull;
                work_reply.dataHandle = NULL;
            }
        }
        if (disp == -1) {
            eden_ae_record_t *rec = ae_get_record(theAppleEvent);
            AEEventHandlerUPP handler = NULL;
            SRefCon refcon = NULL;
            if (rec != NULL &&
                ae_lookup_handler(rec->eventClass, rec->eventID, &handler, &refcon)) {
                status = (OSStatus)handler(theAppleEvent, &work_reply, refcon);
            } else {
                status = errAEEventNotHandled;
            }
        } else {
            AEEventHandlerUPP custom = (AEEventHandlerUPP)dispatcher;
            status = (OSStatus)custom(theAppleEvent, &work_reply, handlerRefcon);
        }
    }

    pthread_mutex_lock(&s_ae_suspend_lock);
    ctx->final_reply = work_reply;
    ctx->has_final_reply = 1;
    ctx->resume_status = status;
    ctx->has_resume_status = 1;
    ctx->resumed = 1;
    pthread_cond_broadcast(&s_ae_suspend_cond);
    pthread_mutex_unlock(&s_ae_suspend_lock);
    return (OSErr)status;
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

    eden_ae_record_t *rec = ae_get_record(event);
    if (rec == NULL) {
        return errAENotAEDesc;
    }

    if (!ae_is_self_target(rec)) {
        return procNotFound;
    }

    AppleEvent localReply = {typeNull, NULL};
    OSErr rrc = AECreateAppleEvent(typeAppleEvent, kAEAnswer, NULL, rec->returnID,
                                   rec->transactionID, &localReply);
    if (rrc != noErr) {
        return (OSStatus)rrc;
    }

    AEEventHandlerUPP handler = NULL;
    SRefCon refcon = NULL;
    if (!ae_lookup_handler(rec->eventClass, rec->eventID, &handler, &refcon)) {
        if (reply != NULL) {
            *reply = localReply;
        } else {
            (void)AEDisposeDesc(&localReply);
        }
        return errAEEventNotHandled;
    }

    eden_ae_dispatch_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.event_key = event;
    ctx.handler_reply = &localReply;
    ctx.final_reply.descriptorType = typeNull;
    ctx.final_reply.dataHandle = NULL;
    ctx.prev_thread = t_ae_current_ctx;
    t_ae_current_ctx = &ctx;

    /* Invoke handler without holding s_ae_handler_lock so callbacks may re-enter AE APIs. */
    OSErr hrc = handler(event, &localReply, refcon);
    t_ae_current_ctx = ctx.prev_thread;

    OSStatus final_status = (OSStatus)hrc;
    pthread_mutex_lock(&s_ae_suspend_lock);
    if (ctx.suspended) {
        if (!ctx.resumed) {
            while (!ctx.resumed) {
                pthread_cond_wait(&s_ae_suspend_cond, &s_ae_suspend_lock);
            }
        }
        if (ctx.has_resume_status) {
            final_status = ctx.resume_status;
        }
        if (ctx.has_final_reply) {
            (void)AEDisposeDesc(&localReply);
            localReply = ctx.final_reply;
            ctx.final_reply.descriptorType = typeNull;
            ctx.final_reply.dataHandle = NULL;
        }
    }
    ae_suspend_unlink_locked(&ctx);
    pthread_mutex_unlock(&s_ae_suspend_lock);

    if (reply != NULL) {
        *reply = localReply;
    } else {
        (void)AEDisposeDesc(&localReply);
    }
    return final_status;
}
