/*
 * indium_bridge.cpp - C ABI bridge from Metal.framework to upstream Darling
 *                     Indium + Iridium (0BSD) over Vulkan 1.3
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "eden_vkmetal.h"
#include "msl_library.hpp"

#include <indium/indium.hpp>
#include <indium/device.private.hpp>
#include <indium/translation-store.private.hpp>
#include "../VulkanLoader/eden_vk_iosurface.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace {

std::mutex g_indium_init_mutex;
int g_indium_refcount = 0;

void set_err(char *buf, size_t cap, const std::string &msg) {
    if (!buf || cap == 0) return;
    std::snprintf(buf, cap, "%s", msg.c_str());
}

Indium::PixelFormat to_indium_format(eden_vkm_format_t fmt) {
    switch (fmt) {
        case EDEN_VKM_FMT_R8_UNORM:        return Indium::PixelFormat::R8Unorm;
        case EDEN_VKM_FMT_R32_FLOAT:       return Indium::PixelFormat::R32Float;
        case EDEN_VKM_FMT_RGBA8_UNORM:     return Indium::PixelFormat::RGBA8Unorm;
        case EDEN_VKM_FMT_RGBA8_SRGB:      return Indium::PixelFormat::RGBA8Unorm_sRGB;
        case EDEN_VKM_FMT_BGRA8_UNORM:     return Indium::PixelFormat::BGRA8Unorm;
        case EDEN_VKM_FMT_BGRA8_SRGB:      return Indium::PixelFormat::BGRA8Unorm_sRGB;
        case EDEN_VKM_FMT_RGBA16_FLOAT:    return Indium::PixelFormat::RGBA16Float;
        case EDEN_VKM_FMT_RGBA32_FLOAT:    return Indium::PixelFormat::RGBA32Float;
        case EDEN_VKM_FMT_DEPTH32_FLOAT:   return Indium::PixelFormat::Depth32Float;
        case EDEN_VKM_FMT_STENCIL8:        return Indium::PixelFormat::Stencil8;
        case EDEN_VKM_FMT_DEPTH24_STENCIL8:return Indium::PixelFormat::Depth24Unorm_Stencil8;
        case EDEN_VKM_FMT_DEPTH32_STENCIL8:return Indium::PixelFormat::Depth32Float_Stencil8;
        default:                           return Indium::PixelFormat::Invalid;
    }
}

bool is_depth_or_stencil_format(eden_vkm_format_t fmt) {
    return fmt == EDEN_VKM_FMT_DEPTH32_FLOAT ||
           fmt == EDEN_VKM_FMT_STENCIL8 ||
           fmt == EDEN_VKM_FMT_DEPTH24_STENCIL8 ||
           fmt == EDEN_VKM_FMT_DEPTH32_STENCIL8;
}

Indium::ResourceOptions to_resource_options(eden_vkm_storage_mode_t mode) {
    switch (mode) {
        case EDEN_VKM_STORAGE_PRIVATE: return Indium::ResourceOptions::StorageModePrivate;
        case EDEN_VKM_STORAGE_MANAGED: return Indium::ResourceOptions::StorageModeManaged;
        case EDEN_VKM_STORAGE_SHARED:
        default:                       return Indium::ResourceOptions::StorageModeShared;
    }
}

Indium::StorageMode to_storage_mode(eden_vkm_storage_mode_t mode) {
    switch (mode) {
        case EDEN_VKM_STORAGE_PRIVATE: return Indium::StorageMode::Private;
        case EDEN_VKM_STORAGE_MANAGED: return Indium::StorageMode::Managed;
        case EDEN_VKM_STORAGE_SHARED:
        default:                       return Indium::StorageMode::Shared;
    }
}

Indium::LoadAction to_load_action(eden_vkm_load_action_t a) {
    switch (a) {
        case EDEN_VKM_LOAD_LOAD:      return Indium::LoadAction::Load;
        case EDEN_VKM_LOAD_CLEAR:     return Indium::LoadAction::Clear;
        case EDEN_VKM_LOAD_DONT_CARE:
        default:                      return Indium::LoadAction::DontCare;
    }
}

Indium::StoreAction to_store_action(eden_vkm_store_action_t a) {
    switch (a) {
        case EDEN_VKM_STORE_STORE:     return Indium::StoreAction::Store;
        case EDEN_VKM_STORE_DONT_CARE:
        default:                       return Indium::StoreAction::DontCare;
    }
}

Indium::PrimitiveType to_prim(eden_vkm_prim_t p) {
    switch (p) {
        case EDEN_VKM_PRIM_POINT:          return Indium::PrimitiveType::Point;
        case EDEN_VKM_PRIM_LINE:           return Indium::PrimitiveType::Line;
        case EDEN_VKM_PRIM_LINE_STRIP:     return Indium::PrimitiveType::LineStrip;
        case EDEN_VKM_PRIM_TRIANGLE_STRIP: return Indium::PrimitiveType::TriangleStrip;
        case EDEN_VKM_PRIM_TRIANGLE:
        default:                           return Indium::PrimitiveType::Triangle;
    }
}

Indium::CompareFunction to_compare_fn(eden_vkm_compare_fn_t fn) {
    switch (fn) {
        case EDEN_VKM_COMPARE_NEVER:         return Indium::CompareFunction::Never;
        case EDEN_VKM_COMPARE_LESS:          return Indium::CompareFunction::Less;
        case EDEN_VKM_COMPARE_EQUAL:         return Indium::CompareFunction::Equal;
        case EDEN_VKM_COMPARE_LESS_EQUAL:    return Indium::CompareFunction::LessEqual;
        case EDEN_VKM_COMPARE_GREATER:       return Indium::CompareFunction::Greater;
        case EDEN_VKM_COMPARE_NOT_EQUAL:     return Indium::CompareFunction::NotEqual;
        case EDEN_VKM_COMPARE_GREATER_EQUAL: return Indium::CompareFunction::GreaterEqual;
        case EDEN_VKM_COMPARE_ALWAYS:
        default:                             return Indium::CompareFunction::Always;
    }
}

Indium::TextureUsage to_texture_usage(uint32_t flags, eden_vkm_format_t fmt) {
    if (flags == 0) {
        if (is_depth_or_stencil_format(fmt)) {
            return Indium::TextureUsage::RenderTarget;
        }
        return Indium::TextureUsage::ShaderRead | Indium::TextureUsage::RenderTarget;
    }
    size_t u = 0;
    if (flags & 0x01) u |= static_cast<size_t>(Indium::TextureUsage::ShaderRead);
    if (flags & 0x02) u |= static_cast<size_t>(Indium::TextureUsage::ShaderWrite);
    if (flags & 0x04) u |= static_cast<size_t>(Indium::TextureUsage::RenderTarget);
    if (flags & 0x10) u |= static_cast<size_t>(Indium::TextureUsage::PixelFormatView);
    if (u == 0) u = static_cast<size_t>(Indium::TextureUsage::ShaderRead);
    return static_cast<Indium::TextureUsage>(u);
}

Indium::VertexStepFunction to_step_fn(uint32_t sf) {
    switch (sf) {
        case 0: return Indium::VertexStepFunction::Constant;
        case 2: return Indium::VertexStepFunction::PerInstance;
        case 1:
        default: return Indium::VertexStepFunction::PerVertex;
    }
}

} // namespace

struct eden_vkm_device {
    std::shared_ptr<Indium::Device> dev;
    std::atomic<bool> stop_poller{false};
    std::thread poller_thread;
};

struct eden_vkm_buffer {
    std::shared_ptr<Indium::Buffer> buf;
};

struct eden_vkm_texture {
    std::shared_ptr<Indium::Texture> tex;
    uint32_t width = 0;
    uint32_t height = 0;
    eden_vkm_format_t fmt = EDEN_VKM_FMT_INVALID;
    void *external_ptr = nullptr;
    size_t external_stride = 0;
    bool has_vk_iosurface = false;
    bool zero_copy = false;
    VkDevice vk_dev = VK_NULL_HANDLE;
    EdenVkIOSurfaceImage vk_iosurface{};
};

struct eden_vkm_sampler {
    std::shared_ptr<Indium::SamplerState> samp;
};

struct eden_vkm_depth_stencil {
    std::shared_ptr<Indium::DepthStencilState> ds;
};

struct eden_vkm_heap {
    std::shared_ptr<Indium::Heap> heap;
};

struct eden_vkm_library {
    std::shared_ptr<Indium::Library> lib;
    std::vector<std::string> func_names;
};

struct eden_vkm_function {
    std::shared_ptr<Indium::Function> fn;
    std::string display_name;
};

struct eden_vkm_arg_encoder {
    std::shared_ptr<Indium::ArgumentEncoder> enc;
    std::shared_ptr<Indium::Buffer> bound_buf;
    size_t bound_offset = 0;
};

struct eden_vkm_render_pipe {
    std::shared_ptr<Indium::RenderPipelineState> pipe;
};

struct eden_vkm_compute_pipe {
    std::shared_ptr<Indium::ComputePipelineState> pipe;
};

struct eden_vkm_cmd_queue {
    std::shared_ptr<Indium::CommandQueue> q;
};

struct eden_vkm_cmd_buf {
    std::shared_ptr<Indium::CommandBuffer> cb;
};

struct eden_vkm_render_enc {
    std::shared_ptr<Indium::RenderCommandEncoder> enc;
};

struct eden_vkm_compute_enc {
    std::shared_ptr<Indium::ComputeCommandEncoder> enc;
};

struct eden_vkm_blit_enc {
    std::shared_ptr<Indium::BlitCommandEncoder> enc;
};

struct eden_vkm_event {
    std::shared_ptr<Indium::Event> ev;
    std::shared_ptr<Indium::SharedEvent> shared;
    std::shared_ptr<std::atomic<uint32_t>> eden_sync_id = std::make_shared<std::atomic<uint32_t>>(0);
    bool owns_eden_sync = false;
};

namespace {

struct EdenVkBridgeFns {
    bool loaded = false;
    VkResult (*import_surf)(VkPhysicalDevice, VkDevice, void *, VkImageUsageFlags, EdenVkIOSurfaceImage *) = nullptr;
    VkResult (*sync_from)(VkDevice, VkQueue, VkCommandPool, EdenVkIOSurfaceImage *) = nullptr;
    VkResult (*sync_to)(VkDevice, VkQueue, VkCommandPool, EdenVkIOSurfaceImage *, uint64_t) = nullptr;
    void (*destroy_surf)(VkDevice, EdenVkIOSurfaceImage *) = nullptr;
    int (*mk_dmabuf_fd)(uint32_t, uint64_t) = nullptr;
    uint32_t (*sync_create)(uint64_t) = nullptr;
    int (*sync_import)(uint32_t, uint64_t *) = nullptr;
    void (*sync_destroy)(uint32_t) = nullptr;
    int (*sync_signal)(uint32_t, uint64_t) = nullptr;
    int (*sync_wait)(uint32_t, uint64_t, uint32_t, uint64_t *) = nullptr;
    int (*sync_read)(uint32_t, uint64_t *) = nullptr;
    void *(*ios_lookup_port)(uint32_t) = nullptr;
    size_t (*ios_get_width)(void *) = nullptr;
    size_t (*ios_get_height)(void *) = nullptr;
    size_t (*ios_get_bpr)(void *) = nullptr;
    uint32_t (*ios_get_pixfmt)(void *) = nullptr;
    void *(*ios_get_base)(void *) = nullptr;
    void (*cf_release)(const void *) = nullptr;
};

EdenVkBridgeFns g_vk_bridge;
std::mutex g_vk_bridge_mu;

const EdenVkBridgeFns &get_vk_bridge() {
    std::lock_guard<std::mutex> lk(g_vk_bridge_mu);
    if (!g_vk_bridge.loaded) {
        void *vkh = dlopen("/usr/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
        if (vkh) {
            g_vk_bridge.import_surf  = reinterpret_cast<decltype(g_vk_bridge.import_surf)>(dlsym(vkh, "eden_vk_iosurface_import"));
            g_vk_bridge.sync_from    = reinterpret_cast<decltype(g_vk_bridge.sync_from)>(dlsym(vkh, "eden_vk_iosurface_sync_from_surface"));
            g_vk_bridge.sync_to      = reinterpret_cast<decltype(g_vk_bridge.sync_to)>(dlsym(vkh, "eden_vk_iosurface_sync_to_surface"));
            g_vk_bridge.destroy_surf = reinterpret_cast<decltype(g_vk_bridge.destroy_surf)>(dlsym(vkh, "eden_vk_iosurface_destroy"));
            g_vk_bridge.mk_dmabuf_fd = reinterpret_cast<decltype(g_vk_bridge.mk_dmabuf_fd)>(dlsym(vkh, "eden_vk_iosurface_create_dmabuf_fd"));
            g_vk_bridge.sync_create  = reinterpret_cast<decltype(g_vk_bridge.sync_create)>(dlsym(vkh, "eden_vk_sync_create"));
            g_vk_bridge.sync_import  = reinterpret_cast<decltype(g_vk_bridge.sync_import)>(dlsym(vkh, "eden_vk_sync_import"));
            g_vk_bridge.sync_destroy = reinterpret_cast<decltype(g_vk_bridge.sync_destroy)>(dlsym(vkh, "eden_vk_sync_destroy"));
            g_vk_bridge.sync_signal  = reinterpret_cast<decltype(g_vk_bridge.sync_signal)>(dlsym(vkh, "eden_vk_sync_signal"));
            g_vk_bridge.sync_wait    = reinterpret_cast<decltype(g_vk_bridge.sync_wait)>(dlsym(vkh, "eden_vk_sync_wait"));
            g_vk_bridge.sync_read    = reinterpret_cast<decltype(g_vk_bridge.sync_read)>(dlsym(vkh, "eden_vk_sync_read"));
        }
        void *iosh = dlopen("/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface", RTLD_LAZY | RTLD_GLOBAL);
        void *sh = iosh ? iosh : RTLD_DEFAULT;
        g_vk_bridge.ios_lookup_port = reinterpret_cast<decltype(g_vk_bridge.ios_lookup_port)>(dlsym(sh, "IOSurfaceLookupFromMachPort"));
        g_vk_bridge.ios_get_width   = reinterpret_cast<decltype(g_vk_bridge.ios_get_width)>(dlsym(sh, "IOSurfaceGetWidth"));
        g_vk_bridge.ios_get_height  = reinterpret_cast<decltype(g_vk_bridge.ios_get_height)>(dlsym(sh, "IOSurfaceGetHeight"));
        g_vk_bridge.ios_get_bpr     = reinterpret_cast<decltype(g_vk_bridge.ios_get_bpr)>(dlsym(sh, "IOSurfaceGetBytesPerRow"));
        g_vk_bridge.ios_get_pixfmt  = reinterpret_cast<decltype(g_vk_bridge.ios_get_pixfmt)>(dlsym(sh, "IOSurfaceGetPixelFormat"));
        g_vk_bridge.ios_get_base    = reinterpret_cast<decltype(g_vk_bridge.ios_get_base)>(dlsym(sh, "IOSurfaceGetBaseAddress"));
        g_vk_bridge.cf_release      = reinterpret_cast<decltype(g_vk_bridge.cf_release)>(dlsym(RTLD_DEFAULT, "CFRelease"));
        g_vk_bridge.loaded = true;
    }
    return g_vk_bridge;
}

} // namespace

extern "C" {

eden_vkm_device_t *
eden_vkm_device_create(char *err_buf, size_t err_cap) {
    try {
        {
            std::lock_guard<std::mutex> lock(g_indium_init_mutex);
            if (g_indium_refcount == 0) {
                Indium::init(nullptr, 0, false);
            }
            ++g_indium_refcount;
        }

        auto dev = Indium::createSystemDefaultDevice();
        if (!dev) {
            std::lock_guard<std::mutex> lock(g_indium_init_mutex);
            if (--g_indium_refcount == 0) {
                Indium::finit();
            }
            set_err(err_buf, err_cap, "Indium::createSystemDefaultDevice() returned null (no Vulkan 1.3 ICD with timelineSemaphore)");
            return nullptr;
        }

        auto *wrapper = new eden_vkm_device();
        wrapper->dev = std::move(dev);
        wrapper->poller_thread = std::thread([wrapper]() {
            while (!wrapper->stop_poller.load(std::memory_order_acquire)) {
                wrapper->dev->pollEvents(UINT64_MAX);
            }
        });
        return wrapper;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, std::string("Indium init failed: ") + e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "Indium init failed with unknown exception");
        return nullptr;
    }
}

void
eden_vkm_device_destroy(eden_vkm_device_t *dev) {
    if (!dev) return;
    dev->stop_poller.store(true, std::memory_order_release);
    if (dev->dev) {
        dev->dev->wakeupEventLoop();
    }
    if (dev->poller_thread.joinable()) {
        dev->poller_thread.join();
    }
    dev->dev.reset();
    delete dev;

    std::lock_guard<std::mutex> lock(g_indium_init_mutex);
    if (g_indium_refcount > 0 && --g_indium_refcount == 0) {
        Indium::finit();
    }
}

int
eden_vkm_device_get_info(eden_vkm_device_t *dev, eden_vkm_device_info_t *out) {
    if (!dev || !dev->dev || !out) return -1;
    std::memset(out, 0, sizeof(*out));
    std::string name = dev->dev->name();
    std::snprintf(out->device_name, sizeof(out->device_name), "%s", name.c_str());
    const char *icd = std::getenv("VK_ICD_FILENAMES");
    if (!icd || !*icd) icd = "/usr/lib/libvulkan.1.dylib";
    std::snprintf(out->icd_path, sizeof(out->icd_path), "%s", icd);
    out->api_version = (1u << 22) | (3u << 12);
    out->vendor_id = dev->dev->vendorID();
    out->device_id = dev->dev->deviceID();
    Indium::Size max_tg = dev->dev->maxThreadsPerThreadgroup();
    out->max_workgroup_size[0] = static_cast<uint32_t>(max_tg.width);
    out->max_workgroup_size[1] = static_cast<uint32_t>(max_tg.height);
    out->max_workgroup_size[2] = static_cast<uint32_t>(max_tg.depth);
    out->max_workgroup_invocations = static_cast<uint32_t>(max_tg.width);
    return 0;
}

void
eden_vkm_get_cache_stats(eden_vkm_cache_stats_t *out) {
    if (!out) return;
    auto st = Indium::TranslationStore::shared().stats();
    out->memory_hits  = st.memoryHits;
    out->disk_hits    = st.diskHits;
    out->translations = st.translations;
    out->stored       = st.stored;
}

/* Buffers */
eden_vkm_buffer_t *
eden_vkm_buffer_create(eden_vkm_device_t *dev, size_t length,
                       const void *initial_data,
                       eden_vkm_storage_mode_t storage_mode) {
    if (!dev || !dev->dev || length == 0) return nullptr;
    try {
        auto opts = to_resource_options(storage_mode);
        auto b = initial_data
            ? dev->dev->newBuffer(initial_data, length, opts)
            : dev->dev->newBuffer(length, opts);
        if (!b) return nullptr;
        auto *w = new eden_vkm_buffer();
        w->buf = std::move(b);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_buffer_destroy(eden_vkm_device_t *dev, eden_vkm_buffer_t *buf) {
    (void)dev;
    delete buf;
}

void *
eden_vkm_buffer_contents(eden_vkm_buffer_t *buf) {
    if (!buf || !buf->buf) return nullptr;
    return buf->buf->contents();
}

size_t
eden_vkm_buffer_length(eden_vkm_buffer_t *buf) {
    if (!buf || !buf->buf) return 0;
    return buf->buf->length();
}

/* Textures */
eden_vkm_texture_t *
eden_vkm_texture_create_ex(eden_vkm_device_t *dev,
                           uint32_t texture_type,
                           uint32_t width, uint32_t height, uint32_t depth,
                           uint32_t mipmap_level_count, uint32_t array_length,
                           eden_vkm_format_t fmt,
                           uint32_t usage_flags,
                           eden_vkm_storage_mode_t storage_mode,
                           void *external_ptr, size_t external_stride) {
    if (!dev || !dev->dev || width == 0 || height == 0) return nullptr;
    try {
        auto pfmt = to_indium_format(fmt);
        if (pfmt == Indium::PixelFormat::Invalid) return nullptr;

        Indium::TextureDescriptor desc = Indium::TextureDescriptor::texture2DDescriptor(pfmt, width, height, false);
        desc.textureType = static_cast<Indium::TextureType>(texture_type);
        desc.depth = depth ? depth : 1;
        desc.mipmapLevelCount = mipmap_level_count ? mipmap_level_count : 1;
        desc.arrayLength = array_length ? array_length : 1;
        // Depth/stencil textures in Indium must use Private storage mode on most Vulkan ICDs
        if (is_depth_or_stencil_format(fmt)) {
            desc.resourceOptions = Indium::ResourceOptions::StorageModePrivate;
        } else if (storage_mode == EDEN_VKM_STORAGE_PRIVATE) {
            desc.resourceOptions = Indium::ResourceOptions::StorageModePrivate;
        } else {
            desc.resourceOptions = Indium::ResourceOptions::StorageModeShared;
        }
        desc.usage = to_texture_usage(usage_flags, fmt);

        auto t = dev->dev->newTexture(desc);
        if (!t) return nullptr;
        auto *w = new eden_vkm_texture();
        w->tex = std::move(t);
        w->width = width;
        w->height = height;
        w->fmt = fmt;
        w->external_ptr = external_ptr;
        w->external_stride = external_stride;
        return w;
    } catch (...) {
        return nullptr;
    }
}

eden_vkm_texture_t *
eden_vkm_texture_create(eden_vkm_device_t *dev,
                        uint32_t width, uint32_t height,
                        eden_vkm_format_t fmt,
                        uint32_t usage_flags,
                        eden_vkm_storage_mode_t storage_mode,
                        void *external_ptr, size_t external_stride) {
    return eden_vkm_texture_create_ex(dev, static_cast<uint32_t>(Indium::TextureType::e2D),
                                      width, height, 1, 1, 1,
                                      fmt, usage_flags, storage_mode,
                                      external_ptr, external_stride);
}

void
eden_vkm_texture_destroy(eden_vkm_device_t *dev, eden_vkm_texture_t *tex) {
    (void)dev;
    if (tex && tex->has_vk_iosurface) {
        const auto &b = get_vk_bridge();
        if (b.destroy_surf && tex->vk_dev != VK_NULL_HANDLE)
            b.destroy_surf(tex->vk_dev, &tex->vk_iosurface);
        tex->has_vk_iosurface = false;
    }
    delete tex;
}

int
eden_vkm_texture_upload_ex(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                           uint32_t level, uint32_t slice,
                           uint32_t x, uint32_t y, uint32_t z,
                           uint32_t w, uint32_t h, uint32_t d,
                           const void *src, size_t bytes_per_row,
                           size_t bytes_per_image) {
    (void)dev;
    if (!tex || !tex->tex || !src || w == 0 || h == 0) return -1;
    try {
        Indium::Region r;
        r.origin = Indium::Origin{x, y, z};
        r.size = Indium::Size{w, h, d ? d : 1};
        if (slice == 0 && bytes_per_image == 0) {
            tex->tex->replaceRegion(r, level, src, bytes_per_row);
        } else {
            tex->tex->replaceRegion(r, level, slice, src, bytes_per_row, bytes_per_image);
        }
        return 0;
    } catch (...) {
        return -1;
    }
}

int
eden_vkm_texture_upload(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                        uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        const void *src, size_t bytes_per_row) {
    return eden_vkm_texture_upload_ex(dev, tex, 0, 0, x, y, 0, w, h, 1, src, bytes_per_row, 0);
}

int
eden_vkm_texture_readback_ex(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                             uint32_t level, uint32_t slice,
                             uint32_t x, uint32_t y, uint32_t z,
                             uint32_t w, uint32_t h, uint32_t d,
                             void *dst, size_t bytes_per_row,
                             size_t bytes_per_image) {
    (void)dev;
    if (!tex || !tex->tex || !dst || w == 0 || h == 0) return -1;
    try {
        Indium::Region r;
        r.origin = Indium::Origin{x, y, z};
        r.size = Indium::Size{w, h, d ? d : 1};
        if (slice == 0 && bytes_per_image == 0) {
            tex->tex->getBytes(r, level, dst, bytes_per_row);
        } else {
            tex->tex->getBytes(r, level, slice, dst, bytes_per_row, bytes_per_image);
        }
        return 0;
    } catch (...) {
        return -1;
    }
}

int
eden_vkm_texture_readback(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                          uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          void *dst, size_t bytes_per_row) {
    return eden_vkm_texture_readback_ex(dev, tex, 0, 0, x, y, 0, w, h, 1, dst, bytes_per_row, 0);
}

int
eden_vkm_texture_sync_external(eden_vkm_device_t *dev, eden_vkm_texture_t *tex) {
    if (!tex) return 0;
    if (tex->zero_copy && tex->has_vk_iosurface) {
        /* Zero-copy EdenGPUBuffer/Venus path: publish timeline fence only (0 CPU copies) */
        const auto &b = get_vk_bridge();
        if (b.sync_to && tex->vk_dev != VK_NULL_HANDLE) {
            uint64_t next_seq = tex->vk_iosurface.last_fence_seq + 1u;
            (void)b.sync_to(tex->vk_dev, VK_NULL_HANDLE, VK_NULL_HANDLE,
                            &tex->vk_iosurface, next_seq);
        }
        return 0;
    }
    if (!tex->tex || !tex->external_ptr || tex->external_stride == 0) return 0;
    return eden_vkm_texture_readback(dev, tex, 0, 0, tex->width, tex->height,
                                     tex->external_ptr, tex->external_stride);
}

eden_vkm_texture_t *
eden_vkm_texture_create_from_iosurface(eden_vkm_device_t *dev,
                                       void *iosurface_ref,
                                       uint32_t usage_flags) {
    if (!dev || !dev->dev || !iosurface_ref) return nullptr;
    const auto &b = get_vk_bridge();
    if (!b.ios_get_width || !b.ios_get_height || !b.ios_get_bpr)
        return nullptr;

    uint32_t w = static_cast<uint32_t>(b.ios_get_width(iosurface_ref));
    uint32_t h = static_cast<uint32_t>(b.ios_get_height(iosurface_ref));
    size_t bpr = b.ios_get_bpr(iosurface_ref);
    uint32_t pixfmt = b.ios_get_pixfmt ? b.ios_get_pixfmt(iosurface_ref) : 0x42475241u;
    if (w == 0 || h == 0) return nullptr;

    eden_vkm_format_t vkm_fmt = (pixfmt == 0x52474241u)
        ? EDEN_VKM_FMT_RGBA8_UNORM : EDEN_VKM_FMT_BGRA8_UNORM;

    auto pdev = std::dynamic_pointer_cast<Indium::PrivateDevice>(dev->dev);
    if (pdev && b.import_surf) {
        EdenVkIOSurfaceImage vk_img{};
        VkPhysicalDevice vk_pd = pdev->physicalDevice();
        VkDevice vk_d = pdev->device();
        if (vk_pd != VK_NULL_HANDLE && vk_d != VK_NULL_HANDLE &&
            b.import_surf(vk_pd, vk_d, iosurface_ref, 0, &vk_img) == VK_SUCCESS) {
            bool is_zc = (vk_img.mode == EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY);
            Indium::TextureDescriptor desc =
                Indium::TextureDescriptor::texture2DDescriptor(to_indium_format(vkm_fmt), w, h, false);
            desc.resourceOptions = Indium::ResourceOptions::StorageModeShared;
            desc.usage = to_texture_usage(usage_flags, vkm_fmt);

            std::shared_ptr<Indium::Texture> t;
            if (is_zc && vk_img.virtio_res_id != 0 && b.mk_dmabuf_fd) {
                int fd = b.mk_dmabuf_fd(vk_img.virtio_res_id, vk_img.alloc_size);
                if (fd >= 0) {
                    t = dev->dev->newTextureWithDMABuf(desc, fd, 0, bpr);
                    if (!t) close(fd);
                }
            }
            if (!t) {
                try { t = dev->dev->newTexture(desc); } catch (...) { t = nullptr; }
            }
            if (t) {
                auto *wtex = new eden_vkm_texture();
                wtex->tex = std::move(t);
                wtex->width = w;
                wtex->height = h;
                wtex->fmt = vkm_fmt;
                wtex->external_ptr = b.ios_get_base ? b.ios_get_base(iosurface_ref) : nullptr;
                wtex->external_stride = bpr;
                wtex->has_vk_iosurface = true;
                wtex->zero_copy = is_zc;
                wtex->vk_dev = vk_d;
                wtex->vk_iosurface = vk_img;
                return wtex;
            }
            if (b.destroy_surf)
                b.destroy_surf(vk_d, &vk_img);
        }
    }

    /* Fallback: CPU-shared external pointer (SwiftShader / software Vulkan) */
    void *base = b.ios_get_base ? b.ios_get_base(iosurface_ref) : nullptr;
    return eden_vkm_texture_create(dev, w, h, vkm_fmt, usage_flags,
                                   EDEN_VKM_STORAGE_SHARED, base, bpr);
}

eden_vkm_texture_t *
eden_vkm_texture_create_from_iosurface_mach_port(eden_vkm_device_t *dev,
                                                 uint32_t mach_port,
                                                 uint32_t usage_flags) {
    if (!dev || mach_port == 0) return nullptr;
    const auto &b = get_vk_bridge();
    if (!b.ios_lookup_port) return nullptr;
    void *surf = b.ios_lookup_port(mach_port);
    if (!surf) return nullptr;
    eden_vkm_texture_t *tex = eden_vkm_texture_create_from_iosurface(dev, surf, usage_flags);
    if (b.cf_release) b.cf_release(surf);
    return tex;
}

int
eden_vkm_texture_is_zero_copy(eden_vkm_texture_t *tex) {
    return (tex && tex->zero_copy) ? 1 : 0;
}

uint32_t
eden_vkm_texture_get_virtio_res_id(eden_vkm_texture_t *tex) {
    return (tex && tex->has_vk_iosurface) ? tex->vk_iosurface.virtio_res_id : 0;
}

uint32_t
eden_vkm_texture_get_sync_id(eden_vkm_texture_t *tex) {
    return (tex && tex->has_vk_iosurface) ? tex->vk_iosurface.sync_id : 0;
}

int
eden_vkm_texture_signal_iosurface(eden_vkm_device_t *dev,
                                  eden_vkm_texture_t *tex,
                                  uint64_t fence_seq) {
    (void)dev;
    if (!tex || !tex->has_vk_iosurface) return -1;
    const auto &b = get_vk_bridge();
    if (!b.sync_to || tex->vk_dev == VK_NULL_HANDLE) return -1;
    return b.sync_to(tex->vk_dev, VK_NULL_HANDLE, VK_NULL_HANDLE,
                     &tex->vk_iosurface, fence_seq) == VK_SUCCESS ? 0 : -1;
}

int
eden_vkm_texture_wait_iosurface(eden_vkm_device_t *dev,
                                eden_vkm_texture_t *tex,
                                uint64_t target_seq,
                                uint32_t timeout_ms) {
    (void)dev;
    if (!tex || !tex->has_vk_iosurface) return -1;
    const auto &b = get_vk_bridge();
    if (tex->vk_iosurface.sync_id != 0 && b.sync_wait) {
        uint64_t completed = 0;
        return b.sync_wait(tex->vk_iosurface.sync_id, target_seq, timeout_ms, &completed);
    }
    if (b.sync_from && tex->vk_dev != VK_NULL_HANDLE) {
        return b.sync_from(tex->vk_dev, VK_NULL_HANDLE, VK_NULL_HANDLE,
                           &tex->vk_iosurface) == VK_SUCCESS ? 0 : -1;
    }
    return 0;
}

/* Samplers */
eden_vkm_sampler_t *
eden_vkm_sampler_create(eden_vkm_device_t *dev,
                        int linear_min, int linear_mag,
                        int clamp_s, int clamp_t,
                        int normalized_coords) {
    if (!dev || !dev->dev) return nullptr;
    try {
        Indium::SamplerDescriptor desc;
        desc.minFilter = linear_min ? Indium::SamplerMinMagFilter::Linear : Indium::SamplerMinMagFilter::Nearest;
        desc.magFilter = linear_mag ? Indium::SamplerMinMagFilter::Linear : Indium::SamplerMinMagFilter::Nearest;
        desc.sAddressMode = clamp_s ? Indium::SamplerAddressMode::ClampToEdge : Indium::SamplerAddressMode::Repeat;
        desc.tAddressMode = clamp_t ? Indium::SamplerAddressMode::ClampToEdge : Indium::SamplerAddressMode::Repeat;
        desc.normalizedCoordinates = (normalized_coords != 0);
        auto s = dev->dev->newSamplerState(desc);
        if (!s) return nullptr;
        auto *w = new eden_vkm_sampler();
        w->samp = std::move(s);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_sampler_destroy(eden_vkm_device_t *dev, eden_vkm_sampler_t *samp) {
    (void)dev;
    delete samp;
}

/* DepthStencilState */
static Indium::StencilDescriptor to_stencil_desc(const eden_vkm_stencil_desc_t &s) {
    Indium::StencilDescriptor d;
    d.stencilCompareFunction = to_compare_fn(static_cast<eden_vkm_compare_fn_t>(s.compare_fn));
    d.stencilFailureOperation = static_cast<Indium::StencilOperation>(s.stencil_fail_op);
    d.depthFailureOperation = static_cast<Indium::StencilOperation>(s.depth_fail_op);
    d.depthStencilPassOperation = static_cast<Indium::StencilOperation>(s.depth_stencil_pass_op);
    d.readMask = s.read_mask;
    d.writeMask = s.write_mask;
    return d;
}

eden_vkm_depth_stencil_t *
eden_vkm_depth_stencil_create_ex(eden_vkm_device_t *dev,
                                 eden_vkm_compare_fn_t compare_fn,
                                 int depth_write_enabled,
                                 const eden_vkm_stencil_desc_t *front,
                                 const eden_vkm_stencil_desc_t *back) {
    if (!dev || !dev->dev) return nullptr;
    try {
        Indium::DepthStencilDescriptor desc;
        desc.depthCompareFunction = to_compare_fn(compare_fn);
        desc.depthWriteEnabled = (depth_write_enabled != 0);
        if (front && front->enabled) {
            desc.frontFaceStencil = to_stencil_desc(*front);
        }
        if (back && back->enabled) {
            desc.backFaceStencil = to_stencil_desc(*back);
        }
        auto ds = dev->dev->newDepthStencilState(desc);
        if (!ds) return nullptr;
        auto *w = new eden_vkm_depth_stencil();
        w->ds = std::move(ds);
        return w;
    } catch (...) {
        return nullptr;
    }
}

eden_vkm_depth_stencil_t *
eden_vkm_depth_stencil_create(eden_vkm_device_t *dev,
                              eden_vkm_compare_fn_t compare_fn,
                              int depth_write_enabled) {
    return eden_vkm_depth_stencil_create_ex(dev, compare_fn, depth_write_enabled, nullptr, nullptr);
}

void
eden_vkm_depth_stencil_destroy(eden_vkm_device_t *dev, eden_vkm_depth_stencil_t *ds) {
    (void)dev;
    delete ds;
}

/* Heaps */
eden_vkm_heap_t *
eden_vkm_heap_create(eden_vkm_device_t *dev, size_t size,
                     eden_vkm_storage_mode_t storage_mode) {
    if (!dev || !dev->dev || size == 0) return nullptr;
    try {
        Indium::HeapDescriptor desc;
        desc.size = size;
        desc.storageMode = (storage_mode == EDEN_VKM_STORAGE_PRIVATE)
            ? Indium::StorageMode::Private
            : Indium::StorageMode::Shared;
        desc.type = Indium::HeapType::Automatic;
        auto h = dev->dev->newHeap(desc);
        if (!h) return nullptr;
        auto *w = new eden_vkm_heap();
        w->heap = std::move(h);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_heap_destroy(eden_vkm_device_t *dev, eden_vkm_heap_t *heap) {
    (void)dev;
    delete heap;
}

size_t
eden_vkm_heap_size(eden_vkm_heap_t *heap) {
    return (heap && heap->heap) ? heap->heap->size() : 0;
}

size_t
eden_vkm_heap_used_size(eden_vkm_heap_t *heap) {
    return (heap && heap->heap) ? heap->heap->usedSize() : 0;
}

eden_vkm_buffer_t *
eden_vkm_heap_new_buffer(eden_vkm_device_t *dev, eden_vkm_heap_t *heap,
                         size_t length, eden_vkm_storage_mode_t storage_mode) {
    (void)dev;
    if (!heap || !heap->heap || length == 0) return nullptr;
    try {
        auto opts = to_resource_options(storage_mode);
        auto b = heap->heap->newBuffer(length, opts);
        if (!b) return nullptr;
        auto *w = new eden_vkm_buffer();
        w->buf = std::move(b);
        return w;
    } catch (...) {
        return nullptr;
    }
}

eden_vkm_texture_t *
eden_vkm_heap_new_texture(eden_vkm_device_t *dev, eden_vkm_heap_t *heap,
                          uint32_t width, uint32_t height,
                          eden_vkm_format_t fmt, uint32_t usage_flags,
                          eden_vkm_storage_mode_t storage_mode) {
    (void)dev;
    if (!heap || !heap->heap || width == 0 || height == 0) return nullptr;
    try {
        auto pfmt = to_indium_format(fmt);
        if (pfmt == Indium::PixelFormat::Invalid) return nullptr;
        Indium::TextureDescriptor desc = Indium::TextureDescriptor::texture2DDescriptor(pfmt, width, height, false);
        desc.resourceOptions = to_resource_options(storage_mode);
        desc.usage = to_texture_usage(usage_flags, fmt);
        auto t = heap->heap->newTexture(desc);
        if (!t) return nullptr;
        auto *w = new eden_vkm_texture();
        w->tex = std::move(t);
        w->width = width;
        w->height = height;
        w->fmt = fmt;
        return w;
    } catch (...) {
        return nullptr;
    }
}

/* Libraries & Functions */
eden_vkm_library_t *
eden_vkm_library_create_from_metallib(eden_vkm_device_t *dev,
                                      const void *data, size_t len,
                                      char *err_buf, size_t err_cap) {
    if (!dev || !dev->dev || !data || len < 4) {
        set_err(err_buf, err_cap, "invalid metallib data");
        return nullptr;
    }
    try {
        auto lib = dev->dev->newLibrary(data, len);
        if (!lib) {
            set_err(err_buf, err_cap, "Indium/Iridium failed to translate MTLB/AIR metallib");
            return nullptr;
        }
        auto *w = new eden_vkm_library();
        w->lib = std::move(lib);
        w->func_names = w->lib->functionNames();
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, std::string("metallib translation error: ") + e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "metallib translation threw unknown exception");
        return nullptr;
    }
}

eden_vkm_library_t *
eden_vkm_library_create_from_source(eden_vkm_device_t *dev, const char *source,
                                    const char *const *macro_names, const char *const *macro_values,
                                    size_t macro_count, char *err_buf, size_t err_cap) {
    if (!dev || !dev->dev || !source) {
        set_err(err_buf, err_cap, "invalid MSL source");
        return nullptr;
    }
    try {
        std::vector<std::pair<std::string, std::string>> macros;
        for (size_t i = 0; i < macro_count; ++i) macros.emplace_back(macro_names[i], macro_values[i]);
        EdenMslLibrary compiled;
        std::string err;
        if (!eden_msl_compile(source, macros, compiled, err)) {
            set_err(err_buf, err_cap, err);
            return nullptr;
        }
        auto lib = dev->dev->newLibrary(compiled.spirv.empty() ? nullptr : compiled.spirv.data(),
                                        compiled.spirv.size(), compiled.reflection, &err);
        if (!lib) {
            set_err(err_buf, err_cap, "Indium rejected the compiled source: " + err);
            return nullptr;
        }
        auto *w = new eden_vkm_library();
        w->lib = std::move(lib);
        w->func_names = w->lib->functionNames();
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, std::string("MSL compilation error: ") + e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "MSL compilation threw unknown exception");
        return nullptr;
    }
}

void
eden_vkm_library_destroy(eden_vkm_library_t *lib) {
    delete lib;
}

size_t
eden_vkm_library_function_count(eden_vkm_library_t *lib) {
    return lib ? lib->func_names.size() : 0;
}

const char *
eden_vkm_library_function_name_at(eden_vkm_library_t *lib, size_t idx) {
    if (!lib || idx >= lib->func_names.size()) return nullptr;
    return lib->func_names[idx].c_str();
}

eden_vkm_function_t *
eden_vkm_library_new_function(eden_vkm_library_t *lib,
                              const char *name,
                              char *err_buf, size_t err_cap) {
    return eden_vkm_library_new_function_with_constants(lib, name, nullptr, 0, err_buf, err_cap);
}

/* The scalar type and component count of an MTLDataType a function constant can have. */
static bool constant_type(uint32_t type, Indium::FunctionConstantType &scalar, size_t &size, size_t &components) {
    using T = Indium::FunctionConstantType;
    static const struct { uint32_t first; T scalar; size_t size; } types[] = {
        { 3, T::Float, 4 }, { 16, T::Half, 2 }, { 29, T::Int, 4 }, { 33, T::UInt, 4 }, { 37, T::Short, 2 },
        { 41, T::UShort, 2 }, { 45, T::Char, 1 }, { 49, T::UChar, 1 }, { 53, T::Bool, 1 },
    };
    for (const auto &t : types) {
        if (type >= t.first && type < t.first + 4) {
            scalar = t.scalar;
            size = t.size;
            components = type - t.first + 1;
            return true;
        }
    }
    return false;
}

eden_vkm_function_t *
eden_vkm_library_new_function_with_constants(eden_vkm_library_t *lib, const char *name,
                                             const eden_vkm_constant_t *constants, size_t count,
                                             char *err_buf, size_t err_cap) {
    if (!lib || !name) {
        set_err(err_buf, err_cap, "invalid arguments to new_function");
        return nullptr;
    }
    try {
        std::shared_ptr<Indium::Function> fn;
        Indium::FunctionConstantValues values;
        for (size_t i = 0; i < count; ++i) {
            const auto &c = constants[i];
            Indium::FunctionConstantType scalar;
            size_t size = 0, components = 0;
            if (!c.bytes || !constant_type(c.type, scalar, size, components)) {
                set_err(err_buf, err_cap, std::string("function constant ") + (c.name ? c.name : std::to_string(c.index).c_str())
                        + " has unsupported data type " + std::to_string(c.type));
                return nullptr;
            }
            std::vector<uint64_t> bits(components, 0);
            for (size_t k = 0; k < components; ++k) {
                memcpy(&bits[k], static_cast<const uint8_t *>(c.bytes) + k * size, size);
                if (scalar == Indium::FunctionConstantType::Bool) bits[k] = bits[k] != 0;
            }
            if (components == 1) {
                c.name ? values.setValue(std::string(c.name), scalar, bits[0]) : values.setValue(c.index, scalar, bits[0]);
            } else {
                c.name ? values.setVectorValue(std::string(c.name), scalar, bits) : values.setVectorValue(c.index, scalar, bits);
            }
        }
        std::string message;
        fn = count ? lib->lib->newFunction(name, values, &message) : lib->lib->newFunction(name);
        if (!fn && !message.empty()) {
            set_err(err_buf, err_cap, message);
            return nullptr;
        }
        if (!fn) {
            set_err(err_buf, err_cap, std::string("function '") + name + "' not found in library");
            return nullptr;
        }
        auto *w = new eden_vkm_function();
        w->fn = std::move(fn);
        w->display_name = name;
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in new_function");
        return nullptr;
    }
}

void
eden_vkm_function_destroy(eden_vkm_function_t *fn) {
    delete fn;
}

const char *
eden_vkm_function_name(eden_vkm_function_t *fn) {
    return fn ? fn->display_name.c_str() : "";
}

eden_vkm_stage_t
eden_vkm_function_stage(eden_vkm_function_t *fn) {
    if (!fn || !fn->fn) return EDEN_VKM_STAGE_VERTEX;
    switch (fn->fn->functionType()) {
        case Indium::FunctionType::Fragment: return EDEN_VKM_STAGE_FRAGMENT;
        case Indium::FunctionType::Kernel:   return EDEN_VKM_STAGE_COMPUTE;
        case Indium::FunctionType::Vertex:
        default:                             return EDEN_VKM_STAGE_VERTEX;
    }
}

/* ArgumentEncoder */
eden_vkm_arg_encoder_t *
eden_vkm_arg_encoder_create(eden_vkm_function_t *fn, size_t buffer_index) {
    if (!fn || !fn->fn) return nullptr;
    try {
        auto enc = fn->fn->newArgumentEncoder(buffer_index);
        if (!enc) return nullptr;
        auto *w = new eden_vkm_arg_encoder();
        w->enc = std::move(enc);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_arg_encoder_destroy(eden_vkm_arg_encoder_t *enc) {
    delete enc;
}

size_t
eden_vkm_arg_encoder_encoded_length(eden_vkm_arg_encoder_t *enc) {
    return (enc && enc->enc) ? enc->enc->encodedLength() : 0;
}

size_t
eden_vkm_arg_encoder_alignment(eden_vkm_arg_encoder_t *enc) {
    return (enc && enc->enc) ? enc->enc->alignment() : 8;
}

void
eden_vkm_arg_encoder_set_arg_buffer(eden_vkm_arg_encoder_t *enc,
                                    eden_vkm_buffer_t *buf, size_t offset) {
    if (!enc || !enc->enc || !buf || !buf->buf) return;
    enc->bound_buf = buf->buf;
    enc->bound_offset = offset;
    enc->enc->setArgumentBuffer(buf->buf, offset);
}

void
eden_vkm_arg_encoder_set_buffer(eden_vkm_arg_encoder_t *enc,
                                eden_vkm_buffer_t *buf, size_t offset, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setBuffer(buf ? buf->buf : nullptr, offset, index);
}

void
eden_vkm_arg_encoder_set_texture(eden_vkm_arg_encoder_t *enc,
                                 eden_vkm_texture_t *tex, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setTexture(tex ? tex->tex : nullptr, index);
}

void
eden_vkm_arg_encoder_set_sampler(eden_vkm_arg_encoder_t *enc,
                                 eden_vkm_sampler_t *samp, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setSamplerState(samp ? samp->samp : nullptr, index);
}

void *
eden_vkm_arg_encoder_constant_data(eden_vkm_arg_encoder_t *enc, size_t index) {
    if (!enc || !enc->bound_buf || !enc->bound_buf->contents()) return nullptr;
    uint8_t *base = static_cast<uint8_t *>(enc->bound_buf->contents());
    return base + enc->bound_offset + index * 8;
}

/* Pipelines */
eden_vkm_render_pipe_t *
eden_vkm_render_pipeline_create(eden_vkm_device_t *dev,
                                const eden_vkm_render_pipe_desc_t *desc,
                                char *err_buf, size_t err_cap) {
    if (!dev || !dev->dev || !desc || !desc->vs_fn || !desc->vs_fn->fn) {
        set_err(err_buf, err_cap, "invalid render pipeline descriptor");
        return nullptr;
    }
    try {
        Indium::RenderPipelineDescriptor rpd;
        rpd.vertexFunction = desc->vs_fn->fn;
        if (desc->fs_fn && desc->fs_fn->fn) {
            rpd.fragmentFunction = desc->fs_fn->fn;
        }
        size_t color_count = EDEN_VKM_MAX_COLOR_ATTACHMENTS;
        while (color_count && desc->colors[color_count - 1].format == EDEN_VKM_FMT_INVALID) --color_count;
        for (size_t i = 0; i < color_count; ++i) {
            const auto &c = desc->colors[i];
            Indium::RenderPipelineColorAttachmentDescriptor ca;
            ca.pixelFormat = to_indium_format(c.format);
            ca.writeMask = static_cast<Indium::ColorWriteMask>(c.write_mask);
            ca.blendingEnabled = (c.blend_enable != 0);
            ca.sourceRGBBlendFactor = static_cast<Indium::BlendFactor>(c.src_rgb);
            ca.destinationRGBBlendFactor = static_cast<Indium::BlendFactor>(c.dst_rgb);
            ca.rgbBlendOperation = static_cast<Indium::BlendOperation>(c.op_rgb);
            ca.sourceAlphaBlendFactor = static_cast<Indium::BlendFactor>(c.src_alpha);
            ca.destinationAlphaBlendFactor = static_cast<Indium::BlendFactor>(c.dst_alpha);
            ca.alphaBlendOperation = static_cast<Indium::BlendOperation>(c.op_alpha);
            rpd.colorAttachments.push_back(ca);
        }
        if (desc->depth_fmt != EDEN_VKM_FMT_INVALID) {
            rpd.depthAttachmentPixelFormat = to_indium_format(desc->depth_fmt);
        }
        if (desc->stencil_fmt != EDEN_VKM_FMT_INVALID) {
            rpd.stencilAttachmentPixelFormat = to_indium_format(desc->stencil_fmt);
        }
        if ((desc->attr_count > 0 && desc->attrs) || (desc->layout_count > 0 && desc->layouts)) {
            Indium::VertexDescriptor vd;
            for (uint32_t i = 0; i < desc->attr_count; ++i) {
                Indium::VertexAttributeDescriptor a;
                a.format = static_cast<Indium::VertexFormat>(desc->attrs[i].format);
                a.offset = desc->attrs[i].offset;
                a.bufferIndex = desc->attrs[i].buffer_index;
                vd.attributes[desc->attrs[i].index] = a;
            }
            for (uint32_t i = 0; i < desc->layout_count; ++i) {
                Indium::VertexBufferLayoutDescriptor l;
                l.stride = desc->layouts[i].stride;
                l.stepFunction = to_step_fn(desc->layouts[i].step_function);
                l.stepRate = desc->layouts[i].step_rate ? desc->layouts[i].step_rate : 1;
                vd.layouts[desc->layouts[i].buffer_index] = l;
            }
            rpd.vertexDescriptor = std::move(vd);
        }

        auto pso = dev->dev->newRenderPipelineState(rpd);
        if (!pso) {
            set_err(err_buf, err_cap, "Indium newRenderPipelineState returned null");
            return nullptr;
        }
        auto *w = new eden_vkm_render_pipe();
        w->pipe = std::move(pso);
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in render pipeline creation");
        return nullptr;
    }
}

void
eden_vkm_render_pipeline_destroy(eden_vkm_render_pipe_t *pipe) {
    delete pipe;
}

eden_vkm_compute_pipe_t *
eden_vkm_compute_pipeline_create(eden_vkm_device_t *dev,
                                 eden_vkm_function_t *cs_fn,
                                 char *err_buf, size_t err_cap) {
    if (!dev || !dev->dev || !cs_fn || !cs_fn->fn) {
        set_err(err_buf, err_cap, "invalid compute pipeline function");
        return nullptr;
    }
    try {
        auto pso = dev->dev->newComputePipelineState(cs_fn->fn);
        if (!pso) {
            set_err(err_buf, err_cap, "Indium newComputePipelineState returned null");
            return nullptr;
        }
        auto *w = new eden_vkm_compute_pipe();
        w->pipe = std::move(pso);
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in compute pipeline creation");
        return nullptr;
    }
}

void
eden_vkm_compute_pipeline_destroy(eden_vkm_compute_pipe_t *pipe) {
    delete pipe;
}

size_t
eden_vkm_compute_pipeline_max_threads(eden_vkm_compute_pipe_t *pipe) {
    return (pipe && pipe->pipe) ? pipe->pipe->maxTotalThreadsPerThreadgroup() : 256;
}

/* CommandQueue & CommandBuffer */
eden_vkm_cmd_queue_t *
eden_vkm_queue_create(eden_vkm_device_t *dev) {
    if (!dev || !dev->dev) return nullptr;
    try {
        auto q = dev->dev->newCommandQueue();
        if (!q) return nullptr;
        auto *w = new eden_vkm_cmd_queue();
        w->q = std::move(q);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_queue_destroy(eden_vkm_cmd_queue_t *q) {
    delete q;
}

eden_vkm_cmd_buf_t *
eden_vkm_cmdbuf_create(eden_vkm_cmd_queue_t *q) {
    if (!q || !q->q) return nullptr;
    try {
        auto cb = q->q->commandBuffer();
        if (!cb) return nullptr;
        auto *w = new eden_vkm_cmd_buf();
        w->cb = std::move(cb);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_cmdbuf_destroy(eden_vkm_cmd_buf_t *cb) {
    delete cb;
}

void
eden_vkm_cmdbuf_add_completed_handler(eden_vkm_cmd_buf_t *cb,
                                      eden_vkm_completed_cb_t cb_fn,
                                      void *ctx) {
    if (!cb || !cb->cb || !cb_fn) return;
    cb->cb->addCompletedHandler([cb_fn, ctx](std::shared_ptr<Indium::CommandBuffer>) {
        cb_fn(ctx);
    });
}

void
eden_vkm_cmdbuf_commit(eden_vkm_cmd_buf_t *cb) {
    if (!cb || !cb->cb) return;
    cb->cb->commit();
}

void
eden_vkm_cmdbuf_wait_until_completed(eden_vkm_cmd_buf_t *cb) {
    if (!cb || !cb->cb) return;
    cb->cb->waitUntilCompleted();
}

int
eden_vkm_cmdbuf_encode_signal_event(eden_vkm_cmd_buf_t *cb, eden_vkm_event_t *ev, uint64_t value,
                                    char *err_buf, size_t err_cap) {
    if (!cb || !cb->cb || !ev || !ev->ev) {
        set_err(err_buf, err_cap, "encodeSignalEvent: invalid command buffer or event");
        return -1;
    }
    try {
        cb->cb->encodeSignalEvent(ev->ev, value);
        if (ev->shared && ev->eden_sync_id) {
            auto syncIdCell = ev->eden_sync_id;
            cb->cb->addCompletedHandler([syncIdCell, value](std::shared_ptr<Indium::CommandBuffer>) {
                const uint32_t sid = syncIdCell->load(std::memory_order_acquire);
                if (sid != 0) {
                    const auto &b = get_vk_bridge();
                    if (b.sync_signal)
                        (void)b.sync_signal(sid, value);
                }
            });
        }
        return 0;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        fprintf(stderr, "eden_vkm_cmdbuf_encode_signal_event: %s\n", e.what());
        return -1;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in encodeSignalEvent");
        fprintf(stderr, "eden_vkm_cmdbuf_encode_signal_event: unknown exception\n");
        return -1;
    }
}

int
eden_vkm_cmdbuf_encode_wait_event(eden_vkm_cmd_buf_t *cb, eden_vkm_event_t *ev, uint64_t value,
                                  char *err_buf, size_t err_cap) {
    if (!cb || !cb->cb || !ev || !ev->ev) {
        set_err(err_buf, err_cap, "encodeWaitForEvent: invalid command buffer or event");
        return -1;
    }
    try {
        if (ev->shared && ev->eden_sync_id) {
            const uint32_t sid = ev->eden_sync_id->load(std::memory_order_acquire);
            if (sid != 0 && ev->shared->signaledValue() < value) {
                const auto &b = get_vk_bridge();
                if (b.sync_read) {
                    uint64_t completed = 0;
                    if (b.sync_read(sid, &completed) == 0 && completed > ev->shared->signaledValue()) {
                        ev->shared->setSignaledValue(completed);
                    }
                }
                if (ev->shared->signaledValue() < value && b.sync_wait && b.sync_import && b.sync_destroy) {
                    uint64_t importedCompleted = 0;
                    if (b.sync_import(sid, &importedCompleted) == 0) {
                        if (importedCompleted >= value) {
                            if (importedCompleted > ev->shared->signaledValue())
                                ev->shared->setSignaledValue(importedCompleted);
                            b.sync_destroy(sid);
                        } else {
                            std::weak_ptr<Indium::SharedEvent> weak_se = ev->shared;
                            std::thread([weak_se, sid, value]() {
                                const auto &br = get_vk_bridge();
                                uint64_t completed = 0;
                                if (br.sync_wait && br.sync_wait(sid, value, 0x7fffffffu, &completed) == 0) {
                                    if (auto se = weak_se.lock()) {
                                        if (completed > se->signaledValue())
                                            se->setSignaledValue(completed);
                                    }
                                }
                                if (br.sync_destroy)
                                    br.sync_destroy(sid);
                            }).detach();
                        }
                    }
                }
            }
        }
        cb->cb->encodeWaitForEvent(ev->ev, value);
        return 0;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        fprintf(stderr, "eden_vkm_cmdbuf_encode_wait_event: %s\n", e.what());
        return -1;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in encodeWaitForEvent");
        fprintf(stderr, "eden_vkm_cmdbuf_encode_wait_event: unknown exception\n");
        return -1;
    }
}

eden_vkm_event_t *
eden_vkm_event_create(eden_vkm_device_t *dev) {
    if (!dev || !dev->dev) return nullptr;
    try {
        auto ev = dev->dev->newEvent();
        if (!ev) return nullptr;
        auto *w = new eden_vkm_event();
        w->ev = std::move(ev);
        return w;
    } catch (...) {
        return nullptr;
    }
}

eden_vkm_event_t *
eden_vkm_shared_event_create(eden_vkm_device_t *dev) {
    if (!dev || !dev->dev) return nullptr;
    try {
        auto se = dev->dev->newSharedEvent();
        if (!se) return nullptr;
        auto *w = new eden_vkm_event();
        w->shared = se;
        w->ev = std::move(se);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_event_destroy(eden_vkm_event_t *ev) {
    if (ev && ev->owns_eden_sync && ev->eden_sync_id) {
        const uint32_t sid = ev->eden_sync_id->exchange(0, std::memory_order_acq_rel);
        if (sid != 0) {
            const auto &b = get_vk_bridge();
            if (b.sync_destroy)
                b.sync_destroy(sid);
        }
    }
    delete ev;
}

uint64_t
eden_vkm_shared_event_get_value(eden_vkm_event_t *ev) {
    if (!ev || !ev->shared) return 0;
    uint64_t localVal = ev->shared->signaledValue();
    const uint32_t sid = ev->eden_sync_id ? ev->eden_sync_id->load(std::memory_order_acquire) : 0;
    if (sid != 0) {
        const auto &b = get_vk_bridge();
        if (b.sync_read) {
            uint64_t completed = 0;
            if (b.sync_read(sid, &completed) == 0 && completed > localVal) {
                ev->shared->setSignaledValue(completed);
                return completed;
            }
        }
    }
    return localVal;
}

void
eden_vkm_shared_event_set_value(eden_vkm_event_t *ev, uint64_t value) {
    if (!ev || !ev->shared) return;
    ev->shared->setSignaledValue(value);
    const uint32_t sid = ev->eden_sync_id ? ev->eden_sync_id->load(std::memory_order_acquire) : 0;
    if (sid != 0) {
        const auto &b = get_vk_bridge();
        if (b.sync_signal)
            (void)b.sync_signal(sid, value);
    }
}

int
eden_vkm_shared_event_wait(eden_vkm_event_t *ev, uint64_t value, uint64_t timeout_ms) {
    if (!ev || !ev->shared) return 0;
    const uint32_t sid = ev->eden_sync_id ? ev->eden_sync_id->load(std::memory_order_acquire) : 0;
    if (sid != 0) {
        const auto &b = get_vk_bridge();
        if (b.sync_wait) {
            uint64_t completed = 0;
            uint32_t tms = (timeout_ms > 0xffffffffULL) ? 0xffffffffu : static_cast<uint32_t>(timeout_ms);
            if (b.sync_wait(sid, value, tms, &completed) == 0) {
                if (completed > ev->shared->signaledValue())
                    ev->shared->setSignaledValue(completed);
                return 1;
            }
            return 0;
        }
    }
    return ev->shared->waitUntilSignaledValue(value, timeout_ms) ? 1 : 0;
}

void
eden_vkm_shared_event_bind_eden_sync(eden_vkm_event_t *ev, uint32_t sync_id) {
    if (!ev || !ev->eden_sync_id) return;
    ev->eden_sync_id->store(sync_id, std::memory_order_release);
}

uint32_t
eden_vkm_shared_event_get_eden_sync_id(eden_vkm_event_t *ev) {
    return (ev && ev->eden_sync_id) ? ev->eden_sync_id->load(std::memory_order_acquire) : 0;
}

uint32_t
eden_vkm_shared_event_export_sync_id(eden_vkm_event_t *ev) {
    if (!ev || !ev->shared || !ev->eden_sync_id) return 0;
    uint32_t sid = ev->eden_sync_id->load(std::memory_order_acquire);
    if (sid != 0) return sid;
    const auto &b = get_vk_bridge();
    if (!b.sync_create) return 0;
    sid = b.sync_create(ev->shared->signaledValue());
    if (sid == 0) return 0;
    uint32_t expected = 0;
    if (ev->eden_sync_id->compare_exchange_strong(expected, sid, std::memory_order_acq_rel)) {
        ev->owns_eden_sync = true;
        return sid;
    }
    if (b.sync_destroy)
        b.sync_destroy(sid);
    return expected;
}

eden_vkm_event_t *
eden_vkm_shared_event_import(eden_vkm_device_t *dev, uint32_t sync_id) {
    if (!dev || !dev->dev || sync_id == 0) return nullptr;
    const auto &b = get_vk_bridge();
    if (!b.sync_import) return nullptr;
    uint64_t completed = 0;
    if (b.sync_import(sync_id, &completed) != 0)
        return nullptr;
    try {
        auto se = dev->dev->newSharedEvent();
        if (!se) {
            if (b.sync_destroy) b.sync_destroy(sync_id);
            return nullptr;
        }
        if (completed > 0)
            se->setSignaledValue(completed);
        auto *w = new eden_vkm_event();
        w->shared = se;
        w->ev = std::move(se);
        w->eden_sync_id->store(sync_id, std::memory_order_release);
        w->owns_eden_sync = true;
        return w;
    } catch (...) {
        if (b.sync_destroy) b.sync_destroy(sync_id);
        return nullptr;
    }
}

void
eden_vkm_shared_event_notify(eden_vkm_event_t *ev, uint64_t value,
                             eden_vkm_event_notify_cb_t cb, void *ctx) {
    if (!ev || !ev->shared || !cb) return;
    const uint32_t sid = ev->eden_sync_id ? ev->eden_sync_id->load(std::memory_order_acquire) : 0;
    if (sid != 0) {
        const auto &b = get_vk_bridge();
        if (b.sync_wait && b.sync_import && b.sync_destroy) {
            uint64_t importedCompleted = 0;
            if (b.sync_import(sid, &importedCompleted) == 0) {
                if (importedCompleted >= value) {
                    if (importedCompleted > ev->shared->signaledValue())
                        ev->shared->setSignaledValue(importedCompleted);
                    b.sync_destroy(sid);
                    cb(ctx, importedCompleted);
                    return;
                }
                std::weak_ptr<Indium::SharedEvent> weak_se = ev->shared;
                std::thread([weak_se, sid, value, cb, ctx]() {
                    const auto &br = get_vk_bridge();
                    uint64_t completed = 0;
                    if (br.sync_wait && br.sync_wait(sid, value, 0x7fffffffu, &completed) == 0) {
                        if (auto se = weak_se.lock()) {
                            if (completed > se->signaledValue())
                                se->setSignaledValue(completed);
                        }
                        cb(ctx, completed);
                    }
                    if (br.sync_destroy)
                        br.sync_destroy(sid);
                }).detach();
                return;
            }
        }
    }
    std::weak_ptr<Indium::SharedEvent> weak_se = ev->shared;
    ev->shared->notify(value, [weak_se, value, cb, ctx]() {
        uint64_t reached = value;
        if (auto se = weak_se.lock()) {
            reached = se->signaledValue();
        }
        cb(ctx, reached);
    });
}

/* RenderCommandEncoder */
eden_vkm_render_enc_t *
eden_vkm_render_enc_begin(eden_vkm_cmd_buf_t *cb,
                          const eden_vkm_render_pass_desc_t *desc,
                          char *err_buf, size_t err_cap) {
    if (!cb || !cb->cb || !desc) {
        set_err(err_buf, err_cap, "invalid render pass descriptor");
        return nullptr;
    }
    try {
        Indium::RenderPassDescriptor rpd;
        size_t color_count = EDEN_VKM_MAX_COLOR_ATTACHMENTS;
        while (color_count && !desc->colors[color_count - 1].target) --color_count;
        for (size_t i = 0; i < color_count; ++i) {
            const auto &c = desc->colors[i];
            Indium::RenderPassColorAttachmentDescriptor ca;
            if (c.target) ca.texture = c.target->tex;
            ca.level = c.level;
            ca.slice = c.slice;
            ca.loadAction = to_load_action(c.load);
            ca.storeAction = to_store_action(c.store);
            ca.clearColor = Indium::ClearColor(c.clear[0], c.clear[1], c.clear[2], c.clear[3]);
            rpd.colorAttachments.push_back(std::move(ca));
        }
        if (desc->depth_target && desc->depth_target->tex) {
            Indium::RenderPassDepthAttachmentDescriptor da;
            da.texture = desc->depth_target->tex;
            da.level = desc->depth_level;
            da.slice = desc->depth_slice;
            da.loadAction = to_load_action(desc->depth_load);
            da.storeAction = to_store_action(desc->depth_store);
            da.clearDepth = desc->clear_depth;
            rpd.depthAttachment = std::move(da);
        }
        if (desc->stencil_target && desc->stencil_target->tex) {
            Indium::RenderPassStencilAttachmentDescriptor sa;
            sa.texture = desc->stencil_target->tex;
            sa.level = desc->stencil_level;
            sa.slice = desc->stencil_slice;
            sa.loadAction = to_load_action(desc->stencil_load);
            sa.storeAction = to_store_action(desc->stencil_store);
            sa.clearStencil = desc->clear_stencil;
            rpd.stencilAttachment = std::move(sa);
        }
        if (desc->visibility_result_buf && desc->visibility_result_buf->buf) {
            rpd.visibilityResultBuffer = desc->visibility_result_buf->buf;
        }
        auto enc = cb->cb->renderCommandEncoder(rpd);
        if (!enc) {
            set_err(err_buf, err_cap, "Indium renderCommandEncoder returned null");
            return nullptr;
        }
        auto *w = new eden_vkm_render_enc();
        w->enc = std::move(enc);
        return w;
    } catch (const std::exception &e) {
        set_err(err_buf, err_cap, e.what());
        return nullptr;
    } catch (...) {
        set_err(err_buf, err_cap, "unknown exception in render_enc_begin");
        return nullptr;
    }
}

void
eden_vkm_render_enc_set_pipeline(eden_vkm_render_enc_t *enc, eden_vkm_render_pipe_t *pipe) {
    if (!enc || !enc->enc || !pipe || !pipe->pipe) return;
    enc->enc->setRenderPipelineState(pipe->pipe);
}

void
eden_vkm_render_enc_set_depth_stencil(eden_vkm_render_enc_t *enc, eden_vkm_depth_stencil_t *ds) {
    if (!enc || !enc->enc || !ds || !ds->ds) return;
    enc->enc->setDepthStencilState(ds->ds);
}

void
eden_vkm_render_enc_set_viewport(eden_vkm_render_enc_t *enc,
                                 double x, double y, double w, double h,
                                 double znear, double zfar) {
    if (!enc || !enc->enc) return;
    Indium::Viewport vp{x, y, w, h, znear, zfar};
    enc->enc->setViewport(vp);
}

void
eden_vkm_render_enc_set_scissor(eden_vkm_render_enc_t *enc,
                                uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    if (!enc || !enc->enc) return;
    Indium::ScissorRect sr{h, w, x, y};
    enc->enc->setScissorRect(sr);
}

void
eden_vkm_render_enc_set_cull_mode(eden_vkm_render_enc_t *enc, uint32_t cull_mode) {
    if (!enc || !enc->enc) return;
    enc->enc->setCullMode(static_cast<Indium::CullMode>(cull_mode));
}

void
eden_vkm_render_enc_set_front_facing_winding(eden_vkm_render_enc_t *enc, uint32_t winding) {
    if (!enc || !enc->enc) return;
    enc->enc->setFrontFacingWinding(static_cast<Indium::Winding>(winding));
}

void
eden_vkm_render_enc_set_triangle_fill_mode(eden_vkm_render_enc_t *enc, uint32_t fill_mode) {
    if (!enc || !enc->enc) return;
    enc->enc->setTriangleFillMode(static_cast<Indium::TriangleFillMode>(fill_mode));
}

void
eden_vkm_render_enc_set_depth_clip_mode(eden_vkm_render_enc_t *enc, uint32_t depth_clip_mode) {
    if (!enc || !enc->enc) return;
    enc->enc->setDepthClipMode(static_cast<Indium::DepthClipMode>(depth_clip_mode));
}

void
eden_vkm_render_enc_set_depth_bias(eden_vkm_render_enc_t *enc,
                                   float depth_bias, float slope_scale, float clamp) {
    if (!enc || !enc->enc) return;
    enc->enc->setDepthBias(depth_bias, slope_scale, clamp);
}

void
eden_vkm_render_enc_set_blend_color(eden_vkm_render_enc_t *enc,
                                    float r, float g, float b, float a) {
    if (!enc || !enc->enc) return;
    enc->enc->setBlendColor(r, g, b, a);
}

void
eden_vkm_render_enc_set_stencil_ref(eden_vkm_render_enc_t *enc,
                                    uint32_t front, uint32_t back) {
    if (!enc || !enc->enc) return;
    if (front == back) {
        enc->enc->setStencilReferenceValue(front);
    } else {
        enc->enc->setStencilReferenceValue(front, back);
    }
}

void
eden_vkm_render_enc_set_visibility_result_mode(eden_vkm_render_enc_t *enc,
                                               uint32_t mode, size_t offset) {
    if (!enc || !enc->enc) return;
    enc->enc->setVisibilityResultMode(static_cast<Indium::VisibilityResultMode>(mode), offset);
}

void
eden_vkm_render_enc_set_vertex_buffer(eden_vkm_render_enc_t *enc,
                                      eden_vkm_buffer_t *buf, size_t offset, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setVertexBuffer(buf ? buf->buf : nullptr, offset, index);
}

void
eden_vkm_render_enc_set_vertex_bytes(eden_vkm_render_enc_t *enc,
                                     const void *bytes, size_t length, size_t index) {
    if (!enc || !enc->enc || !bytes || length == 0) return;
    enc->enc->setVertexBytes(bytes, length, index);
}

void
eden_vkm_render_enc_set_vertex_texture(eden_vkm_render_enc_t *enc,
                                       eden_vkm_texture_t *tex, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setVertexTexture(tex ? tex->tex : nullptr, index);
}

void
eden_vkm_render_enc_set_vertex_sampler(eden_vkm_render_enc_t *enc,
                                       eden_vkm_sampler_t *samp, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setVertexSamplerState(samp ? samp->samp : nullptr, index);
}

void
eden_vkm_render_enc_set_vertex_sampler_lod(eden_vkm_render_enc_t *enc,
                                           eden_vkm_sampler_t *samp,
                                           float lod_min, float lod_max, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setVertexSamplerState(samp ? samp->samp : nullptr, lod_min, lod_max, index);
}

void
eden_vkm_render_enc_set_fragment_buffer(eden_vkm_render_enc_t *enc,
                                        eden_vkm_buffer_t *buf, size_t offset, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setFragmentBuffer(buf ? buf->buf : nullptr, offset, index);
}

void
eden_vkm_render_enc_set_fragment_bytes(eden_vkm_render_enc_t *enc,
                                       const void *bytes, size_t length, size_t index) {
    if (!enc || !enc->enc || !bytes || length == 0) return;
    enc->enc->setFragmentBytes(bytes, length, index);
}

void
eden_vkm_render_enc_set_fragment_texture(eden_vkm_render_enc_t *enc,
                                         eden_vkm_texture_t *tex, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setFragmentTexture(tex ? tex->tex : nullptr, index);
}

void
eden_vkm_render_enc_set_fragment_sampler(eden_vkm_render_enc_t *enc,
                                         eden_vkm_sampler_t *samp, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setFragmentSamplerState(samp ? samp->samp : nullptr, index);
}

void
eden_vkm_render_enc_set_fragment_sampler_lod(eden_vkm_render_enc_t *enc,
                                             eden_vkm_sampler_t *samp,
                                             float lod_min, float lod_max, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setFragmentSamplerState(samp ? samp->samp : nullptr, lod_min, lod_max, index);
}

void
eden_vkm_render_enc_use_buffer(eden_vkm_render_enc_t *enc,
                               eden_vkm_buffer_t *buf, uint32_t usage, uint32_t stages) {
    if (!enc || !enc->enc || !buf || !buf->buf) return;
    if (stages == 0) {
        enc->enc->useResource(buf->buf, static_cast<Indium::ResourceUsage>(usage));
    } else {
        enc->enc->useResource(buf->buf, static_cast<Indium::ResourceUsage>(usage),
                              static_cast<Indium::RenderStages>(stages));
    }
}

void
eden_vkm_render_enc_use_texture(eden_vkm_render_enc_t *enc,
                                eden_vkm_texture_t *tex, uint32_t usage, uint32_t stages) {
    if (!enc || !enc->enc || !tex || !tex->tex) return;
    if (stages == 0) {
        enc->enc->useResource(tex->tex, static_cast<Indium::ResourceUsage>(usage));
    } else {
        enc->enc->useResource(tex->tex, static_cast<Indium::ResourceUsage>(usage),
                              static_cast<Indium::RenderStages>(stages));
    }
}

void
eden_vkm_render_enc_draw(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                         size_t vertex_start, size_t vertex_count, size_t instance_count,
                         size_t base_instance) {
    if (!enc || !enc->enc) return;
    enc->enc->drawPrimitives(to_prim(prim), vertex_start, vertex_count,
                             instance_count ? instance_count : 1, base_instance);
}

void
eden_vkm_render_enc_draw_indexed(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                 size_t index_count, eden_vkm_index_type_t index_type,
                                 eden_vkm_buffer_t *index_buf, size_t index_offset,
                                 size_t instance_count, int64_t base_vertex, size_t base_instance) {
    if (!enc || !enc->enc || !index_buf || !index_buf->buf) return;
    auto it = (index_type == EDEN_VKM_INDEX_UINT32)
        ? Indium::IndexType::UInt32
        : Indium::IndexType::UInt16;
    enc->enc->drawIndexedPrimitives(to_prim(prim), index_count, it, index_buf->buf,
                                    index_offset, instance_count ? instance_count : 1, base_vertex, base_instance);
}

void
eden_vkm_render_enc_draw_indirect(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                  eden_vkm_buffer_t *indirect_buf, size_t indirect_offset) {
    if (!enc || !enc->enc || !indirect_buf || !indirect_buf->buf) return;
    enc->enc->drawPrimitives(to_prim(prim), indirect_buf->buf, indirect_offset);
}

void
eden_vkm_render_enc_draw_indexed_indirect(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                          eden_vkm_index_type_t index_type,
                                          eden_vkm_buffer_t *index_buf, size_t index_offset,
                                          eden_vkm_buffer_t *indirect_buf, size_t indirect_offset) {
    if (!enc || !enc->enc || !index_buf || !index_buf->buf || !indirect_buf || !indirect_buf->buf) return;
    auto it = (index_type == EDEN_VKM_INDEX_UINT32)
        ? Indium::IndexType::UInt32
        : Indium::IndexType::UInt16;
    enc->enc->drawIndexedPrimitives(to_prim(prim), it, index_buf->buf, index_offset,
                                    indirect_buf->buf, indirect_offset);
}

void
eden_vkm_render_enc_end(eden_vkm_render_enc_t *enc) {
    if (!enc) return;
    if (enc->enc) enc->enc->endEncoding();
    delete enc;
}

/* ComputeCommandEncoder */
eden_vkm_compute_enc_t *
eden_vkm_compute_enc_begin(eden_vkm_cmd_buf_t *cb) {
    if (!cb || !cb->cb) return nullptr;
    try {
        auto enc = cb->cb->computeCommandEncoder();
        if (!enc) return nullptr;
        auto *w = new eden_vkm_compute_enc();
        w->enc = std::move(enc);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_compute_enc_set_pipeline(eden_vkm_compute_enc_t *enc, eden_vkm_compute_pipe_t *pipe) {
    if (!enc || !enc->enc || !pipe || !pipe->pipe) return;
    enc->enc->setComputePipelineState(pipe->pipe);
}

void
eden_vkm_compute_enc_set_buffer(eden_vkm_compute_enc_t *enc,
                                eden_vkm_buffer_t *buf, size_t offset, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setBuffer(buf ? buf->buf : nullptr, offset, index);
}

void
eden_vkm_compute_enc_set_bytes(eden_vkm_compute_enc_t *enc,
                               const void *bytes, size_t length, size_t index) {
    if (!enc || !enc->enc || !bytes || length == 0) return;
    enc->enc->setBytes(bytes, length, index);
}

void
eden_vkm_compute_enc_set_texture(eden_vkm_compute_enc_t *enc,
                                 eden_vkm_texture_t *tex, size_t index) {
    if (!enc || !enc->enc) return;
    enc->enc->setTexture(tex ? tex->tex : nullptr, index);
}

void
eden_vkm_compute_enc_dispatch_threadgroups(eden_vkm_compute_enc_t *enc,
                                           size_t gx, size_t gy, size_t gz,
                                           size_t tx, size_t ty, size_t tz) {
    if (!enc || !enc->enc) return;
    enc->enc->dispatchThreadgroups(Indium::Size{gx, gy, gz}, Indium::Size{tx, ty, tz});
}

void
eden_vkm_compute_enc_dispatch_threads(eden_vkm_compute_enc_t *enc,
                                      size_t gx, size_t gy, size_t gz,
                                      size_t tx, size_t ty, size_t tz) {
    if (!enc || !enc->enc) return;
    enc->enc->dispatchThreads(Indium::Size{gx, gy, gz}, Indium::Size{tx, ty, tz});
}

void
eden_vkm_compute_enc_end(eden_vkm_compute_enc_t *enc) {
    if (!enc) return;
    if (enc->enc) enc->enc->endEncoding();
    delete enc;
}

/* BlitCommandEncoder */
eden_vkm_blit_enc_t *
eden_vkm_blit_enc_begin(eden_vkm_cmd_buf_t *cb) {
    if (!cb || !cb->cb) return nullptr;
    try {
        auto enc = cb->cb->blitCommandEncoder();
        if (!enc) return nullptr;
        auto *w = new eden_vkm_blit_enc();
        w->enc = std::move(enc);
        return w;
    } catch (...) {
        return nullptr;
    }
}

void
eden_vkm_blit_enc_copy_buffer(eden_vkm_blit_enc_t *enc,
                              eden_vkm_buffer_t *src, size_t src_off,
                              eden_vkm_buffer_t *dst, size_t dst_off,
                              size_t size) {
    if (!enc || !enc->enc || !src || !src->buf || !dst || !dst->buf || size == 0) return;
    enc->enc->copy(src->buf, src_off, dst->buf, dst_off, size);
}

void
eden_vkm_blit_enc_copy_texture_ex(eden_vkm_blit_enc_t *enc,
                                  eden_vkm_texture_t *src, uint32_t src_slice, uint32_t src_level,
                                  uint32_t sx, uint32_t sy, uint32_t sz,
                                  uint32_t w, uint32_t h, uint32_t d,
                                  eden_vkm_texture_t *dst, uint32_t dst_slice, uint32_t dst_level,
                                  uint32_t dx, uint32_t dy, uint32_t dz) {
    if (!enc || !enc->enc || !src || !src->tex || !dst || !dst->tex || w == 0 || h == 0) return;
    enc->enc->copy(src->tex, src_slice, src_level, Indium::Origin{sx, sy, sz},
                   Indium::Size{w, h, d ? d : 1},
                   dst->tex, dst_slice, dst_level, Indium::Origin{dx, dy, dz});
}

void
eden_vkm_blit_enc_copy_texture(eden_vkm_blit_enc_t *enc,
                               eden_vkm_texture_t *src, uint32_t sx, uint32_t sy,
                               eden_vkm_texture_t *dst, uint32_t dx, uint32_t dy,
                               uint32_t w, uint32_t h) {
    eden_vkm_blit_enc_copy_texture_ex(enc, src, 0, 0, sx, sy, 0, w, h, 1,
                                      dst, 0, 0, dx, dy, 0);
}

void
eden_vkm_blit_enc_copy_buffer_to_texture(eden_vkm_blit_enc_t *enc,
                                         eden_vkm_buffer_t *src, size_t src_off,
                                         size_t src_bpr, size_t src_bpi,
                                         uint32_t w, uint32_t h, uint32_t d,
                                         eden_vkm_texture_t *dst, uint32_t dst_slice, uint32_t dst_level,
                                         uint32_t dx, uint32_t dy, uint32_t dz,
                                         uint32_t options) {
    if (!enc || !enc->enc || !src || !src->buf || !dst || !dst->tex || w == 0 || h == 0) return;
    enc->enc->copy(src->buf, src_off, src_bpr, src_bpi,
                   Indium::Size{w, h, d ? d : 1},
                   dst->tex, dst_slice, dst_level, Indium::Origin{dx, dy, dz},
                   static_cast<Indium::BlitOption>(options));
}

void
eden_vkm_blit_enc_copy_texture_to_buffer(eden_vkm_blit_enc_t *enc,
                                         eden_vkm_texture_t *src, uint32_t src_slice, uint32_t src_level,
                                         uint32_t sx, uint32_t sy, uint32_t sz,
                                         uint32_t w, uint32_t h, uint32_t d,
                                         eden_vkm_buffer_t *dst, size_t dst_off,
                                         size_t dst_bpr, size_t dst_bpi,
                                         uint32_t options) {
    if (!enc || !enc->enc || !src || !src->tex || !dst || !dst->buf || w == 0 || h == 0) return;
    enc->enc->copy(src->tex, src_slice, src_level, Indium::Origin{sx, sy, sz},
                   Indium::Size{w, h, d ? d : 1},
                   dst->buf, dst_off, dst_bpr, dst_bpi,
                   static_cast<Indium::BlitOption>(options));
}

void
eden_vkm_blit_enc_fill_buffer(eden_vkm_blit_enc_t *enc,
                              eden_vkm_buffer_t *buf, size_t offset, size_t length,
                              uint8_t value) {
    if (!enc || !enc->enc || !buf || !buf->buf || length == 0) return;
    enc->enc->fillBuffer(buf->buf, Indium::Range<size_t>{offset, length}, value);
}

void
eden_vkm_blit_enc_generate_mipmaps(eden_vkm_blit_enc_t *enc, eden_vkm_texture_t *tex) {
    if (!enc || !enc->enc || !tex || !tex->tex) return;
    enc->enc->generateMipmapsForTexture(tex->tex);
}

void
eden_vkm_blit_enc_synchronize_buffer(eden_vkm_blit_enc_t *enc, eden_vkm_buffer_t *buf) {
    if (!enc || !enc->enc || !buf || !buf->buf) return;
    enc->enc->synchronize(buf->buf);
}

void
eden_vkm_blit_enc_synchronize_texture(eden_vkm_blit_enc_t *enc, eden_vkm_texture_t *tex) {
    if (!enc || !enc->enc || !tex || !tex->tex) return;
    enc->enc->synchronize(tex->tex);
}

void
eden_vkm_blit_enc_end(eden_vkm_blit_enc_t *enc) {
    if (!enc) return;
    if (enc->enc) enc->enc->endEncoding();
    delete enc;
}

} // extern "C"
