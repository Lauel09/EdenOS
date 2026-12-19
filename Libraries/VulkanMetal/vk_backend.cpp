/*
 * vk_backend.cpp - Vulkan 1.x execution engine for EdenOS Metal.framework
 *
 * Dynamically loads any standard Vulkan 1.x ICD (SwiftShader, Mesa Lavapipe,
 * or VirtIO-GPU Venus) via dlopen + vkGetInstanceProcAddr.
 * Executes real Vulkan graphics pipelines (vertex + fragment + textures) and
 * Vulkan compute pipelines (storage buffers + textures + specialization constants),
 * synchronizing directly with host/IOSurface memory.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>

#include "eden_vkmetal.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <string>
#include <vector>

namespace {

void set_err(char *buf, size_t cap, const char *msg) {
    if (!buf || cap == 0) return;
    std::snprintf(buf, cap, "%s", msg ? msg : "");
}

uint32_t format_bpp(eden_vkm_format_t fmt) {
    switch (fmt) {
    case EDEN_VKM_FMT_RGBA32_FLOAT: return 16;
    case EDEN_VKM_FMT_R32_FLOAT:    return 4;
    case EDEN_VKM_FMT_R8_UNORM:     return 1;
    case EDEN_VKM_FMT_RGBA8_UNORM:
    case EDEN_VKM_FMT_BGRA8_UNORM:
    default:                        return 4;
    }
}

VkPrimitiveTopology map_topology(eden_vkm_prim_t p) {
    switch (p) {
    case EDEN_VKM_PRIM_POINT:          return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case EDEN_VKM_PRIM_LINE:           return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case EDEN_VKM_PRIM_LINE_STRIP:     return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case EDEN_VKM_PRIM_TRIANGLE_STRIP: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    case EDEN_VKM_PRIM_TRIANGLE:
    default:                           return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

} // namespace

struct eden_vkm_device {
    std::mutex mutex;
    void *icd_dl = nullptr;
    std::string icd_path;

    PFN_vkGetInstanceProcAddr       vkGetInstanceProcAddr = nullptr;
    PFN_vkCreateInstance            vkCreateInstance = nullptr;
    PFN_vkDestroyInstance           vkDestroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices  vkEnumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkCreateDevice              vkCreateDevice = nullptr;
    PFN_vkGetDeviceProcAddr         vkGetDeviceProcAddr = nullptr;

    PFN_vkDestroyDevice             vkDestroyDevice = nullptr;
    PFN_vkGetDeviceQueue            vkGetDeviceQueue = nullptr;
    PFN_vkQueueSubmit               vkQueueSubmit = nullptr;
    PFN_vkQueueWaitIdle             vkQueueWaitIdle = nullptr;
    PFN_vkCreateCommandPool         vkCreateCommandPool = nullptr;
    PFN_vkDestroyCommandPool        vkDestroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers    vkAllocateCommandBuffers = nullptr;
    PFN_vkFreeCommandBuffers        vkFreeCommandBuffers = nullptr;
    PFN_vkBeginCommandBuffer        vkBeginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer          vkEndCommandBuffer = nullptr;
    PFN_vkCreateBuffer              vkCreateBuffer = nullptr;
    PFN_vkDestroyBuffer             vkDestroyBuffer = nullptr;
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements = nullptr;
    PFN_vkAllocateMemory            vkAllocateMemory = nullptr;
    PFN_vkFreeMemory                vkFreeMemory = nullptr;
    PFN_vkBindBufferMemory          vkBindBufferMemory = nullptr;
    PFN_vkMapMemory                 vkMapMemory = nullptr;
    PFN_vkUnmapMemory               vkUnmapMemory = nullptr;
    PFN_vkCreateImage               vkCreateImage = nullptr;
    PFN_vkDestroyImage              vkDestroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements = nullptr;
    PFN_vkBindImageMemory           vkBindImageMemory = nullptr;
    PFN_vkCreateImageView           vkCreateImageView = nullptr;
    PFN_vkDestroyImageView          vkDestroyImageView = nullptr;
    PFN_vkCreateSampler             vkCreateSampler = nullptr;
    PFN_vkDestroySampler            vkDestroySampler = nullptr;
    PFN_vkCreateShaderModule        vkCreateShaderModule = nullptr;
    PFN_vkDestroyShaderModule       vkDestroyShaderModule = nullptr;
    PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout = nullptr;
    PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout = nullptr;
    PFN_vkCreatePipelineLayout      vkCreatePipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout     vkDestroyPipelineLayout = nullptr;
    PFN_vkCreateDescriptorPool      vkCreateDescriptorPool = nullptr;
    PFN_vkDestroyDescriptorPool     vkDestroyDescriptorPool = nullptr;
    PFN_vkAllocateDescriptorSets    vkAllocateDescriptorSets = nullptr;
    PFN_vkUpdateDescriptorSets      vkUpdateDescriptorSets = nullptr;
    PFN_vkResetDescriptorPool       vkResetDescriptorPool = nullptr;
    PFN_vkCreateRenderPass          vkCreateRenderPass = nullptr;
    PFN_vkDestroyRenderPass         vkDestroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer         vkCreateFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer        vkDestroyFramebuffer = nullptr;
    PFN_vkCreateGraphicsPipelines   vkCreateGraphicsPipelines = nullptr;
    PFN_vkCreateComputePipelines    vkCreateComputePipelines = nullptr;
    PFN_vkDestroyPipeline           vkDestroyPipeline = nullptr;
    PFN_vkCmdPipelineBarrier        vkCmdPipelineBarrier = nullptr;
    PFN_vkCmdCopyBufferToImage      vkCmdCopyBufferToImage = nullptr;
    PFN_vkCmdCopyImageToBuffer      vkCmdCopyImageToBuffer = nullptr;
    PFN_vkCmdBeginRenderPass        vkCmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass          vkCmdEndRenderPass = nullptr;
    PFN_vkCmdBindPipeline           vkCmdBindPipeline = nullptr;
    PFN_vkCmdBindDescriptorSets     vkCmdBindDescriptorSets = nullptr;
    PFN_vkCmdSetViewport            vkCmdSetViewport = nullptr;
    PFN_vkCmdSetScissor             vkCmdSetScissor = nullptr;
    PFN_vkCmdDraw                   vkCmdDraw = nullptr;
    PFN_vkCmdDispatch               vkCmdDispatch = nullptr;

    VkInstance               instance = VK_NULL_HANDLE;
    VkPhysicalDevice         phys_dev = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties phys_props{};
    VkPhysicalDeviceMemoryProperties mem_props{};
    uint32_t                 queue_family = 0;
    VkDevice                 device = VK_NULL_HANDLE;
    VkQueue                  queue = VK_NULL_HANDLE;
    VkCommandPool            cmd_pool = VK_NULL_HANDLE;
    VkDescriptorSetLayout    dset_layout = VK_NULL_HANDLE;
    VkPipelineLayout         pipe_layout = VK_NULL_HANDLE;
    VkDescriptorPool         dpool = VK_NULL_HANDLE;

    /* Dummy descriptors for unbound slots */
    eden_vkm_buffer_t       *dummy_buf = nullptr;
    eden_vkm_texture_t      *dummy_tex = nullptr;
    eden_vkm_sampler_t      *dummy_samp = nullptr;
};

struct eden_vkm_buffer {
    VkBuffer       buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void          *mapped = nullptr;
    size_t         length = 0;
};

struct eden_vkm_texture {
    VkImage           image = VK_NULL_HANDLE;
    VkDeviceMemory    memory = VK_NULL_HANDLE;
    VkImageView       view = VK_NULL_HANDLE;
    uint32_t          width = 0;
    uint32_t          height = 0;
    eden_vkm_format_t format = EDEN_VKM_FMT_BGRA8_UNORM;
    VkImageLayout     layout = VK_IMAGE_LAYOUT_UNDEFINED;
    void             *external_ptr = nullptr;
    size_t            external_stride = 0;
};

struct eden_vkm_sampler {
    VkSampler sampler = VK_NULL_HANDLE;
};

struct eden_vkm_render_pipe {
    VkShaderModule    vs_mod = VK_NULL_HANDLE;
    VkShaderModule    fs_mod = VK_NULL_HANDLE;
    VkRenderPass      compat_rp = VK_NULL_HANDLE;
    VkPipeline        pipeline = VK_NULL_HANDLE;
    eden_vkm_format_t color_fmt = EDEN_VKM_FMT_BGRA8_UNORM;
    int               blend_enable = 0;
};

struct eden_vkm_compute_pipe {
    VkShaderModule cs_mod = VK_NULL_HANDLE;
    VkPipeline     cached_pipe = VK_NULL_HANDLE;
    uint32_t       cached_tg[3] = {0, 0, 0};
};

namespace {

int find_memory_type(eden_vkm_device_t *dev, uint32_t type_bits, VkMemoryPropertyFlags props) {
    for (uint32_t i = 0; i < dev->mem_props.memoryTypeCount; ++i) {
        if ((type_bits & (1u << i)) &&
            (dev->mem_props.memoryTypes[i].propertyFlags & props) == props) {
            return (int)i;
        }
    }
    return -1;
}

VkCommandBuffer begin_one_shot(eden_vkm_device_t *dev) {
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = dev->cmd_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (dev->vkAllocateCommandBuffers(dev->device, &ai, &cmd) != VK_SUCCESS)
        return VK_NULL_HANDLE;

    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    dev->vkBeginCommandBuffer(cmd, &bi);
    return cmd;
}

bool end_and_submit(eden_vkm_device_t *dev, VkCommandBuffer cmd) {
    dev->vkEndCommandBuffer(cmd);
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VkResult r = dev->vkQueueSubmit(dev->queue, 1, &si, VK_NULL_HANDLE);
    if (r == VK_SUCCESS)
        r = dev->vkQueueWaitIdle(dev->queue);
    dev->vkFreeCommandBuffers(dev->device, dev->cmd_pool, 1, &cmd);
    return r == VK_SUCCESS;
}

void cmd_transition_image(eden_vkm_device_t *dev, VkCommandBuffer cmd,
                          eden_vkm_texture_t *tex, VkImageLayout new_layout) {
    if (tex->layout == new_layout) return;

    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = tex->layout;
    b.newLayout = new_layout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = tex->image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.baseMipLevel = 0;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.baseArrayLayer = 0;
    b.subresourceRange.layerCount = 1;
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;

    dev->vkCmdPipelineBarrier(cmd,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              0, 0, nullptr, 0, nullptr, 1, &b);
    tex->layout = new_layout;
}

VkRenderPass create_render_pass(eden_vkm_device_t *dev, eden_vkm_format_t fmt,
                                eden_vkm_load_action_t load_act, VkImageLayout init_layout) {
    VkAttachmentDescription color{};
    color.format = (VkFormat)fmt;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    if (load_act == EDEN_VKM_LOAD_CLEAR)
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    else if (load_act == EDEN_VKM_LOAD_LOAD)
        color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    else
        color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = (load_act == EDEN_VKM_LOAD_LOAD) ? init_layout : VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference color_ref{};
    color_ref.attachment = 0;
    color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkRenderPassCreateInfo rpci{};
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &color;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &subpass;

    VkRenderPass rp = VK_NULL_HANDLE;
    dev->vkCreateRenderPass(dev->device, &rpci, nullptr, &rp);
    return rp;
}

bool upload_texture_locked(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                           uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                           const void *src, size_t src_stride) {
    if (!tex || !src || w == 0 || h == 0) return false;
    uint32_t bpp = format_bpp(tex->format);
    size_t row_bytes = (size_t)w * bpp;
    size_t total = row_bytes * h;
    if (src_stride == 0) src_stride = row_bytes;

    eden_vkm_buffer_t *staging = eden_vkm_buffer_create(dev, total, nullptr);
    if (!staging) return false;
    uint8_t *dst_p = (uint8_t *)staging->mapped;
    const uint8_t *src_p = (const uint8_t *)src;
    for (uint32_t row = 0; row < h; ++row) {
        std::memcpy(dst_p + row * row_bytes, src_p + row * src_stride, row_bytes);
    }

    VkCommandBuffer cmd = begin_one_shot(dev);
    if (!cmd) {
        eden_vkm_buffer_destroy(dev, staging);
        return false;
    }
    cmd_transition_image(dev, cmd, tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {(int32_t)x, (int32_t)y, 0};
    region.imageExtent = {w, h, 1};
    dev->vkCmdCopyBufferToImage(cmd, staging->buffer, tex->image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    cmd_transition_image(dev, cmd, tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    bool ok = end_and_submit(dev, cmd);
    eden_vkm_buffer_destroy(dev, staging);
    return ok;
}

bool readback_texture_locked(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                             uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             void *dst, size_t dst_stride) {
    if (!tex || !dst || w == 0 || h == 0) return false;
    uint32_t bpp = format_bpp(tex->format);
    size_t row_bytes = (size_t)w * bpp;
    size_t total = row_bytes * h;
    if (dst_stride == 0) dst_stride = row_bytes;

    eden_vkm_buffer_t *staging = eden_vkm_buffer_create(dev, total, nullptr);
    if (!staging) return false;

    VkCommandBuffer cmd = begin_one_shot(dev);
    if (!cmd) {
        eden_vkm_buffer_destroy(dev, staging);
        return false;
    }
    VkImageLayout prev = tex->layout;
    cmd_transition_image(dev, cmd, tex, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {(int32_t)x, (int32_t)y, 0};
    region.imageExtent = {w, h, 1};
    dev->vkCmdCopyImageToBuffer(cmd, tex->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                staging->buffer, 1, &region);
    if (prev == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
        prev == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        cmd_transition_image(dev, cmd, tex, prev);
    }
    bool ok = end_and_submit(dev, cmd);
    if (ok) {
        const uint8_t *src_p = (const uint8_t *)staging->mapped;
        uint8_t *dst_p = (uint8_t *)dst;
        for (uint32_t row = 0; row < h; ++row) {
            std::memcpy(dst_p + row * dst_stride, src_p + row * row_bytes, row_bytes);
        }
    }
    eden_vkm_buffer_destroy(dev, staging);
    return ok;
}

void write_descriptor_set_locked(eden_vkm_device_t *dev, VkDescriptorSet dset,
                                 const eden_vkm_buffer_binding_t bufs[EDEN_VKM_MAX_BUFFERS],
                                 const eden_vkm_texture_binding_t texs[EDEN_VKM_MAX_TEXTURES]) {
    VkDescriptorBufferInfo binfo[EDEN_VKM_MAX_BUFFERS]{};
    VkDescriptorImageInfo iinfo[EDEN_VKM_MAX_TEXTURES]{};
    VkWriteDescriptorSet writes[EDEN_VKM_MAX_BUFFERS + EDEN_VKM_MAX_TEXTURES]{};
    uint32_t wcount = 0;

    for (uint32_t i = 0; i < EDEN_VKM_MAX_BUFFERS; ++i) {
        eden_vkm_buffer_t *b = (bufs && bufs[i].buffer) ? bufs[i].buffer : dev->dummy_buf;
        uint64_t off = (bufs && bufs[i].buffer) ? bufs[i].offset : 0;
        uint64_t range = VK_WHOLE_SIZE;
        if (bufs && bufs[i].buffer && bufs[i].length > 0 && off + bufs[i].length <= b->length)
            range = bufs[i].length;
        binfo[i].buffer = b->buffer;
        binfo[i].offset = off;
        binfo[i].range = range;

        writes[wcount].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[wcount].dstSet = dset;
        writes[wcount].dstBinding = i;
        writes[wcount].descriptorCount = 1;
        writes[wcount].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[wcount].pBufferInfo = &binfo[i];
        ++wcount;
    }

    for (uint32_t i = 0; i < EDEN_VKM_MAX_TEXTURES; ++i) {
        eden_vkm_texture_t *t = (texs && texs[i].texture) ? texs[i].texture : dev->dummy_tex;
        eden_vkm_sampler_t *s = (texs && texs[i].sampler) ? texs[i].sampler : dev->dummy_samp;
        iinfo[i].sampler = s->sampler;
        iinfo[i].imageView = t->view;
        iinfo[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        writes[wcount].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[wcount].dstSet = dset;
        writes[wcount].dstBinding = 16 + i;
        writes[wcount].descriptorCount = 1;
        writes[wcount].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[wcount].pImageInfo = &iinfo[i];
        ++wcount;
    }

    dev->vkUpdateDescriptorSets(dev->device, wcount, writes, 0, nullptr);
}

#define LOAD_INST(fn) \
    dev->fn = (PFN_##fn)dev->vkGetInstanceProcAddr(dev->instance, #fn); \
    if (!dev->fn) { set_err(err_buf, err_cap, "missing Vulkan instance fn: " #fn); goto fail; }

#define LOAD_DEV(fn) \
    dev->fn = (PFN_##fn)dev->vkGetDeviceProcAddr(dev->device, #fn); \
    if (!dev->fn) { set_err(err_buf, err_cap, "missing Vulkan device fn: " #fn); goto fail; }

} // namespace

extern "C" eden_vkm_device_t *
eden_vkm_device_create(char *err_buf, size_t err_cap) {
    eden_vkm_device_t *dev = new eden_vkm_device_t();

    std::vector<const char *> candidates;
    if (const char *env_icd = std::getenv("EDEN_VK_ICD"))
        candidates.push_back(env_icd);
    candidates.push_back("/usr/lib/libvk_swiftshader.dylib");
    candidates.push_back("/usr/lib/libvulkan_lvp.dylib");
    candidates.push_back("/usr/lib/libvulkan.1.dylib");
    candidates.push_back("/usr/local/lib/libvk_swiftshader.dylib");

    for (const char *path : candidates) {
        void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (h) {
            dev->icd_dl = h;
            dev->icd_path = path;
            break;
        }
    }
    if (!dev->icd_dl) {
        set_err(err_buf, err_cap, "failed to dlopen Vulkan ICD (libvk_swiftshader.dylib / libvulkan_lvp.dylib)");
        delete dev;
        return nullptr;
    }

    typedef VkResult (VKAPI_PTR *PFN_vk_icdNegotiateLoaderICDInterfaceVersion)(uint32_t *pVersion);
    PFN_vk_icdNegotiateLoaderICDInterfaceVersion negotiate_fn =
        (PFN_vk_icdNegotiateLoaderICDInterfaceVersion)dlsym(dev->icd_dl, "vk_icdNegotiateLoaderICDInterfaceVersion");
    if (negotiate_fn) {
        uint32_t icd_ver = 5;
        negotiate_fn(&icd_ver);
    }

    dev->vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(dev->icd_dl, "vk_icdGetInstanceProcAddr");
    if (!dev->vkGetInstanceProcAddr)
        dev->vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(dev->icd_dl, "vkGetInstanceProcAddr");
    if (!dev->vkGetInstanceProcAddr) {
        set_err(err_buf, err_cap, "Vulkan ICD missing vkGetInstanceProcAddr");
        goto fail;
    }

    dev->vkCreateInstance = (PFN_vkCreateInstance)dev->vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");
    if (!dev->vkCreateInstance) {
        set_err(err_buf, err_cap, "Vulkan ICD missing vkCreateInstance");
        goto fail;
    }

    {
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "EdenOS-Metal";
        app.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        app.pEngineName = "EdenVKMetal";
        app.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        app.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &app;

        VkResult ir = dev->vkCreateInstance(&ici, nullptr, &dev->instance);
        if (ir != VK_SUCCESS) {
            char msg[128];
            std::snprintf(msg, sizeof(msg), "vkCreateInstance failed (VkResult=%d)", (int)ir);
            set_err(err_buf, err_cap, msg);
            goto fail;
        }
    }

    LOAD_INST(vkDestroyInstance);
    LOAD_INST(vkEnumeratePhysicalDevices);
    LOAD_INST(vkGetPhysicalDeviceProperties);
    LOAD_INST(vkGetPhysicalDeviceMemoryProperties);
    LOAD_INST(vkGetPhysicalDeviceQueueFamilyProperties);
    LOAD_INST(vkCreateDevice);
    LOAD_INST(vkGetDeviceProcAddr);

    {
        uint32_t pcount = 0;
        if (dev->vkEnumeratePhysicalDevices(dev->instance, &pcount, nullptr) != VK_SUCCESS || pcount == 0) {
            set_err(err_buf, err_cap, "no Vulkan physical devices found");
            goto fail;
        }
        std::vector<VkPhysicalDevice> pdevs(pcount);
        dev->vkEnumeratePhysicalDevices(dev->instance, &pcount, pdevs.data());
        dev->phys_dev = pdevs[0];
        dev->vkGetPhysicalDeviceProperties(dev->phys_dev, &dev->phys_props);
        dev->vkGetPhysicalDeviceMemoryProperties(dev->phys_dev, &dev->mem_props);

        uint32_t qcount = 0;
        dev->vkGetPhysicalDeviceQueueFamilyProperties(dev->phys_dev, &qcount, nullptr);
        std::vector<VkQueueFamilyProperties> qprops(qcount);
        dev->vkGetPhysicalDeviceQueueFamilyProperties(dev->phys_dev, &qcount, qprops.data());
        bool found_q = false;
        for (uint32_t i = 0; i < qcount; ++i) {
            if ((qprops[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
                dev->queue_family = i;
                found_q = true;
                break;
            }
        }
        if (!found_q) {
            set_err(err_buf, err_cap, "no graphics+compute queue family");
            goto fail;
        }

        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = dev->queue_family;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;

        if (dev->vkCreateDevice(dev->phys_dev, &dci, nullptr, &dev->device) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreateDevice failed");
            goto fail;
        }
    }

    LOAD_DEV(vkDestroyDevice);
    LOAD_DEV(vkGetDeviceQueue);
    LOAD_DEV(vkQueueSubmit);
    LOAD_DEV(vkQueueWaitIdle);
    LOAD_DEV(vkCreateCommandPool);
    LOAD_DEV(vkDestroyCommandPool);
    LOAD_DEV(vkAllocateCommandBuffers);
    LOAD_DEV(vkFreeCommandBuffers);
    LOAD_DEV(vkBeginCommandBuffer);
    LOAD_DEV(vkEndCommandBuffer);
    LOAD_DEV(vkCreateBuffer);
    LOAD_DEV(vkDestroyBuffer);
    LOAD_DEV(vkGetBufferMemoryRequirements);
    LOAD_DEV(vkAllocateMemory);
    LOAD_DEV(vkFreeMemory);
    LOAD_DEV(vkBindBufferMemory);
    LOAD_DEV(vkMapMemory);
    LOAD_DEV(vkUnmapMemory);
    LOAD_DEV(vkCreateImage);
    LOAD_DEV(vkDestroyImage);
    LOAD_DEV(vkGetImageMemoryRequirements);
    LOAD_DEV(vkBindImageMemory);
    LOAD_DEV(vkCreateImageView);
    LOAD_DEV(vkDestroyImageView);
    LOAD_DEV(vkCreateSampler);
    LOAD_DEV(vkDestroySampler);
    LOAD_DEV(vkCreateShaderModule);
    LOAD_DEV(vkDestroyShaderModule);
    LOAD_DEV(vkCreateDescriptorSetLayout);
    LOAD_DEV(vkDestroyDescriptorSetLayout);
    LOAD_DEV(vkCreatePipelineLayout);
    LOAD_DEV(vkDestroyPipelineLayout);
    LOAD_DEV(vkCreateDescriptorPool);
    LOAD_DEV(vkDestroyDescriptorPool);
    LOAD_DEV(vkAllocateDescriptorSets);
    LOAD_DEV(vkUpdateDescriptorSets);
    LOAD_DEV(vkResetDescriptorPool);
    LOAD_DEV(vkCreateRenderPass);
    LOAD_DEV(vkDestroyRenderPass);
    LOAD_DEV(vkCreateFramebuffer);
    LOAD_DEV(vkDestroyFramebuffer);
    LOAD_DEV(vkCreateGraphicsPipelines);
    LOAD_DEV(vkCreateComputePipelines);
    LOAD_DEV(vkDestroyPipeline);
    LOAD_DEV(vkCmdPipelineBarrier);
    LOAD_DEV(vkCmdCopyBufferToImage);
    LOAD_DEV(vkCmdCopyImageToBuffer);
    LOAD_DEV(vkCmdBeginRenderPass);
    LOAD_DEV(vkCmdEndRenderPass);
    LOAD_DEV(vkCmdBindPipeline);
    LOAD_DEV(vkCmdBindDescriptorSets);
    LOAD_DEV(vkCmdSetViewport);
    LOAD_DEV(vkCmdSetScissor);
    LOAD_DEV(vkCmdDraw);
    LOAD_DEV(vkCmdDispatch);

    dev->vkGetDeviceQueue(dev->device, dev->queue_family, 0, &dev->queue);

    {
        VkCommandPoolCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpci.queueFamilyIndex = dev->queue_family;
        if (dev->vkCreateCommandPool(dev->device, &cpci, nullptr, &dev->cmd_pool) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreateCommandPool failed");
            goto fail;
        }
    }

    {
        VkDescriptorSetLayoutBinding bindings[EDEN_VKM_MAX_BUFFERS + EDEN_VKM_MAX_TEXTURES]{};
        for (uint32_t i = 0; i < EDEN_VKM_MAX_BUFFERS; ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_ALL;
        }
        for (uint32_t i = 0; i < EDEN_VKM_MAX_TEXTURES; ++i) {
            bindings[EDEN_VKM_MAX_BUFFERS + i].binding = 16 + i;
            bindings[EDEN_VKM_MAX_BUFFERS + i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[EDEN_VKM_MAX_BUFFERS + i].descriptorCount = 1;
            bindings[EDEN_VKM_MAX_BUFFERS + i].stageFlags = VK_SHADER_STAGE_ALL;
        }
        VkDescriptorSetLayoutCreateInfo dslci{};
        dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dslci.bindingCount = EDEN_VKM_MAX_BUFFERS + EDEN_VKM_MAX_TEXTURES;
        dslci.pBindings = bindings;
        if (dev->vkCreateDescriptorSetLayout(dev->device, &dslci, nullptr, &dev->dset_layout) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreateDescriptorSetLayout failed");
            goto fail;
        }

        VkDescriptorSetLayout layouts[2] = {dev->dset_layout, dev->dset_layout};
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 2;
        plci.pSetLayouts = layouts;
        if (dev->vkCreatePipelineLayout(dev->device, &plci, nullptr, &dev->pipe_layout) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreatePipelineLayout failed");
            goto fail;
        }

        VkDescriptorPoolSize psizes[2]{};
        psizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        psizes[0].descriptorCount = 64 * EDEN_VKM_MAX_BUFFERS;
        psizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        psizes[1].descriptorCount = 64 * EDEN_VKM_MAX_TEXTURES;
        VkDescriptorPoolCreateInfo dpci{};
        dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dpci.maxSets = 64;
        dpci.poolSizeCount = 2;
        dpci.pPoolSizes = psizes;
        if (dev->vkCreateDescriptorPool(dev->device, &dpci, nullptr, &dev->dpool) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreateDescriptorPool failed");
            goto fail;
        }
    }

    dev->dummy_buf = eden_vkm_buffer_create(dev, 256, nullptr);
    dev->dummy_tex = eden_vkm_texture_create(dev, 1, 1, EDEN_VKM_FMT_RGBA8_UNORM, nullptr, 0);
    dev->dummy_samp = eden_vkm_sampler_create(dev, 1, 1, 1, 1);
    if (!dev->dummy_buf || !dev->dummy_tex || !dev->dummy_samp) {
        set_err(err_buf, err_cap, "failed to create dummy descriptors");
        goto fail;
    }
    {
        uint32_t white = 0xFFFFFFFFu;
        upload_texture_locked(dev, dev->dummy_tex, 0, 0, 1, 1, &white, 4);
    }

    return dev;

fail:
    eden_vkm_device_destroy(dev);
    return nullptr;
}

extern "C" void
eden_vkm_device_destroy(eden_vkm_device_t *dev) {
    if (!dev) return;
    if (dev->dummy_samp) eden_vkm_sampler_destroy(dev, dev->dummy_samp);
    if (dev->dummy_tex)  eden_vkm_texture_destroy(dev, dev->dummy_tex);
    if (dev->dummy_buf)  eden_vkm_buffer_destroy(dev, dev->dummy_buf);
    if (dev->device) {
        if (dev->dpool)       dev->vkDestroyDescriptorPool(dev->device, dev->dpool, nullptr);
        if (dev->pipe_layout) dev->vkDestroyPipelineLayout(dev->device, dev->pipe_layout, nullptr);
        if (dev->dset_layout) dev->vkDestroyDescriptorSetLayout(dev->device, dev->dset_layout, nullptr);
        if (dev->cmd_pool)    dev->vkDestroyCommandPool(dev->device, dev->cmd_pool, nullptr);
        dev->vkDestroyDevice(dev->device, nullptr);
    }
    if (dev->instance && dev->vkDestroyInstance)
        dev->vkDestroyInstance(dev->instance, nullptr);
    if (dev->icd_dl)
        dlclose(dev->icd_dl);
    delete dev;
}

extern "C" int
eden_vkm_device_get_info(eden_vkm_device_t *dev, eden_vkm_device_info_t *out) {
    if (!dev || !out) return -1;
    std::memset(out, 0, sizeof(*out));
    std::snprintf(out->device_name, sizeof(out->device_name), "%s", dev->phys_props.deviceName);
    std::snprintf(out->icd_path, sizeof(out->icd_path), "%s", dev->icd_path.c_str());
    out->api_version = dev->phys_props.apiVersion;
    out->driver_version = dev->phys_props.driverVersion;
    out->vendor_id = dev->phys_props.vendorID;
    out->device_id = dev->phys_props.deviceID;
    for (int i = 0; i < 3; ++i)
        out->max_workgroup_size[i] = dev->phys_props.limits.maxComputeWorkGroupSize[i];
    out->max_workgroup_invocations = dev->phys_props.limits.maxComputeWorkGroupInvocations;
    return 0;
}

extern "C" eden_vkm_buffer_t *
eden_vkm_buffer_create(eden_vkm_device_t *dev, size_t length, const void *initial_data) {
    if (!dev || length == 0) return nullptr;
    size_t alloc_len = (length < 16) ? 16 : length;
    eden_vkm_buffer_t *buf = new eden_vkm_buffer_t();
    buf->length = length;

    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = alloc_len;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (dev->vkCreateBuffer(dev->device, &bci, nullptr, &buf->buffer) != VK_SUCCESS) {
        delete buf;
        return nullptr;
    }

    VkMemoryRequirements req{};
    dev->vkGetBufferMemoryRequirements(dev->device, buf->buffer, &req);
    int mtype = find_memory_type(dev, req.memoryTypeBits,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mtype < 0) {
        dev->vkDestroyBuffer(dev->device, buf->buffer, nullptr);
        delete buf;
        return nullptr;
    }

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = (uint32_t)mtype;
    if (dev->vkAllocateMemory(dev->device, &mai, nullptr, &buf->memory) != VK_SUCCESS) {
        dev->vkDestroyBuffer(dev->device, buf->buffer, nullptr);
        delete buf;
        return nullptr;
    }

    dev->vkBindBufferMemory(dev->device, buf->buffer, buf->memory, 0);
    if (dev->vkMapMemory(dev->device, buf->memory, 0, VK_WHOLE_SIZE, 0, &buf->mapped) != VK_SUCCESS) {
        dev->vkFreeMemory(dev->device, buf->memory, nullptr);
        dev->vkDestroyBuffer(dev->device, buf->buffer, nullptr);
        delete buf;
        return nullptr;
    }

    if (initial_data)
        std::memcpy(buf->mapped, initial_data, length);
    else
        std::memset(buf->mapped, 0, length);

    return buf;
}

extern "C" void
eden_vkm_buffer_destroy(eden_vkm_device_t *dev, eden_vkm_buffer_t *buf) {
    if (!dev || !buf) return;
    if (buf->mapped) dev->vkUnmapMemory(dev->device, buf->memory);
    if (buf->buffer) dev->vkDestroyBuffer(dev->device, buf->buffer, nullptr);
    if (buf->memory) dev->vkFreeMemory(dev->device, buf->memory, nullptr);
    delete buf;
}

extern "C" void *
eden_vkm_buffer_contents(eden_vkm_buffer_t *buf) {
    return buf ? buf->mapped : nullptr;
}

extern "C" size_t
eden_vkm_buffer_length(eden_vkm_buffer_t *buf) {
    return buf ? buf->length : 0;
}

extern "C" eden_vkm_texture_t *
eden_vkm_texture_create(eden_vkm_device_t *dev, uint32_t width, uint32_t height,
                        eden_vkm_format_t fmt, void *external_ptr, size_t external_stride) {
    if (!dev || width == 0 || height == 0) return nullptr;
    eden_vkm_texture_t *tex = new eden_vkm_texture_t();
    tex->width = width;
    tex->height = height;
    tex->format = fmt;
    tex->external_ptr = external_ptr;
    tex->external_stride = external_stride ? external_stride : (size_t)width * format_bpp(fmt);

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = (VkFormat)fmt;
    ici.extent = {width, height, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (dev->vkCreateImage(dev->device, &ici, nullptr, &tex->image) != VK_SUCCESS) {
        delete tex;
        return nullptr;
    }

    VkMemoryRequirements req{};
    dev->vkGetImageMemoryRequirements(dev->device, tex->image, &req);
    int mtype = find_memory_type(dev, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mtype < 0)
        mtype = find_memory_type(dev, req.memoryTypeBits, 0);
    if (mtype < 0) {
        dev->vkDestroyImage(dev->device, tex->image, nullptr);
        delete tex;
        return nullptr;
    }

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = (uint32_t)mtype;
    if (dev->vkAllocateMemory(dev->device, &mai, nullptr, &tex->memory) != VK_SUCCESS) {
        dev->vkDestroyImage(dev->device, tex->image, nullptr);
        delete tex;
        return nullptr;
    }
    dev->vkBindImageMemory(dev->device, tex->image, tex->memory, 0);

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = tex->image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = (VkFormat)fmt;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.baseMipLevel = 0;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount = 1;
    if (dev->vkCreateImageView(dev->device, &ivci, nullptr, &tex->view) != VK_SUCCESS) {
        dev->vkFreeMemory(dev->device, tex->memory, nullptr);
        dev->vkDestroyImage(dev->device, tex->image, nullptr);
        delete tex;
        return nullptr;
    }

    return tex;
}

extern "C" void
eden_vkm_texture_destroy(eden_vkm_device_t *dev, eden_vkm_texture_t *tex) {
    if (!dev || !tex) return;
    if (tex->view)   dev->vkDestroyImageView(dev->device, tex->view, nullptr);
    if (tex->image)  dev->vkDestroyImage(dev->device, tex->image, nullptr);
    if (tex->memory) dev->vkFreeMemory(dev->device, tex->memory, nullptr);
    delete tex;
}

extern "C" int
eden_vkm_texture_upload(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                        uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        const void *src, size_t bytes_per_row) {
    if (!dev || !tex || !src) return -1;
    std::lock_guard<std::mutex> lk(dev->mutex);
    // Also mirror into external backing if present
    if (tex->external_ptr) {
        uint32_t bpp = format_bpp(tex->format);
        size_t copy_bytes = (size_t)w * bpp;
        size_t s_stride = bytes_per_row ? bytes_per_row : copy_bytes;
        const uint8_t *sp = (const uint8_t *)src;
        uint8_t *dp = (uint8_t *)tex->external_ptr;
        for (uint32_t row = 0; row < h; ++row) {
            std::memcpy(dp + (size_t)(y + row) * tex->external_stride + (size_t)x * bpp,
                        sp + (size_t)row * s_stride, copy_bytes);
        }
    }
    return upload_texture_locked(dev, tex, x, y, w, h, src, bytes_per_row) ? 0 : -1;
}

extern "C" int
eden_vkm_texture_readback(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                          uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          void *dst, size_t bytes_per_row) {
    if (!dev || !tex || !dst) return -1;
    std::lock_guard<std::mutex> lk(dev->mutex);
    return readback_texture_locked(dev, tex, x, y, w, h, dst, bytes_per_row) ? 0 : -1;
}

extern "C" eden_vkm_sampler_t *
eden_vkm_sampler_create(eden_vkm_device_t *dev, int linear_min, int linear_mag,
                        int clamp_s, int clamp_t) {
    if (!dev) return nullptr;
    eden_vkm_sampler_t *s = new eden_vkm_sampler_t();
    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.minFilter = linear_min ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    sci.magFilter = linear_mag ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = clamp_s ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeV = clamp_t ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxLod = 1.0f;
    if (dev->vkCreateSampler(dev->device, &sci, nullptr, &s->sampler) != VK_SUCCESS) {
        delete s;
        return nullptr;
    }
    return s;
}

extern "C" void
eden_vkm_sampler_destroy(eden_vkm_device_t *dev, eden_vkm_sampler_t *samp) {
    if (!dev || !samp) return;
    if (samp->sampler) dev->vkDestroySampler(dev->device, samp->sampler, nullptr);
    delete samp;
}

extern "C" eden_vkm_render_pipe_t *
eden_vkm_render_pipeline_create(eden_vkm_device_t *dev,
                                const uint32_t *vs_words, size_t vs_count,
                                const uint32_t *fs_words, size_t fs_count,
                                eden_vkm_format_t color_fmt, int blend_enable,
                                char *err_buf, size_t err_cap) {
    if (!dev || !vs_words || vs_count == 0 || !fs_words || fs_count == 0) {
        set_err(err_buf, err_cap, "invalid shader SPIR-V for render pipeline");
        return nullptr;
    }
    std::lock_guard<std::mutex> lk(dev->mutex);
    eden_vkm_render_pipe_t *pipe = new eden_vkm_render_pipe_t();
    pipe->color_fmt = color_fmt;
    pipe->blend_enable = blend_enable;

    VkShaderModuleCreateInfo vsci{};
    vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vsci.codeSize = vs_count * sizeof(uint32_t);
    vsci.pCode = vs_words;
    if (dev->vkCreateShaderModule(dev->device, &vsci, nullptr, &pipe->vs_mod) != VK_SUCCESS) {
        set_err(err_buf, err_cap, "vkCreateShaderModule(VS) failed");
        eden_vkm_render_pipeline_destroy(dev, pipe);
        return nullptr;
    }

    VkShaderModuleCreateInfo fsci{};
    fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    fsci.codeSize = fs_count * sizeof(uint32_t);
    fsci.pCode = fs_words;
    if (dev->vkCreateShaderModule(dev->device, &fsci, nullptr, &pipe->fs_mod) != VK_SUCCESS) {
        set_err(err_buf, err_cap, "vkCreateShaderModule(FS) failed");
        eden_vkm_render_pipeline_destroy(dev, pipe);
        return nullptr;
    }

    pipe->compat_rp = create_render_pass(dev, color_fmt, EDEN_VKM_LOAD_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED);
    if (!pipe->compat_rp) {
        set_err(err_buf, err_cap, "vkCreateRenderPass(compat) failed");
        eden_vkm_render_pipeline_destroy(dev, pipe);
        return nullptr;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = pipe->vs_mod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = pipe->fs_mod;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (blend_enable) {
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
    }

    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;

    VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;

    VkGraphicsPipelineCreateInfo gpci{};
    gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpci.stageCount = 2;
    gpci.pStages = stages;
    gpci.pVertexInputState = &vi;
    gpci.pInputAssemblyState = &ia;
    gpci.pViewportState = &vp;
    gpci.pRasterizationState = &rs;
    gpci.pMultisampleState = &ms;
    gpci.pColorBlendState = &cb;
    gpci.pDynamicState = &dyn;
    gpci.layout = dev->pipe_layout;
    gpci.renderPass = pipe->compat_rp;
    gpci.subpass = 0;

    if (dev->vkCreateGraphicsPipelines(dev->device, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipe->pipeline) != VK_SUCCESS) {
        set_err(err_buf, err_cap, "vkCreateGraphicsPipelines failed");
        eden_vkm_render_pipeline_destroy(dev, pipe);
        return nullptr;
    }

    return pipe;
}

extern "C" void
eden_vkm_render_pipeline_destroy(eden_vkm_device_t *dev, eden_vkm_render_pipe_t *pipe) {
    if (!dev || !pipe) return;
    if (pipe->pipeline)  dev->vkDestroyPipeline(dev->device, pipe->pipeline, nullptr);
    if (pipe->compat_rp) dev->vkDestroyRenderPass(dev->device, pipe->compat_rp, nullptr);
    if (pipe->fs_mod)    dev->vkDestroyShaderModule(dev->device, pipe->fs_mod, nullptr);
    if (pipe->vs_mod)    dev->vkDestroyShaderModule(dev->device, pipe->vs_mod, nullptr);
    delete pipe;
}

extern "C" eden_vkm_compute_pipe_t *
eden_vkm_compute_pipeline_create(eden_vkm_device_t *dev,
                                 const uint32_t *cs_words, size_t cs_count,
                                 char *err_buf, size_t err_cap) {
    if (!dev || !cs_words || cs_count == 0) {
        set_err(err_buf, err_cap, "invalid compute SPIR-V");
        return nullptr;
    }
    std::lock_guard<std::mutex> lk(dev->mutex);
    eden_vkm_compute_pipe_t *pipe = new eden_vkm_compute_pipe_t();

    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = cs_count * sizeof(uint32_t);
    smci.pCode = cs_words;
    if (dev->vkCreateShaderModule(dev->device, &smci, nullptr, &pipe->cs_mod) != VK_SUCCESS) {
        set_err(err_buf, err_cap, "vkCreateShaderModule(CS) failed");
        delete pipe;
        return nullptr;
    }
    return pipe;
}

extern "C" void
eden_vkm_compute_pipeline_destroy(eden_vkm_device_t *dev, eden_vkm_compute_pipe_t *pipe) {
    if (!dev || !pipe) return;
    if (pipe->cached_pipe) dev->vkDestroyPipeline(dev->device, pipe->cached_pipe, nullptr);
    if (pipe->cs_mod)      dev->vkDestroyShaderModule(dev->device, pipe->cs_mod, nullptr);
    delete pipe;
}

extern "C" int
eden_vkm_execute_render(eden_vkm_device_t *dev, const eden_vkm_render_pass_t *pass,
                        char *err_buf, size_t err_cap) {
    if (!dev || !pass || !pass->color_target) {
        set_err(err_buf, err_cap, "invalid render pass");
        return -1;
    }
    std::lock_guard<std::mutex> lk(dev->mutex);
    eden_vkm_texture_t *target = pass->color_target;

    // Ensure sampled textures are uploaded/transitioned to SHADER_READ_ONLY_OPTIMAL
    for (uint32_t d = 0; d < pass->draw_count; ++d) {
        for (uint32_t t = 0; t < EDEN_VKM_MAX_TEXTURES; ++t) {
            eden_vkm_texture_t *tex = pass->draws[d].fragment_textures[t].texture;
            if (!tex) continue;
            if (tex->external_ptr) {
                upload_texture_locked(dev, tex, 0, 0, tex->width, tex->height,
                                      tex->external_ptr, tex->external_stride);
            } else if (tex->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
                VkCommandBuffer c = begin_one_shot(dev);
                if (c) {
                    cmd_transition_image(dev, c, tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    end_and_submit(dev, c);
                }
            }
        }
    }

    // If LOAD action, ensure color target is in COLOR_ATTACHMENT_OPTIMAL
    if (pass->load_action == EDEN_VKM_LOAD_LOAD) {
        if (target->external_ptr && target->layout == VK_IMAGE_LAYOUT_UNDEFINED) {
            upload_texture_locked(dev, target, 0, 0, target->width, target->height,
                                  target->external_ptr, target->external_stride);
        }
        if (target->layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
            VkCommandBuffer c = begin_one_shot(dev);
            if (c) {
                cmd_transition_image(dev, c, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                end_and_submit(dev, c);
            }
        }
    }

    VkRenderPass rp = create_render_pass(dev, target->format, pass->load_action, target->layout);
    if (!rp) {
        set_err(err_buf, err_cap, "create_render_pass failed");
        return -1;
    }

    VkFramebufferCreateInfo fbci{};
    fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbci.renderPass = rp;
    fbci.attachmentCount = 1;
    fbci.pAttachments = &target->view;
    fbci.width = target->width;
    fbci.height = target->height;
    fbci.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    if (dev->vkCreateFramebuffer(dev->device, &fbci, nullptr, &fb) != VK_SUCCESS) {
        dev->vkDestroyRenderPass(dev->device, rp, nullptr);
        set_err(err_buf, err_cap, "vkCreateFramebuffer failed");
        return -1;
    }

    dev->vkResetDescriptorPool(dev->device, dev->dpool, 0);

    VkCommandBuffer cmd = begin_one_shot(dev);
    if (!cmd) {
        dev->vkDestroyFramebuffer(dev->device, fb, nullptr);
        dev->vkDestroyRenderPass(dev->device, rp, nullptr);
        set_err(err_buf, err_cap, "begin_one_shot failed");
        return -1;
    }

    VkClearValue clear_val{};
    clear_val.color.float32[0] = pass->clear_color[0];
    clear_val.color.float32[1] = pass->clear_color[1];
    clear_val.color.float32[2] = pass->clear_color[2];
    clear_val.color.float32[3] = pass->clear_color[3];

    VkRenderPassBeginInfo rpbi{};
    rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = rp;
    rpbi.framebuffer = fb;
    rpbi.renderArea.offset = {0, 0};
    rpbi.renderArea.extent = {target->width, target->height};
    rpbi.clearValueCount = 1;
    rpbi.pClearValues = &clear_val;

    dev->vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

    for (uint32_t d = 0; d < pass->draw_count; ++d) {
        const eden_vkm_draw_call_t &dc = pass->draws[d];
        if (!dc.pipeline || !dc.pipeline->pipeline || dc.vertex_count == 0) continue;

        VkDescriptorSetLayout layouts[2] = {dev->dset_layout, dev->dset_layout};
        VkDescriptorSetAllocateInfo dsai{};
        dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = dev->dpool;
        dsai.descriptorSetCount = 2;
        dsai.pSetLayouts = layouts;
        VkDescriptorSet dsets[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
        if (dev->vkAllocateDescriptorSets(dev->device, &dsai, dsets) != VK_SUCCESS)
            break;

        write_descriptor_set_locked(dev, dsets[0], dc.vertex_buffers, nullptr);
        write_descriptor_set_locked(dev, dsets[1], dc.fragment_buffers, dc.fragment_textures);

        dev->vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dc.pipeline->pipeline);
        dev->vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                     dev->pipe_layout, 0, 2, dsets, 0, nullptr);

        VkViewport vp{};
        if (dc.has_viewport) {
            vp.x = dc.vp_x;
            vp.y = dc.vp_y;
            vp.width = dc.vp_w;
            vp.height = dc.vp_h;
            vp.minDepth = dc.vp_znear;
            vp.maxDepth = dc.vp_zfar;
        } else {
            vp.x = 0.0f;
            vp.y = 0.0f;
            vp.width = (float)target->width;
            vp.height = (float)target->height;
            vp.minDepth = 0.0f;
            vp.maxDepth = 1.0f;
        }
        dev->vkCmdSetViewport(cmd, 0, 1, &vp);

        VkRect2D sc{};
        sc.offset = {0, 0};
        sc.extent = {target->width, target->height};
        dev->vkCmdSetScissor(cmd, 0, 1, &sc);

        uint32_t inst = dc.instance_count ? dc.instance_count : 1;
        dev->vkCmdDraw(cmd, dc.vertex_count, inst, dc.vertex_start, 0);
    }

    dev->vkCmdEndRenderPass(cmd);
    target->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    bool ok = end_and_submit(dev, cmd);
    dev->vkDestroyFramebuffer(dev->device, fb, nullptr);
    dev->vkDestroyRenderPass(dev->device, rp, nullptr);

    if (!ok) {
        set_err(err_buf, err_cap, "vkQueueSubmit(render) failed");
        return -1;
    }

    // Read back rendered pixels directly into external IOSurface backing memory
    if (pass->store_result && target->external_ptr) {
        if (!readback_texture_locked(dev, target, 0, 0, target->width, target->height,
                                     target->external_ptr, target->external_stride)) {
            set_err(err_buf, err_cap, "render target readback to IOSurface failed");
            return -1;
        }
    }
    return 0;
}

extern "C" int
eden_vkm_execute_compute(eden_vkm_device_t *dev, const eden_vkm_compute_dispatch_t *dispatch,
                         char *err_buf, size_t err_cap) {
    if (!dev || !dispatch || !dispatch->pipeline || !dispatch->pipeline->cs_mod) {
        set_err(err_buf, err_cap, "invalid compute dispatch");
        return -1;
    }
    std::lock_guard<std::mutex> lk(dev->mutex);
    eden_vkm_compute_pipe_t *pipe = dispatch->pipeline;

    uint32_t tgx = dispatch->threads_per_group_x ? dispatch->threads_per_group_x : 1;
    uint32_t tgy = dispatch->threads_per_group_y ? dispatch->threads_per_group_y : 1;
    uint32_t tgz = dispatch->threads_per_group_z ? dispatch->threads_per_group_z : 1;

    if (!pipe->cached_pipe ||
        pipe->cached_tg[0] != tgx || pipe->cached_tg[1] != tgy || pipe->cached_tg[2] != tgz) {
        if (pipe->cached_pipe) {
            dev->vkDestroyPipeline(dev->device, pipe->cached_pipe, nullptr);
            pipe->cached_pipe = VK_NULL_HANDLE;
        }
        uint32_t spec_data[3] = {tgx, tgy, tgz};
        VkSpecializationMapEntry entries[3]{};
        for (uint32_t i = 0; i < 3; ++i) {
            entries[i].constantID = i;
            entries[i].offset = i * sizeof(uint32_t);
            entries[i].size = sizeof(uint32_t);
        }
        VkSpecializationInfo sinfo{};
        sinfo.mapEntryCount = 3;
        sinfo.pMapEntries = entries;
        sinfo.dataSize = sizeof(spec_data);
        sinfo.pData = spec_data;

        VkComputePipelineCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpci.stage.module = pipe->cs_mod;
        cpci.stage.pName = "main";
        cpci.stage.pSpecializationInfo = &sinfo;
        cpci.layout = dev->pipe_layout;

        if (dev->vkCreateComputePipelines(dev->device, VK_NULL_HANDLE, 1, &cpci, nullptr, &pipe->cached_pipe) != VK_SUCCESS) {
            set_err(err_buf, err_cap, "vkCreateComputePipelines failed");
            return -1;
        }
        pipe->cached_tg[0] = tgx;
        pipe->cached_tg[1] = tgy;
        pipe->cached_tg[2] = tgz;
    }

    dev->vkResetDescriptorPool(dev->device, dev->dpool, 0);
    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = dev->dpool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &dev->dset_layout;
    VkDescriptorSet dset = VK_NULL_HANDLE;
    if (dev->vkAllocateDescriptorSets(dev->device, &dsai, &dset) != VK_SUCCESS) {
        set_err(err_buf, err_cap, "vkAllocateDescriptorSets(compute) failed");
        return -1;
    }
    write_descriptor_set_locked(dev, dset, dispatch->buffers, dispatch->textures);

    VkCommandBuffer cmd = begin_one_shot(dev);
    if (!cmd) {
        set_err(err_buf, err_cap, "begin_one_shot(compute) failed");
        return -1;
    }
    dev->vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe->cached_pipe);
    dev->vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                 dev->pipe_layout, 0, 1, &dset, 0, nullptr);
    dev->vkCmdDispatch(cmd,
                       dispatch->group_count_x ? dispatch->group_count_x : 1,
                       dispatch->group_count_y ? dispatch->group_count_y : 1,
                       dispatch->group_count_z ? dispatch->group_count_z : 1);

    if (!end_and_submit(dev, cmd)) {
        set_err(err_buf, err_cap, "vkQueueSubmit(compute) failed");
        return -1;
    }
    return 0;
}
