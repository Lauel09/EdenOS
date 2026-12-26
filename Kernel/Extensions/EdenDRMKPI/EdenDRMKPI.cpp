/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenDRMKPI.cpp - IOKit service & IOUserClient wrapper around eden_drm_core
 * (`GPU-2`).
 */

#include "EdenDRMKPI.h"

#include <IOKit/IOLib.h>

#define super IOService
OSDefineMetaClassAndStructors(EdenDRMKPI, IOService);

static EdenDRMKPI *gSharedDRMKPI = NULL;

EdenDRMKPI *EdenDRMKPI::sharedInstance() {
    return gSharedDRMKPI;
}

IOReturn EdenDRMKPI::statusToIOReturn(int rc) {
    switch (rc) {
    case EDEN_GPU_OK:
        return kIOReturnSuccess;
    case EDEN_GPU_ERR_INVAL:
        return kIOReturnBadArgument;
    case EDEN_GPU_ERR_NOMEM:
        return kIOReturnNoMemory;
    case EDEN_GPU_ERR_NOENT:
        return kIOReturnNotFound;
    case EDEN_GPU_ERR_NOSPC:
        return kIOReturnNoSpace;
    case EDEN_GPU_ERR_BUSY:
        return kIOReturnBusy;
    case EDEN_GPU_ERR_TIMEDOUT:
        return kIOReturnTimeout;
    case EDEN_GPU_ERR_UNSUP:
        return kIOReturnUnsupported;
    case EDEN_GPU_ERR_RESET:
        return kIOReturnAborted;
    default:
        return kIOReturnIOError;
    }
}

bool EdenDRMKPI::start(IOService *provider) {
    if (!super::start(provider))
        return false;

    fLock = IOLockAlloc();
    if (fLock == NULL)
        return false;

    eden_drm_core_init(&fCore);
    fNextClientId = 1u;
    gSharedDRMKPI = this;

    setProperty("EdenGPUInterfaceVersion", EDEN_GPU_ABI_VERSION, 32);
    registerService();
    IOLog("EdenDRMKPI: common GPU driver interface ready (ABI v%u)\n",
          EDEN_GPU_ABI_VERSION);
    return true;
}

void EdenDRMKPI::stop(IOService *provider) {
    if (gSharedDRMKPI == this)
        gSharedDRMKPI = NULL;
    if (fLock != NULL) {
        IOLockLock(fLock);
        eden_drm_core_destroy(&fCore);
        IOLockUnlock(fLock);
    }
    super::stop(provider);
}

void EdenDRMKPI::free() {
    if (fLock != NULL) {
        IOLockFree(fLock);
        fLock = NULL;
    }
    super::free();
}

IOReturn EdenDRMKPI::newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type, OSDictionary *properties,
                                   IOUserClient **handler) {
    if (handler == NULL)
        return kIOReturnBadArgument;

    EdenDRMKPIUserClient *client = new EdenDRMKPIUserClient;
    if (client == NULL)
        return kIOReturnNoMemory;

    if (!client->initWithTask(owningTask, securityID, type, properties) ||
        !client->attach(this) || !client->start(this)) {
        client->release();
        return kIOReturnError;
    }
    *handler = client;
    return kIOReturnSuccess;
}

IOReturn EdenDRMKPI::newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type, IOUserClient **handler) {
    return newUserClient(owningTask, securityID, type, NULL, handler);
}

IOReturn EdenDRMKPI::registerProvider(const eden_gpu_provider_desc_t *desc,
                                      uint32_t *outProviderId) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_register_provider(&fCore, desc, outProviderId);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::unregisterProvider(uint32_t providerId) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_unregister_provider(&fCore, providerId);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::markProviderFailed(uint32_t providerId) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_mark_provider_failed(&fCore, providerId);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::getCapabilities(eden_gpu_capabilities_t *outCaps) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_get_active_capabilities(&fCore, outCaps);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::setMode(uint32_t width, uint32_t height,
                             eden_gpu_mode_t *outActive) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_set_mode(&fCore, width, height, outActive);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::flushRect(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    eden_gpu_rect_t rect = {x, y, w, h};
    IOLockLock(fLock);
    int rc = eden_drm_flush_rect(&fCore, &rect);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::setRefreshSuppression(bool suppress, bool *outPrev) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    int prev = 0;
    IOLockLock(fLock);
    int rc = eden_drm_set_refresh_suppression(&fCore, suppress ? 1 : 0, &prev);
    IOLockUnlock(fLock);
    if (outPrev != NULL)
        *outPrev = (prev != 0);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::cursorUpdate(uint32_t x, uint32_t y, uint32_t hotX,
                                  uint32_t hotY, bool visible) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    eden_gpu_cursor_state_t st = {x, y, hotX, hotY, visible ? 1u : 0u, 0u};
    IOLockLock(fLock);
    int rc = eden_drm_cursor_update(&fCore, &st);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::cursorMove(uint32_t x, uint32_t y) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_cursor_move(&fCore, x, y);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::cursorSetImage(const uint32_t *pixels, uint32_t width,
                                    uint32_t height) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_cursor_set_image(&fCore, pixels, width, height);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::getBrightness(eden_gpu_brightness_info_t *outInfo) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_get_brightness(&fCore, outInfo);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::setBrightness(uint32_t normalizedLevel) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_set_brightness(&fCore, normalizedLevel);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemAlloc(uint32_t clientId,
                              const eden_gpu_gem_alloc_req_t *req,
                              eden_gpu_gem_alloc_resp_t *outResp) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_alloc(&fCore, clientId, req, outResp);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemFree(uint32_t clientId, uint32_t handle) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_free(&fCore, clientId, handle);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemMap(uint32_t clientId, uint32_t handle, uint64_t *outVa,
                            uint64_t *outSize) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_map(&fCore, clientId, handle, outVa, outSize);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemUnmap(uint32_t clientId, uint32_t handle) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_unmap(&fCore, clientId, handle);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemExport(uint32_t clientId, uint32_t handle,
                               uint32_t *outName) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_export(&fCore, clientId, handle, outName);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::gemImport(uint32_t clientId, uint32_t globalName,
                               uint32_t *outHandle, uint64_t *outSize) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_gem_import(&fCore, clientId, globalName, outHandle, outSize);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::ctxCreate(uint32_t clientId, uint32_t flags,
                               uint32_t *outCtxId) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_ctx_create(&fCore, clientId, flags, outCtxId);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::ctxDestroy(uint32_t clientId, uint32_t ctxId) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_ctx_destroy(&fCore, clientId, ctxId);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::execBuf(uint32_t clientId,
                             const eden_gpu_execbuf_req_t *req,
                             eden_gpu_execbuf_resp_t *outResp) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_execbuf(&fCore, clientId, req, outResp);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::fencePoll(uint64_t seqno,
                               eden_gpu_fence_status_t *outStatus) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_fence_poll(&fCore, seqno, outStatus);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

IOReturn EdenDRMKPI::getResetStats(eden_gpu_reset_stats_t *outStats) {
    if (fLock == NULL)
        return kIOReturnNotReady;
    IOLockLock(fLock);
    int rc = eden_drm_get_reset_stats(&fCore, outStats);
    IOLockUnlock(fLock);
    return statusToIOReturn(rc);
}

void EdenDRMKPI::cleanupClient(uint32_t clientId) {
    if (fLock == NULL)
        return;
    IOLockLock(fLock);
    eden_drm_cleanup_client(&fCore, clientId);
    IOLockUnlock(fLock);
}

/* ---- EdenDRMKPIUserClient ---- */

#undef super
#define super IOUserClient
OSDefineMetaClassAndStructors(EdenDRMKPIUserClient, IOUserClient);

static uint32_t gNextUserClientId = 1u;

bool EdenDRMKPIUserClient::initWithTask(task_t owningTask, void *securityToken,
                                        UInt32 type, OSDictionary *properties) {
    if (!super::initWithTask(owningTask, securityToken, type, properties))
        return false;
    fOwner = NULL;
    fClientType = type;
    fClientId = __sync_fetch_and_add(&gNextUserClientId, 1u);
    if (fClientId == 0u)
        fClientId = 1u;
    return true;
}

bool EdenDRMKPIUserClient::start(IOService *provider) {
    if (!super::start(provider))
        return false;
    fOwner = OSDynamicCast(EdenDRMKPI, provider);
    return fOwner != NULL;
}

IOReturn EdenDRMKPIUserClient::clientClose() {
    if (fOwner != NULL) {
        fOwner->cleanupClient(fClientId);
    }
    terminate();
    return kIOReturnSuccess;
}

IOReturn EdenDRMKPIUserClient::externalMethod(
    uint32_t selector, IOExternalMethodArguments *args,
    IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) {
    (void)dispatch;
    (void)target;
    (void)reference;

    if (fOwner == NULL || args == NULL)
        return kIOReturnNotReady;

    switch (selector) {
    case kEdenGPUSelectorSetMode: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        eden_gpu_mode_t active;
        IOReturn kr = fOwner->setMode((uint32_t)args->scalarInput[0],
                                      (uint32_t)args->scalarInput[1], &active);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 3) {
            args->scalarOutput[0] = active.width;
            args->scalarOutput[1] = active.height;
            args->scalarOutput[2] = active.stride;
        }
        return kr;
    }
    case kEdenGPUSelectorFlush: {
        if (args->scalarInputCount < 4)
            return kIOReturnBadArgument;
        return fOwner->flushRect((uint32_t)args->scalarInput[0],
                                 (uint32_t)args->scalarInput[1],
                                 (uint32_t)args->scalarInput[2],
                                 (uint32_t)args->scalarInput[3]);
    }
    case kEdenGPUSelectorUpdateCursor: {
        if (args->scalarInputCount < 5)
            return kIOReturnBadArgument;
        return fOwner->cursorUpdate(
            (uint32_t)args->scalarInput[0], (uint32_t)args->scalarInput[1],
            (uint32_t)args->scalarInput[2], (uint32_t)args->scalarInput[3],
            args->scalarInput[4] != 0ULL);
    }
    case kEdenGPUSelectorMoveCursor: {
        if (args->scalarInputCount < 2)
            return kIOReturnBadArgument;
        return fOwner->cursorMove((uint32_t)args->scalarInput[0],
                                  (uint32_t)args->scalarInput[1]);
    }
    case kEdenGPUSelectorSetRefreshSuppression: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        bool prev = false;
        IOReturn kr = fOwner->setRefreshSuppression(
            args->scalarInput[0] != 0ULL, &prev);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 1) {
            args->scalarOutput[0] = prev ? 1ULL : 0ULL;
        }
        return kr;
    }
    case kEdenGPUSelectorSetCursorImage: {
        if (args->scalarInputCount < 2 || args->structureInput == NULL ||
            args->structureInputSize < 4u)
            return kIOReturnBadArgument;
        uint32_t w = (uint32_t)args->scalarInput[0];
        uint32_t h = (uint32_t)args->scalarInput[1];
        if (w == 0u || h == 0u || w > EDEN_GPU_CURSOR_DIM ||
            h > EDEN_GPU_CURSOR_DIM ||
            args->structureInputSize < (size_t)w * (size_t)h * 4u) {
            return kIOReturnBadArgument;
        }
        return fOwner->cursorSetImage(
            (const uint32_t *)args->structureInput, w, h);
    }
    case kEdenGPUSelectorGetCapabilities: {
        eden_gpu_capabilities_t caps;
        IOReturn kr = fOwner->getCapabilities(&caps);
        if (kr != kIOReturnSuccess)
            return kr;
        if (args->structureOutput != NULL &&
            args->structureOutputSize >= sizeof(caps)) {
            memcpy(args->structureOutput, &caps, sizeof(caps));
            args->structureOutputSize = sizeof(caps);
        }
        if (args->scalarOutputCount >= 6) {
            args->scalarOutput[0] = caps.vendor;
            args->scalarOutput[1] = caps.priority;
            args->scalarOutput[2] = caps.caps;
            args->scalarOutput[3] = caps.active_width;
            args->scalarOutput[4] = caps.active_height;
            args->scalarOutput[5] = caps.active_stride;
        }
        return kIOReturnSuccess;
    }
    case kEdenGPUSelectorGetBrightness: {
        eden_gpu_brightness_info_t info;
        IOReturn kr = fOwner->getBrightness(&info);
        if (kr == kIOReturnSuccess && args->scalarOutputCount >= 3) {
            args->scalarOutput[0] = info.current_level;
            args->scalarOutput[1] = info.max_level;
            args->scalarOutput[2] = info.normalized;
        }
        return kr;
    }
    case kEdenGPUSelectorSetBrightness: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return fOwner->setBrightness((uint32_t)args->scalarInput[0]);
    }
    case kEdenGPUSelectorGemAlloc: {
        if (args->scalarInputCount < 2 || args->scalarOutputCount < 3)
            return kIOReturnBadArgument;
        eden_gpu_gem_alloc_req_t req = {
            args->scalarInput[0],
            (uint32_t)args->scalarInput[1],
            args->scalarInputCount >= 3 ? (uint32_t)args->scalarInput[2] : 0u,
        };
        eden_gpu_gem_alloc_resp_t resp;
        IOReturn kr = fOwner->gemAlloc(fClientId, &req, &resp);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = resp.handle;
            args->scalarOutput[1] = resp.aligned_size;
            args->scalarOutput[2] = resp.gpu_va;
        }
        return kr;
    }
    case kEdenGPUSelectorGemFree: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return fOwner->gemFree(fClientId, (uint32_t)args->scalarInput[0]);
    }
    case kEdenGPUSelectorGemMap: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        uint64_t va = 0ULL, sz = 0ULL;
        IOReturn kr = fOwner->gemMap(fClientId, (uint32_t)args->scalarInput[0],
                                     &va, &sz);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = va;
            args->scalarOutput[1] = sz;
        }
        return kr;
    }
    case kEdenGPUSelectorGemUnmap: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return fOwner->gemUnmap(fClientId, (uint32_t)args->scalarInput[0]);
    }
    case kEdenGPUSelectorGemExport: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint32_t name = 0u;
        IOReturn kr = fOwner->gemExport(
            fClientId, (uint32_t)args->scalarInput[0], &name);
        if (kr == kIOReturnSuccess)
            args->scalarOutput[0] = name;
        return kr;
    }
    case kEdenGPUSelectorGemImport: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        uint32_t h = 0u;
        uint64_t sz = 0ULL;
        IOReturn kr = fOwner->gemImport(
            fClientId, (uint32_t)args->scalarInput[0], &h, &sz);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = h;
            args->scalarOutput[1] = sz;
        }
        return kr;
    }
    case kEdenGPUSelectorCtxCreate: {
        if (args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        uint32_t flags =
            args->scalarInputCount >= 1 ? (uint32_t)args->scalarInput[0] : 0u;
        uint32_t ctxId = 0u;
        IOReturn kr = fOwner->ctxCreate(fClientId, flags, &ctxId);
        if (kr == kIOReturnSuccess)
            args->scalarOutput[0] = ctxId;
        return kr;
    }
    case kEdenGPUSelectorCtxDestroy: {
        if (args->scalarInputCount < 1)
            return kIOReturnBadArgument;
        return fOwner->ctxDestroy(fClientId, (uint32_t)args->scalarInput[0]);
    }
    case kEdenGPUSelectorExecBuf: {
        if (args->scalarInputCount < 4 || args->scalarOutputCount < 1)
            return kIOReturnBadArgument;
        eden_gpu_execbuf_req_t req = {
            (uint32_t)args->scalarInput[0],
            (uint32_t)args->scalarInput[1],
            (uint32_t)args->scalarInput[2],
            (uint32_t)args->scalarInput[3],
            args->scalarInputCount >= 5 ? (uint32_t)args->scalarInput[4] : 0u,
            args->scalarInputCount >= 6 ? (uint32_t)args->scalarInput[5] : 0u,
        };
        eden_gpu_execbuf_resp_t resp;
        IOReturn kr = fOwner->execBuf(fClientId, &req, &resp);
        if (kr == kIOReturnSuccess)
            args->scalarOutput[0] = resp.fence_seqno;
        return kr;
    }
    case kEdenGPUSelectorFencePoll:
    case kEdenGPUSelectorFenceWait:
    case kEdenGPUSelectorWaitFence: {
        if (args->scalarInputCount < 1 || args->scalarOutputCount < 2)
            return kIOReturnBadArgument;
        eden_gpu_fence_status_t st;
        IOReturn kr = fOwner->fencePoll(args->scalarInput[0], &st);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = st.signaled;
            args->scalarOutput[1] = st.completed_seqno;
        }
        return kr;
    }
    case kEdenGPUSelectorGetResetStats: {
        if (args->scalarOutputCount < 3)
            return kIOReturnBadArgument;
        eden_gpu_reset_stats_t rs;
        IOReturn kr = fOwner->getResetStats(&rs);
        if (kr == kIOReturnSuccess) {
            args->scalarOutput[0] = rs.reset_count;
            args->scalarOutput[1] = rs.active_hangs;
            args->scalarOutput[2] = rs.fallback_count;
        }
        return kr;
    }
    default:
        return kIOReturnUnsupported;
    }
}
