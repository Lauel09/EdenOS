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
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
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

/* Lookup an IOSurface by IOSurfaceID and import it as a VkImage + VkDeviceMemory. */
VkResult eden_vk_iosurface_import_by_id(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t iosurface_id,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img);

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
