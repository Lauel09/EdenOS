/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenDRMKPI.h - IOKit kernel extension exposing the common GPU provider
 * registry, display/backlight dispatch, GEM memory manager, and fence sync
 * (`GPU-2`).
 */

#pragma once

#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>

#include "eden_drm_core.h"

class EdenDRMKPI : public IOService {
    OSDeclareDefaultStructors(EdenDRMKPI);

public:
    static EdenDRMKPI *sharedInstance();

    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type, OSDictionary *properties,
                                   IOUserClient **handler) APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityID,
                                   UInt32 type,
                                   IOUserClient **handler) APPLE_KEXT_OVERRIDE;

    /* Kernel-internal provider registration API for GPU drivers */
    IOReturn registerProvider(const eden_gpu_provider_desc_t *desc,
                              uint32_t *outProviderId);
    IOReturn unregisterProvider(uint32_t providerId);
    IOReturn markProviderFailed(uint32_t providerId);

    /* Synchronized core dispatch for IOUserClient */
    IOReturn getCapabilities(eden_gpu_capabilities_t *outCaps);
    IOReturn setMode(uint32_t width, uint32_t height,
                     eden_gpu_mode_t *outActive);
    IOReturn flushRect(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    IOReturn setRefreshSuppression(bool suppress, bool *outPrev);
    IOReturn cursorUpdate(uint32_t x, uint32_t y, uint32_t hotX, uint32_t hotY,
                          bool visible);
    IOReturn cursorMove(uint32_t x, uint32_t y);
    IOReturn cursorSetImage(const uint32_t *pixels, uint32_t width,
                            uint32_t height);
    IOReturn getBrightness(eden_gpu_brightness_info_t *outInfo);
    IOReturn setBrightness(uint32_t normalizedLevel);

    IOReturn gemAlloc(uint32_t clientId, const eden_gpu_gem_alloc_req_t *req,
                      eden_gpu_gem_alloc_resp_t *outResp);
    IOReturn gemFree(uint32_t clientId, uint32_t handle);
    IOReturn gemMap(uint32_t clientId, uint32_t handle, uint64_t *outVa,
                    uint64_t *outSize);
    IOReturn gemUnmap(uint32_t clientId, uint32_t handle);
    IOReturn gemExport(uint32_t clientId, uint32_t handle, uint32_t *outName);
    IOReturn gemImport(uint32_t clientId, uint32_t globalName,
                       uint32_t *outHandle, uint64_t *outSize);
    IOReturn ctxCreate(uint32_t clientId, uint32_t flags, uint32_t *outCtxId);
    IOReturn ctxDestroy(uint32_t clientId, uint32_t ctxId);
    IOReturn execBuf(uint32_t clientId, const eden_gpu_execbuf_req_t *req,
                     eden_gpu_execbuf_resp_t *outResp);
    IOReturn fencePoll(uint64_t seqno, eden_gpu_fence_status_t *outStatus);
    IOReturn getResetStats(eden_gpu_reset_stats_t *outStats);
    void     cleanupClient(uint32_t clientId);

private:
    static IOReturn statusToIOReturn(int rc);

    IOLock          *fLock;
    eden_drm_core_t  fCore;
    uint32_t         fNextClientId;
};

class EdenDRMKPIUserClient : public IOUserClient {
    OSDeclareDefaultStructors(EdenDRMKPIUserClient);

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken,
                              UInt32 type,
                              OSDictionary *properties) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientClose() APPLE_KEXT_OVERRIDE;
    virtual IOReturn externalMethod(
        uint32_t selector, IOExternalMethodArguments *args,
        IOExternalMethodDispatch *dispatch, OSObject *target,
        void *reference) APPLE_KEXT_OVERRIDE;

private:
    EdenDRMKPI *fOwner;
    uint32_t    fClientId;
    uint32_t    fClientType;
};
