/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenGPUInterface.h - Driver-neutral GPU & display kernel/user ABI contract.
 *
 * One owner per fact:
 *   - Display modeset, flush, atomic page-flip, VBlank, and hardware cursor
 *     belong to EdenDisplay providers (brightness belongs to IODisplay only).
 *   - Hardware Vulkan ICD selection belongs to libvulkan.1.dylib querying
 *     IORegistry EdenGPUAccelerator properties (VulkanICDPath, IsHardware).
 *   - GPU memory and timeline synchronization belong to EdenGPUCore
 *     (EdenGPUBuffer, EdenSyncObj, EdenDisplay).
 */
#ifndef EDEN_GPU_INTERFACE_H
#define EDEN_GPU_INTERFACE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDEN_GPU_ABI_VERSION 1u
#define EDEN_GPU_PAGE_SIZE   16384u
#define EDEN_GPU_CURSOR_DIM  64u

/* UserClient open type for display operations (matches IOVirtIOGPU type=2). */
#define EDEN_GPU_USERCLIENT_DISPLAY 2u

/* IORegistry discovery properties (no hardcoded service names). */
#define EDEN_GPU_PROP_DISPLAY     "EdenDisplay"
#define EDEN_GPU_PROP_PRIORITY    "EdenGPUPriority"
#define EDEN_GPU_PROP_VENDOR      "EdenGPUVendor"
#define EDEN_GPU_PROP_CAPS        "EdenGPUCapabilities"
#define EDEN_GPU_PROP_ABI_VERSION "EdenGPUInterfaceVersion"

#define EDEN_GPU_PROP_ACCEL       "EdenGPUAccelerator"
#define EDEN_GPU_PROP_VK_ICD_PATH "VulkanICDPath"
#define EDEN_GPU_PROP_VK_ICD_NAME "VulkanICDName"
#define EDEN_GPU_PROP_IS_HARDWARE "IsHardware"

/* Provider priority levels (higher wins during IORegistry discovery). */
#define EDEN_GPU_PRIORITY_FIRMWARE  10u
#define EDEN_GPU_PRIORITY_VIRTIO    50u
#define EDEN_GPU_PRIORITY_NATIVE_HW 100u

/* Vendor identifiers. */
enum {
    EDEN_GPU_VENDOR_UNKNOWN  = 0u,
    EDEN_GPU_VENDOR_FIRMWARE = 1u,
    EDEN_GPU_VENDOR_VIRTIO   = 2u,
    EDEN_GPU_VENDOR_INTEL    = 3u,
    EDEN_GPU_VENDOR_AMD      = 4u,
    EDEN_GPU_VENDOR_NVIDIA   = 5u,
    EDEN_GPU_VENDOR_APPLE    = 6u,
};

/* Display & accelerator capability flags (brightness is IODisplay-only). */
#define EDEN_GPU_CAP_FIRMWARE_FB  (1ULL << 0)
#define EDEN_GPU_CAP_MODESET      (1ULL << 1)
#define EDEN_GPU_CAP_FLUSH_RECT   (1ULL << 2)
#define EDEN_GPU_CAP_HW_CURSOR    (1ULL << 3)
#define EDEN_GPU_CAP_SCANOUT_BLOB (1ULL << 4)
#define EDEN_GPU_CAP_PAGE_FLIP    (1ULL << 5)
#define EDEN_GPU_CAP_VBLANK       (1ULL << 6)
#define EDEN_GPU_CAP_GEM_MEMORY   (1ULL << 7)
#define EDEN_GPU_CAP_EXECBUF      (1ULL << 8)
#define EDEN_GPU_CAP_FENCE_SYNC   (1ULL << 9)

/* Common IOUserClient externalMethod selectors (aligned with IOVirtIOGPU 0..22). */
enum {
    kEdenGPUSelectorGetDisplayInfo        = 0,
    kEdenGPUSelectorSetMode               = 1,
    kEdenGPUSelectorFlush                 = 2,
    kEdenGPUSelectorUpdateCursor          = 3,
    kEdenGPUSelectorMoveCursor            = 4,
    kEdenGPUSelectorSetScanoutBlob        = 20,
    kEdenGPUSelectorSetRefreshSuppression = 21,
    kEdenGPUSelectorSetCursorImage        = 22,
    kEdenGPUSelectorGetCapabilities       = 23,
    kEdenGPUSelectorPageFlip              = 24,
    kEdenGPUSelectorWaitVBlank            = 25,
    kEdenGPUSelectorSyncCreate            = 26,
    kEdenGPUSelectorSyncDestroy           = 27,
    kEdenGPUSelectorSyncSignal            = 28,
    kEdenGPUSelectorSyncWait              = 29,
    kEdenGPUSelectorSyncRead              = 30,
    kEdenGPUSelectorImportResource        = 31,
    kEdenGPUSelectorSyncImport            = 32,
};

typedef struct eden_gpu_capabilities {
    uint32_t abi_version;
    uint32_t vendor;
    uint32_t priority;
    uint32_t pci_vendor_id;
    uint32_t pci_device_id;
    uint32_t active_width;
    uint32_t active_height;
    uint32_t active_stride;
    uint64_t caps;
    uint64_t reserved;
} eden_gpu_capabilities_t;

typedef struct eden_gpu_vblank_info {
    uint64_t sequence;
    uint64_t timestamp_ns;
    uint32_t scanout_id;
    uint32_t refresh_period_ns;
} eden_gpu_vblank_info_t;

typedef struct eden_gpu_page_flip_req {
    uint32_t scanout_id;
    uint32_t resource_id;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t stride;
    uint64_t flags;
} eden_gpu_page_flip_req_t;

#if defined(__cplusplus)
static_assert(sizeof(eden_gpu_capabilities_t) == 48, "eden_gpu_capabilities_t size");
static_assert(offsetof(eden_gpu_capabilities_t, caps) == 32, "caps offset");
static_assert(sizeof(eden_gpu_vblank_info_t) == 24, "eden_gpu_vblank_info_t size");
static_assert(offsetof(eden_gpu_vblank_info_t, timestamp_ns) == 8, "timestamp_ns offset");
static_assert(sizeof(eden_gpu_page_flip_req_t) == 32, "eden_gpu_page_flip_req_t size");
static_assert(offsetof(eden_gpu_page_flip_req_t, flags) == 24, "flags offset");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(eden_gpu_capabilities_t) == 48, "eden_gpu_capabilities_t size");
_Static_assert(offsetof(eden_gpu_capabilities_t, caps) == 32, "caps offset");
_Static_assert(sizeof(eden_gpu_vblank_info_t) == 24, "eden_gpu_vblank_info_t size");
_Static_assert(offsetof(eden_gpu_vblank_info_t, timestamp_ns) == 8, "timestamp_ns offset");
_Static_assert(sizeof(eden_gpu_page_flip_req_t) == 32, "eden_gpu_page_flip_req_t size");
_Static_assert(offsetof(eden_gpu_page_flip_req_t, flags) == 24, "flags offset");
#endif

#ifdef __cplusplus
}
#endif

#endif /* EDEN_GPU_INTERFACE_H */
