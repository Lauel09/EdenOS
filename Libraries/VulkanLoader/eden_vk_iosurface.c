/*
 * eden_vk_iosurface.c - Shared zero-copy IOSurface <-> Vulkan external-memory
 * bridge for OpenGL (Zink), Metal (Indium), and SkyLightServer compositor.
 *
 * Uses Mach-port IOSurface sharing exclusively (no legacy IOSurfaceLookup),
 * external-memory VirtIO-GPU blob / EdenGPUBuffer import/export, and kernel
 * EdenSyncObj timeline fences on hardware Vulkan ICDs, with automatic CPU-shared
 * fallback on SwiftShader / software ICDs.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "eden_vk_iosurface.h"
#include "eden_vk_loader.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

#define EDEN_EXPORT __attribute__((visibility("default")))

/* Mirror of IOVirtIOGPU / EdenGPUInterface timeline sync selectors */
enum {
    EDEN_GPU_SEL_SYNC_CREATE  = 26,
    EDEN_GPU_SEL_SYNC_DESTROY = 27,
    EDEN_GPU_SEL_SYNC_SIGNAL  = 28,
    EDEN_GPU_SEL_SYNC_WAIT    = 29,
    EDEN_GPU_SEL_SYNC_READ    = 30,
    EDEN_GPU_SEL_SYNC_IMPORT  = 32,
};

typedef struct EdenGPUFdPayload {
    uint32_t magic;
    uint32_t kind;
    uint32_t handle_id;
    uint32_t flags;
    uint64_t size;
} EdenGPUFdPayload;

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
    void *(*lookup_mach_port)(uint32_t port);
    uint32_t (*get_id)(void *surf);
    size_t (*get_width)(void *surf);
    size_t (*get_height)(void *surf);
    size_t (*get_bpr)(void *surf);
    uint32_t (*get_pixfmt)(void *surf);
    int (*lock)(void *surf, uint32_t options, uint32_t *seed);
    int (*unlock)(void *surf, uint32_t options, uint32_t *seed);
    void *(*get_base)(void *surf);
    size_t (*get_plane_count)(void *surf);
    size_t (*get_plane_width)(void *surf, size_t plane);
    size_t (*get_plane_height)(void *surf, size_t plane);
    size_t (*get_plane_bpr)(void *surf, size_t plane);
    void *(*get_plane_base)(void *surf, size_t plane);
    int (*get_virtio_info)(void *surf, EdenIOSurfaceVirtIOInfo *out_info);
    int (*set_virtio_info)(void *surf, const EdenIOSurfaceVirtIOInfo *info);
    int (*set_virtio_fence)(void *surf, uint64_t fence_seq);
} EdenIOSurfaceAPI;

static EdenIOSurfaceAPI g_ios = {0};
static pthread_mutex_t g_sync_conn_lock = PTHREAD_MUTEX_INITIALIZER;
static io_connect_t g_sync_conn = 0;

static io_connect_t get_gpu_sync_conn(void)
{
    pthread_mutex_lock(&g_sync_conn_lock);
    if (g_sync_conn != 0) {
        io_connect_t c = g_sync_conn;
        pthread_mutex_unlock(&g_sync_conn_lock);
        return c;
    }
    io_service_t svc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (!svc) {
        svc = IOServiceGetMatchingService(
            kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
    }
    if (svc) {
        io_connect_t conn = 0;
        if (IOServiceOpen(svc, mach_task_self(), 2, &conn) == KERN_SUCCESS && conn != 0)
            g_sync_conn = conn;
        IOObjectRelease(svc);
    }
    io_connect_t c = g_sync_conn;
    pthread_mutex_unlock(&g_sync_conn_lock);
    return c;
}

static int ensure_iosurface_api(void)
{
    if (g_ios.loaded)
        return g_ios.get_width != NULL;

    void *h = dlopen("/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface",
                     RTLD_LAZY | RTLD_GLOBAL);
    void *sym_handle = h ? h : RTLD_DEFAULT;

    g_ios.lookup_mach_port = (void *(*)(uint32_t))dlsym(sym_handle, "IOSurfaceLookupFromMachPort");
    g_ios.get_id           = (uint32_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetID");
    g_ios.get_width        = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetWidth");
    g_ios.get_height       = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetHeight");
    g_ios.get_bpr          = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetBytesPerRow");
    g_ios.get_pixfmt       = (uint32_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetPixelFormat");
    g_ios.lock             = (int (*)(void *, uint32_t, uint32_t *))dlsym(sym_handle, "IOSurfaceLock");
    g_ios.unlock           = (int (*)(void *, uint32_t, uint32_t *))dlsym(sym_handle, "IOSurfaceUnlock");
    g_ios.get_base         = (void *(*)(void *))dlsym(sym_handle, "IOSurfaceGetBaseAddress");
    g_ios.get_plane_count  = (size_t (*)(void *))dlsym(sym_handle, "IOSurfaceGetPlaneCount");
    g_ios.get_plane_width  = (size_t (*)(void *, size_t))dlsym(sym_handle, "IOSurfaceGetWidthOfPlane");
    g_ios.get_plane_height = (size_t (*)(void *, size_t))dlsym(sym_handle, "IOSurfaceGetHeightOfPlane");
    g_ios.get_plane_bpr    = (size_t (*)(void *, size_t))dlsym(sym_handle, "IOSurfaceGetBytesPerRowOfPlane");
    g_ios.get_plane_base   = (void *(*)(void *, size_t))dlsym(sym_handle, "IOSurfaceGetBaseAddressOfPlane");
    g_ios.get_virtio_info  = (int (*)(void *, EdenIOSurfaceVirtIOInfo *))dlsym(sym_handle, "IOSurfaceGetVirtIOBlobInfo");
    g_ios.set_virtio_info  = (int (*)(void *, const EdenIOSurfaceVirtIOInfo *))dlsym(sym_handle, "IOSurfaceSetVirtIOBlobInfo");
    g_ios.set_virtio_fence = (int (*)(void *, uint64_t))dlsym(sym_handle, "IOSurfaceSetVirtIOFenceSeq");
    g_ios.loaded = 1;
    return g_ios.get_width != NULL;
}

EDEN_EXPORT int eden_vk_iosurface_create_dmabuf_fd(uint32_t virtio_res_id, uint64_t size)
{
    if (virtio_res_id == 0)
        return -1;
    char tmpl[] = "/tmp/.eden_gpu_hdl_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0)
        return -1;
    (void)unlink(tmpl);

    EdenGPUFdPayload payload;
    memset(&payload, 0, sizeof(payload));
    payload.magic     = EDEN_VK_GPU_FD_MAGIC;
    payload.kind      = EDEN_VK_GPU_FD_KIND_BO;
    payload.handle_id = virtio_res_id;
    payload.flags     = 0x0007u; /* MAPPABLE | SHAREABLE | CROSS_DEVICE */
    payload.size      = size;
    if (pwrite(fd, &payload, sizeof(payload), 0) != (ssize_t)sizeof(payload)) {
        close(fd);
        return -1;
    }
    return fd;
}

EDEN_EXPORT uint32_t eden_vk_iosurface_fd_get_res_id(int fd, uint64_t *out_size)
{
    if (fd < 0)
        return 0;
    EdenGPUFdPayload payload;
    memset(&payload, 0, sizeof(payload));
    if (pread(fd, &payload, sizeof(payload), 0) != (ssize_t)sizeof(payload))
        return 0;
    if (payload.magic != EDEN_VK_GPU_FD_MAGIC ||
        payload.kind != EDEN_VK_GPU_FD_KIND_BO ||
        payload.handle_id == 0)
        return 0;
    if (out_size)
        *out_size = payload.size;
    return payload.handle_id;
}

EDEN_EXPORT uint32_t eden_vk_sync_create(uint64_t initial_val)
{
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return 0;
    uint64_t in[1] = { initial_val };
    uint64_t out[1] = { 0 };
    uint32_t cnt = 1;
    if (IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_CREATE, in, 1, out, &cnt) == KERN_SUCCESS &&
        cnt >= 1)
        return (uint32_t)out[0];
    return 0;
}

EDEN_EXPORT int eden_vk_sync_import(uint32_t sync_id, uint64_t *out_completed)
{
    if (sync_id == 0)
        return -1;
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return -1;
    uint64_t in[1] = { sync_id };
    uint64_t out[1] = { 0 };
    uint32_t cnt = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_IMPORT, in, 1, out, &cnt);
    if (kr == KERN_SUCCESS) {
        if (out_completed && cnt >= 1)
            *out_completed = out[0];
        return 0;
    }
    return -1;
}

EDEN_EXPORT void eden_vk_sync_destroy(uint32_t sync_id)
{
    if (sync_id == 0)
        return;
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return;
    uint64_t in[1] = { sync_id };
    (void)IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_DESTROY, in, 1, NULL, NULL);
}

EDEN_EXPORT int eden_vk_sync_signal(uint32_t sync_id, uint64_t value)
{
    if (sync_id == 0)
        return -1;
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return -1;
    uint64_t in[2] = { sync_id, value };
    return IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_SIGNAL, in, 2, NULL, NULL) == KERN_SUCCESS
               ? 0 : -1;
}

EDEN_EXPORT int eden_vk_sync_wait(uint32_t sync_id, uint64_t target_val, uint32_t timeout_ms,
                                  uint64_t *out_completed)
{
    if (sync_id == 0)
        return -1;
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return -1;
    uint64_t in[3] = { sync_id, target_val, (uint64_t)timeout_ms };
    uint64_t out[1] = { 0 };
    uint32_t cnt = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_WAIT, in, 3, out, &cnt);
    if (out_completed && cnt >= 1)
        *out_completed = out[0];
    return kr == KERN_SUCCESS ? 0 : -1;
}

EDEN_EXPORT int eden_vk_sync_read(uint32_t sync_id, uint64_t *out_completed)
{
    if (sync_id == 0 || !out_completed)
        return -1;
    io_connect_t conn = get_gpu_sync_conn();
    if (!conn)
        return -1;
    uint64_t in[1] = { sync_id };
    uint64_t out[1] = { 0 };
    uint32_t cnt = 1;
    kern_return_t kr = IOConnectCallScalarMethod(conn, EDEN_GPU_SEL_SYNC_READ, in, 1, out, &cnt);
    if (kr == KERN_SUCCESS && cnt >= 1) {
        *out_completed = out[0];
        return 0;
    }
    return -1;
}

static VkFormat iosurface_pixfmt_to_vk(uint32_t pixfmt)
{
    switch (pixfmt) {
    case 0x42475241u: /* 'BGRA' */
        return VK_FORMAT_B8G8R8A8_UNORM;
    case 0x52474241u: /* 'RGBA' */
        return VK_FORMAT_R8G8B8A8_UNORM;
    case 0x34323076u: /* '420v' (NV12 video range) */
    case 0x34323066u: /* '420f' (NV12 full range) */
        return VK_FORMAT_G8_B8R8_2PLANE_420_UNORM;
    default:
        return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

static int is_nv12_vk_format(VkFormat fmt)
{
    return (fmt == VK_FORMAT_G8_B8R8_2PLANE_420_UNORM);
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
    VkFormat vk_fmt = iosurface_pixfmt_to_vk(pixfmt);
    if (w == 0 || h == 0)
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    if (is_nv12_vk_format(vk_fmt)) {
        if ((w & 1u) != 0u || (h & 1u) != 0u)
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        size_t ybpr = (g_ios.get_plane_bpr && g_ios.get_plane_count &&
                       g_ios.get_plane_count(iosurface_ref) >= 2u)
                          ? g_ios.get_plane_bpr(iosurface_ref, 0)
                          : (size_t)bpr;
        if (ybpr < (size_t)w)
            return VK_ERROR_FORMAT_NOT_SUPPORTED;
        bpr = (uint32_t)ybpr;
    } else if (bpr < w * 4u) {
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    }

    EdenIOSurfaceVirtIOInfo vinfo;
    memset(&vinfo, 0, sizeof(vinfo));
    if (g_ios.get_virtio_info)
        (void)g_ios.get_virtio_info(iosurface_ref, &vinfo);

    int is_hw = eden_vk_loader_is_hardware();
    VkImageUsageFlags eff_usage = usage ? usage
        : (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);

    VkExternalMemoryImageCreateInfo ext_ici;
    memset(&ext_ici, 0, sizeof(ext_ici));
    ext_ici.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    ext_ici.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT |
                          VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

    VkImageCreateInfo ici;
    memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.pNext = is_hw ? &ext_ici : NULL;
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
    if (res != VK_SUCCESS && is_hw) {
        /* Some host ICDs (e.g. macOS Venus over SHM/external_memory_host)
         * reject dma-buf handleTypes on VkExternalMemoryImageCreateInfo while
         * still supporting external VkDeviceMemory export/import. Retry image
         * creation without ext_ici while keeping the hardware zero-copy path. */
        ici.pNext = NULL;
        res = vkCreateImage(device, &ici, NULL, &image);
    }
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
    if (mem_idx == UINT32_MAX)
        mem_idx = find_memory_type(phys_dev, mr.memoryTypeBits, 0);
    if (mem_idx == UINT32_MAX) {
        vkDestroyImage(device, image, NULL);
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }

    VkDeviceMemory mem = VK_NULL_HANDLE;
    int zero_copy = 0;
    uint32_t sync_id = (uint32_t)vinfo.blob_id;

    if (is_hw && vinfo.virtio_res_id != 0) {
        /* Zero-copy import of existing shared VirtIO blob / EdenGPUBuffer */
        int imp_fd = eden_vk_iosurface_create_dmabuf_fd(vinfo.virtio_res_id, mr.size);
        if (imp_fd >= 0) {
            VkImportMemoryFdInfoKHR imp_info;
            memset(&imp_info, 0, sizeof(imp_info));
            imp_info.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR;
            imp_info.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
            imp_info.fd = imp_fd;

            VkMemoryAllocateInfo mai;
            memset(&mai, 0, sizeof(mai));
            mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            mai.pNext = &imp_info;
            mai.allocationSize = mr.size;
            mai.memoryTypeIndex = mem_idx;

            res = vkAllocateMemory(device, &mai, NULL, &mem);
            if (res == VK_SUCCESS) {
                /* Ownership of imp_fd transferred to Vulkan on success */
                zero_copy = 1;
            } else {
                close(imp_fd);
                mem = VK_NULL_HANDLE;
            }
        }
    } else if (is_hw) {
        /* First hardware GPU user: allocate exportable blob and publish res_id + sync_id */
        PFN_vkGetMemoryFdKHR fn_get_fd =
            (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(device, "vkGetMemoryFdKHR");
        if (fn_get_fd) {
            VkExportMemoryAllocateInfo exp_info;
            memset(&exp_info, 0, sizeof(exp_info));
            exp_info.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
            exp_info.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

            VkMemoryAllocateInfo mai;
            memset(&mai, 0, sizeof(mai));
            mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            mai.pNext = &exp_info;
            mai.allocationSize = mr.size;
            mai.memoryTypeIndex = mem_idx;

            res = vkAllocateMemory(device, &mai, NULL, &mem);
            if (res == VK_SUCCESS) {
                VkMemoryGetFdInfoKHR gfi;
                memset(&gfi, 0, sizeof(gfi));
                gfi.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
                gfi.memory = mem;
                gfi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
                int exp_fd = -1;
                if (fn_get_fd(device, &gfi, &exp_fd) == VK_SUCCESS && exp_fd >= 0) {
                    uint64_t exp_sz = 0;
                    uint32_t res_id = eden_vk_iosurface_fd_get_res_id(exp_fd, &exp_sz);
                    close(exp_fd);
                    if (res_id != 0) {
                        if (sync_id == 0)
                            sync_id = eden_vk_sync_create(0);
                        vinfo.virtio_res_id = res_id;
                        vinfo.flags = 0x0007u;
                        vinfo.blob_id = (uint64_t)sync_id;
                        if (g_ios.set_virtio_info)
                            (void)g_ios.set_virtio_info(iosurface_ref, &vinfo);
                        zero_copy = 1;
                    }
                }
            }
        }
    }

    if (mem == VK_NULL_HANDLE) {
        /* CPU-shared fallback (SwiftShader / Lavapipe / non-external ICD) */
        VkMemoryAllocateInfo mai;
        memset(&mai, 0, sizeof(mai));
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = mem_idx;

        res = vkAllocateMemory(device, &mai, NULL, &mem);
        if (res != VK_SUCCESS) {
            vkDestroyImage(device, image, NULL);
            return res;
        }
    }

    res = vkBindImageMemory(device, image, mem, 0);
    if (res != VK_SUCCESS) {
        vkFreeMemory(device, mem, NULL);
        vkDestroyImage(device, image, NULL);
        return res;
    }

    void *mapped = NULL;
    if (!zero_copy) {
        res = vkMapMemory(device, mem, 0, mr.size, 0, &mapped);
        if (res != VK_SUCCESS) {
            vkFreeMemory(device, mem, NULL);
            vkDestroyImage(device, image, NULL);
            return res;
        }
    } else {
        /* Best-effort map for optional host inspection; not required for GPU zero-copy */
        if (vkMapMemory(device, mem, 0, mr.size, 0, &mapped) != VK_SUCCESS)
            mapped = NULL;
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
    out_img->sync_id = sync_id;
    out_img->blob_id = vinfo.blob_id;
    out_img->host_shm_offset = vinfo.host_shm_offset;
    out_img->last_fence_seq = vinfo.last_fence_seq;
    out_img->cpu_copy_count = 0;
    out_img->mode = zero_copy
                        ? EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY
                        : EDEN_VK_IOSURFACE_MODE_CPU_SHARED;
    out_img->iosurface_ref = iosurface_ref;
    out_img->mapped_ptr = mapped;
    out_img->alloc_size = mr.size;
    return VK_SUCCESS;
}

EDEN_EXPORT VkResult eden_vk_iosurface_import_mach_port(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t mach_port,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img)
{
    if (!ensure_iosurface_api() || !g_ios.lookup_mach_port || mach_port == 0)
        return VK_ERROR_INVALID_EXTERNAL_HANDLE;

    void *surf = g_ios.lookup_mach_port(mach_port);
    if (!surf)
        return VK_ERROR_INVALID_EXTERNAL_HANDLE;

    VkResult res = eden_vk_iosurface_import(phys_dev, device, surf, usage, out_img);
    CFRelease((CFTypeRef)surf);
    return res;
}

EDEN_EXPORT VkResult eden_vk_iosurface_import_by_id(
    VkPhysicalDevice phys_dev,
    VkDevice device,
    uint32_t iosurface_id,
    VkImageUsageFlags usage,
    EdenVkIOSurfaceImage *out_img)
{
    /* Legacy global IOSurfaceLookup is retired; cross-process sharing must use
     * Mach ports via eden_vk_iosurface_import_mach_port(). */
    (void)phys_dev;
    (void)device;
    (void)iosurface_id;
    (void)usage;
    (void)out_img;
    return VK_ERROR_INVALID_EXTERNAL_HANDLE;
}

EDEN_EXPORT VkResult eden_vk_iosurface_sync_from_surface(
    VkDevice device,
    VkQueue queue,
    VkCommandPool cmd_pool,
    EdenVkIOSurfaceImage *img)
{
    (void)queue;
    (void)cmd_pool;
    if (!device || !img || !img->iosurface_ref)
        return VK_ERROR_INITIALIZATION_FAILED;

    if (img->mode == EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY) {
        /* Zero-copy Venus blob: wait on timeline EdenSyncObj only (0 CPU copies) */
        EdenIOSurfaceVirtIOInfo vinfo;
        memset(&vinfo, 0, sizeof(vinfo));
        if (g_ios.get_virtio_info &&
            g_ios.get_virtio_info(img->iosurface_ref, &vinfo) == 0) {
            img->last_fence_seq = vinfo.last_fence_seq;
            if (img->sync_id == 0 && vinfo.blob_id != 0)
                img->sync_id = (uint32_t)vinfo.blob_id;
        }
        if (img->sync_id != 0 && img->last_fence_seq != 0) {
            uint64_t completed = 0;
            (void)eden_vk_sync_wait(img->sync_id, img->last_fence_seq, 2000, &completed);
        }
        return VK_SUCCESS;
    }

    if (!img->mapped_ptr)
        return VK_ERROR_INITIALIZATION_FAILED;

    if (g_ios.lock(img->iosurface_ref, 1u /* kIOSurfaceLockReadOnly */, NULL) != 0)
        return VK_ERROR_DEVICE_LOST;

    if (is_nv12_vk_format(img->format)) {
        VkImageSubresource sub_y = { VK_IMAGE_ASPECT_PLANE_0_BIT, 0, 0 };
        VkImageSubresource sub_uv = { VK_IMAGE_ASPECT_PLANE_1_BIT, 0, 0 };
        VkSubresourceLayout lay_y, lay_uv;
        memset(&lay_y, 0, sizeof(lay_y));
        memset(&lay_uv, 0, sizeof(lay_uv));
        vkGetImageSubresourceLayout(device, img->image, &sub_y, &lay_y);
        vkGetImageSubresourceLayout(device, img->image, &sub_uv, &lay_uv);

        const uint8_t *src_y = NULL;
        const uint8_t *src_uv = NULL;
        size_t src_ybpr = img->bytes_per_row;
        size_t src_uvbpr = img->bytes_per_row;
        if (g_ios.get_plane_count && g_ios.get_plane_count(img->iosurface_ref) >= 2u &&
            g_ios.get_plane_base && g_ios.get_plane_bpr) {
            src_y = (const uint8_t *)g_ios.get_plane_base(img->iosurface_ref, 0);
            src_uv = (const uint8_t *)g_ios.get_plane_base(img->iosurface_ref, 1);
            src_ybpr = g_ios.get_plane_bpr(img->iosurface_ref, 0);
            src_uvbpr = g_ios.get_plane_bpr(img->iosurface_ref, 1);
        } else {
            src_y = (const uint8_t *)g_ios.get_base(img->iosurface_ref);
            if (src_y)
                src_uv = src_y + (size_t)img->height * src_ybpr;
        }
        if (src_y && src_uv) {
            uint8_t *dst_y = (uint8_t *)img->mapped_ptr + lay_y.offset;
            uint8_t *dst_uv = (uint8_t *)img->mapped_ptr + lay_uv.offset;
            for (uint32_t y = 0; y < img->height; y++) {
                memcpy(dst_y + (size_t)y * (size_t)lay_y.rowPitch,
                       src_y + (size_t)y * src_ybpr,
                       (size_t)img->width);
            }
            for (uint32_t y = 0; y < img->height / 2u; y++) {
                memcpy(dst_uv + (size_t)y * (size_t)lay_uv.rowPitch,
                       src_uv + (size_t)y * src_uvbpr,
                       (size_t)img->width);
            }
            img->cpu_copy_count++;
        }
        g_ios.unlock(img->iosurface_ref, 1u, NULL);
        return VK_SUCCESS;
    }

    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0 };
    VkSubresourceLayout layout;
    memset(&layout, 0, sizeof(layout));
    vkGetImageSubresourceLayout(device, img->image, &sub, &layout);

    const uint8_t *src = (const uint8_t *)g_ios.get_base(img->iosurface_ref);
    uint8_t *dst = (uint8_t *)img->mapped_ptr + layout.offset;
    size_t row_bytes = (size_t)img->width * 4u;
    if (src) {
        for (uint32_t y = 0; y < img->height; y++) {
            memcpy(dst + (size_t)y * (size_t)layout.rowPitch,
                   src + (size_t)y * (size_t)img->bytes_per_row,
                   row_bytes);
        }
        img->cpu_copy_count++;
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
    if (!device || !img || !img->iosurface_ref)
        return VK_ERROR_INITIALIZATION_FAILED;

    if (queue != VK_NULL_HANDLE)
        vkQueueWaitIdle(queue);

    if (img->mode == EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY) {
        if (fence_seq != 0) {
            if (img->sync_id != 0)
                (void)eden_vk_sync_signal(img->sync_id, fence_seq);
            if (g_ios.set_virtio_fence)
                (void)g_ios.set_virtio_fence(img->iosurface_ref, fence_seq);
            img->last_fence_seq = fence_seq;
        }
        return VK_SUCCESS;
    }

    if (!img->mapped_ptr)
        return VK_ERROR_INITIALIZATION_FAILED;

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
        img->cpu_copy_count++;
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
