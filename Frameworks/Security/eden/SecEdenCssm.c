// SPDX-License-Identifier: MPL-2.0
#include "SecEden.h"
#include "Security.h"
#include "B65CssmErrors.h"
#include <string.h>
#include <stdio.h>

#define CSSM_ERR_INVALID_POINTER 4
#define CSSM_ERR_INVALID_ADDIN_HANDLE (-2147417855)
#define CSSM_ERR_MODULE_NOT_LOADED (-2147417826)
#define CSSM_ERR_MDS_ERROR (-2147418109)
#define CSSM_ERR_INVALID_SERVICE_MASK (-2147417827)
#define CSSM_ERR_FUNCTION_FAILED (-2147418102)
#define CSSM_ERR_NOT_INITIALIZED (-2147417854)

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define GUID_BE32(x) __builtin_bswap32(x)
#define GUID_BE16(x) __builtin_bswap16(x)
#else
#define GUID_BE32(x) (x)
#define GUID_BE16(x) (x)
#endif

const CSSM_GUID gGuidCssm = {GUID_BE32(0x87191ca0), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};
const CSSM_GUID gGuidAppleFileDL = {GUID_BE32(0x87191ca1), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};
const CSSM_GUID gGuidAppleCSP = {GUID_BE32(0x87191ca2), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};
const CSSM_GUID gGuidAppleCSPDL = {GUID_BE32(0x87191ca3), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};
const CSSM_GUID gGuidAppleX509CL = {GUID_BE32(0x87191ca4), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};
const CSSM_GUID gGuidAppleX509TP = {GUID_BE32(0x87191ca5), GUID_BE16(0x0fc9), GUID_BE16(0x11d4), {0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22}};

#define CSSM_MAX_LOADED 16
#define CSSM_MAX_ATTACHED 64

static int gInitCount;
static CSSM_PRIVILEGE gCssmPrivilege;
static struct {
    const CSSM_GUID *guid;
    int count;
} gLoadedModules[CSSM_MAX_LOADED];
static int gNumLoadedModules;
static struct {
    bool used;
    CSSM_MODULE_HANDLE handle;
    const CSSM_GUID *guid;
    CSSM_VERSION version;
    CSSM_SERVICE_TYPE service;
    CSSM_API_MEMORY_FUNCS mem;
} gAttachedModules[CSSM_MAX_ATTACHED];
static CSSM_INTPTR gNextModuleHandle = 0x1000;

static bool guid_eq(const CSSM_GUID *a, const CSSM_GUID *b) {
    return a && b && memcmp(a, b, sizeof(CSSM_GUID)) == 0;
}

static bool guid_known(const CSSM_GUID *guid) {
    return guid_eq(guid, &gGuidCssm) || guid_eq(guid, &gGuidAppleFileDL) || guid_eq(guid, &gGuidAppleCSP) ||
           guid_eq(guid, &gGuidAppleCSPDL) || guid_eq(guid, &gGuidAppleX509CL) || guid_eq(guid, &gGuidAppleX509TP);
}

static int loaded_index(const CSSM_GUID *guid) {
    for (int i = 0; i < gNumLoadedModules; i++)
        if (guid_eq(gLoadedModules[i].guid, guid)) return i;
    return -1;
}

static bool service_supported(const CSSM_GUID *guid, CSSM_SERVICE_TYPE service) {
    if (guid_eq(guid, &gGuidAppleCSP)) return service == CSSM_SERVICE_CSP;
    if (guid_eq(guid, &gGuidAppleCSPDL)) return service == CSSM_SERVICE_CSP || service == CSSM_SERVICE_DL;
    if (guid_eq(guid, &gGuidAppleFileDL)) return service == CSSM_SERVICE_DL;
    if (guid_eq(guid, &gGuidAppleX509CL)) return service == CSSM_SERVICE_CL;
    if (guid_eq(guid, &gGuidAppleX509TP)) return service == CSSM_SERVICE_TP;
    if (guid_eq(guid, &gGuidCssm)) return true;
    return false;
}

static int attached_index(CSSM_MODULE_HANDLE handle) {
    for (int i = 0; i < CSSM_MAX_ATTACHED; i++)
        if (gAttachedModules[i].used && gAttachedModules[i].handle == handle) return i;
    return -1;
}

CSSM_RETURN CSSM_Init(const CSSM_VERSION *Version, CSSM_PRIVILEGE_SCOPE Scope, const CSSM_GUID *CallerGuid, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_PVC_MODE *PvcPolicy, const void *Reserved) {
    (void)Scope;
    (void)KeyHierarchy;
    (void)Reserved;
    if (!Version || !CallerGuid || !PvcPolicy) return CSSM_ERR_INVALID_POINTER;
    gInitCount++;
    return 0;
}

CSSM_RETURN CSSM_Terminate(void) {
    for (int i = 0; i < CSSM_MAX_ATTACHED; i++)
        if (gAttachedModules[i].used) return CSSM_ERR_FUNCTION_FAILED;
    if (gInitCount == 0) return CSSM_ERR_NOT_INITIALIZED;
    if (--gInitCount == 0) gNumLoadedModules = 0;
    return 0;
}

CSSM_RETURN CSSM_ModuleLoad(const CSSM_GUID *ModuleGuid, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_API_ModuleEventHandler AppNotifyCallback, void *AppNotifyCallbackCtx) {
    (void)KeyHierarchy;
    (void)AppNotifyCallback;
    (void)AppNotifyCallbackCtx;
    if (!ModuleGuid) return CSSM_ERR_INVALID_POINTER;
    if (!guid_known(ModuleGuid)) return CSSM_ERR_MDS_ERROR;
    int i = loaded_index(ModuleGuid);
    if (i >= 0) gLoadedModules[i].count++;
    else if (gNumLoadedModules < CSSM_MAX_LOADED) {
        gLoadedModules[gNumLoadedModules].guid = ModuleGuid;
        gLoadedModules[gNumLoadedModules].count = 1;
        gNumLoadedModules++;
    }
    return 0;
}

CSSM_RETURN CSSM_ModuleUnload(const CSSM_GUID *ModuleGuid, CSSM_API_ModuleEventHandler AppNotifyCallback, void *AppNotifyCallbackCtx) {
    (void)AppNotifyCallback;
    (void)AppNotifyCallbackCtx;
    if (!ModuleGuid) return CSSM_ERR_INVALID_POINTER;
    int i = loaded_index(ModuleGuid);
    if (i < 0) return CSSM_ERR_MODULE_NOT_LOADED;
    if (--gLoadedModules[i].count == 0) gLoadedModules[i] = gLoadedModules[--gNumLoadedModules];
    return 0;
}

CSSM_RETURN CSSM_ModuleAttach(const CSSM_GUID *ModuleGuid, const CSSM_VERSION *Version, const CSSM_API_MEMORY_FUNCS *MemoryFuncs, uint32_t SubserviceID, CSSM_SERVICE_TYPE SubServiceType, CSSM_ATTACH_FLAGS AttachFlags, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_FUNC_NAME_ADDR *FunctionTable, uint32_t NumFunctionTable, const void *Reserved, CSSM_MODULE_HANDLE_PTR NewModuleHandle) {
    (void)SubserviceID;
    (void)AttachFlags;
    (void)KeyHierarchy;
    (void)FunctionTable;
    (void)NumFunctionTable;
    (void)Reserved;
    if (!NewModuleHandle) return CSSM_ERR_INVALID_POINTER;
    *NewModuleHandle = 0;
    if (!ModuleGuid || !Version) return CSSM_ERR_INVALID_POINTER;
    if (loaded_index(ModuleGuid) < 0) return CSSM_ERR_MODULE_NOT_LOADED;
    if (!service_supported(ModuleGuid, SubServiceType)) return CSSM_ERR_INVALID_SERVICE_MASK;
    if (!MemoryFuncs) return CSSM_ERR_INVALID_POINTER;
    for (int i = 0; i < CSSM_MAX_ATTACHED; i++) {
        if (gAttachedModules[i].used) continue;
        gAttachedModules[i].used = true;
        gAttachedModules[i].handle = gNextModuleHandle++;
        gAttachedModules[i].guid = ModuleGuid;
        gAttachedModules[i].version = *Version;
        gAttachedModules[i].service = SubServiceType;
        gAttachedModules[i].mem = *MemoryFuncs;
        *NewModuleHandle = gAttachedModules[i].handle;
        return 0;
    }
    return CSSM_ERR_FUNCTION_FAILED;
}

CSSM_RETURN CSSM_ModuleDetach(CSSM_MODULE_HANDLE ModuleHandle) {
    int i = attached_index(ModuleHandle);
    if (i < 0) return CSSM_ERR_INVALID_ADDIN_HANDLE;
    memset(&gAttachedModules[i], 0, sizeof(gAttachedModules[i]));
    return 0;
}

CSSM_RETURN CSSM_GetAPIMemoryFunctions(CSSM_MODULE_HANDLE AddInHandle, CSSM_API_MEMORY_FUNCS_PTR AppMemoryFuncs) {
    int i = attached_index(AddInHandle);
    if (i < 0) return CSSM_ERR_INVALID_ADDIN_HANDLE;
    if (!AppMemoryFuncs) return CSSM_ERR_INVALID_POINTER;
    *AppMemoryFuncs = gAttachedModules[i].mem;
    return 0;
}

CSSM_RETURN CSSM_GetModuleGUIDFromHandle(CSSM_MODULE_HANDLE ModuleHandle, CSSM_GUID_PTR ModuleGUID) {
    int i = attached_index(ModuleHandle);
    if (i < 0) return CSSM_ERR_INVALID_ADDIN_HANDLE;
    if (!ModuleGUID) return CSSM_ERR_INVALID_POINTER;
    *ModuleGUID = *gAttachedModules[i].guid;
    return 0;
}

CSSM_RETURN CSSM_GetSubserviceUIDFromHandle(CSSM_MODULE_HANDLE ModuleHandle, CSSM_SUBSERVICE_UID_PTR SubserviceUID) {
    int i = attached_index(ModuleHandle);
    if (i < 0) return CSSM_ERR_INVALID_ADDIN_HANDLE;
    if (!SubserviceUID) return CSSM_ERR_INVALID_POINTER;
    SubserviceUID->Guid = *gAttachedModules[i].guid;
    SubserviceUID->Version = gAttachedModules[i].version;
    SubserviceUID->SubserviceId = 0;
    SubserviceUID->SubserviceType = gAttachedModules[i].service;
    return 0;
}

CSSM_RETURN CSSM_SetPrivilege(CSSM_PRIVILEGE Privilege) {
    gCssmPrivilege = Privilege;
    return 0;
}

CSSM_RETURN CSSM_GetPrivilege(CSSM_PRIVILEGE *Privilege) {
    if (!Privilege) return CSSM_ERR_INVALID_POINTER;
    *Privilege = gCssmPrivilege;
    return 0;
}

CSSM_RETURN CSSM_ListAttachedModuleManagers(uint32_t *NumberOfModuleManagers, CSSM_GUID_PTR ModuleManagerGuids) {
    (void)ModuleManagerGuids;
    if (!NumberOfModuleManagers) return CSSM_ERR_INVALID_POINTER;
    *NumberOfModuleManagers = 0;
    return 0;
}

/* errSecErrnoBase/Limit (SDK cssmapple.h): the host maps this range
 * through strerror() before looking at any CSSM table. */
#define ERRNO_BASE 100000
#define ERRNO_LIMIT 100255

const char *cssmErrorString(CSSM_RETURN error) {
    static _Thread_local char buf[300];
    if (error >= ERRNO_BASE && error <= ERRNO_LIMIT) {
        snprintf(buf, sizeof buf, "UNIX[%s]", strerror((int)error - ERRNO_BASE));
        return buf;
    }
    if (error == 0) return "No error.";
    switch (error) {
#define X(v, s) case v: return s;
        B65_CSSM_ERRORS(X)
#undef X
    default:
        snprintf(buf, sizeof buf, "unknown error %ld=%lx", (long)error, (long)error);
        return buf;
    }
}

void cssmPerror(const char *how, CSSM_RETURN error) {
    fprintf(stderr, "%s: %s\n", how ? how : "error", cssmErrorString(error));
}
