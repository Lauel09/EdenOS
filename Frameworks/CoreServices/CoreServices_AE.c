/* SPDX-License-Identifier: MPL-2.0 */
#include "CoreServices.h"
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
 * In-process AERecord / AppleEvent storage layout.
 * AEDataStorage is a Handle (char **), where *dataHandle points to a
 * heap-allocated eden_ae_record_t when created in-process.
 */
#define EDEN_AE_RECORD_MAGIC 0x45444145U /* 'EDAE' */

typedef struct {
    AEKeyword keyword;
    DescType type;
    uint32_t dataSize;
    uint8_t *data;
} eden_ae_param_t;

typedef struct {
    uint32_t magic;
    uint32_t count;
    eden_ae_param_t *params;
} eden_ae_record_t;

OSErr AEGetParamDesc(const AppleEvent *theAppleEvent,
                     AEKeyword theAEKeyword,
                     DescType desiredType,
                     AEDesc *result)
{
    if (theAppleEvent == NULL || result == NULL) {
        return (OSErr)paramErr;
    }

    result->descriptorType = typeNull;
    result->dataHandle = NULL;

    if (theAppleEvent->dataHandle == NULL ||
        (theAppleEvent->descriptorType != typeAppleEvent &&
         theAppleEvent->descriptorType != typeAERecord)) {
        return (OSErr)errAENotAEDesc;
    }

    const void *storagePtr = *(const void *const *)theAppleEvent->dataHandle;
    if (storagePtr == NULL) {
        return (OSErr)errAEDescNotFound;
    }

    const eden_ae_record_t *rec = (const eden_ae_record_t *)storagePtr;
    if (rec->magic != EDEN_AE_RECORD_MAGIC || rec->params == NULL) {
        return (OSErr)errAEDescNotFound;
    }

    for (uint32_t i = 0; i < rec->count; i++) {
        const eden_ae_param_t *p = &rec->params[i];
        if (p->keyword != theAEKeyword) {
            continue;
        }
        if (desiredType != typeWildCard && p->type != desiredType) {
            return (OSErr)errAEWrongDataType;
        }
        AEDataStorage handle = (AEDataStorage)malloc(sizeof(AEDataStorageType));
        if (handle == NULL) {
            return -108; /* memFullErr */
        }
        char *copy = NULL;
        if (p->dataSize > 0 && p->data != NULL) {
            copy = (char *)malloc(p->dataSize);
            if (copy == NULL) {
                free(handle);
                return -108;
            }
            memcpy(copy, p->data, p->dataSize);
        }
        *handle = copy;
        result->descriptorType = p->type;
        result->dataHandle = handle;
        return (OSErr)noErr;
    }

    return (OSErr)errAEDescNotFound;
}

OSStatus AESendMessage(const AppleEvent *event,
                       AppleEvent *reply,
                       AESendMode sendMode,
                       long timeOutInTicks)
{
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
