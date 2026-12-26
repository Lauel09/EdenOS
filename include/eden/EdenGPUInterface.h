/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenGPUInterface.h - Common kernel and userspace GPU driver ABI (`GPU-2`).
 *
 * Vendor-neutral interface for display mode setting, scanout flush, hardware
 * cursor, backlight brightness, GEM buffer memory management, command buffer
 * submission, and fence synchronization across Intel, VirtIO, firmware GOP,
 * and future Nvidia/Apple GPU drivers.
 */

#ifndef EDEN_GPU_INTERFACE_H
#define EDEN_GPU_INTERFACE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDEN_GPU_ABI_VERSION 1u

/* IOKit service class names probed in priority order by SkyLightServer / Mesa */
#define EDEN_GPU_SERVICE_INTEL "EdenIntelGfx"
#define EDEN_GPU_SERVICE_DRMKPI "EdenDRMKPI"
#define EDEN_GPU_SERVICE_VIRTIO "IOVirtIOGPU"
#define EDEN_GPU_SERVICE_GOP "IOGOPFramebuffer"

/* IOServiceOpen user-client connection types */
#define EDEN_GPU_USERCLIENT_DISPLAY 2u /* Compatible with IOVirtIOGPU display/3D client */
#define EDEN_GPU_USERCLIENT_RENDER 3u  /* Dedicated GEM/execbuf render client */

/* Provider priority tiers (higher wins active primary display/render selection) */
#define EDEN_GPU_PRIORITY_FIRMWARE 10u   /* UEFI GOP / simple framebuffer fallback */
#define EDEN_GPU_PRIORITY_VIRTIO 50u     /* Paravirtualized VirtIO-GPU */
#define EDEN_GPU_PRIORITY_NATIVE_HW 100u /* Native PCI/SoC GPU (Intel, Nvidia, Apple) */

/* Vendor families */
typedef enum eden_gpu_vendor {
    EDEN_GPU_VENDOR_UNKNOWN = 0u,
    EDEN_GPU_VENDOR_FIRMWARE = 1u,
    EDEN_GPU_VENDOR_VIRTIO = 2u,
    EDEN_GPU_VENDOR_INTEL = 3u,
    EDEN_GPU_VENDOR_NVIDIA = 4u,
    EDEN_GPU_VENDOR_APPLE = 5u,
} eden_gpu_vendor_t;

/* Capability bitmask returned by kEdenGPUSelectorGetCapabilities */
#define EDEN_GPU_CAP_MODESET (1ULL << 0)
#define EDEN_GPU_CAP_FLUSH_RECT (1ULL << 1)
#define EDEN_GPU_CAP_HW_CURSOR (1ULL << 2)
#define EDEN_GPU_CAP_BACKLIGHT (1ULL << 3)
#define EDEN_GPU_CAP_GEM_MEMORY (1ULL << 4)
#define EDEN_GPU_CAP_EXECBUF (1ULL << 5)
#define EDEN_GPU_CAP_FENCE_SYNC (1ULL << 6)
#define EDEN_GPU_CAP_SCANOUT_BLOB (1ULL << 7)
#define EDEN_GPU_CAP_GPU_RESET (1ULL << 8)
#define EDEN_GPU_CAP_FIRMWARE_FB (1ULL << 9)

/* Normalized pixel format tags (DRM fourcc-aligned) */
#define EDEN_GPU_FMT_BGRA8888 0x34325241u /* AR24 / B8G8R8A8 */
#define EDEN_GPU_FMT_BGRX8888 0x34325258u /* XR24 / B8G8R8X8 */
#define EDEN_GPU_FMT_RGBA8888 0x34324241u /* AB24 / R8G8B8A8 */
#define EDEN_GPU_FMT_RGB565 0x36314752u   /* RG16 */

/* GEM allocation flags */
#define EDEN_GPU_GEM_CPU_MAPPABLE (1u << 0)
#define EDEN_GPU_GEM_SCANOUT (1u << 1)
#define EDEN_GPU_GEM_COHERENT (1u << 2)
#define EDEN_GPU_GEM_BATCH (1u << 3)
#define EDEN_GPU_GEM_PINNED_GGTT (1u << 4)

/* Backlight normalized scale: 0 (off) .. 10000 (100.00%) */
#define EDEN_GPU_BRIGHTNESS_MAX_NORM 10000u

/* Limits */
#define EDEN_GPU_MAX_PROVIDERS 8u
#define EDEN_GPU_MAX_MODES 32u
#define EDEN_GPU_MAX_WIDTH 7680u
#define EDEN_GPU_MAX_HEIGHT 4320u
#define EDEN_GPU_CURSOR_DIM 64u
#define EDEN_GPU_MAX_GEM_HANDLES 256u
#define EDEN_GPU_MAX_CONTEXTS 64u
#define EDEN_GPU_MAX_BO_SIZE (512ULL * 1024ULL * 1024ULL)

/*
 * IOUserClient external method selectors.
 *
 * Selectors 1..22 match existing IOVirtIOGPU wire selectors verbatim so
 * SkyLightServer and Mesa remain 100% compatible across all providers.
 * Selectors 30..55 provide the common GPU capability, backlight, GEM,
 * execbuf, fence synchronization, and reset-stats ABI.
 */
enum eden_gpu_selector {
    /* Legacy-compatible display / VirtIO selectors */
    kEdenGPUSelectorGetInfo = 0u,
    kEdenGPUSelectorSetMode = 1u,
    kEdenGPUSelectorFlush = 2u,
    kEdenGPUSelectorUpdateCursor = 3u,
    kEdenGPUSelectorMoveCursor = 4u,
    kEdenGPUSelectorGetFeatures = 10u,
    kEdenGPUSelectorWaitFence = 19u,
    kEdenGPUSelectorSetScanoutBlob = 20u,
    kEdenGPUSelectorSetRefreshSuppression = 21u,
    kEdenGPUSelectorSetCursorImage = 22u,

    /* Common GPU display & backlight extensions */
    kEdenGPUSelectorGetCapabilities = 30u,
    kEdenGPUSelectorGetModeList = 31u,
    kEdenGPUSelectorGetBrightness = 32u,
    kEdenGPUSelectorSetBrightness = 33u,

    /* Common GEM memory management */
    kEdenGPUSelectorGemAlloc = 40u,
    kEdenGPUSelectorGemFree = 41u,
    kEdenGPUSelectorGemMap = 42u,
    kEdenGPUSelectorGemUnmap = 43u,
    kEdenGPUSelectorGemExport = 44u,
    kEdenGPUSelectorGemImport = 45u,

    /* Common command submission, contexts, and fence sync */
    kEdenGPUSelectorCtxCreate = 50u,
    kEdenGPUSelectorCtxDestroy = 51u,
    kEdenGPUSelectorExecBuf = 52u,
    kEdenGPUSelectorFenceWait = 53u,
    kEdenGPUSelectorFencePoll = 54u,
    kEdenGPUSelectorGetResetStats = 55u,
};

/* Common error codes (0 = success, negative POSIX-style codes in pure C core) */
typedef enum eden_gpu_status {
    EDEN_GPU_OK = 0,
    EDEN_GPU_ERR_INVAL = -22,    /* EINVAL */
    EDEN_GPU_ERR_NOMEM = -12,    /* ENOMEM */
    EDEN_GPU_ERR_NOENT = -2,     /* ENOENT */
    EDEN_GPU_ERR_NOSPC = -28,    /* ENOSPC */
    EDEN_GPU_ERR_BUSY = -16,     /* EBUSY */
    EDEN_GPU_ERR_TIMEDOUT = -60, /* ETIMEDOUT */
    EDEN_GPU_ERR_UNSUP = -45,    /* ENOTSUP */
    EDEN_GPU_ERR_IO = -5,        /* EIO */
    EDEN_GPU_ERR_RESET = -54,    /* ECONNRESET / GPU hang reset */
} eden_gpu_status_t;

typedef struct eden_gpu_mode {
    uint32_t width;
    uint32_t height;
    uint32_t refresh_mhz; /* Refresh rate in millihertz (e.g. 60000 = 60 Hz) */
    uint32_t stride;
    uint32_t bpp;
    uint32_t pixel_format;
    uint32_t flags; /* bit 0: preferred/native panel mode */
    uint32_t reserved;
} eden_gpu_mode_t;

#define EDEN_GPU_MODE_FLAG_PREFERRED (1u << 0)

typedef struct eden_gpu_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
} eden_gpu_rect_t;

typedef struct eden_gpu_cursor_state {
    uint32_t x;
    uint32_t y;
    uint32_t hot_x;
    uint32_t hot_y;
    uint32_t visible;
    uint32_t reserved;
} eden_gpu_cursor_state_t;

typedef struct eden_gpu_brightness_info {
    uint32_t current_level;
    uint32_t max_level;
    uint32_t normalized; /* 0..EDEN_GPU_BRIGHTNESS_MAX_NORM */
    uint32_t supported;
} eden_gpu_brightness_info_t;

typedef struct eden_gpu_capabilities {
    uint32_t abi_version;
    uint32_t vendor;
    uint32_t pci_vendor_id;
    uint32_t pci_device_id;
    uint32_t priority;
    uint32_t mode_count;
    uint64_t caps;
    uint32_t active_width;
    uint32_t active_height;
    uint32_t active_stride;
    uint32_t active_bpp;
    char name[32];
} eden_gpu_capabilities_t;

typedef struct eden_gpu_gem_alloc_req {
    uint64_t size;
    uint32_t flags;
    uint32_t alignment; /* 0 -> 4096 page alignment */
} eden_gpu_gem_alloc_req_t;

typedef struct eden_gpu_gem_alloc_resp {
    uint32_t handle;
    uint32_t reserved;
    uint64_t aligned_size;
    uint64_t gpu_va;
} eden_gpu_gem_alloc_resp_t;

typedef struct eden_gpu_execbuf_req {
    uint32_t ctx_id;
    uint32_t batch_handle;
    uint32_t batch_offset;
    uint32_t batch_len;
    uint32_t engine_id; /* 0 = RCS0 / primary 3D render engine */
    uint32_t flags;
} eden_gpu_execbuf_req_t;

typedef struct eden_gpu_execbuf_resp {
    uint64_t fence_seqno;
} eden_gpu_execbuf_resp_t;

typedef struct eden_gpu_fence_status {
    uint64_t requested_seqno;
    uint64_t completed_seqno;
    uint32_t signaled;
    int32_t error;
} eden_gpu_fence_status_t;

typedef struct eden_gpu_reset_stats {
    uint32_t reset_count;
    uint32_t active_hangs;
    uint32_t fallback_count;
    uint32_t reserved;
} eden_gpu_reset_stats_t;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_GPU_INTERFACE_H */
