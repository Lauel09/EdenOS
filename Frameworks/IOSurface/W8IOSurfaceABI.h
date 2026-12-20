/* SPDX-License-Identifier: MPL-2.0 */
#ifndef W8_IOSURFACE_ABI_H
#define W8_IOSURFACE_ABI_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct W8SurfaceInfo {
    uint64_t width, height, bytesPerElement, bytesPerRow;
    uint64_t elementWidth, elementHeight, offset, allocSize;
    uint32_t pixelFormat, seed, planeCount, isGlobal;
} W8SurfaceInfo;
typedef struct W8CreateArgs {
    uint64_t width, height, bytesPerElement, bytesPerRow;
    uint64_t elementWidth, elementHeight, offset, allocSize;
    uint32_t pixelFormat, isGlobal;
} W8CreateArgs;
/* P8-GPU-1: VirtIO-GPU zero-copy blob metadata attached to an IOSurfaceKernelSurface */
typedef struct W8SurfaceVirtIOInfo {
    uint32_t virtio_res_id;
    uint32_t flags;
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
} W8SurfaceVirtIOInfo;
enum {
    kW8SelCreate = 0,
    kW8SelLookup,
    kW8SelRelease,
    kW8SelLock,
    kW8SelUnlock,
    kW8SelGetSeed,
    kW8SelIncUse,
    kW8SelDecUse,
    kW8SelMachPortRef,
    kW8SelLookupCapable,
    kW8SelGetGlobalUse,
    kW8SelCreateMachPort,   /* scalarIn[0]=surfaceID -> scalarOut[0]=mach_port_name_t (SEND) */
    kW8SelLookupMachPort,   /* scalarIn[0]=mach_port_name_t -> scalarOut[0]=surfaceID, structOut=W8SurfaceInfo (80B) */
    kW8SelSetVirtIOInfo,    /* scalarIn[0]=surfaceID, structIn=W8SurfaceVirtIOInfo (32B) */
    kW8SelGetVirtIOInfo,    /* scalarIn[0]=surfaceID -> structOut=W8SurfaceVirtIOInfo (32B) */
    kW8SelSetVirtIOFence,   /* scalarIn[0]=surfaceID, scalarIn[1]=fence_seq -> scalarOut[0]=prev_fence_seq */
    kW8SelGetStats,         /* -> scalarOut[0]=live_surfaces, scalarOut[1]=total_created, scalarOut[2]=total_destroyed */
    kW8SelNum
};
#ifdef __cplusplus
}
#endif
#if defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(struct W8SurfaceInfo) == 80, "W8SurfaceInfo size");
static_assert(sizeof(struct W8CreateArgs) == 72, "W8CreateArgs size");
static_assert(sizeof(struct W8SurfaceVirtIOInfo) == 32, "W8SurfaceVirtIOInfo size");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(struct W8SurfaceInfo) == 80, "W8SurfaceInfo size");
_Static_assert(sizeof(struct W8CreateArgs) == 72, "W8CreateArgs size");
_Static_assert(sizeof(struct W8SurfaceVirtIOInfo) == 32, "W8SurfaceVirtIOInfo size");
#endif
#endif
