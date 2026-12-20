/*
 * eden_vk_iosurface.c - Shared zero-copy IOSurface <-> Vulkan external-memory
 * bridge for OpenGL (Zink), Metal (Indium), and SkyLightServer compositor.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "eden_vk_iosurface.h"
#include "eden_vk_loader.h"

#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#include <CoreFoundation/CoreFoundation.h>

#define EDEN_EXPORT __attribute__((visibility("default")))

/* Mirror of IOSurfaceVirtIOBlobInfo from Frameworks/IOSurface/IOSurfaceRef.h */
typedef struct EdenIOSurfaceVirtIOInfo {
    uint32_t virtio_res_id;
    uint32_t flags;
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
} EdenIOSurfaceVirtIOInfo;

typedef struct EdenIOSurfaceAPI {
    int loaded;
    void *(*lookup)(uint32_t csid);
    uint32_t (*get_id)(void *surf);
    size_t (*get_width)(void *surf);
    size_t (*get_height)(void *surf);
    size_t (*get_bpr)(void *surf);
    uint32_t (*get_pixfmt)(void *surf);
    int (*lock)(void *surf, uint32_t options, uint32_t *seed);
    int (*unlock)(void *surf, uint32_t options, uint32_t *seed);
    void *(*get_base)(void *surf);
    int (*get_virtio_info)(void *surf, EdenIOSurfaceVirtIOInfo *out_info);
    int (*set_virtio_fence)(void *surf, uint64_t fence_seq);
} EdenIOSurfaceAPI;

static EdenIOSurfaceAPI g_ios = {0};

static int ensure_iosurface_api(void)
{
    if (g_ios.loaded)
        return g_ios.get_width != NULL;

    void *h = dlopen("/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface",
                     RTLD_LAZY | RTLD_GLOBAL);
    void *sym_handle = h ? h : RTLD_DEFAULT;

    g_ios.lookup           = (void *(*)(uint32_t))dlsym(sym_handle, "IOSurfaceLookup");
    g_ios.get_id           = (uint32_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetID");
    g_ios.get_width        = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetWidth");
    g_ios.get_height       = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetHeight");
    g_ios.get_bpr          = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetBytesPerRow");
    g_ios.get_pixfmt       = (uint32_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetPixelFormat");
    g_ios.lock             = (int (*)(void *, uint32_t, uint32_t *))dlsym(sym_handle, "IOSurfaceLock");
    g_ios.unlock           = (int (*)(void *, uint32_t, uint32_t *))dlsym(sym_handle, "IOSurfaceUnlock");
    g_ios.get_base         = (void *(*)(void *))dlsym(sym_handle, "IOSurfaceGetBaseAddress");
    g_ios.get_virtio_info  = (int (*)(void *, EdenIOSurfaceVirtIOInfo *))dlsym(sym_handle, "IOSurfaceGetVirtIOBlobInfo");
    g_ios.set_virtio_fence = (int (*)(void *, uint64_t))dlsym(sym_handle, "IOSurfaceSetVirtIOFenceSeq");
    g_ios.loaded = 1;
    return g_ios.get_width != NULL;
}

static VkFormat iosurface_pixfmt_to_vk(uint32_t pixfmt)
{
    switch (pixfmt) {
    case 0x42475241u: /* 'BGRA' */
        return VK_FORMAT_B8G8R8A8_UNORM;
    case 0x52474241u: /* 'RGBA' */
        return VK_FORMAT_R8G8B8A8_UNORM;
    default:
        return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

static uint32_t find_memory_type(VkPhysicalDevice phys_dev,
                                 uint32_t type_filter,
                                 VkMemoryPropertyFlags props)
{
    VkPhysicalDeviceMemoryProperties mp;
    memset(&mp, 0, sizeof(mp));
    vkGetPhysicalDeviceMemoryProperties(phys_dev, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((type_filter & (1u << i)) &&
            (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

EDEN_EXPORT const char *eden_vk_iosurface_mode_name(EdenVkIOSurfaceMode mode)
{
    switch (mode) {
    case EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY:
        return "venus-zero-copy";
    case EDEN_VK_IOSURFACE_MODE_CPU_SHARED:
        return "cpu-shared";
    default:
        return "none";
    }
}

EDEN_EXPORT VkResult eden_vk_iosurface_import(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    void *iosurface_ref,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img)
{
    if (!phys_dev || !device || !iosurface_ref || !out_img)
        return VK_ERROR_INITIALIZATION_FAILED;
    if (!ensure_iosurface_api())
        return VK_ERROR_INITIALIZATION_FAILED;

    memset(out_img, 0, sizeof(*out_img));

    uint32_t w = (uint32_t)g_ios.get_width(iosurface_ref);
    uint32_t h = (uint32_t)g_ios.get_height(iosurface_ref);
    uint32_t bpr = (uint32_t)g_ios.get_bpr(iosurface_ref);
    uint32_t pixfmt = g_ios.get_pixfmt ? g_ios.get_pixfmt(iosurface_ref) : 0x42475241u;
    if (w == 0 || h == 0 || bpr < w * 4u)
        return VK_ERROR_FORMAT_NOT_SUPPORTED;

    EdenIOSurfaceVirtIOInfo vinfo;
    memset(&vinfo, 0, sizeof(vinfo));
    if (g_ios.get_virtio_info)
        (void)g_ios.get_virtio_info(iosurface_ref, &vinfo);

    int use_venus_zero_copy = (vinfo.virtio_res_id != 0 &&
                               eden_vk_loader_venus_available() &&
                               strcmp(eden_vk_loader_selected_icd_name(), "venus") == 0);

    VkFormat vk_fmt = iosurface_pixfmt_to_vk(pixfmt);
    VkImageUsageFlags eff_usage = usage ? usage
        : (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);

    VkImageCreateInfo ici;
    memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = vk_fmt;
    ici.extent.width = w;
    ici.extent.height = h;
    ici.extent.depth = 1;
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_LINEAR;
    ici.usage = eff_usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImage image = VK_NULL_HANDLE;
    VkResult res = vkCreateImage(device, &ici, NULL, &image);
    if (res != VK_SUCCESS)
        return res;

    VkMemoryRequirements mr;
    memset(&mr, 0, sizeof(mr));
    vkGetImageMemoryRequirements(device, image, &mr);

    uint32_t mem_idx = find_memory_type(
        phys_dev, mr.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mem_idx == UINT32_MAX)
        mem_idx = find_memory_type(phys_dev, mr.memoryTypeBits,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    if (mem_idx == UINT32_MAX) {
        vkDestroyImage(device, image, NULL);
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }

    VkMemoryAllocateInfo mai;
    memset(&mai, 0, sizeof(mai));
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mem_idx;

    VkDeviceMemory mem = VK_NULL_HANDLE;
    res = vkAllocateMemory(device, &mai, NULL, &mem);
    if (res != VK_SUCCESS) {
        vkDestroyImage(device, image, NULL);
        return res;
    }

    res = vkBindImageMemory(device, image, mem, 0);
    if (res != VK_SUCCESS) {
        vkFreeMemory(device, mem, NULL);
        vkDestroyImage(device, image, NULL);
        return res;
    }

    void *mapped = NULL;
    res = vkMapMemory(device, mem, 0, mr.size, 0, &mapped);
    if (res != VK_SUCCESS) {
        vkFreeMemory(device, mem, NULL);
        vkDestroyImage(device, image, NULL);
        return res;
    }

    CFRetain((CFTypeRef)iosurface_ref);

    out_img->image = image;
    out_img->memory = mem;
    out_img->format = vk_fmt;
    out_img->width = w;
    out_img->height = h;
    out_img->bytes_per_row = bpr;
    out_img->iosurface_id = g_ios.get_id ? g_ios.get_id(iosurface_ref) : 0;
    out_img->virtio_res_id = vinfo.virtio_res_id;
    out_img->virtio_flags = vinfo.flags;
    out_img->blob_id = vinfo.blob_id;
    out_img->host_shm_offset = vinfo.host_shm_offset;
    out_img->last_fence_seq = vinfo.last_fence_seq;
    out_img->mode = use_venus_zero_copy
                        ? EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY
                        : EDEN_VK_IOSURFACE_MODE_CPU_SHARED;
    out_img->iosurface_ref = iosurface_ref;
    out_img->mapped_ptr = mapped;
    out_img->alloc_size = mr.size;
    return VK_SUCCESS;
}

EDEN_EXPORT VkResult eden_vk_iosurface_import_by_id(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t iosurface_id,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img)
{
    if (!ensure_iosurface_api() || !g_ios.lookup || iosurface_id == 0)
        return VK_ERROR_INVALID_EXTERNAL_HANDLE;

    void *surf = g_ios.lookup(iosurface_id);
    if (!surf)
        return VK_ERROR_INVALID_EXTERNAL_HANDLE;

    VkResult res = eden_vk_iosurface_import(phys_dev, device, surf, usage, out_img);
    CFRelease((CFTypeRef)surf);
    return res;
}

EDEN_EXPORT VkResult eden_vk_iosurface_sync_from_surface(
    VkDevice device,
    VkQueue queue,
    VkCommandPool cmd_pool,
    EdenVkIOSurfaceImage *img)
{
    (void)queue;
    (void)cmd_pool;
    if (!device || !img || !img->iosurface_ref || !img->mapped_ptr)
        return VK_ERROR_INITIALIZATION_FAILED;

    if (img->mode == EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY) {
        /* Zero-copy Venus blob: refresh last_fence_seq from IOSurfaceRoot */
        EdenIOSurfaceVirtIOInfo vinfo;
        memset(&vinfo, 0, sizeof(vinfo));
        if (g_ios.get_virtio_info &&
            g_ios.get_virtio_info(img->iosurface_ref, &vinfo) == 0) {
            img->last_fence_seq = vinfo.last_fence_seq;
        }
        return VK_SUCCESS;
    }

    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0 };
    VkSubresourceLayout layout;
    memset(&layout, 0, sizeof(layout));
    vkGetImageSubresourceLayout(device, img->image, &sub, &layout);

    if (g_ios.lock(img->iosurface_ref, 1u /* kIOSurfaceLockReadOnly */, NULL) != 0)
        return VK_ERROR_DEVICE_LOST;
    const uint8_t *src = (const uint8_t *)g_ios.get_base(img->iosurface_ref);
    uint8_t *dst = (uint8_t *)img->mapped_ptr + layout.offset;
    size_t row_bytes = (size_t)img->width * 4u;
    if (src) {
        for (uint32_t y = 0; y < img->height; y++) {
            memcpy(dst + (size_t)y * (size_t)layout.rowPitch,
                   src + (size_t)y * (size_t)img->bytes_per_row,
                   row_bytes);
        }
    }
    g_ios.unlock(img->iosurface_ref, 1u, NULL);
    return VK_SUCCESS;
}

EDEN_EXPORT VkResult eden_vk_iosurface_sync_to_surface(
    VkDevice device,
    VkQueue queue,
    VkCommandPool cmd_pool,
    EdenVkIOSurfaceImage *img,
    uint64_t fence_seq)
{
    (void)cmd_pool;
    if (!device || !img || !img->iosurface_ref || !img->mapped_ptr)
        return VK_ERROR_INITIALIZATION_FAILED;

    if (queue != VK_NULL_HANDLE)
        vkQueueWaitIdle(queue);

    if (img->mode == EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY) {
        if (g_ios.set_virtio_fence && fence_seq != 0) {
            (void)g_ios.set_virtio_fence(img->iosurface_ref, fence_seq);
            img->last_fence_seq = fence_seq;
        }
        return VK_SUCCESS;
    }

    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0 };
    VkSubresourceLayout layout;
    memset(&layout, 0, sizeof(layout));
    vkGetImageSubresourceLayout(device, img->image, &sub, &layout);

    if (g_ios.lock(img->iosurface_ref, 0u, NULL) != 0)
        return VK_ERROR_DEVICE_LOST;
    uint8_t *dst = (uint8_t *)g_ios.get_base(img->iosurface_ref);
    const uint8_t *src = (const uint8_t *)img->mapped_ptr + layout.offset;
    size_t row_bytes = (size_t)img->width * 4u;
    if (dst) {
        for (uint32_t y = 0; y < img->height; y++) {
            memcpy(dst + (size_t)y * (size_t)img->bytes_per_row,
                   src + (size_t)y * (size_t)layout.rowPitch,
                   row_bytes);
        }
    }
    g_ios.unlock(img->iosurface_ref, 0u, NULL);

    if (g_ios.set_virtio_fence && fence_seq != 0) {
        (void)g_ios.set_virtio_fence(img->iosurface_ref, fence_seq);
        img->last_fence_seq = fence_seq;
    }
    return VK_SUCCESS;
}

EDEN_EXPORT void eden_vk_iosurface_destroy(
    VkDevice device,
    EdenVkIOSurfaceImage *img)
{
    if (!img)
        return;
    if (device != VK_NULL_HANDLE) {
        if (img->mapped_ptr && img->memory != VK_NULL_HANDLE) {
            vkUnmapMemory(device, img->memory);
            img->mapped_ptr = NULL;
        }
        if (img->image != VK_NULL_HANDLE) {
            vkDestroyImage(device, img->image, NULL);
            img->image = VK_NULL_HANDLE;
        }
        if (img->memory != VK_NULL_HANDLE) {
            vkFreeMemory(device, img->memory, NULL);
            img->memory = VK_NULL_HANDLE;
        }
    }
    if (img->iosurface_ref) {
        CFRelease((CFTypeRef)img->iosurface_ref);
        img->iosurface_ref = NULL;
    }
    img->mode = EDEN_VK_IOSURFACE_MODE_NONE;
}
