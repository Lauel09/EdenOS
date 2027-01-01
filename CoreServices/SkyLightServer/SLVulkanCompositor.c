/* SPDX-License-Identifier: MPL-2.0
 * SLVulkanCompositor.c -- Direct Vulkan 1.3 GPU compositor for SkyLightServer.
 *
 * Implements:
 *   Pass 0: Dirty-rect damage culling & scissoring (up to 8 rects)
 *   Pass 1: Pre-baked resident wallpaper VkImage + opaque windows
 *   Pass 2: Opt-in radius-derived separable backdrop blur (OFF by default: 0 bytes)
 *   Pass 3: Analytical SDF rounded corners, two-layer drop shadow, 1px hairline
 *           & 1px inner specular rim in premultiplied SrcOver
 *   Pass 4: Zero-copy SET_SCANOUT_BLOB + fence wait (when VirtIO blob active)
 *           or scissored linear readback to comp_surface / /dev/fb
 */
#include "SLVulkanCompositor.h"
#include "SLVulkanShaders.h"
#include "SLBackdropBlur.h"
#include "SLChromeRender.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vulkan/vulkan.h>

#include "VulkanLoader/eden_vk_loader.h"
#include "VulkanLoader/eden_vk_iosurface.h"

#define kVirtIOGPUSelectorFlush 2u
#define kVirtIOGPUSelectorGetFeatures 10u
#define kVirtIOGPUSelectorCreateBlob 12u
#define kVirtIOGPUSelectorDestroyRes 13u
#define kVirtIOGPUSelectorWaitFence 19u
#define kVirtIOGPUSelectorSetScanoutBlob 20u

#define VIRTIO_GPU_F_RESOURCE_BLOB (1u << 3)
#define SL_VK_SURFACE_CACHE_MAX 64
#define SL_VK_TB_CACHE_MAX 32
#define SL_VK_SHADOW_CACHE_MAX 16
#define SL_VK_MAX_DESC_SETS 192
#define SL_VK_FRAME_SLOTS 2
#define SL_VK_MAX_DIRTY_RECTS 8

typedef struct sl_vk_quad_pc {
    float rect[4];   /* x, y, w, h */
    float fb_uv[4];  /* fb_w, fb_h, uv_scale_x, uv_scale_y */
    float uv_off[4]; /* uv_off_x, uv_off_y, corner_radius, alpha */
    float color[4];  /* r, g, b, a */
    float extra[4];  /* mode, param0, param1, param2 */
    float rim[4];    /* outer density, inner density, outer width, inner width */
    float colors[4]; /* packed outer RGB, packed inner RGB, rim flags, 0 */
} sl_vk_quad_pc_t;

typedef struct sl_vk_rt {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkFramebuffer fb;
    uint32_t w;
    uint32_t h;
    size_t alloc_bytes;
} sl_vk_rt_t;

typedef struct sl_vk_surf_slot {
    int used;
    uint32_t iosurface_id;
    uint64_t last_frame;
    EdenVkIOSurfaceImage vk_img;
    VkImageView view;
    VkDescriptorSet desc_set;
} sl_vk_surf_slot_t;

typedef struct sl_vk_tb_slot {
    int used;
    uint32_t wid;
    uint32_t w;
    uint32_t h;
    uint64_t state_hash;
    uint64_t last_frame;
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkDescriptorSet desc_set;
    void *mapped;
    size_t row_pitch;
    size_t offset;
} sl_vk_tb_slot_t;

typedef struct sl_vk_shadow_slot {
    int used;
    uint32_t wid;
    uint32_t w;
    uint32_t h;
    uint64_t state_hash;
    uint64_t last_frame;
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkDescriptorSet desc_set;
} sl_vk_shadow_slot_t;

static struct {
    int initialized;
    int active;
    char backend_name[32];
    char scanout_mode[32];
    io_connect_t gpu_conn;
    int has_scanout_blob;

    VkInstance instance;
    VkPhysicalDevice phys_dev;
    VkDevice device;
    uint32_t queue_family;
    VkQueue queue;
    VkCommandPool cmd_pool;
    VkCommandBuffer cmd_bufs[SL_VK_FRAME_SLOTS];
    VkFence fences[SL_VK_FRAME_SLOTS];
    int fence_submitted[SL_VK_FRAME_SLOTS];
    uint32_t frame_slot;
    VkCommandBuffer upload_cmd_buf;
    VkFence upload_fence;
    VkSampler sampler;

    VkDescriptorSetLayout desc_layout;
    VkDescriptorPool desc_pool;
    VkPipelineLayout pipe_layout;
    VkRenderPass rp_load;
    VkRenderPass rp_clear;

    VkPipeline pipe_blit_sdf;
    VkPipeline pipe_blur_down;
    VkPipeline pipe_blur_box;
    VkPipeline pipe_blur_up;

    /* Main render target (full resolution) + linear readback staging buffer */
    sl_vk_rt_t main_rt;
    VkBuffer readback_buf;
    VkDeviceMemory readback_mem;
    void *readback_ptr;
    size_t readback_size;

    /* Resident wallpaper texture (zero per-frame CPU memcpy) */
    VkImage wp_image;
    VkDeviceMemory wp_mem;
    VkImageView wp_view;
    VkDescriptorSet wp_desc;
    uint32_t wp_w;
    uint32_t wp_h;
    uint64_t wp_hash;
    int wp_uploaded;

    /* 1x1 white dummy texture for non-textured SDF/shadow draws */
    VkImage dummy_image;
    VkDeviceMemory dummy_mem;
    VkImageView dummy_view;
    VkDescriptorSet dummy_desc;

    /* Opt-in radius-derived separable blur targets (lazily allocated ONLY when Blur ON) */
    sl_vk_rt_t blur_quarter;
    sl_vk_rt_t blur_quarter_tmp;
    VkDescriptorSet main_desc;
    VkDescriptorSet blur_quarter_desc;
    VkDescriptorSet blur_quarter_tmp_desc;
    int blur_targets_ready;

    /* Generation/LRU IOSurface texture cache */
    sl_vk_surf_slot_t surf_cache[SL_VK_SURFACE_CACHE_MAX];
    /* Cached per-window titlebar textures for exact back-to-front Z-order */
    sl_vk_tb_slot_t tb_cache[SL_VK_TB_CACHE_MAX];
    /* Cached alpha-shape shadow layers (content-shaped transparent windows) */
    sl_vk_shadow_slot_t shadow_cache[SL_VK_SHADOW_CACHE_MAX];
    sl_vk_titlebar_render_fn tb_render_fn;
    uint64_t frame_gen;

    sl_vk_comp_stats_t stats;
} g_vk = {
    .backend_name = "cpu",
    .scanout_mode = "2d-fb",
};

static void wait_all_frame_fences(void) {
    if (g_vk.device == VK_NULL_HANDLE)
        return;
    for (uint32_t i = 0; i < SL_VK_FRAME_SLOTS; i++) {
        if (g_vk.fences[i] != VK_NULL_HANDLE && g_vk.fence_submitted[i]) {
            (void)vkWaitForFences(g_vk.device, 1, &g_vk.fences[i], VK_TRUE, UINT64_MAX);
            g_vk.fence_submitted[i] = 0;
        }
    }
}

static uint32_t find_mem_type(uint32_t type_bits, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(g_vk.phys_dev, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if (type_bits & (1u << i))
            return i;
    }
    return UINT32_MAX;
}

static VkDescriptorSet alloc_and_bind_image_desc(VkImageView view) {
    VkDescriptorSetAllocateInfo ai = {0};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = g_vk.desc_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &g_vk.desc_layout;

    VkDescriptorSet ds = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(g_vk.device, &ai, &ds) != VK_SUCCESS)
        return VK_NULL_HANDLE;

    VkDescriptorImageInfo ii = {0};
    ii.sampler = g_vk.sampler;
    ii.imageView = view;
    ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet wr = {0};
    wr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wr.dstSet = ds;
    wr.dstBinding = 0;
    wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wr.pImageInfo = &ii;
    vkUpdateDescriptorSets(g_vk.device, 1, &wr, 0, NULL);
    return ds;
}

static void update_image_desc(VkDescriptorSet ds, VkImageView view) {
    if (ds == VK_NULL_HANDLE || view == VK_NULL_HANDLE)
        return;
    VkDescriptorImageInfo ii = {0};
    ii.sampler = g_vk.sampler;
    ii.imageView = view;
    ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet wr = {0};
    wr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    wr.dstSet = ds;
    wr.dstBinding = 0;
    wr.descriptorCount = 1;
    wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wr.pImageInfo = &ii;
    vkUpdateDescriptorSets(g_vk.device, 1, &wr, 0, NULL);
}

static void cmd_image_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l,
                              VkImageLayout new_l, VkAccessFlags src_a, VkAccessFlags dst_a,
                              VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s) {
    VkImageMemoryBarrier b = {0};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = old_l;
    b.newLayout = new_l;
    b.srcAccessMask = src_a;
    b.dstAccessMask = dst_a;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, NULL, 0, NULL, 1, &b);
}

static void destroy_rt(sl_vk_rt_t *rt) {
    if (g_vk.device == VK_NULL_HANDLE)
        return;
    if (rt->fb != VK_NULL_HANDLE)
        vkDestroyFramebuffer(g_vk.device, rt->fb, NULL);
    if (rt->view != VK_NULL_HANDLE)
        vkDestroyImageView(g_vk.device, rt->view, NULL);
    if (rt->image != VK_NULL_HANDLE)
        vkDestroyImage(g_vk.device, rt->image, NULL);
    if (rt->memory != VK_NULL_HANDLE)
        vkFreeMemory(g_vk.device, rt->memory, NULL);
    memset(rt, 0, sizeof(*rt));
}

static int create_rt(sl_vk_rt_t *rt, uint32_t w, uint32_t h, VkImageUsageFlags extra_usage) {
    destroy_rt(rt);
    if (w == 0 || h == 0)
        return 0;

    VkImageCreateInfo ici = {0};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_B8G8R8A8_UNORM;
    ici.extent.width = w;
    ici.extent.height = h;
    ici.extent.depth = 1;
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extra_usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(g_vk.device, &ici, NULL, &rt->image) != VK_SUCCESS)
        return 0;

    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g_vk.device, rt->image, &mr);
    uint32_t mt = find_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) {
        destroy_rt(rt);
        return 0;
    }

    VkMemoryAllocateInfo mai = {0};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(g_vk.device, &mai, NULL, &rt->memory) != VK_SUCCESS) {
        destroy_rt(rt);
        return 0;
    }
    if (vkBindImageMemory(g_vk.device, rt->image, rt->memory, 0) != VK_SUCCESS) {
        destroy_rt(rt);
        return 0;
    }

    VkImageViewCreateInfo vci = {0};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = rt->image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_B8G8R8A8_UNORM;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    if (vkCreateImageView(g_vk.device, &vci, NULL, &rt->view) != VK_SUCCESS) {
        destroy_rt(rt);
        return 0;
    }

    VkFramebufferCreateInfo fci = {0};
    fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fci.renderPass = g_vk.rp_load;
    fci.attachmentCount = 1;
    fci.pAttachments = &rt->view;
    fci.width = w;
    fci.height = h;
    fci.layers = 1;
    if (vkCreateFramebuffer(g_vk.device, &fci, NULL, &rt->fb) != VK_SUCCESS) {
        destroy_rt(rt);
        return 0;
    }

    rt->w = w;
    rt->h = h;
    rt->alloc_bytes = (size_t)mr.size;
    return 1;
}

static void destroy_blur_targets(void) {
    destroy_rt(&g_vk.blur_quarter);
    destroy_rt(&g_vk.blur_quarter_tmp);
    g_vk.blur_targets_ready = 0;
    g_vk.stats.blur_buffer_bytes = 0;
}

static int ensure_blur_targets(void) {
    uint32_t qw = (g_vk.main_rt.w + 3u) / 4u;
    uint32_t qh = (g_vk.main_rt.h + 3u) / 4u;
    if (qw == 0)
        qw = 1;
    if (qh == 0)
        qh = 1;

    if (g_vk.blur_targets_ready && g_vk.blur_quarter.w == qw && g_vk.blur_quarter.h == qh &&
        g_vk.blur_quarter_tmp.w == qw && g_vk.blur_quarter_tmp.h == qh) {
        return 1;
    }

    destroy_blur_targets();
    if (!create_rt(&g_vk.blur_quarter, qw, qh, 0) ||
        !create_rt(&g_vk.blur_quarter_tmp, qw, qh, 0)) {
        destroy_blur_targets();
        return 0;
    }

    if (g_vk.blur_quarter_desc == VK_NULL_HANDLE)
        g_vk.blur_quarter_desc = alloc_and_bind_image_desc(g_vk.blur_quarter.view);
    else
        update_image_desc(g_vk.blur_quarter_desc, g_vk.blur_quarter.view);

    if (g_vk.blur_quarter_tmp_desc == VK_NULL_HANDLE)
        g_vk.blur_quarter_tmp_desc = alloc_and_bind_image_desc(g_vk.blur_quarter_tmp.view);
    else
        update_image_desc(g_vk.blur_quarter_tmp_desc, g_vk.blur_quarter_tmp.view);

    g_vk.blur_targets_ready = 1;
    g_vk.stats.blur_buffer_bytes =
        g_vk.blur_quarter.alloc_bytes + g_vk.blur_quarter_tmp.alloc_bytes;
    return 1;
}

static int create_pipeline(const uint32_t *frag_spv, size_t frag_sz, int enable_blend,
                           VkPipeline *out_pipe) {
    VkShaderModuleCreateInfo vsci = {0};
    vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vsci.codeSize = kSLVkShaderQuadVertSize;
    vsci.pCode = kSLVkShaderQuadVert;
    VkShaderModule vs = VK_NULL_HANDLE;
    if (vkCreateShaderModule(g_vk.device, &vsci, NULL, &vs) != VK_SUCCESS)
        return 0;

    VkShaderModuleCreateInfo fsci = {0};
    fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    fsci.codeSize = frag_sz;
    fsci.pCode = frag_spv;
    VkShaderModule fs = VK_NULL_HANDLE;
    if (vkCreateShaderModule(g_vk.device, &fsci, NULL, &fs) != VK_SUCCESS) {
        vkDestroyShaderModule(g_vk.device, vs, NULL);
        return 0;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {0};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi = {0};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo ia = {0};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp = {0};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs = {0};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = {0};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState cba = {0};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (enable_blend) {
        cba.blendEnable = VK_TRUE;
        /* Premultiplied SrcOver */
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
    }

    VkPipelineColorBlendStateCreateInfo cb = {0};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;

    VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn = {0};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;

    VkGraphicsPipelineCreateInfo pci = {0};
    pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pci.stageCount = 2;
    pci.pStages = stages;
    pci.pVertexInputState = &vi;
    pci.pInputAssemblyState = &ia;
    pci.pViewportState = &vp;
    pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms;
    pci.pColorBlendState = &cb;
    pci.pDynamicState = &dyn;
    pci.layout = g_vk.pipe_layout;
    pci.renderPass = g_vk.rp_load;
    pci.subpass = 0;

    VkResult r = vkCreateGraphicsPipelines(g_vk.device, VK_NULL_HANDLE, 1, &pci, NULL, out_pipe);
    vkDestroyShaderModule(g_vk.device, fs, NULL);
    vkDestroyShaderModule(g_vk.device, vs, NULL);
    return (r == VK_SUCCESS);
}

static int create_host_texture(uint32_t w, uint32_t h, const uint32_t *bgra, VkImage *out_img,
                               VkDeviceMemory *out_mem, VkImageView *out_view) {
    VkImageCreateInfo ici = {0};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_B8G8R8A8_UNORM;
    ici.extent.width = w;
    ici.extent.height = h;
    ici.extent.depth = 1;
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_LINEAR;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED;

    if (vkCreateImage(g_vk.device, &ici, NULL, out_img) != VK_SUCCESS)
        return 0;

    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g_vk.device, *out_img, &mr);
    uint32_t mt = find_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX)
        return 0;

    VkMemoryAllocateInfo mai = {0};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(g_vk.device, &mai, NULL, out_mem) != VK_SUCCESS)
        return 0;
    if (vkBindImageMemory(g_vk.device, *out_img, *out_mem, 0) != VK_SUCCESS)
        return 0;

    VkImageSubresource sub = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0};
    VkSubresourceLayout lay;
    vkGetImageSubresourceLayout(g_vk.device, *out_img, &sub, &lay);

    void *ptr = NULL;
    if (vkMapMemory(g_vk.device, *out_mem, 0, mr.size, 0, &ptr) == VK_SUCCESS && ptr != NULL) {
        uint8_t *dst = (uint8_t *)ptr + lay.offset;
        for (uint32_t y = 0; y < h; y++) {
            memcpy(dst + (size_t)y * (size_t)lay.rowPitch, bgra + (size_t)y * (size_t)w,
                   (size_t)w * 4u);
        }
        vkUnmapMemory(g_vk.device, *out_mem);
    }

    VkImageViewCreateInfo vci = {0};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = *out_img;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_B8G8R8A8_UNORM;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    if (vkCreateImageView(g_vk.device, &vci, NULL, out_view) != VK_SUCCESS)
        return 0;

    /* Transition PREINITIALIZED -> SHADER_READ_ONLY_OPTIMAL */
    VkCommandBufferBeginInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(g_vk.upload_cmd_buf, 0);
    vkBeginCommandBuffer(g_vk.upload_cmd_buf, &bi);
    cmd_image_barrier(g_vk.upload_cmd_buf, *out_img, VK_IMAGE_LAYOUT_PREINITIALIZED,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_HOST_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vkEndCommandBuffer(g_vk.upload_cmd_buf);

    VkSubmitInfo si = {0};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &g_vk.upload_cmd_buf;
    vkResetFences(g_vk.device, 1, &g_vk.upload_fence);
    vkQueueSubmit(g_vk.queue, 1, &si, g_vk.upload_fence);
    vkWaitForFences(g_vk.device, 1, &g_vk.upload_fence, VK_TRUE, UINT64_MAX);
    return 1;
}

static void destroy_readback_buf(void) {
    if (g_vk.device == VK_NULL_HANDLE)
        return;
    if (g_vk.readback_ptr != NULL && g_vk.readback_mem != VK_NULL_HANDLE) {
        vkUnmapMemory(g_vk.device, g_vk.readback_mem);
        g_vk.readback_ptr = NULL;
    }
    if (g_vk.readback_buf != VK_NULL_HANDLE) {
        vkDestroyBuffer(g_vk.device, g_vk.readback_buf, NULL);
        g_vk.readback_buf = VK_NULL_HANDLE;
    }
    if (g_vk.readback_mem != VK_NULL_HANDLE) {
        vkFreeMemory(g_vk.device, g_vk.readback_mem, NULL);
        g_vk.readback_mem = VK_NULL_HANDLE;
    }
    g_vk.readback_size = 0;
}

static int ensure_readback_buf(size_t bytes) {
    if (g_vk.readback_buf != VK_NULL_HANDLE && g_vk.readback_size >= bytes)
        return 1;
    destroy_readback_buf();

    VkBufferCreateInfo bci = {0};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(g_vk.device, &bci, NULL, &g_vk.readback_buf) != VK_SUCCESS)
        return 0;

    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g_vk.device, g_vk.readback_buf, &mr);
    uint32_t mt = find_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX) {
        destroy_readback_buf();
        return 0;
    }
    VkMemoryAllocateInfo mai = {0};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(g_vk.device, &mai, NULL, &g_vk.readback_mem) != VK_SUCCESS) {
        destroy_readback_buf();
        return 0;
    }
    if (vkBindBufferMemory(g_vk.device, g_vk.readback_buf, g_vk.readback_mem, 0) != VK_SUCCESS) {
        destroy_readback_buf();
        return 0;
    }
    if (vkMapMemory(g_vk.device, g_vk.readback_mem, 0, mr.size, 0, &g_vk.readback_ptr) !=
        VK_SUCCESS) {
        destroy_readback_buf();
        return 0;
    }
    g_vk.readback_size = (size_t)mr.size;
    return 1;
}

static void free_surf_slot(sl_vk_surf_slot_t *slot) {
    if (!slot->used)
        return;
    if (slot->view != VK_NULL_HANDLE)
        vkDestroyImageView(g_vk.device, slot->view, NULL);
    eden_vk_iosurface_destroy(g_vk.device, &slot->vk_img);
    /* Keep desc_set for reuse so descriptor pool never exhausts */
    VkDescriptorSet keep_ds = slot->desc_set;
    memset(slot, 0, sizeof(*slot));
    slot->desc_set = keep_ds;
    g_vk.stats.surface_evictions++;
}

static sl_vk_surf_slot_t *acquire_window_surface(uint32_t iosurface_id) {
    if (iosurface_id == 0)
        return NULL;
    for (int i = 0; i < SL_VK_SURFACE_CACHE_MAX; i++) {
        if (g_vk.surf_cache[i].used && g_vk.surf_cache[i].iosurface_id == iosurface_id) {
            g_vk.surf_cache[i].last_frame = g_vk.frame_gen;
            (void)eden_vk_iosurface_sync_from_surface(g_vk.device, g_vk.queue, g_vk.cmd_pool,
                                                      &g_vk.surf_cache[i].vk_img);
            return &g_vk.surf_cache[i];
        }
    }

    int free_idx = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < SL_VK_SURFACE_CACHE_MAX; i++) {
        if (!g_vk.surf_cache[i].used) {
            free_idx = i;
            break;
        }
        if (g_vk.surf_cache[i].last_frame < oldest) {
            oldest = g_vk.surf_cache[i].last_frame;
            free_idx = i;
        }
    }
    if (free_idx < 0)
        return NULL;
    if (g_vk.surf_cache[free_idx].used)
        free_surf_slot(&g_vk.surf_cache[free_idx]);

    sl_vk_surf_slot_t *slot = &g_vk.surf_cache[free_idx];
    if (eden_vk_iosurface_import_by_id(g_vk.phys_dev, g_vk.device, iosurface_id,
                                       VK_IMAGE_USAGE_SAMPLED_BIT, &slot->vk_img) != VK_SUCCESS) {
        return NULL;
    }
    (void)eden_vk_iosurface_sync_from_surface(g_vk.device, g_vk.queue, g_vk.cmd_pool,
                                              &slot->vk_img);

    VkImageViewCreateInfo vci = {0};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = slot->vk_img.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = slot->vk_img.format;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    if (vkCreateImageView(g_vk.device, &vci, NULL, &slot->view) != VK_SUCCESS) {
        eden_vk_iosurface_destroy(g_vk.device, &slot->vk_img);
        return NULL;
    }

    if (slot->desc_set == VK_NULL_HANDLE)
        slot->desc_set = alloc_and_bind_image_desc(slot->view);
    else
        update_image_desc(slot->desc_set, slot->view);

    slot->used = 1;
    slot->iosurface_id = iosurface_id;
    slot->last_frame = g_vk.frame_gen;
    g_vk.stats.surface_imports++;
    return slot;
}

static uint64_t fnv1a_bytes(uint64_t h, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t compute_wallpaper_hash(const uint32_t *bgra, uint32_t w, uint32_t h) {
    uint64_t hash = 14695981039346656037ULL;
    size_t total = (size_t)w * (size_t)h;
    size_t step = (total > 256u) ? (total / 256u) : 1u;
    hash = fnv1a_bytes(hash, &w, sizeof(w));
    hash = fnv1a_bytes(hash, &h, sizeof(h));
    for (size_t i = 0; i < total; i += step) {
        hash = fnv1a_bytes(hash, &bgra[i], sizeof(uint32_t));
    }
    return hash;
}

static uint64_t compute_titlebar_hash(const ca_window_snapshot_t *w, int win_dark,
                                      const ca_desktop_snapshot_t *desk, float backing_scale) {
    uint64_t h = 14695981039346656037ULL;
    uint32_t fields[10] = {(uint32_t)w->w,
                           (uint32_t)w->focused,
                           (uint32_t)w->hover_button,
                           (uint32_t)w->resizing,
                           (uint32_t)w->backdrop_material,
                           (uint32_t)win_dark,
                           desk ? desk->theme_family : 0u,
                           desk ? desk->accent_color : 0u,
                           desk ? (uint32_t)desk->increase_contrast : 0u,
                           (uint32_t)(backing_scale * 100.0f + 0.5f)};
    h = fnv1a_bytes(h, fields, sizeof(fields));
    h = fnv1a_bytes(h, w->title, strnlen(w->title, sizeof(w->title)));
    return h;
}

static void free_tb_slot(sl_vk_tb_slot_t *slot) {
    if (!slot->used)
        return;
    if (slot->mapped != NULL && slot->memory != VK_NULL_HANDLE) {
        vkUnmapMemory(g_vk.device, slot->memory);
        slot->mapped = NULL;
    }
    if (slot->view != VK_NULL_HANDLE)
        vkDestroyImageView(g_vk.device, slot->view, NULL);
    if (slot->image != VK_NULL_HANDLE)
        vkDestroyImage(g_vk.device, slot->image, NULL);
    if (slot->memory != VK_NULL_HANDLE)
        vkFreeMemory(g_vk.device, slot->memory, NULL);
    VkDescriptorSet keep_ds = slot->desc_set;
    memset(slot, 0, sizeof(*slot));
    slot->desc_set = keep_ds;
}

void sl_vk_comp_set_titlebar_renderer(sl_vk_titlebar_render_fn fn) {
    g_vk.tb_render_fn = fn;
}

static sl_vk_tb_slot_t *acquire_window_titlebar(const ca_window_snapshot_t *w, int win_dark,
                                                const ca_desktop_snapshot_t *desk,
                                                float backing_scale) {
    if (g_vk.tb_render_fn == NULL || !w->titled || w->w <= 0)
        return NULL;
    uint32_t tb_w = (uint32_t)w->w;
    uint32_t tb_h = (uint32_t)ca_scaled_titlebar_h(backing_scale);
    uint64_t shash = compute_titlebar_hash(w, win_dark, desk, backing_scale);

    sl_vk_tb_slot_t *slot = NULL;
    for (int i = 0; i < SL_VK_TB_CACHE_MAX; i++) {
        if (g_vk.tb_cache[i].used && g_vk.tb_cache[i].wid == w->wid) {
            slot = &g_vk.tb_cache[i];
            break;
        }
    }
    if (slot != NULL) {
        slot->last_frame = g_vk.frame_gen;
        if (slot->w == tb_w && slot->h == tb_h && slot->state_hash == shash) {
            return slot;
        }
        if (slot->w == tb_w && slot->h == tb_h && slot->mapped != NULL) {
            uint8_t *dst = (uint8_t *)slot->mapped + slot->offset;
            for (uint32_t y = 0; y < tb_h; y++)
                memset(dst + (size_t)y * slot->row_pitch, 0, (size_t)tb_w * 4u);
            g_vk.tb_render_fn(dst, (uint32_t)slot->row_pitch, w, win_dark, desk, backing_scale);
            slot->state_hash = shash;
            return slot;
        }
        free_tb_slot(slot);
    } else {
        int free_idx = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < SL_VK_TB_CACHE_MAX; i++) {
            if (!g_vk.tb_cache[i].used) {
                free_idx = i;
                break;
            }
            if (g_vk.tb_cache[i].last_frame < oldest) {
                oldest = g_vk.tb_cache[i].last_frame;
                free_idx = i;
            }
        }
        if (free_idx < 0)
            return NULL;
        slot = &g_vk.tb_cache[free_idx];
        if (slot->used)
            free_tb_slot(slot);
    }

    VkImageCreateInfo ici = {0};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_B8G8R8A8_UNORM;
    ici.extent.width = tb_w;
    ici.extent.height = tb_h;
    ici.extent.depth = 1;
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_LINEAR;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED;
    if (vkCreateImage(g_vk.device, &ici, NULL, &slot->image) != VK_SUCCESS)
        return NULL;

    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g_vk.device, slot->image, &mr);
    uint32_t mt = find_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX) {
        vkDestroyImage(g_vk.device, slot->image, NULL);
        slot->image = VK_NULL_HANDLE;
        return NULL;
    }
    VkMemoryAllocateInfo mai = {0};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(g_vk.device, &mai, NULL, &slot->memory) != VK_SUCCESS ||
        vkBindImageMemory(g_vk.device, slot->image, slot->memory, 0) != VK_SUCCESS ||
        vkMapMemory(g_vk.device, slot->memory, 0, mr.size, 0, &slot->mapped) != VK_SUCCESS) {
        slot->used = 1;
        free_tb_slot(slot);
        return NULL;
    }

    VkImageSubresource sub = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0};
    VkSubresourceLayout lay;
    vkGetImageSubresourceLayout(g_vk.device, slot->image, &sub, &lay);
    slot->row_pitch = (size_t)lay.rowPitch;
    slot->offset = (size_t)lay.offset;

    uint8_t *dst = (uint8_t *)slot->mapped + slot->offset;
    for (uint32_t y = 0; y < tb_h; y++)
        memset(dst + (size_t)y * slot->row_pitch, 0, (size_t)tb_w * 4u);
    g_vk.tb_render_fn(dst, (uint32_t)slot->row_pitch, w, win_dark, desk, backing_scale);

    VkImageViewCreateInfo vci = {0};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = slot->image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_B8G8R8A8_UNORM;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    if (vkCreateImageView(g_vk.device, &vci, NULL, &slot->view) != VK_SUCCESS) {
        slot->used = 1;
        free_tb_slot(slot);
        return NULL;
    }

    /* Transition PREINITIALIZED -> SHADER_READ_ONLY_OPTIMAL */
    VkCommandBufferBeginInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(g_vk.upload_cmd_buf, 0);
    vkBeginCommandBuffer(g_vk.upload_cmd_buf, &bi);
    cmd_image_barrier(g_vk.upload_cmd_buf, slot->image, VK_IMAGE_LAYOUT_PREINITIALIZED,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_HOST_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vkEndCommandBuffer(g_vk.upload_cmd_buf);
    VkSubmitInfo si = {0};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &g_vk.upload_cmd_buf;
    vkResetFences(g_vk.device, 1, &g_vk.upload_fence);
    vkQueueSubmit(g_vk.queue, 1, &si, g_vk.upload_fence);
    vkWaitForFences(g_vk.device, 1, &g_vk.upload_fence, VK_TRUE, UINT64_MAX);

    if (slot->desc_set == VK_NULL_HANDLE)
        slot->desc_set = alloc_and_bind_image_desc(slot->view);
    else
        update_image_desc(slot->desc_set, slot->view);

    slot->used = 1;
    slot->wid = w->wid;
    slot->w = tb_w;
    slot->h = tb_h;
    slot->state_hash = shash;
    slot->last_frame = g_vk.frame_gen;
    return slot;
}

static uint64_t compute_alpha_shadow_hash(const ca_window_snapshot_t *w,
                                          const sl_shadow_params_t *sp, float win_alpha,
                                          float scale, int32_t surf_w, int32_t surf_h,
                                          uint64_t shape_hash) {
    int64_t fields[24];
    fields[0] = w->wid;
    fields[1] = (int64_t)shape_hash;
    fields[2] = w->w;
    fields[3] = w->h;
    fields[4] = surf_w;
    fields[5] = surf_h;
    fields[6] = sp->focused;
    fields[7] = sp->custom;
    fields[8] = sp->style;
    fields[9] = (int64_t)llroundf(sp->std_dev * 1000.0f);
    fields[10] = (int64_t)llroundf(sp->density * 1000.0f);
    fields[11] = sp->offset_x;
    fields[12] = sp->offset_y;
    fields[13] = sp->flags;
    fields[14] = (int64_t)llroundf(sp->rim_density * 1000.0f);
    fields[15] = (int64_t)llroundf(sp->inner_rim_density * 1000.0f);
    fields[16] = sp->rim_color;
    fields[17] = sp->inner_rim_color;
    fields[18] = (int64_t)llroundf(scale * 1000.0f);
    fields[19] = (int64_t)llroundf(win_alpha * 1000.0f);
    fields[20] = sp->rim_style;
    fields[21] = sp->content_aware;
    fields[22] = 0;
    fields[23] = 0;
    return fnv1a_bytes(14695981039346656037ULL, fields, sizeof(fields));
}

static void free_shadow_slot(sl_vk_shadow_slot_t *slot) {
    if (!slot->used)
        return;
    if (slot->view != VK_NULL_HANDLE)
        vkDestroyImageView(g_vk.device, slot->view, NULL);
    if (slot->image != VK_NULL_HANDLE)
        vkDestroyImage(g_vk.device, slot->image, NULL);
    if (slot->memory != VK_NULL_HANDLE)
        vkFreeMemory(g_vk.device, slot->memory, NULL);
    VkDescriptorSet keep_ds = slot->desc_set;
    memset(slot, 0, sizeof(*slot));
    slot->desc_set = keep_ds;
}

static sl_vk_shadow_slot_t *acquire_alpha_shadow(const ca_window_snapshot_t *w,
                                                 const sl_shadow_params_t *sp, float win_alpha,
                                                 float scale) {
    if (w->surface == NULL || w->w <= 0 || w->h <= 0)
        return NULL;
    if (IOSurfaceLock(w->surface, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return NULL;
    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(w->surface);
    size_t sw = IOSurfaceGetWidth(w->surface);
    size_t sh = IOSurfaceGetHeight(w->surface);
    size_t bpr = IOSurfaceGetBytesPerRow(w->surface);
    if (base == NULL || sw == 0 || sh == 0 || bpr < sw * 4u) {
        IOSurfaceUnlock(w->surface, kIOSurfaceLockReadOnly, NULL);
        return NULL;
    }
    uint64_t shape_hash = sl_alpha_shape_hash(base, (uint32_t)bpr, (int32_t)sw, (int32_t)sh);
    uint64_t hash =
        compute_alpha_shadow_hash(w, sp, win_alpha, scale, (int32_t)sw, (int32_t)sh, shape_hash);
    for (int i = 0; i < SL_VK_SHADOW_CACHE_MAX; i++) {
        sl_vk_shadow_slot_t *slot = &g_vk.shadow_cache[i];
        if (slot->used && slot->wid == w->wid && slot->state_hash == hash) {
            slot->last_frame = g_vk.frame_gen;
            IOSurfaceUnlock(w->surface, kIOSurfaceLockReadOnly, NULL);
            return slot;
        }
    }
    uint32_t *layer = NULL;
    int32_t ew = 0, eh = 0, ml = 0, mt = 0;
    int ok = 0;
    ok = sl_render_window_shadow_alpha_layer_transient(
        w->w, w->h, sp, win_alpha, scale, base, (uint32_t)bpr, (int32_t)sw, (int32_t)sh, shape_hash,
        w->wid, &layer, &ew, &eh, &ml, &mt);
    IOSurfaceUnlock(w->surface, kIOSurfaceLockReadOnly, NULL);
    (void)ml;
    (void)mt;
    if (!ok || layer == NULL || ew <= 0 || eh <= 0) {
        free(layer);
        sl_alpha_shadow_cache_drop_layer(w->wid, shape_hash);
        return NULL;
    }
    sl_vk_shadow_slot_t *slot = NULL;
    for (int i = 0; i < SL_VK_SHADOW_CACHE_MAX; i++) {
        if (g_vk.shadow_cache[i].used && g_vk.shadow_cache[i].wid == w->wid) {
            slot = &g_vk.shadow_cache[i];
            break;
        }
    }
    if (slot == NULL) {
        int free_idx = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < SL_VK_SHADOW_CACHE_MAX; i++) {
            if (!g_vk.shadow_cache[i].used) {
                free_idx = i;
                break;
            }
            if (g_vk.shadow_cache[i].last_frame < oldest) {
                oldest = g_vk.shadow_cache[i].last_frame;
                free_idx = i;
            }
        }
        if (free_idx < 0) {
            free(layer);
            return NULL;
        }
        slot = &g_vk.shadow_cache[free_idx];
    }
    if (slot->used) {
        wait_all_frame_fences();
        free_shadow_slot(slot);
    }
    if (!create_host_texture((uint32_t)ew, (uint32_t)eh, layer, &slot->image, &slot->memory,
                             &slot->view)) {
        free(layer);
        sl_alpha_shadow_cache_drop_layer(w->wid, shape_hash);
        memset(slot, 0, sizeof(*slot));
        return NULL;
    }
    free(layer);
    /* The texture now owns the uploaded layer; drop any cached CPU copy. */
    sl_alpha_shadow_cache_drop_layer(w->wid, shape_hash);
    if (slot->desc_set == VK_NULL_HANDLE)
        slot->desc_set = alloc_and_bind_image_desc(slot->view);
    else
        update_image_desc(slot->desc_set, slot->view);
    slot->used = 1;
    slot->wid = w->wid;
    slot->w = (uint32_t)ew;
    slot->h = (uint32_t)eh;
    slot->state_hash = hash;
    slot->last_frame = g_vk.frame_gen;
    return slot;
}

static void evict_stale_surfaces(const ca_window_snapshot_t *wins, size_t nwins) {
    uint32_t live_wids[64] = {0};
    size_t nlive = 0;
    for (size_t j = 0; j < nwins && nlive < 64; j++) {
        if (!wins[j].menubar_extra)
            live_wids[nlive++] = wins[j].wid;
    }
    sl_alpha_shadow_cache_evict_except(live_wids, nlive);
    uint32_t cached = 0;
    for (int i = 0; i < SL_VK_SURFACE_CACHE_MAX; i++) {
        if (!g_vk.surf_cache[i].used)
            continue;
        int alive = 0;
        for (size_t j = 0; j < nwins; j++) {
            if (wins[j].surface != NULL &&
                (uint32_t)IOSurfaceGetID(wins[j].surface) == g_vk.surf_cache[i].iosurface_id) {
                alive = 1;
                break;
            }
        }
        if (!alive) {
            free_surf_slot(&g_vk.surf_cache[i]);
        } else {
            cached++;
        }
    }
    g_vk.stats.cached_surfaces = cached;

    for (int i = 0; i < SL_VK_TB_CACHE_MAX; i++) {
        if (!g_vk.tb_cache[i].used)
            continue;
        int alive = 0;
        for (size_t j = 0; j < nwins; j++) {
            if (wins[j].titled && !wins[j].menubar_extra && wins[j].wid == g_vk.tb_cache[i].wid) {
                alive = 1;
                break;
            }
        }
        if (!alive)
            free_tb_slot(&g_vk.tb_cache[i]);
    }
    for (int i = 0; i < SL_VK_SHADOW_CACHE_MAX; i++) {
        if (!g_vk.shadow_cache[i].used)
            continue;
        int alive = 0;
        for (size_t j = 0; j < nwins; j++) {
            if (!wins[j].menubar_extra && wins[j].wid == g_vk.shadow_cache[i].wid) {
                alive = 1;
                break;
            }
        }
        if (!alive) {
            wait_all_frame_fences();
            free_shadow_slot(&g_vk.shadow_cache[i]);
        }
    }
}

int sl_vk_comp_init(uint32_t width, uint32_t height, io_connect_t gpu_conn) {
    if (g_vk.initialized)
        return g_vk.active;
    g_vk.initialized = 1;
    g_vk.gpu_conn = gpu_conn;

    const char *env_be = getenv("EDEN_COMP_BACKEND");
    int force_cpu = (env_be != NULL && strcmp(env_be, "cpu") == 0);
    int force_vk =
        (env_be != NULL && (strcmp(env_be, "vulkan") == 0 || strcmp(env_be, "vulkan-sw") == 0 ||
                            strcmp(env_be, "vulkan-venus") == 0));

    int venus_hw = eden_vk_loader_venus_available();
    if (force_cpu || (!force_vk && !venus_hw)) {
        snprintf(g_vk.backend_name, sizeof(g_vk.backend_name), "cpu");
        snprintf(g_vk.scanout_mode, sizeof(g_vk.scanout_mode), "2d-fb");
        g_vk.active = 0;
        return 0;
    }

    /* Check IOVirtIOGPU RESOURCE_BLOB capability for SET_SCANOUT_BLOB */
    if (gpu_conn != MACH_PORT_NULL) {
        uint64_t feat_out[6] = {0};
        uint32_t feat_cnt = 6;
        if (IOConnectCallScalarMethod(gpu_conn, kVirtIOGPUSelectorGetFeatures, NULL, 0, feat_out,
                                      &feat_cnt) == KERN_SUCCESS) {
            g_vk.has_scanout_blob = ((feat_out[0] & VIRTIO_GPU_F_RESOURCE_BLOB) != 0);
        }
    }

    VkApplicationInfo ai = {0};
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    ai.pApplicationName = "SkyLightServer";
    ai.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo ici = {0};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &ai;
    if (vkCreateInstance(&ici, NULL, &g_vk.instance) != VK_SUCCESS)
        goto fail;

    uint32_t pcount = 0;
    if (vkEnumeratePhysicalDevices(g_vk.instance, &pcount, NULL) != VK_SUCCESS || pcount == 0)
        goto fail;
    VkPhysicalDevice pdevs[4];
    if (pcount > 4)
        pcount = 4;
    if (vkEnumeratePhysicalDevices(g_vk.instance, &pcount, pdevs) != VK_SUCCESS || pcount == 0)
        goto fail;
    g_vk.phys_dev = pdevs[0];

    uint32_t qf_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys_dev, &qf_count, NULL);
    VkQueueFamilyProperties qprops[16];
    if (qf_count > 16)
        qf_count = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys_dev, &qf_count, qprops);
    g_vk.queue_family = UINT32_MAX;
    for (uint32_t i = 0; i < qf_count; i++) {
        if (qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            g_vk.queue_family = i;
            break;
        }
    }
    if (g_vk.queue_family == UINT32_MAX)
        goto fail;

    float qprio = 1.0f;
    VkDeviceQueueCreateInfo qci = {0};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = g_vk.queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qprio;

    VkDeviceCreateInfo dci = {0};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    if (vkCreateDevice(g_vk.phys_dev, &dci, NULL, &g_vk.device) != VK_SUCCESS)
        goto fail;
    vkGetDeviceQueue(g_vk.device, g_vk.queue_family, 0, &g_vk.queue);

    VkCommandPoolCreateInfo cpci = {0};
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = g_vk.queue_family;
    if (vkCreateCommandPool(g_vk.device, &cpci, NULL, &g_vk.cmd_pool) != VK_SUCCESS)
        goto fail;

    VkCommandBuffer alloc_cbs[SL_VK_FRAME_SLOTS + 1] = {0};
    VkCommandBufferAllocateInfo cbai = {0};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = g_vk.cmd_pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = SL_VK_FRAME_SLOTS + 1;
    if (vkAllocateCommandBuffers(g_vk.device, &cbai, alloc_cbs) != VK_SUCCESS)
        goto fail;
    for (uint32_t i = 0; i < SL_VK_FRAME_SLOTS; i++)
        g_vk.cmd_bufs[i] = alloc_cbs[i];
    g_vk.upload_cmd_buf = alloc_cbs[SL_VK_FRAME_SLOTS];

    VkFenceCreateInfo fci = {0};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    for (uint32_t i = 0; i < SL_VK_FRAME_SLOTS; i++) {
        if (vkCreateFence(g_vk.device, &fci, NULL, &g_vk.fences[i]) != VK_SUCCESS)
            goto fail;
        g_vk.fence_submitted[i] = 0;
    }
    if (vkCreateFence(g_vk.device, &fci, NULL, &g_vk.upload_fence) != VK_SUCCESS)
        goto fail;
    g_vk.frame_slot = 0;

    VkSamplerCreateInfo sci = {0};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(g_vk.device, &sci, NULL, &g_vk.sampler) != VK_SUCCESS)
        goto fail;

    VkDescriptorSetLayoutBinding dslb = {0};
    dslb.binding = 0;
    dslb.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    dslb.descriptorCount = 1;
    dslb.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslci = {0};
    dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1;
    dslci.pBindings = &dslb;
    if (vkCreateDescriptorSetLayout(g_vk.device, &dslci, NULL, &g_vk.desc_layout) != VK_SUCCESS)
        goto fail;

    VkDescriptorPoolSize dps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SL_VK_MAX_DESC_SETS};
    VkDescriptorPoolCreateInfo dpci = {0};
    dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = SL_VK_MAX_DESC_SETS;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes = &dps;
    if (vkCreateDescriptorPool(g_vk.device, &dpci, NULL, &g_vk.desc_pool) != VK_SUCCESS)
        goto fail;

    VkPushConstantRange pcr = {0};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(sl_vk_quad_pc_t);
    VkPipelineLayoutCreateInfo plci = {0};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &g_vk.desc_layout;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(g_vk.device, &plci, NULL, &g_vk.pipe_layout) != VK_SUCCESS)
        goto fail;

    /* Render pass (LOAD_OP_LOAD so dirty-rect scissored passes preserve untouched pixels) */
    VkAttachmentDescription att = {0};
    att.format = VK_FORMAT_B8G8R8A8_UNORM;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp = {0};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1;
    sp.pColorAttachments = &ref;

    VkRenderPassCreateInfo rpci = {0};
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &att;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &sp;
    if (vkCreateRenderPass(g_vk.device, &rpci, NULL, &g_vk.rp_load) != VK_SUCCESS)
        goto fail;

    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    if (vkCreateRenderPass(g_vk.device, &rpci, NULL, &g_vk.rp_clear) != VK_SUCCESS)
        goto fail;

    if (!create_pipeline(kSLVkShaderBlitSdfFrag, kSLVkShaderBlitSdfFragSize, 1,
                         &g_vk.pipe_blit_sdf) ||
        !create_pipeline(kSLVkShaderBlurDownFrag, kSLVkShaderBlurDownFragSize, 0,
                         &g_vk.pipe_blur_down) ||
        !create_pipeline(kSLVkShaderBlurBoxFrag, kSLVkShaderBlurBoxFragSize, 0,
                         &g_vk.pipe_blur_box) ||
        !create_pipeline(kSLVkShaderBlurUpFrag, kSLVkShaderBlurUpFragSize, 1, &g_vk.pipe_blur_up))
        goto fail;

    /* 1x1 white dummy texture */
    uint32_t white_px = 0xffffffffu;
    if (!create_host_texture(1, 1, &white_px, &g_vk.dummy_image, &g_vk.dummy_mem, &g_vk.dummy_view))
        goto fail;
    g_vk.dummy_desc = alloc_and_bind_image_desc(g_vk.dummy_view);

    if (!sl_vk_comp_resize(width, height))
        goto fail;

    const char *icd = eden_vk_loader_selected_icd_name();
    if (icd != NULL && strcmp(icd, "venus") == 0)
        snprintf(g_vk.backend_name, sizeof(g_vk.backend_name), "vulkan-venus");
    else
        snprintf(g_vk.backend_name, sizeof(g_vk.backend_name), "vulkan-sw");
    snprintf(g_vk.scanout_mode, sizeof(g_vk.scanout_mode),
             g_vk.has_scanout_blob ? "set-scanout-blob" : "2d-fb");
    g_vk.active = 1;
    return 1;

fail:
    sl_vk_comp_destroy();
    snprintf(g_vk.backend_name, sizeof(g_vk.backend_name), "cpu");
    snprintf(g_vk.scanout_mode, sizeof(g_vk.scanout_mode), "2d-fb");
    g_vk.initialized = 1;
    g_vk.active = 0;
    return 0;
}

int sl_vk_comp_resize(uint32_t width, uint32_t height) {
    if (g_vk.device == VK_NULL_HANDLE || width == 0 || height == 0)
        return 0;
    if (g_vk.main_rt.w == width && g_vk.main_rt.h == height && g_vk.main_rt.image != VK_NULL_HANDLE)
        return 1;

    if (g_vk.active) {
        vkDeviceWaitIdle(g_vk.device);
        g_vk.stats.vk_wait_idle_count++;
    }
    for (uint32_t i = 0; i < SL_VK_FRAME_SLOTS; i++)
        g_vk.fence_submitted[i] = 0;
    destroy_blur_targets();
    if (!create_rt(&g_vk.main_rt, width, height, VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
        return 0;

    if (g_vk.main_desc == VK_NULL_HANDLE)
        g_vk.main_desc = alloc_and_bind_image_desc(g_vk.main_rt.view);
    else
        update_image_desc(g_vk.main_desc, g_vk.main_rt.view);

    if (!ensure_readback_buf((size_t)width * (size_t)height * 4u))
        return 0;

    /* Transition main_rt UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL */
    VkCommandBufferBeginInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(g_vk.upload_cmd_buf, 0);
    vkBeginCommandBuffer(g_vk.upload_cmd_buf, &bi);
    cmd_image_barrier(g_vk.upload_cmd_buf, g_vk.main_rt.image, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    vkEndCommandBuffer(g_vk.upload_cmd_buf);

    VkSubmitInfo si = {0};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &g_vk.upload_cmd_buf;
    vkResetFences(g_vk.device, 1, &g_vk.upload_fence);
    vkQueueSubmit(g_vk.queue, 1, &si, g_vk.upload_fence);
    vkWaitForFences(g_vk.device, 1, &g_vk.upload_fence, VK_TRUE, UINT64_MAX);
    return 1;
}

int sl_vk_comp_upload_wallpaper(const uint32_t *bgra, uint32_t width, uint32_t height) {
    if (!g_vk.active || bgra == NULL || width == 0 || height == 0)
        return 0;
    uint64_t whash = compute_wallpaper_hash(bgra, width, height);
    if (g_vk.wp_uploaded && g_vk.wp_w == width && g_vk.wp_h == height && g_vk.wp_hash == whash)
        return 1;

    wait_all_frame_fences();
    if (g_vk.wp_view != VK_NULL_HANDLE)
        vkDestroyImageView(g_vk.device, g_vk.wp_view, NULL);
    if (g_vk.wp_image != VK_NULL_HANDLE)
        vkDestroyImage(g_vk.device, g_vk.wp_image, NULL);
    if (g_vk.wp_mem != VK_NULL_HANDLE)
        vkFreeMemory(g_vk.device, g_vk.wp_mem, NULL);
    g_vk.wp_view = VK_NULL_HANDLE;
    g_vk.wp_image = VK_NULL_HANDLE;
    g_vk.wp_mem = VK_NULL_HANDLE;

    if (!create_host_texture(width, height, bgra, &g_vk.wp_image, &g_vk.wp_mem, &g_vk.wp_view))
        return 0;

    if (g_vk.wp_desc == VK_NULL_HANDLE)
        g_vk.wp_desc = alloc_and_bind_image_desc(g_vk.wp_view);
    else
        update_image_desc(g_vk.wp_desc, g_vk.wp_view);

    g_vk.wp_w = width;
    g_vk.wp_h = height;
    g_vk.wp_hash = whash;
    g_vk.wp_uploaded = 1;
    return 1;
}

void sl_vk_comp_evict_surface(uint32_t iosurface_id) {
    if (!g_vk.active || iosurface_id == 0)
        return;
    for (int i = 0; i < SL_VK_SURFACE_CACHE_MAX; i++) {
        if (g_vk.surf_cache[i].used && g_vk.surf_cache[i].iosurface_id == iosurface_id) {
            wait_all_frame_fences();
            free_surf_slot(&g_vk.surf_cache[i]);
            if (g_vk.stats.cached_surfaces > 0)
                g_vk.stats.cached_surfaces--;
            return;
        }
    }
}

static void record_quad(VkCommandBuffer cmd, VkPipeline pipe, VkDescriptorSet ds,
                        const sl_vk_quad_pc_t *pc) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_vk.pipe_layout, 0, 1, &ds, 0,
                            NULL);
    vkCmdPushConstants(cmd, g_vk.pipe_layout,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(*pc),
                       pc);
    vkCmdDraw(cmd, 6, 1, 0, 0);
}

/* True when a shadow support rect has any pixel inside both the framebuffer
 * and at least one dirty clip.  Used to skip alpha-shadow rebuilds for fully
 * off-screen or unclipped shadows. */
static int vk_shadow_rect_visible(const sl_clip_rect_t *rect, const ca_dirty_rect_t *clips,
                                  int nclips, uint32_t fb_w, uint32_t fb_h) {
    int32_t sx0 = rect->x0 < 0 ? 0 : rect->x0;
    int32_t sy0 = rect->y0 < 0 ? 0 : rect->y0;
    int32_t sx1 = rect->x1 > (int32_t)fb_w ? (int32_t)fb_w : rect->x1;
    int32_t sy1 = rect->y1 > (int32_t)fb_h ? (int32_t)fb_h : rect->y1;
    if (sx0 >= sx1 || sy0 >= sy1)
        return 0;
    for (int c = 0; c < nclips; c++) {
        if (sx0 < clips[c].x1 && sx1 > clips[c].x0 && sy0 < clips[c].y1 && sy1 > clips[c].y0)
            return 1;
    }
    return 0;
}

int sl_vk_comp_composite_frame(uint8_t *dst_base, uint32_t dst_stride, const ca_dirty_rect_t *clips,
                               int nclips, const ca_window_snapshot_t *wins, size_t nwins,
                               const ca_desktop_snapshot_t *desk, float backing_scale,
                               int *out_presented_via_blob) {
    if (out_presented_via_blob != NULL)
        *out_presented_via_blob = 0;
    if (!g_vk.active || dst_base == NULL || clips == NULL || nclips <= 0)
        return 0;

    g_vk.frame_gen++;
    uint32_t fb_w = g_vk.main_rt.w;
    uint32_t fb_h = g_vk.main_rt.h;
    int blur_on = sl_backdrop_blur_is_enabled();
    if (!blur_on && g_vk.blur_targets_ready) {
        wait_all_frame_fences();
        destroy_blur_targets();
    }

    /* Evict closed/dead window surfaces immediately so 100+ create/destroy leaks 0 */
    evict_stale_surfaces(wins, nwins);

    /* Pre-import active window IOSurfaces and cached titlebar textures before recording */
    sl_vk_surf_slot_t *win_slots[64] = {0};
    sl_vk_tb_slot_t *tb_slots[64] = {0};
    for (size_t i = 0; i < nwins && i < 64; i++) {
        if (wins[i].menubar_extra)
            continue;
        if (wins[i].surface != NULL) {
            uint32_t sid = (uint32_t)IOSurfaceGetID(wins[i].surface);
            win_slots[i] = acquire_window_surface(sid);
        }
        if (wins[i].titled && wins[i].w > 0 && wins[i].h > 0 && wins[i].alpha > 0.0f) {
            int wdark = desk->dark_mode;
            if (wins[i].backdrop_appearance == SL_BACKDROP_APPEARANCE_LIGHT)
                wdark = 0;
            else if (wins[i].backdrop_appearance == SL_BACKDROP_APPEARANCE_DARK)
                wdark = 1;
            tb_slots[i] = acquire_window_titlebar(&wins[i], wdark, desk, backing_scale);
        }
    }

    /* Compute union dirty bounding box for Pass 4 readback */
    int32_t ux0 = (int32_t)fb_w, uy0 = (int32_t)fb_h, ux1 = 0, uy1 = 0;
    for (int i = 0; i < nclips; i++) {
        if (clips[i].x0 < ux0)
            ux0 = clips[i].x0;
        if (clips[i].y0 < uy0)
            uy0 = clips[i].y0;
        if (clips[i].x1 > ux1)
            ux1 = clips[i].x1;
        if (clips[i].y1 > uy1)
            uy1 = clips[i].y1;
    }
    if (ux0 < 0)
        ux0 = 0;
    if (uy0 < 0)
        uy0 = 0;
    if (ux1 > (int32_t)fb_w)
        ux1 = (int32_t)fb_w;
    if (uy1 > (int32_t)fb_h)
        uy1 = (int32_t)fb_h;
    if (ux0 >= ux1 || uy0 >= uy1)
        return 1;

    uint32_t slot_idx = g_vk.frame_slot;
    g_vk.frame_slot = (slot_idx + 1u) % SL_VK_FRAME_SLOTS;
    VkCommandBuffer cmd = g_vk.cmd_bufs[slot_idx];
    VkFence fence = g_vk.fences[slot_idx];
    if (g_vk.fence_submitted[slot_idx]) {
        (void)vkWaitForFences(g_vk.device, 1, &fence, VK_TRUE, UINT64_MAX);
        g_vk.fence_submitted[slot_idx] = 0;
    }
    VkCommandBufferBeginInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(cmd, 0);
    if (vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS)
        return 0;

    VkViewport vp_full = {0.0f, 0.0f, (float)fb_w, (float)fb_h, 0.0f, 1.0f};
    VkRect2D sc_union = {{ux0, uy0}, {(uint32_t)(ux1 - ux0), (uint32_t)(uy1 - uy0)}};

    /* Pass 1: Wallpaper + Base Render Pass */
    VkRenderPassBeginInfo rpbi = {0};
    rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = g_vk.rp_load;
    rpbi.framebuffer = g_vk.main_rt.fb;
    rpbi.renderArea = sc_union;
    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0, 1, &vp_full);

    for (int c = 0; c < nclips; c++) {
        VkRect2D sc = {
            {clips[c].x0, clips[c].y0},
            {(uint32_t)(clips[c].x1 - clips[c].x0), (uint32_t)(clips[c].y1 - clips[c].y0)}};
        vkCmdSetScissor(cmd, 0, 1, &sc);
        if (g_vk.wp_uploaded && g_vk.wp_desc != VK_NULL_HANDLE) {
            sl_vk_quad_pc_t pc = {0};
            pc.rect[0] = 0.0f;
            pc.rect[1] = 0.0f;
            pc.rect[2] = (float)fb_w;
            pc.rect[3] = (float)fb_h;
            pc.fb_uv[0] = (float)fb_w;
            pc.fb_uv[1] = (float)fb_h;
            pc.fb_uv[2] = 1.0f;
            pc.fb_uv[3] = 1.0f;
            pc.uv_off[3] = 1.0f;
            pc.extra[0] = 0.0f; /* mode 0: textured wallpaper */
            record_quad(cmd, g_vk.pipe_blit_sdf, g_vk.wp_desc, &pc);
        }
    }

    /* Pass 2 & Pass 3: Per-window back-to-front opt-in separable box blur or fast tint,
     * drop shadow, titlebar, analytical SDF rounded-corner IOSurface blit, and
     * 1px outer hairline + 1px inner specular rim. */
    for (size_t i = 0; i < nwins && i < 64; i++) {
        const ca_window_snapshot_t *w = &wins[i];
        if (w->menubar_extra || w->w <= 0 || w->h <= 0 || w->alpha <= 0.0f)
            continue;

        int has_backdrop = (w->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                            w->backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
        sl_shadow_params_t sh_params;
        int has_shadow = sl_shadow_resolve_window(
            w->focused, w->titled, w->opaque, has_backdrop, w->shadow_custom, w->shadow_std_dev,
            w->shadow_density, w->shadow_offset_x, w->shadow_offset_y, w->shadow_flags, &sh_params);
        float cr = sl_backdrop_resolve_corner_radius(
            w->backdrop_material, w->backdrop_corner_radius, w->titled, backing_scale);
        cr = ca_resolve_window_corner_radius_px(
            cr, w->backdrop_corner_radius, w->titled, w->opaque, w->backdrop_material,
            w->menubar_extra, w->level, w->w, w->h, fb_w, fb_h,
            sl_backdrop_get_theme_data()->window_corner_radius_pt, backing_scale);
        int win_dark = desk->dark_mode;
        if (w->backdrop_appearance == SL_BACKDROP_APPEARANCE_LIGHT)
            win_dark = 0;
        else if (w->backdrop_appearance == SL_BACKDROP_APPEARANCE_DARK)
            win_dark = 1;

        int32_t tb_h = ca_scaled_titlebar_h(backing_scale);
        int32_t top_y = w->titled ? (w->y - tb_h) : w->y;
        int32_t full_h = w->titled ? (w->h + tb_h) : w->h;

        /* Opt-in Pass 2: radius-derived 4x-downsampled separable box blur ONLY
         * when EDEN_BACKDROP_BLUR=1, tightly scissored per window. */
        if (has_backdrop && blur_on && ensure_blur_targets()) {
            int32_t ix0 = w->x > ux0 ? w->x : ux0;
            int32_t iy0 = top_y > uy0 ? top_y : uy0;
            int32_t ix1 = (w->x + w->w) < ux1 ? (w->x + w->w) : ux1;
            int32_t iy1 = (top_y + full_h) < uy1 ? (top_y + full_h) : uy1;
            if (ix0 < ix1 && iy0 < iy1) {
                float blur_r = sl_backdrop_resolve_blur_radius(
                    w->backdrop_material, w->backdrop_blur_radius, backing_scale);
                int32_t rad_qtr = sl_backdrop_blur_quarter_radius(blur_r);
                int32_t pad = sl_backdrop_blur_pad(blur_r);

                int32_t rx0 = ix0 - pad;
                if (rx0 < 0)
                    rx0 = 0;
                int32_t ry0 = iy0 - pad;
                if (ry0 < 0)
                    ry0 = 0;
                int32_t rx1 = ix1 + pad;
                if (rx1 > (int32_t)fb_w)
                    rx1 = (int32_t)fb_w;
                int32_t ry1 = iy1 + pad;
                if (ry1 > (int32_t)fb_h)
                    ry1 = (int32_t)fb_h;
                int32_t rw = rx1 - rx0;
                int32_t rh = ry1 - ry0;
                int32_t dw = (rw + 3) / 4;
                int32_t dh = (rh + 3) / 4;
                if (dw > (int32_t)g_vk.blur_quarter.w)
                    dw = (int32_t)g_vk.blur_quarter.w;
                if (dh > (int32_t)g_vk.blur_quarter.h)
                    dh = (int32_t)g_vk.blur_quarter.h;

                if (rw > 0 && rh > 0 && dw > 0 && dh > 0) {
                    VkRect2D sc_q = {{0, 0}, {(uint32_t)dw, (uint32_t)dh}};
                    VkViewport vp_qfull = {
                        0, 0, (float)g_vk.blur_quarter.w, (float)g_vk.blur_quarter.h, 0, 1};

                    vkCmdEndRenderPass(cmd);
                    cmd_image_barrier(
                        cmd, g_vk.main_rt.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

                    /* Pass 2a: exact 4x4 box downsample of the padded source ROI.
                     * The target may still be read by the previous window's upsample
                     * pass, so wait for fragment reads before discarding it. */
                    cmd_image_barrier(
                        cmd, g_vk.blur_quarter.image, VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
                    VkRenderPassBeginInfo brp = {0};
                    brp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
                    brp.renderPass = g_vk.rp_load;
                    brp.framebuffer = g_vk.blur_quarter.fb;
                    brp.renderArea = sc_q;
                    vkCmdBeginRenderPass(cmd, &brp, VK_SUBPASS_CONTENTS_INLINE);
                    vkCmdSetViewport(cmd, 0, 1, &vp_qfull);
                    vkCmdSetScissor(cmd, 0, 1, &sc_q);
                    sl_vk_quad_pc_t bp = {0};
                    bp.rect[2] = (float)dw;
                    bp.rect[3] = (float)dh;
                    bp.fb_uv[0] = (float)g_vk.blur_quarter.w;
                    bp.fb_uv[1] = (float)g_vk.blur_quarter.h;
                    bp.uv_off[0] = (float)rx0;
                    bp.uv_off[1] = (float)ry0;
                    bp.uv_off[2] = (float)rx1;
                    bp.uv_off[3] = (float)ry1;
                    record_quad(cmd, g_vk.pipe_blur_down, g_vk.main_desc, &bp);
                    vkCmdEndRenderPass(cmd);

                    /* Pass 2b: 2x separable box blur (H,V,H,V) at quarter res. */
                    sl_vk_rt_t *src_rt = &g_vk.blur_quarter;
                    sl_vk_rt_t *dst_rt = &g_vk.blur_quarter_tmp;
                    VkDescriptorSet src_desc = g_vk.blur_quarter_desc;
                    VkDescriptorSet dst_desc = g_vk.blur_quarter_tmp_desc;
                    for (int p = 0; p < 4; p++) {
                        cmd_image_barrier(
                            cmd, src_rt->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                        cmd_image_barrier(cmd, dst_rt->image, VK_IMAGE_LAYOUT_UNDEFINED,
                                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                          VK_ACCESS_SHADER_READ_BIT,
                                          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
                        brp.framebuffer = dst_rt->fb;
                        vkCmdBeginRenderPass(cmd, &brp, VK_SUBPASS_CONTENTS_INLINE);
                        vkCmdSetViewport(cmd, 0, 1, &vp_qfull);
                        vkCmdSetScissor(cmd, 0, 1, &sc_q);
                        bp = (sl_vk_quad_pc_t){0};
                        bp.rect[2] = (float)dw;
                        bp.rect[3] = (float)dh;
                        bp.fb_uv[0] = (float)dst_rt->w;
                        bp.fb_uv[1] = (float)dst_rt->h;
                        bp.uv_off[0] = (float)dw;
                        bp.uv_off[1] = (float)dh;
                        bp.uv_off[2] = (float)rad_qtr;
                        bp.uv_off[3] = (float)(p & 1);
                        record_quad(cmd, g_vk.pipe_blur_box, src_desc, &bp);
                        vkCmdEndRenderPass(cmd);
                        sl_vk_rt_t *tmp_rt = src_rt;
                        src_rt = dst_rt;
                        dst_rt = tmp_rt;
                        VkDescriptorSet tmp_desc = src_desc;
                        src_desc = dst_desc;
                        dst_desc = tmp_desc;
                    }
                    cmd_image_barrier(cmd, src_rt->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                      VK_ACCESS_SHADER_READ_BIT,
                                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                    cmd_image_barrier(
                        cmd, g_vk.main_rt.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

                    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
                    vkCmdSetViewport(cmd, 0, 1, &vp_full);
                    vkCmdSetScissor(cmd, 0, 1, &sc_union);

                    sl_backdrop_preset_t preset;
                    sl_backdrop_get_preset(w->backdrop_material, &preset);
                    float tint_a =
                        (w->backdrop_tint_opacity >= 0.0f)
                            ? w->backdrop_tint_opacity
                            : (win_dark ? preset.dark_tint_alpha : preset.light_tint_alpha);

                    sl_vk_quad_pc_t ku = {0};
                    ku.rect[0] = (float)w->x;
                    ku.rect[1] = (float)top_y;
                    ku.rect[2] = (float)w->w;
                    ku.rect[3] = (float)full_h;
                    ku.fb_uv[0] = (float)fb_w;
                    ku.fb_uv[1] = (float)fb_h;
                    ku.fb_uv[2] = (float)w->w / (float)fb_w;
                    ku.fb_uv[3] = (float)full_h / (float)fb_h;
                    ku.uv_off[0] = (float)w->x / (float)fb_w;
                    ku.uv_off[1] = (float)top_y / (float)fb_h;
                    ku.uv_off[2] = cr;
                    ku.uv_off[3] = w->alpha;
                    ku.color[0] = (float)(win_dark ? preset.dark_r : preset.light_r) / 255.0f;
                    ku.color[1] = (float)(win_dark ? preset.dark_g : preset.light_g) / 255.0f;
                    ku.color[2] = (float)(win_dark ? preset.dark_b : preset.light_b) / 255.0f;
                    ku.color[3] = tint_a;
                    ku.extra[0] = preset.saturation;
                    ku.extra[1] = (float)(win_dark ? 1 : 0);
                    ku.extra[2] = (float)rx0;
                    ku.extra[3] = (float)ry0;
                    ku.rim[0] = (float)dw;
                    ku.rim[1] = (float)dh;
                    record_quad(cmd, g_vk.pipe_blur_up, src_desc, &ku);
                    g_vk.stats.blur_passes++;
                }
            }
        }

        vkCmdSetScissor(cmd, 0, 1, &sc_union);

        /* Pass 3b: Fast Blur-OFF tinted rounded surface */
        if (has_backdrop && !blur_on) {
            sl_backdrop_preset_t preset;
            sl_backdrop_get_preset(w->backdrop_material, &preset);
            float tint_a;
            if (w->backdrop_tint_opacity >= 0.0f) {
                tint_a = w->backdrop_tint_opacity;
                if (tint_a < 0.0f)
                    tint_a = 0.0f;
                if (tint_a > 1.0f)
                    tint_a = 1.0f;
            } else if (w->backdrop_material == SL_BACKDROP_MATERIAL_SIDEBAR ||
                       w->backdrop_material == SL_BACKDROP_MATERIAL_TITLEBAR) {
                tint_a = 1.0f;
            } else if (w->backdrop_material == SL_BACKDROP_MATERIAL_FULLSCREEN_UI) {
                tint_a = win_dark ? 0.58f : 0.62f;
            } else if (w->backdrop_material == SL_BACKDROP_MATERIAL_DOCK ||
                       w->backdrop_material == SL_BACKDROP_MATERIAL_MENU ||
                       w->backdrop_material == SL_BACKDROP_MATERIAL_POPOVER ||
                       w->backdrop_material == SL_BACKDROP_MATERIAL_HUD_WINDOW) {
                tint_a = win_dark ? preset.dark_tint_alpha : preset.light_tint_alpha;
            } else if (w->backdrop_material == SL_BACKDROP_MATERIAL_MENUBAR) {
                tint_a = 0.0f;
            } else {
                /* Fallback: crisp elevated surface from theme data. */
                tint_a = sl_backdrop_get_theme_data()->no_blur_tint_alpha[win_dark ? 1 : 0];
            }
            if (sl_backdrop_get_harmony_high_contrast() &&
                w->backdrop_material != SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
                tint_a = 1.0f;

            sl_vk_quad_pc_t tr = {0};
            tr.rect[0] = (float)w->x;
            tr.rect[1] = (float)top_y;
            tr.rect[2] = (float)w->w;
            tr.rect[3] = (float)full_h;
            tr.fb_uv[0] = (float)fb_w;
            tr.fb_uv[1] = (float)fb_h;
            tr.uv_off[2] = cr;
            tr.uv_off[3] = w->alpha;
            tr.color[0] = (float)(win_dark ? preset.dark_r : preset.light_r) / 255.0f;
            tr.color[1] = (float)(win_dark ? preset.dark_g : preset.light_g) / 255.0f;
            tr.color[2] = (float)(win_dark ? preset.dark_b : preset.light_b) / 255.0f;
            /* Pass unquantized tint opacity; the shader applies window alpha
             * and software-matching 8-bit quantization once. */
            tr.color[3] = tint_a;
            tr.extra[0] = 2.0f; /* mode 2: fast Blur-OFF rounded tint */
            record_quad(cmd, g_vk.pipe_blit_sdf, g_vk.dummy_desc, &tr);
        }

        /* Pass 3c: Cached titlebar chrome in exact back-to-front window Z-order */
        if (w->titled && tb_slots[i] != NULL && tb_slots[i]->desc_set != VK_NULL_HANDLE) {
            sl_vk_quad_pc_t tbq = {0};
            tbq.rect[0] = (float)w->x;
            tbq.rect[1] = (float)top_y;
            tbq.rect[2] = (float)w->w;
            tbq.rect[3] = (float)tb_h;
            tbq.fb_uv[0] = (float)fb_w;
            tbq.fb_uv[1] = (float)fb_h;
            tbq.fb_uv[2] = 1.0f;
            tbq.fb_uv[3] = 1.0f;
            tbq.uv_off[2] = cr;
            tbq.uv_off[3] = w->alpha;
            tbq.extra[0] = 1.0f; /* mode 1: SDF textured blit */
            tbq.extra[1] = 1.0f; /* clip_top=1, clip_bottom=0 */
            record_quad(cmd, g_vk.pipe_blit_sdf, tb_slots[i]->desc_set, &tbq);
        }

        /* Pass 3d: Textured IOSurface window content with analytical SDF corner clip */
        if (win_slots[i] != NULL && win_slots[i]->desc_set != VK_NULL_HANDLE) {
            int32_t crop_top = 0, crop_bot = 0;
            uint32_t surf_h =
                (w->surface != NULL) ? (uint32_t)IOSurfaceGetHeight(w->surface) : (uint32_t)w->h;
            ca_alacritty_surface_crop(w->titled, (int32_t)surf_h, w->title, backing_scale,
                                      &crop_top, &crop_bot);
            float uv_off_y = 0.0f;
            float uv_scale_y = 1.0f;
            ca_surface_crop_uv_y(surf_h, crop_top, crop_bot, &uv_off_y, &uv_scale_y);
            sl_vk_quad_pc_t wb = {0};
            wb.rect[0] = (float)w->x;
            wb.rect[1] = (float)w->y;
            wb.rect[2] = (float)w->w;
            wb.rect[3] = (float)w->h;
            wb.fb_uv[0] = (float)fb_w;
            wb.fb_uv[1] = (float)fb_h;
            wb.fb_uv[2] = 1.0f;
            wb.fb_uv[3] = uv_scale_y;
            wb.uv_off[1] = uv_off_y;
            wb.uv_off[2] = cr;
            wb.uv_off[3] = w->alpha;
            wb.extra[0] = 1.0f; /* mode 1: SDF textured blit */
            wb.extra[1] =
                (float)((w->titled ? 0 : 1) | 2); /* clip_bottom always, clip_top if untitled */
            record_quad(cmd, g_vk.pipe_blit_sdf, win_slots[i]->desc_set, &wb);
        }

        /* Pass 3e: Gaussian shadow, 1px dark outer rim and 2px-at-2x bright inner
         * rim drawn over the content with the same combined formula as software.
         * Content-shaped transparent windows sample a cached premultiplied
         * alpha-shape layer instead of the rounded-rectangle formula. */
        if (has_shadow) {
            int alpha_shape = sl_shadow_uses_alpha_shape(w->titled, w->opaque, has_backdrop,
                                                         w->backdrop_corner_radius, cr);
            sl_clip_rect_t sb;
            sl_shadow_bounds(&sh_params, backing_scale, w->x, top_y, w->w, full_h, &sb);
            if (vk_shadow_rect_visible(&sb, clips, nclips, fb_w, fb_h)) {
                if (alpha_shape) {
                    sl_vk_shadow_slot_t *ss =
                        acquire_alpha_shadow(w, &sh_params, w->alpha, backing_scale);
                    if (ss != NULL && ss->desc_set != VK_NULL_HANDLE) {
                        sl_vk_quad_pc_t sh = {0};
                        sh.rect[0] = (float)sb.x0;
                        sh.rect[1] = (float)sb.y0;
                        sh.rect[2] = (float)ss->w;
                        sh.rect[3] = (float)ss->h;
                        /* quad.vert computes clip-space NDC from fb_uv.xy and
                         * v_uv from uv_off.xy + unit * fb_uv.zw. The vertex
                         * stage needs the real framebuffer dimensions; leaving
                         * these at 1x1 pushes the shadow layer off-screen. */
                        sh.fb_uv[0] = (float)fb_w;
                        sh.fb_uv[1] = (float)fb_h;
                        sh.fb_uv[2] = 1.0f;
                        sh.fb_uv[3] = 1.0f;
                        sh.uv_off[3] = w->alpha;
                        sh.extra[0] = 5.0f; /* mode 5: premultiplied alpha-shape layer */
                        record_quad(cmd, g_vk.pipe_blit_sdf, ss->desc_set, &sh);
                    }
                } else {
                    int32_t ml = w->x - sb.x0;
                    int32_t mt = top_y - sb.y0;
                    sl_vk_quad_pc_t sh = {0};
                    sh.rect[0] = (float)sb.x0;
                    sh.rect[1] = (float)sb.y0;
                    sh.rect[2] = (float)(sb.x1 - sb.x0);
                    sh.rect[3] = (float)(sb.y1 - sb.y0);
                    sh.fb_uv[0] = (float)fb_w;
                    sh.fb_uv[1] = (float)fb_h;
                    sh.uv_off[0] = (float)sh_params.offset_x * backing_scale;
                    sh.uv_off[1] = (float)sh_params.offset_y * backing_scale;
                    sh.uv_off[2] = cr;
                    sh.uv_off[3] = w->alpha;
                    sh.color[0] = (float)ml + (float)w->w * 0.5f;
                    sh.color[1] = (float)mt + (float)full_h * 0.5f;
                    sh.color[2] = (float)w->w * 0.5f;
                    sh.color[3] = (float)full_h * 0.5f;
                    sh.extra[0] = 3.0f; /* mode 3: combined shadow + rims */
                    sh.extra[1] = sl_shadow_sigma_px(sh_params.std_dev, backing_scale);
                    sh.extra[2] = sh_params.density;
                    sh.extra[3] = 0.0f;
                    sh.rim[0] = sh_params.rim_density;
                    sh.rim[1] = sh_params.inner_rim_density;
                    sh.rim[2] = sl_shadow_outer_rim_width_px(backing_scale);
                    sh.rim[3] = sl_shadow_inner_rim_width_px(backing_scale);
                    sh.colors[0] = (float)(sh_params.rim_color & 0xffffffu);
                    sh.colors[1] = (float)(sh_params.inner_rim_color & 0xffffffu);
                    sh.colors[2] = (float)(sh_params.flags &
                                           (SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM));
                    record_quad(cmd, g_vk.pipe_blit_sdf, g_vk.dummy_desc, &sh);
                }
            }
        }
    }

    vkCmdEndRenderPass(cmd);

    /* Pass 4 (P8-PERF-3): Per-rect vkCmdCopyImageToBuffer over clips[0..nclips-1]
     * with uint64_t overflow-safe bounds checks against fb_w/fb_h and readback_size. */
    VkBufferImageCopy copies[SL_VK_MAX_DIRTY_RECTS];
    struct {
        int32_t x0, y0;
        uint32_t w, h;
        uint64_t off;
    } copy_meta[SL_VK_MAX_DIRTY_RECTS];
    uint32_t copy_count = 0;
    uint64_t cur_off = 0;
    uint64_t frame_pixels = 0;

    int max_c = (nclips < SL_VK_MAX_DIRTY_RECTS) ? nclips : SL_VK_MAX_DIRTY_RECTS;
    for (int i = 0; i < max_c; i++) {
        int32_t rx0 = clips[i].x0;
        int32_t ry0 = clips[i].y0;
        int32_t rx1 = clips[i].x1;
        int32_t ry1 = clips[i].y1;
        if (rx0 < 0)
            rx0 = 0;
        if (ry0 < 0)
            ry0 = 0;
        if (rx1 > (int32_t)fb_w)
            rx1 = (int32_t)fb_w;
        if (ry1 > (int32_t)fb_h)
            ry1 = (int32_t)fb_h;
        if (rx0 >= rx1 || ry0 >= ry1)
            continue;
        uint32_t rw = (uint32_t)(rx1 - rx0);
        uint32_t rh = (uint32_t)(ry1 - ry0);
        uint64_t rect_px = (uint64_t)rw * (uint64_t)rh;
        uint64_t rect_bytes = rect_px * 4ULL;
        /* Align staging offset to 16 bytes for Vulkan bufferImageCopy optimality */
        uint64_t aligned_off = (cur_off + 15ULL) & ~15ULL;
        if (rect_bytes == 0 || aligned_off > (uint64_t)g_vk.readback_size ||
            rect_bytes > (uint64_t)g_vk.readback_size - aligned_off) {
            copy_count = 0;
            break;
        }
        memset(&copies[copy_count], 0, sizeof(copies[copy_count]));
        copies[copy_count].bufferOffset = (VkDeviceSize)aligned_off;
        copies[copy_count].bufferRowLength = rw;
        copies[copy_count].bufferImageHeight = rh;
        copies[copy_count].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copies[copy_count].imageSubresource.layerCount = 1;
        copies[copy_count].imageOffset.x = rx0;
        copies[copy_count].imageOffset.y = ry0;
        copies[copy_count].imageExtent.width = rw;
        copies[copy_count].imageExtent.height = rh;
        copies[copy_count].imageExtent.depth = 1;
        copy_meta[copy_count].x0 = rx0;
        copy_meta[copy_count].y0 = ry0;
        copy_meta[copy_count].w = rw;
        copy_meta[copy_count].h = rh;
        copy_meta[copy_count].off = aligned_off;
        copy_count++;
        cur_off = aligned_off + rect_bytes;
        frame_pixels += rect_px;
    }

    if (copy_count == 0) {
        uint32_t copy_w = (uint32_t)(ux1 - ux0);
        uint32_t copy_h = (uint32_t)(uy1 - uy0);
        uint64_t rect_px = (uint64_t)copy_w * (uint64_t)copy_h;
        if (rect_px * 4ULL > (uint64_t)g_vk.readback_size)
            return 0;
        memset(&copies[0], 0, sizeof(copies[0]));
        copies[0].bufferOffset = 0;
        copies[0].bufferRowLength = copy_w;
        copies[0].bufferImageHeight = copy_h;
        copies[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copies[0].imageSubresource.layerCount = 1;
        copies[0].imageOffset.x = ux0;
        copies[0].imageOffset.y = uy0;
        copies[0].imageExtent.width = copy_w;
        copies[0].imageExtent.height = copy_h;
        copies[0].imageExtent.depth = 1;
        copy_meta[0].x0 = ux0;
        copy_meta[0].y0 = uy0;
        copy_meta[0].w = copy_w;
        copy_meta[0].h = copy_h;
        copy_meta[0].off = 0;
        copy_count = 1;
        frame_pixels = rect_px;
    }

    cmd_image_barrier(cmd, g_vk.main_rt.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT);

    vkCmdCopyImageToBuffer(cmd, g_vk.main_rt.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           g_vk.readback_buf, copy_count, copies);

    cmd_image_barrier(cmd, g_vk.main_rt.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
        return 0;

    VkSubmitInfo si = {0};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkResetFences(g_vk.device, 1, &fence);
    if (vkQueueSubmit(g_vk.queue, 1, &si, fence) != VK_SUCCESS)
        return 0;
    g_vk.fence_submitted[slot_idx] = 1;
    if (vkWaitForFences(g_vk.device, 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
        return 0;
    g_vk.fence_submitted[slot_idx] = 0;

    /* Copy only each dirty rect's rows directly into dst_base (/dev/fb or surface) */
    const uint8_t *rb_base = (const uint8_t *)g_vk.readback_ptr;
    for (uint32_t i = 0; i < copy_count; i++) {
        const uint8_t *src = rb_base + copy_meta[i].off;
        size_t row_bytes = (size_t)copy_meta[i].w * 4u;
        for (uint32_t y = 0; y < copy_meta[i].h; y++) {
            memcpy(dst_base + (size_t)(copy_meta[i].y0 + (int32_t)y) * dst_stride +
                       (size_t)copy_meta[i].x0 * 4u,
                   src + (size_t)y * row_bytes, row_bytes);
        }
    }

    g_vk.stats.vk_frames++;
    g_vk.stats.dirty_pixels_copied += frame_pixels;
    g_vk.stats.readback_rects_count += copy_count;
    return 1;
}

int sl_vk_comp_is_active(void) {
    return g_vk.active;
}
const char *sl_vk_comp_backend_name(void) {
    return g_vk.backend_name;
}
const char *sl_vk_comp_scanout_mode_name(void) {
    return g_vk.scanout_mode;
}
size_t sl_vk_comp_blur_buffer_bytes(void) {
    return g_vk.stats.blur_buffer_bytes;
}

void sl_vk_comp_drop_blur_targets(void) {
    if (g_vk.active && g_vk.device != VK_NULL_HANDLE && g_vk.blur_targets_ready) {
        wait_all_frame_fences();
        destroy_blur_targets();
    }
}

void sl_vk_comp_get_stats(sl_vk_comp_stats_t *out) {
    if (out != NULL)
        *out = g_vk.stats;
}

void sl_vk_comp_destroy(void) {
    if (g_vk.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(g_vk.device);
        for (int i = 0; i < SL_VK_SURFACE_CACHE_MAX; i++)
            free_surf_slot(&g_vk.surf_cache[i]);
        for (int i = 0; i < SL_VK_TB_CACHE_MAX; i++)
            free_tb_slot(&g_vk.tb_cache[i]);
        for (int i = 0; i < SL_VK_SHADOW_CACHE_MAX; i++)
            free_shadow_slot(&g_vk.shadow_cache[i]);
        destroy_blur_targets();
        destroy_rt(&g_vk.main_rt);
        destroy_readback_buf();
        if (g_vk.wp_view != VK_NULL_HANDLE)
            vkDestroyImageView(g_vk.device, g_vk.wp_view, NULL);
        if (g_vk.wp_image != VK_NULL_HANDLE)
            vkDestroyImage(g_vk.device, g_vk.wp_image, NULL);
        if (g_vk.wp_mem != VK_NULL_HANDLE)
            vkFreeMemory(g_vk.device, g_vk.wp_mem, NULL);
        if (g_vk.dummy_view != VK_NULL_HANDLE)
            vkDestroyImageView(g_vk.device, g_vk.dummy_view, NULL);
        if (g_vk.dummy_image != VK_NULL_HANDLE)
            vkDestroyImage(g_vk.device, g_vk.dummy_image, NULL);
        if (g_vk.dummy_mem != VK_NULL_HANDLE)
            vkFreeMemory(g_vk.device, g_vk.dummy_mem, NULL);
        if (g_vk.pipe_blit_sdf != VK_NULL_HANDLE)
            vkDestroyPipeline(g_vk.device, g_vk.pipe_blit_sdf, NULL);
        if (g_vk.pipe_blur_down != VK_NULL_HANDLE)
            vkDestroyPipeline(g_vk.device, g_vk.pipe_blur_down, NULL);
        if (g_vk.pipe_blur_box != VK_NULL_HANDLE)
            vkDestroyPipeline(g_vk.device, g_vk.pipe_blur_box, NULL);
        if (g_vk.pipe_blur_up != VK_NULL_HANDLE)
            vkDestroyPipeline(g_vk.device, g_vk.pipe_blur_up, NULL);
        if (g_vk.rp_load != VK_NULL_HANDLE)
            vkDestroyRenderPass(g_vk.device, g_vk.rp_load, NULL);
        if (g_vk.rp_clear != VK_NULL_HANDLE)
            vkDestroyRenderPass(g_vk.device, g_vk.rp_clear, NULL);
        if (g_vk.pipe_layout != VK_NULL_HANDLE)
            vkDestroyPipelineLayout(g_vk.device, g_vk.pipe_layout, NULL);
        if (g_vk.desc_pool != VK_NULL_HANDLE)
            vkDestroyDescriptorPool(g_vk.device, g_vk.desc_pool, NULL);
        if (g_vk.desc_layout != VK_NULL_HANDLE)
            vkDestroyDescriptorSetLayout(g_vk.device, g_vk.desc_layout, NULL);
        if (g_vk.sampler != VK_NULL_HANDLE)
            vkDestroySampler(g_vk.device, g_vk.sampler, NULL);
        for (uint32_t i = 0; i < SL_VK_FRAME_SLOTS; i++) {
            if (g_vk.fences[i] != VK_NULL_HANDLE)
                vkDestroyFence(g_vk.device, g_vk.fences[i], NULL);
        }
        if (g_vk.upload_fence != VK_NULL_HANDLE)
            vkDestroyFence(g_vk.device, g_vk.upload_fence, NULL);
        if (g_vk.cmd_pool != VK_NULL_HANDLE)
            vkDestroyCommandPool(g_vk.device, g_vk.cmd_pool, NULL);
        vkDestroyDevice(g_vk.device, NULL);
    }
    if (g_vk.instance != VK_NULL_HANDLE)
        vkDestroyInstance(g_vk.instance, NULL);
    memset(&g_vk, 0, sizeof(g_vk));
    snprintf(g_vk.backend_name, sizeof(g_vk.backend_name), "cpu");
    snprintf(g_vk.scanout_mode, sizeof(g_vk.scanout_mode), "2d-fb");
}
