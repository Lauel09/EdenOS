/*
 * eden_vk_iosurface.h - Shared zero-copy IOSurface <-> Vulkan external-memory
 * bridge for OpenGL (Zink), Metal (Indium), and SkyLightServer compositor.
 *
 * When VirtIO-GPU Venus blob memory is active and the IOSurface carries a
 * valid virtio_res_id, binds the surface without CPU pixel staging copies and
 * synchronizes VirtIO fence sequence numbers via IOSurfaceSetVirtIOFenceSeq.
 * On software Vulkan ICDs (Lavapipe / SwiftShader) or 2D-only hosts, falls
 * back automatically to host-visible VkDeviceMemory + IOSurfaceLock sharing.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef EDEN_VK_IOSURFACE_H
#define EDEN_VK_IOSURFACE_H

#include <stdint.h>
#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shared handle-fd magic & kinds (matches vn_renderer_eden.c) */
#define EDEN_VK_GPU_FD_MAGIC    0x45444750u /* 'EDGP' */
#define EDEN_VK_GPU_FD_KIND_BO   1u
#define EDEN_VK_GPU_FD_KIND_SYNC 2u

typedef enum EdenVkIOSurfaceMode {
    EDEN_VK_IOSURFACE_MODE_NONE = 0,
    EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY = 1,
    EDEN_VK_IOSURFACE_MODE_CPU_SHARED = 2,
} EdenVkIOSurfaceMode;

typedef struct EdenVkIOSurfaceImage {
    VkImage image;
    VkDeviceMemory memory;
    VkFormat format;
    uint32_t width;
    uint32_t height;
    uint32_t bytes_per_row;
    uint32_t iosurface_id;
    uint32_t virtio_res_id;
    uint32_t virtio_flags;
    uint32_t sync_id;
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
    uint64_t cpu_copy_count;
    EdenVkIOSurfaceMode mode;
    void *iosurface_ref;
    void *mapped_ptr;
    VkDeviceSize alloc_size;
} EdenVkIOSurfaceImage;

/* Import an IOSurfaceRef as a VkImage + VkDeviceMemory. Retains iosurface_ref. */
VkResult eden_vk_iosurface_import(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    void *iosurface_ref,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img);

/* Import an IOSurface via Mach send right (IOSurfaceLookupFromMachPort).
 * Preferred cross-process sharing API (no legacy global IOSurfaceLookup). */
VkResult eden_vk_iosurface_import_mach_port(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t mach_port,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img);

/* Deprecated legacy ID lookup stub: returns VK_ERROR_INVALID_EXTERNAL_HANDLE
 * (legacy global IOSurfaceLookup is retired; use eden_vk_iosurface_import_mach_port). */
VkResult eden_vk_iosurface_import_by_id(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t iosurface_id,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img);

/* Create an unlinked POSIX handle fd wrapping a VirtIO-GPU blob resource ID
 * for VK_KHR_external_memory_fd / EGL_LINUX_DMA_BUF_EXT import. Caller closes fd. */
int eden_vk_iosurface_create_dmabuf_fd(uint32_t virtio_res_id, uint64_t size);

/* Parse a VirtIO-GPU blob resource ID from an exported handle fd. Returns 0 on error. */
uint32_t eden_vk_iosurface_fd_get_res_id(int fd, uint64_t *out_size);

/* Timeline EdenSyncObj operations (cross-process GPU fence synchronization). */
uint32_t eden_vk_sync_create(uint64_t initial_val);
int      eden_vk_sync_import(uint32_t sync_id, uint64_t *out_completed);
void     eden_vk_sync_destroy(uint32_t sync_id);
int      eden_vk_sync_signal(uint32_t sync_id, uint64_t value);
int      eden_vk_sync_wait(uint32_t sync_id, uint64_t target_val, uint32_t timeout_ms,
                           uint64_t *out_completed);
int      eden_vk_sync_read(uint32_t sync_id, uint64_t *out_completed);

/* Ensure VkImage contents reflect the latest IOSurface pixels.
 * Zero-copy Venus blob path: fence-checks only (no CPU copy).
 * CPU fallback path: locks IOSurface read-only and copies rows into mapped memory. */
VkResult eden_vk_iosurface_sync_from_surface(
    VkDevice device,
    VkQueue queue,
    VkCommandPool cmd_pool,
    EdenVkIOSurfaceImage *img);

/* Ensure IOSurface reflects the latest VkImage contents and publish fence_seq.
 * Zero-copy Venus blob path: publishes fence_seq to IOSurfaceRoot (no CPU copy).
 * CPU fallback path: reads linear VkImage memory into locked IOSurface. */
VkResult eden_vk_iosurface_sync_to_surface(
    VkDevice device,
    VkQueue queue,
    VkCommandPool cmd_pool,
    EdenVkIOSurfaceImage *img,
    uint64_t fence_seq);

/* Destroy VkImage + VkDeviceMemory and release retained IOSurfaceRef. */
void eden_vk_iosurface_destroy(
    VkDevice device,
    EdenVkIOSurfaceImage *img);

/* Returns human-readable mode string ("venus-zero-copy", "cpu-shared", "none"). */
const char *eden_vk_iosurface_mode_name(EdenVkIOSurfaceMode mode);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VK_IOSURFACE_H */
