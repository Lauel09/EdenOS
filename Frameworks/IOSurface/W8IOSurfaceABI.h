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
    kW8SelNum
};
#ifdef __cplusplus
}
#endif
#if defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(struct W8SurfaceInfo) == 80, "W8SurfaceInfo size");
static_assert(sizeof(struct W8CreateArgs) == 72, "W8CreateArgs size");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(struct W8SurfaceInfo) == 80, "W8SurfaceInfo size");
_Static_assert(sizeof(struct W8CreateArgs) == 72, "W8CreateArgs size");
#endif
#endif
