/*
 * HB-P8-virtio-gpu-3d-probe.c - P8-GPU-2 end-to-end Vulkan 1.3 ICD loader,
 * Mesa Venus / SwiftShader auto-selection, SPIR-V compute + graphics triangle,
 * cross-process IOSurface <-> VkImage & OpenGL (CGLTexImageIOSurface2D) CRC
 * parity, and 100-cycle leak-free stress probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <OpenGL/CGLTypes.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <dlfcn.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <eden/eden_vk_loader.h>
#include <eden/eden_vk_iosurface.h>

extern char **environ;

/* Dynamic IOSurface declarations (linked via -framework IOSurface) */
typedef struct __IOSurface *IOSurfaceRef;
typedef uint32_t IOSurfaceID;
extern IOSurfaceRef IOSurfaceCreate(CFDictionaryRef properties);
extern IOSurfaceRef IOSurfaceLookup(IOSurfaceID csid);
extern IOSurfaceID IOSurfaceGetID(IOSurfaceRef buffer);
extern size_t IOSurfaceGetWidth(IOSurfaceRef buffer);
extern size_t IOSurfaceGetHeight(IOSurfaceRef buffer);
extern size_t IOSurfaceGetBytesPerRow(IOSurfaceRef buffer);
extern void *IOSurfaceGetBaseAddress(IOSurfaceRef buffer);
extern int IOSurfaceLock(IOSurfaceRef buffer, uint32_t options, uint32_t *seed);
extern int IOSurfaceUnlock(IOSurfaceRef buffer, uint32_t options, uint32_t *seed);

extern int CGLGetLastIOSurfaceImportZeroCopy(void);

/* IOVirtIOGPU selectors (from VirtIOGPUProtocol.h) */
#define VIO_F_RESOURCE_BLOB (1u << 3)
enum {
    VIO_SEL_GET_FEATURES     = 10,
    VIO_SEL_CREATE_BLOB      = 12,
    VIO_SEL_DESTROY_RESOURCE = 13,
    VIO_SEL_MAP_BLOB         = 14,
    VIO_SEL_UNMAP_BLOB       = 15,
};

static int g_fails = 0;

static void check_pass(const char *tag, const char *detail)
{
    printf("PROBE_PASS %s %s\n", tag, detail ? detail : "ok");
    fflush(stdout);
}

static void check_fail(const char *tag, const char *detail)
{
    printf("PROBE_FAIL %s %s\n", tag, detail ? detail : "failed");
    fflush(stdout);
    g_fails++;
}

static uint32_t crc32_bytes(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

/* =========================================================================
 * Spec-valid SPIR-V 1.0 shaders (no runtime shader compiler needed)
 * ========================================================================= */

#define SPV_OP(op, wc) (((uint32_t)(wc) << 16) | (uint32_t)(op))

/* Vertex shader:
 *   layout(location=0) in vec2 inPos;
 *   layout(location=1) in vec4 inColor;
 *   layout(location=0) out vec4 outColor;
 *   void main() {
 *       gl_Position = vec4(inPos.x, inPos.y, 0.0, 1.0);
 *       outColor = inColor;
 *   }
 */
static const uint32_t kVertSpv[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 32u, 0u,
    SPV_OP(17, 2), 1u,                                 /* OpCapability Shader */
    SPV_OP(14, 3), 0u, 1u,                             /* OpMemoryModel Logical GLSL450 */
    SPV_OP(15, 9), 0u, 1u, 0x6E69616Du, 0u, 18u, 20u, 22u, 24u, /* OpEntryPoint Vertex %1 "main" %gl_Position %outColor %inPos %inColor */
    SPV_OP(71, 4), 18u, 11u, 0u,                       /* OpDecorate %18 BuiltIn Position */
    SPV_OP(71, 4), 20u, 30u, 0u,                       /* OpDecorate %20 Location 0 (outColor) */
    SPV_OP(71, 4), 22u, 30u, 0u,                       /* OpDecorate %22 Location 0 (inPos) */
    SPV_OP(71, 4), 24u, 30u, 1u,                       /* OpDecorate %24 Location 1 (inColor) */

    SPV_OP(19, 2), 2u,                                 /* %2 = OpTypeVoid */
    SPV_OP(33, 3), 3u, 2u,                             /* %3 = OpTypeFunction %2 */
    SPV_OP(22, 3), 4u, 32u,                            /* %4 = OpTypeFloat 32 */
    SPV_OP(23, 4), 5u, 4u, 2u,                         /* %5 = OpTypeVector %4 2 (vec2) */
    SPV_OP(23, 4), 6u, 4u, 4u,                         /* %6 = OpTypeVector %4 4 (vec4) */
    SPV_OP(32, 4), 7u, 3u, 6u,                         /* %7 = OpTypePointer Output %6 */
    SPV_OP(32, 4), 8u, 1u, 5u,                         /* %8 = OpTypePointer Input %5 */
    SPV_OP(32, 4), 9u, 1u, 6u,                         /* %9 = OpTypePointer Input %6 */
    SPV_OP(43, 4), 4u, 10u, 0x00000000u,               /* %10 = float 0.0 */
    SPV_OP(43, 4), 4u, 11u, 0x3F800000u,               /* %11 = float 1.0 */

    SPV_OP(59, 4), 7u, 18u, 3u,                        /* %18 = OpVariable Output (gl_Position) */
    SPV_OP(59, 4), 7u, 20u, 3u,                        /* %20 = OpVariable Output (outColor) */
    SPV_OP(59, 4), 8u, 22u, 1u,                        /* %22 = OpVariable Input (inPos) */
    SPV_OP(59, 4), 9u, 24u, 1u,                        /* %24 = OpVariable Input (inColor) */

    SPV_OP(54, 5), 2u, 1u, 0u, 3u,                     /* %1 = OpFunction void None %3 */
    SPV_OP(248, 2), 25u,                               /* %25 = OpLabel */
    SPV_OP(61, 4), 5u, 26u, 22u,                       /* %26 = OpLoad %vec2 %inPos */
    SPV_OP(81, 5), 4u, 27u, 26u, 0u,                   /* %27 = OpCompositeExtract %float %26 0 */
    SPV_OP(81, 5), 4u, 28u, 26u, 1u,                   /* %28 = OpCompositeExtract %float %26 1 */
    SPV_OP(80, 7), 6u, 29u, 27u, 28u, 10u, 11u,        /* %29 = OpCompositeConstruct %vec4 %x %y 0.0 1.0 */
    SPV_OP(62, 3), 18u, 29u,                           /* OpStore %gl_Position %29 */
    SPV_OP(61, 4), 6u, 30u, 24u,                       /* %30 = OpLoad %vec4 %inColor */
    SPV_OP(62, 3), 20u, 30u,                           /* OpStore %outColor %30 */
    SPV_OP(253, 1),                                    /* OpReturn */
    SPV_OP(56, 1),                                     /* OpFunctionEnd */
};

/* Fragment shader:
 *   layout(location=0) in vec4 inColor;
 *   layout(location=0) out vec4 outColor;
 *   void main() { outColor = inColor; }
 */
static const uint32_t kFragSpv[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 14u, 0u,
    SPV_OP(17, 2), 1u,                                 /* OpCapability Shader */
    SPV_OP(14, 3), 0u, 1u,                             /* OpMemoryModel Logical GLSL450 */
    SPV_OP(15, 7), 4u, 1u, 0x6E69616Du, 0u, 8u, 9u,    /* OpEntryPoint Fragment %1 "main" %8 %9 */
    SPV_OP(16, 3), 1u, 7u,                             /* OpExecutionMode %1 OriginUpperLeft */
    SPV_OP(71, 4), 8u, 30u, 0u,                        /* OpDecorate %8 Location 0 (outColor) */
    SPV_OP(71, 4), 9u, 30u, 0u,                        /* OpDecorate %9 Location 0 (inColor) */

    SPV_OP(19, 2), 2u,                                 /* %2 = OpTypeVoid */
    SPV_OP(33, 3), 3u, 2u,                             /* %3 = OpTypeFunction %2 */
    SPV_OP(22, 3), 4u, 32u,                            /* %4 = OpTypeFloat 32 */
    SPV_OP(23, 4), 5u, 4u, 4u,                         /* %5 = OpTypeVector %4 4 */
    SPV_OP(32, 4), 6u, 3u, 5u,                         /* %6 = OpTypePointer Output %5 */
    SPV_OP(32, 4), 7u, 1u, 5u,                         /* %7 = OpTypePointer Input %5 */
    SPV_OP(59, 4), 6u, 8u, 3u,                         /* %8 = OpVariable Output */
    SPV_OP(59, 4), 7u, 9u, 1u,                         /* %9 = OpVariable Input */

    SPV_OP(54, 5), 2u, 1u, 0u, 3u,                     /* %1 = OpFunction void None %3 */
    SPV_OP(248, 2), 10u,                               /* %10 = OpLabel */
    SPV_OP(61, 4), 5u, 11u, 9u,                        /* %11 = OpLoad %vec4 %inColor */
    SPV_OP(62, 3), 8u, 11u,                            /* OpStore %outColor %11 */
    SPV_OP(253, 1),                                    /* OpReturn */
    SPV_OP(56, 1),                                     /* OpFunctionEnd */
};

/* Compute shader:
 *   layout(local_size_x=1, local_size_y=1, local_size_z=1) in;
 *   layout(set=0, binding=0) buffer Buf { uint data[]; };
 *   void main() {
 *       uint idx = gl_GlobalInvocationID.x;
 *       data[idx] = (data[idx] ^ 0xA5A55A5Au) + idx * 17u;
 *   }
 */
static const uint32_t kCompSpv[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 30u, 0u,
    SPV_OP(17, 2), 1u,                                 /* OpCapability Shader */
    SPV_OP(14, 3), 0u, 1u,                             /* OpMemoryModel Logical GLSL450 */
    SPV_OP(15, 6), 5u, 1u, 0x6E69616Du, 0u, 11u,       /* OpEntryPoint GLCompute %1 "main" %gl_GlobalInvocationID */
    SPV_OP(16, 6), 1u, 17u, 1u, 1u, 1u,                /* OpExecutionMode %1 LocalSize 1 1 1 */
    SPV_OP(71, 4), 6u, 6u, 4u,                         /* OpDecorate %6 ArrayStride 4 */
    SPV_OP(72, 5), 7u, 0u, 35u, 0u,                    /* OpMemberDecorate %7 0 Offset 0 */
    SPV_OP(71, 3), 7u, 3u,                             /* OpDecorate %7 BufferBlock */
    SPV_OP(71, 4), 9u, 34u, 0u,                        /* OpDecorate %9 DescriptorSet 0 */
    SPV_OP(71, 4), 9u, 33u, 0u,                        /* OpDecorate %9 Binding 0 */
    SPV_OP(71, 4), 11u, 11u, 28u,                      /* OpDecorate %11 BuiltIn GlobalInvocationId */

    SPV_OP(19, 2), 2u,                                 /* %2 = OpTypeVoid */
    SPV_OP(33, 3), 3u, 2u,                             /* %3 = OpTypeFunction %2 */
    SPV_OP(21, 4), 4u, 32u, 0u,                        /* %4 = OpTypeInt 32 0 (uint) */
    SPV_OP(23, 4), 5u, 4u, 3u,                         /* %5 = OpTypeVector %4 3 (uvec3) */
    SPV_OP(29, 3), 6u, 4u,                             /* %6 = OpTypeRuntimeArray %4 */
    SPV_OP(30, 3), 7u, 6u,                             /* %7 = OpTypeStruct %6 */
    SPV_OP(32, 4), 8u, 2u, 7u,                         /* %8 = OpTypePointer Uniform %7 */
    SPV_OP(59, 4), 8u, 9u, 2u,                         /* %9 = OpVariable Uniform (buf) */
    SPV_OP(32, 4), 10u, 1u, 5u,                        /* %10 = OpTypePointer Input %5 */
    SPV_OP(59, 4), 10u, 11u, 1u,                       /* %11 = OpVariable Input (gl_GlobalInvocationID) */
    SPV_OP(32, 4), 12u, 1u, 4u,                        /* %12 = OpTypePointer Input %4 */
    SPV_OP(32, 4), 13u, 2u, 4u,                        /* %13 = OpTypePointer Uniform %4 */
    SPV_OP(43, 4), 4u, 14u, 0u,                        /* %14 = uint 0 */
    SPV_OP(43, 4), 4u, 15u, 0xA5A55A5Au,               /* %15 = uint 0xA5A55A5A */
    SPV_OP(43, 4), 4u, 16u, 17u,                       /* %16 = uint 17 */

    SPV_OP(54, 5), 2u, 1u, 0u, 3u,                     /* %1 = OpFunction void None %3 */
    SPV_OP(248, 2), 17u,                               /* %17 = OpLabel */
    SPV_OP(65, 5), 12u, 18u, 11u, 14u,                 /* %18 = OpAccessChain %ptr_in_uint %11 0 */
    SPV_OP(61, 4), 4u, 19u, 18u,                       /* %19 = OpLoad %uint %18 (idx) */
    SPV_OP(65, 6), 13u, 20u, 9u, 14u, 19u,             /* %20 = OpAccessChain %ptr_uni_uint %9 0 %idx */
    SPV_OP(61, 4), 4u, 21u, 20u,                       /* %21 = OpLoad %uint %20 (val) */
    SPV_OP(198, 5), 4u, 22u, 21u, 15u,                 /* %22 = OpBitwiseXor %uint %21 0xA5A55A5A */
    SPV_OP(132, 5), 4u, 23u, 19u, 16u,                 /* %23 = OpIMul %uint %idx 17 */
    SPV_OP(128, 5), 4u, 24u, 22u, 23u,                 /* %24 = OpIAdd %uint %22 %23 */
    SPV_OP(62, 3), 20u, 24u,                           /* OpStore %20 %24 */
    SPV_OP(253, 1),                                    /* OpReturn */
    SPV_OP(56, 1),                                     /* OpFunctionEnd */
};

/* =========================================================================
 * Vulkan helpers
 * ========================================================================= */

typedef struct VkCtx {
    VkInstance instance;
    VkPhysicalDevice phys;
    VkPhysicalDeviceProperties props;
    VkDevice device;
    uint32_t qfam;
    VkQueue queue;
    VkCommandPool cmd_pool;
} VkCtx;

static uint32_t find_mem_type(VkPhysicalDevice phys, uint32_t type_bits,
                              VkMemoryPropertyFlags req)
{
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) &&
            (mp.memoryTypes[i].propertyFlags & req) == req)
            return i;
    }
    return UINT32_MAX;
}

static int vkctx_init(VkCtx *vc)
{
    memset(vc, 0, sizeof(*vc));

    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "HB-P8-virtio-gpu-3d-probe",
        .applicationVersion = 1,
        .pEngineName = "EdenOS",
        .engineVersion = 1,
        .apiVersion = VK_API_VERSION_1_2,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
    };
    if (vkCreateInstance(&ici, NULL, &vc->instance) != VK_SUCCESS)
        return -1;

    uint32_t pd_cnt = 0;
    if (vkEnumeratePhysicalDevices(vc->instance, &pd_cnt, NULL) != VK_SUCCESS || pd_cnt == 0) {
        vkDestroyInstance(vc->instance, NULL);
        vc->instance = VK_NULL_HANDLE;
        return -2;
    }
    VkPhysicalDevice pds[4];
    if (pd_cnt > 4) pd_cnt = 4;
    if (vkEnumeratePhysicalDevices(vc->instance, &pd_cnt, pds) != VK_SUCCESS) {
        vkDestroyInstance(vc->instance, NULL);
        vc->instance = VK_NULL_HANDLE;
        return -3;
    }
    vc->phys = pds[0];
    vkGetPhysicalDeviceProperties(vc->phys, &vc->props);

    uint32_t qf_cnt = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vc->phys, &qf_cnt, NULL);
    VkQueueFamilyProperties qfs[16];
    if (qf_cnt > 16) qf_cnt = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(vc->phys, &qf_cnt, qfs);
    vc->qfam = UINT32_MAX;
    for (uint32_t i = 0; i < qf_cnt; i++) {
        if ((qfs[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
            (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
            vc->qfam = i;
            break;
        }
    }
    if (vc->qfam == UINT32_MAX)
        vc->qfam = 0;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = vc->qfam,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &qci,
    };
    if (vkCreateDevice(vc->phys, &dci, NULL, &vc->device) != VK_SUCCESS) {
        vkDestroyInstance(vc->instance, NULL);
        vc->instance = VK_NULL_HANDLE;
        return -4;
    }
    vkGetDeviceQueue(vc->device, vc->qfam, 0, &vc->queue);

    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = vc->qfam,
    };
    if (vkCreateCommandPool(vc->device, &cpci, NULL, &vc->cmd_pool) != VK_SUCCESS) {
        vkDestroyDevice(vc->device, NULL);
        vkDestroyInstance(vc->instance, NULL);
        memset(vc, 0, sizeof(*vc));
        return -5;
    }
    return 0;
}

static void vkctx_fini(VkCtx *vc)
{
    if (vc->cmd_pool) vkDestroyCommandPool(vc->device, vc->cmd_pool, NULL);
    if (vc->device) vkDestroyDevice(vc->device, NULL);
    if (vc->instance) vkDestroyInstance(vc->instance, NULL);
    memset(vc, 0, sizeof(*vc));
}

static int create_host_buffer(VkCtx *vc, VkDeviceSize sz, VkBufferUsageFlags usage,
                              VkBuffer *out_buf, VkDeviceMemory *out_mem)
{
    VkBufferCreateInfo bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sz,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateBuffer(vc->device, &bci, NULL, out_buf) != VK_SUCCESS)
        return -1;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(vc->device, *out_buf, &mr);
    uint32_t mt = find_mem_type(vc->phys, mr.memoryTypeBits,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt == UINT32_MAX) {
        vkDestroyBuffer(vc->device, *out_buf, NULL);
        return -2;
    }
    VkMemoryAllocateInfo mai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    if (vkAllocateMemory(vc->device, &mai, NULL, out_mem) != VK_SUCCESS) {
        vkDestroyBuffer(vc->device, *out_buf, NULL);
        return -3;
    }
    if (vkBindBufferMemory(vc->device, *out_buf, *out_mem, 0) != VK_SUCCESS) {
        vkFreeMemory(vc->device, *out_mem, NULL);
        vkDestroyBuffer(vc->device, *out_buf, NULL);
        return -4;
    }
    return 0;
}

/* =========================================================================
 * Test (b): Vulkan Compute + Graphics Triangle Render & Readback
 * ========================================================================= */

static void test_vk_compute(VkCtx *vc)
{
    const uint32_t N = 64;
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (create_host_buffer(vc, N * sizeof(uint32_t),
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &buf, &mem) != 0) {
        check_fail("VK_COMPUTE", "buffer alloc failed");
        return;
    }

    uint32_t expected[64];
    void *mapped = NULL;
    vkMapMemory(vc->device, mem, 0, N * sizeof(uint32_t), 0, &mapped);
    uint32_t *u = (uint32_t *)mapped;
    for (uint32_t i = 0; i < N; i++) {
        uint32_t v = 0x10203040u + i * 0x01010101u;
        u[i] = v;
        expected[i] = (v ^ 0xA5A55A5Au) + i * 17u;
    }
    vkUnmapMemory(vc->device, mem);

    VkShaderModule sm = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo smci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(kCompSpv),
        .pCode = kCompSpv,
    };
    if (vkCreateShaderModule(vc->device, &smci, NULL, &sm) != VK_SUCCESS) {
        check_fail("VK_COMPUTE", "vkCreateShaderModule failed");
        goto cleanup;
    }

    VkDescriptorSetLayoutBinding dslb = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
    };
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorSetLayoutCreateInfo dslci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &dslb,
    };
    vkCreateDescriptorSetLayout(vc->device, &dslci, NULL, &dsl);

    VkPipelineLayout pl = VK_NULL_HANDLE;
    VkPipelineLayoutCreateInfo plci = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &dsl,
    };
    vkCreatePipelineLayout(vc->device, &plci, NULL, &pl);

    VkComputePipelineCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = sm,
            .pName = "main",
        },
        .layout = pl,
    };
    VkPipeline pipe = VK_NULL_HANDLE;
    if (vkCreateComputePipelines(vc->device, VK_NULL_HANDLE, 1, &cpci, NULL, &pipe) != VK_SUCCESS) {
        check_fail("VK_COMPUTE", "vkCreateComputePipelines failed");
        vkDestroyPipelineLayout(vc->device, pl, NULL);
        vkDestroyDescriptorSetLayout(vc->device, dsl, NULL);
        vkDestroyShaderModule(vc->device, sm, NULL);
        goto cleanup;
    }

    VkDescriptorPoolSize dps = { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 };
    VkDescriptorPool dp = VK_NULL_HANDLE;
    VkDescriptorPoolCreateInfo dpci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &dps,
    };
    vkCreateDescriptorPool(vc->device, &dpci, NULL, &dp);

    VkDescriptorSet ds = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo dsai = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = dp,
        .descriptorSetCount = 1,
        .pSetLayouts = &dsl,
    };
    vkAllocateDescriptorSets(vc->device, &dsai, &ds);

    VkDescriptorBufferInfo dbi = { buf, 0, N * sizeof(uint32_t) };
    VkWriteDescriptorSet wds = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = ds,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .pBufferInfo = &dbi,
    };
    vkUpdateDescriptorSets(vc->device, 1, &wds, 0, NULL);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = vc->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    vkAllocateCommandBuffers(vc->device, &cbai, &cmd);
    VkCommandBufferBeginInfo cbbi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cmd, &cbbi);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, NULL);
    vkCmdDispatch(cmd, N, 1, 1);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
    };
    vkQueueSubmit(vc->queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(vc->queue);

    vkMapMemory(vc->device, mem, 0, N * sizeof(uint32_t), 0, &mapped);
    uint32_t got_crc = crc32_bytes(mapped, N * sizeof(uint32_t));
    uint32_t exp_crc = crc32_bytes(expected, N * sizeof(uint32_t));
    int match = (memcmp(mapped, expected, N * sizeof(uint32_t)) == 0);
    vkUnmapMemory(vc->device, mem);

    char msg[128];
    snprintf(msg, sizeof(msg), "crc=0x%08x expected=0x%08x", got_crc, exp_crc);
    if (match)
        check_pass("VK_COMPUTE", msg);
    else
        check_fail("VK_COMPUTE", msg);

    vkFreeCommandBuffers(vc->device, vc->cmd_pool, 1, &cmd);
    vkDestroyDescriptorPool(vc->device, dp, NULL);
    vkDestroyPipeline(vc->device, pipe, NULL);
    vkDestroyPipelineLayout(vc->device, pl, NULL);
    vkDestroyDescriptorSetLayout(vc->device, dsl, NULL);
    vkDestroyShaderModule(vc->device, sm, NULL);
cleanup:
    vkFreeMemory(vc->device, mem, NULL);
    vkDestroyBuffer(vc->device, buf, NULL);
}

static void test_vk_triangle(VkCtx *vc)
{
    const uint32_t W = 64, H = 64;
    const VkDeviceSize img_bytes = (VkDeviceSize)W * H * 4;

    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory img_mem = VK_NULL_HANDLE;
    VkImageCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .extent = { W, H, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (vkCreateImage(vc->device, &ici, NULL, &img) != VK_SUCCESS) {
        check_fail("VK_TRIANGLE", "vkCreateImage failed");
        return;
    }
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(vc->device, img, &mr);
    uint32_t mt = find_mem_type(vc->phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) mt = find_mem_type(vc->phys, mr.memoryTypeBits, 0);
    VkMemoryAllocateInfo mai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mt,
    };
    vkAllocateMemory(vc->device, &mai, NULL, &img_mem);
    vkBindImageMemory(vc->device, img, img_mem, 0);

    VkImageView iv = VK_NULL_HANDLE;
    VkImageViewCreateInfo ivci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    vkCreateImageView(vc->device, &ivci, NULL, &iv);

    VkAttachmentDescription att = {
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    };
    VkAttachmentReference aref = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &aref,
    };
    VkRenderPass rp = VK_NULL_HANDLE;
    VkRenderPassCreateInfo rpci = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &att,
        .subpassCount = 1,
        .pSubpasses = &sub,
    };
    vkCreateRenderPass(vc->device, &rpci, NULL, &rp);

    VkFramebuffer fb = VK_NULL_HANDLE;
    VkFramebufferCreateInfo fbci = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = rp,
        .attachmentCount = 1,
        .pAttachments = &iv,
        .width = W,
        .height = H,
        .layers = 1,
    };
    vkCreateFramebuffer(vc->device, &fbci, NULL, &fb);

    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vsci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(kVertSpv),
        .pCode = kVertSpv,
    };
    VkShaderModuleCreateInfo fsci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(kFragSpv),
        .pCode = kFragSpv,
    };
    if (vkCreateShaderModule(vc->device, &vsci, NULL, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vc->device, &fsci, NULL, &fs) != VK_SUCCESS) {
        check_fail("VK_TRIANGLE", "shader module create failed");
        return;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main" },
    };

    typedef struct { float x, y, r, g, b, a; } Vertex;
    const Vertex verts[3] = {
        {  0.0f, -0.75f, 1.0f, 0.0f, 0.0f, 1.0f },
        {  0.75f, 0.75f, 0.0f, 1.0f, 0.0f, 1.0f },
        { -0.75f, 0.75f, 0.0f, 0.0f, 1.0f, 1.0f },
    };

    VkBuffer vbuf = VK_NULL_HANDLE, sbuf = VK_NULL_HANDLE;
    VkDeviceMemory vmem = VK_NULL_HANDLE, smem = VK_NULL_HANDLE;
    create_host_buffer(vc, sizeof(verts), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &vbuf, &vmem);
    void *vm = NULL;
    vkMapMemory(vc->device, vmem, 0, sizeof(verts), 0, &vm);
    memcpy(vm, verts, sizeof(verts));
    vkUnmapMemory(vc->device, vmem);

    create_host_buffer(vc, img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &sbuf, &smem);

    VkVertexInputBindingDescription vbind = { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription vattr[2] = {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 2 * sizeof(float) },
    };
    VkPipelineVertexInputStateCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &vbind,
        .vertexAttributeDescriptionCount = 2,
        .pVertexAttributeDescriptions = vattr,
    };
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkViewport vp = { 0.0f, 0.0f, (float)W, (float)H, 0.0f, 1.0f };
    VkRect2D sc = { { 0, 0 }, { W, H } };
    VkPipelineViewportStateCreateInfo vps = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .pViewports = &vp,
        .scissorCount = 1, .pScissors = &sc,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineColorBlendAttachmentState cba = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &cba,
    };

    VkPipelineLayout pl = VK_NULL_HANDLE;
    VkPipelineLayoutCreateInfo plci = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    vkCreatePipelineLayout(vc->device, &plci, NULL, &pl);

    VkGraphicsPipelineCreateInfo gpci = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vi,
        .pInputAssemblyState = &ia,
        .pViewportState = &vps,
        .pRasterizationState = &rs,
        .pMultisampleState = &ms,
        .pColorBlendState = &cb,
        .layout = pl,
        .renderPass = rp,
        .subpass = 0,
    };
    VkPipeline pipe = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(vc->device, VK_NULL_HANDLE, 1, &gpci, NULL, &pipe) != VK_SUCCESS) {
        check_fail("VK_TRIANGLE", "vkCreateGraphicsPipelines failed");
        goto cleanup;
    }

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = vc->cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    vkAllocateCommandBuffers(vc->device, &cbai, &cmd);
    VkCommandBufferBeginInfo cbbi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cmd, &cbbi);

    VkClearValue clear = { .color = { .float32 = { 0.05f, 0.05f, 0.1f, 1.0f } } };
    VkRenderPassBeginInfo rpbi = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = rp,
        .framebuffer = fb,
        .renderArea = { { 0, 0 }, { W, H } },
        .clearValueCount = 1,
        .pClearValues = &clear,
    };
    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vbuf, &off);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);

    VkBufferImageCopy bic = {
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { W, H, 1 },
    };
    vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sbuf, 1, &bic);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
    };
    vkQueueSubmit(vc->queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(vc->queue);

    void *pixels = NULL;
    vkMapMemory(vc->device, smem, 0, img_bytes, 0, &pixels);
    const uint8_t *px = (const uint8_t *)pixels;
    uint32_t tri_crc = crc32_bytes(px, img_bytes);
    const uint8_t *cent = px + ((H / 2) * W + (W / 2)) * 4;
    const uint8_t *bg = px;
    /* BGRA layout: cent[2]=R, cent[1]=G, cent[0]=B */
    int ok = (cent[2] > 40 && cent[1] > 40 && cent[0] > 40 &&
              bg[2] < 30 && bg[1] < 30 && bg[0] > 15 && bg[0] < 45);
    char msg[160];
    snprintf(msg, sizeof(msg),
             "crc=0x%08x cent_rgb=(%u,%u,%u) bg_rgb=(%u,%u,%u)",
             tri_crc, cent[2], cent[1], cent[0], bg[2], bg[1], bg[0]);
    if (ok)
        check_pass("VK_TRIANGLE_RENDER", msg);
    else
        check_fail("VK_TRIANGLE_RENDER", msg);
    vkUnmapMemory(vc->device, smem);

    vkFreeCommandBuffers(vc->device, vc->cmd_pool, 1, &cmd);
    vkDestroyPipeline(vc->device, pipe, NULL);
cleanup:
    vkDestroyPipelineLayout(vc->device, pl, NULL);
    vkDestroyShaderModule(vc->device, fs, NULL);
    vkDestroyShaderModule(vc->device, vs, NULL);
    vkFreeMemory(vc->device, smem, NULL);
    vkDestroyBuffer(vc->device, sbuf, NULL);
    vkFreeMemory(vc->device, vmem, NULL);
    vkDestroyBuffer(vc->device, vbuf, NULL);
    vkDestroyFramebuffer(vc->device, fb, NULL);
    vkDestroyRenderPass(vc->device, rp, NULL);
    vkDestroyImageView(vc->device, iv, NULL);
    vkFreeMemory(vc->device, img_mem, NULL);
    vkDestroyImage(vc->device, img, NULL);
}

/* =========================================================================
 * Helper: Create 64x64 BGRA IOSurface
 * ========================================================================= */

static IOSurfaceRef create_bgra_iosurface(uint32_t w, uint32_t h)
{
    int32_t wi = (int32_t)w, hi = (int32_t)h, bpe = 4;
    int32_t bpr = (int32_t)((w * 4u + 63u) & ~63u);
    int32_t pfmt = 0x42475241; /* 'BGRA' */

    CFStringRef keys[6] = {
        CFSTR("IOSurfaceWidth"),
        CFSTR("IOSurfaceHeight"),
        CFSTR("IOSurfaceBytesPerElement"),
        CFSTR("IOSurfaceBytesPerRow"),
        CFSTR("IOSurfacePixelFormat"),
        CFSTR("IOSurfaceIsGlobal"),
    };
    const void *vals[6] = {
        CFNumberCreate(NULL, kCFNumberSInt32Type, &wi),
        CFNumberCreate(NULL, kCFNumberSInt32Type, &hi),
        CFNumberCreate(NULL, kCFNumberSInt32Type, &bpe),
        CFNumberCreate(NULL, kCFNumberSInt32Type, &bpr),
        CFNumberCreate(NULL, kCFNumberSInt32Type, &pfmt),
        kCFBooleanTrue,
    };
    CFDictionaryRef dict = CFDictionaryCreate(
        NULL, (const void **)keys, vals, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(dict);
    for (int i = 0; i < 5; i++)
        CFRelease((CFTypeRef)vals[i]);
    return surf;
}

/* =========================================================================
 * Test (c): Cross-process IOSurface <-> VkImage & OpenGL roundtrip
 * ========================================================================= */

static int run_child_surface_check(IOSurfaceID sid, uint32_t expected_crc)
{
    VkCtx vc;
    if (vkctx_init(&vc) != 0) {
        check_fail("CHILD_VK_INIT", "vkctx_init failed in child");
        return 1;
    }

    /* 1. Cross-process Vulkan import via eden_vk_iosurface_import_by_id */
    EdenVkIOSurfaceImage binding;
    VkResult vr = eden_vk_iosurface_import_by_id(
        vc.phys, vc.device, sid,
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        &binding);
    if (vr != VK_SUCCESS) {
        check_fail("XPROC_IOSURFACE_VK", "eden_vk_iosurface_import_by_id failed");
        vkctx_fini(&vc);
        return 1;
    }

    vr = eden_vk_iosurface_sync_from_surface(vc.device, vc.queue, vc.cmd_pool, &binding);
    if (vr != VK_SUCCESS) {
        check_fail("XPROC_IOSURFACE_VK", "eden_vk_iosurface_sync_from_surface failed");
        eden_vk_iosurface_destroy(vc.device, &binding);
        vkctx_fini(&vc);
        return 1;
    }

    uint32_t W = binding.width, H = binding.height;
    VkDeviceSize bytes = (VkDeviceSize)W * H * 4;
    VkBuffer rbuf = VK_NULL_HANDLE;
    VkDeviceMemory rmem = VK_NULL_HANDLE;
    create_host_buffer(&vc, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &rbuf, &rmem);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = vc.cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    vkAllocateCommandBuffers(vc.device, &cbai, &cmd);
    VkCommandBufferBeginInfo cbbi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cmd, &cbbi);
    VkImageMemoryBarrier to_src = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_GENERAL,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .image = binding.image,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &to_src);
    VkBufferImageCopy bic = {
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { W, H, 1 },
    };
    vkCmdCopyImageToBuffer(cmd, binding.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbuf, 1, &bic);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
    };
    vkQueueSubmit(vc.queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(vc.queue);

    void *mapped = NULL;
    vkMapMemory(vc.device, rmem, 0, bytes, 0, &mapped);
    uint32_t vk_crc = crc32_bytes(mapped, bytes);
    vkUnmapMemory(vc.device, rmem);

    char msg[160];
    snprintf(msg, sizeof(msg), "sid=%u vk_crc=0x%08x expected=0x%08x path=%s",
             sid, vk_crc, expected_crc, eden_vk_iosurface_mode_name(binding.mode));
    if (vk_crc == expected_crc)
        check_pass("XPROC_IOSURFACE_VK", msg);
    else
        check_fail("XPROC_IOSURFACE_VK", msg);

    vkFreeCommandBuffers(vc.device, vc.cmd_pool, 1, &cmd);
    vkFreeMemory(vc.device, rmem, NULL);
    vkDestroyBuffer(vc.device, rbuf, NULL);
    eden_vk_iosurface_destroy(vc.device, &binding);
    vkctx_fini(&vc);

    /* 2. Cross-process OpenGL import via CGLTexImageIOSurface2D */
    IOSurfaceRef surf = IOSurfaceLookup(sid);
    if (!surf) {
        check_fail("XPROC_IOSURFACE_GL", "IOSurfaceLookup failed in child");
        return 1;
    }

    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAColorSize, 32,
        kCGLPFAAlphaSize, 8,
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        0
    };
    CGLPixelFormatObj pf = NULL;
    int npix = 0;
    CGLContextObj glctx = NULL;
    if (CGLChoosePixelFormat(attrs, &pf, &npix) != kCGLNoError ||
        CGLCreateContext(pf, NULL, &glctx) != kCGLNoError ||
        CGLSetCurrentContext(glctx) != kCGLNoError) {
        check_fail("XPROC_IOSURFACE_GL", "CGL context init failed");
        CFRelease(surf);
        return 1;
    }

    GLuint tex = 0, fbo = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    CGLError cerr = CGLTexImageIOSurface2D(
        glctx, GL_TEXTURE_2D, GL_RGBA8, (int)W, (int)H,
        GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, surf, 0);
    int gl_zc = CGLGetLastIOSurfaceImportZeroCopy();

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    uint8_t *gl_px = (uint8_t *)calloc(1, bytes);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, (int)W, (int)H, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, gl_px);
    uint32_t gl_crc = crc32_bytes(gl_px, bytes);
    free(gl_px);

    snprintf(msg, sizeof(msg), "sid=%u gl_crc=0x%08x expected=0x%08x path=%s",
             sid, gl_crc, expected_crc, gl_zc ? "venus_zero_copy" : "cpu_shared");
    if (cerr == kCGLNoError && gl_crc == expected_crc)
        check_pass("XPROC_IOSURFACE_GL", msg);
    else
        check_fail("XPROC_IOSURFACE_GL", msg);

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tex);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(glctx);
    CGLDestroyPixelFormat(pf);
    CFRelease(surf);

    return g_fails ? 1 : 0;
}

static void test_cross_process_iosurface(const char *self_path)
{
    const uint32_t W = 64, H = 64;
    IOSurfaceRef surf = create_bgra_iosurface(W, H);
    if (!surf) {
        check_fail("XPROC_IOSURFACE_SETUP", "IOSurfaceCreate failed");
        return;
    }

    uint32_t *ref = (uint32_t *)malloc((size_t)W * H * 4);
    IOSurfaceLock(surf, 0, NULL);
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    for (uint32_t y = 0; y < H; y++) {
        uint32_t *row = (uint32_t *)(base + y * bpr);
        for (uint32_t x = 0; x < W; x++) {
            uint8_t b = (uint8_t)((x * 4u + y) & 0xFFu);
            uint8_t g = (uint8_t)((y * 4u + 33u) & 0xFFu);
            uint8_t r = (uint8_t)(((x ^ y) * 3u + 17u) & 0xFFu);
            uint8_t a = 0xFFu;
            uint32_t px = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
            row[x] = px;
            ref[y * W + x] = px;
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);

    uint32_t src_crc = crc32_bytes(ref, (size_t)W * H * 4);
    free(ref);

    IOSurfaceID sid = IOSurfaceGetID(surf);
    char sid_str[32], crc_str[32];
    snprintf(sid_str, sizeof(sid_str), "%u", sid);
    snprintf(crc_str, sizeof(crc_str), "%u", src_crc);

    char *argv[] = { (char *)self_path, (char *)"--child-surface", sid_str, crc_str, NULL };
    pid_t pid = 0;
    int sp = posix_spawn(&pid, self_path, NULL, NULL, argv, environ);
    if (sp != 0) {
        check_fail("XPROC_IOSURFACE_SPAWN", "posix_spawn failed");
        CFRelease(surf);
        return;
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        check_fail("XPROC_IOSURFACE_CHILD", "child exited non-zero");
    }
    CFRelease(surf);
}

/* =========================================================================
 * Test (d): 100 create/destroy blob/context/surface stress cycles
 * ========================================================================= */

static io_connect_t open_virtio_gpu(void)
{
    io_connect_t conn = 0;
    io_service_t svc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (svc) {
        if (IOServiceOpen(svc, mach_task_self(), 0, &conn) != KERN_SUCCESS)
            conn = 0;
        IOObjectRelease(svc);
    }
    if (!conn) {
        svc = IOServiceGetMatchingService(
            kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
        if (svc) {
            if (IOServiceOpen(svc, mach_task_self(), 2, &conn) != KERN_SUCCESS)
                conn = 0;
            IOObjectRelease(svc);
        }
    }
    return conn;
}

static void test_stress_100_cycles(VkCtx *vc)
{
    io_connect_t vconn = open_virtio_gpu();
    uint64_t feat0[6] = {0};
    uint32_t cnt = 6;
    int has_vio = 0, has_blob = 0;
    uint64_t res_before = 0;
    if (vconn && IOConnectCallScalarMethod(vconn, VIO_SEL_GET_FEATURES,
                                           NULL, 0, feat0, &cnt) == KERN_SUCCESS && cnt >= 6) {
        has_vio = 1;
        has_blob = (feat0[0] & VIO_F_RESOURCE_BLOB) != 0;
        res_before = feat0[4];
    }

    int blob_cycles = 0;
    IOSurfaceID last_sid = 0;
    for (int i = 0; i < 100; i++) {
        IOSurfaceRef s = create_bgra_iosurface(64, 64);
        if (!s) {
            check_fail("STRESS_100_CYCLES", "IOSurfaceCreate failed during stress");
            if (vconn) IOServiceClose(vconn);
            return;
        }
        last_sid = IOSurfaceGetID(s);

        EdenVkIOSurfaceImage b;
        if (eden_vk_iosurface_import(vc->phys, vc->device, s,
                                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                     &b) != VK_SUCCESS) {
            check_fail("STRESS_100_CYCLES", "eden_vk_iosurface_import failed during stress");
            CFRelease(s);
            if (vconn) IOServiceClose(vconn);
            return;
        }
        eden_vk_iosurface_destroy(vc->device, &b);
        CFRelease(s);

        if (has_blob && vconn) {
            uint64_t cin[4] = { 1 /* GUEST */, 1 /* MAPPABLE */, 0, 4096 };
            uint64_t cout[2] = { 0 };
            uint32_t ccnt = 2;
            if (IOConnectCallScalarMethod(vconn, VIO_SEL_CREATE_BLOB,
                                          cin, 4, cout, &ccnt) == KERN_SUCCESS && cout[0] != 0) {
                uint64_t rid = cout[0];
                IOConnectCallScalarMethod(vconn, VIO_SEL_DESTROY_RESOURCE, &rid, 1, NULL, NULL);
                blob_cycles++;
            }
        }
    }

    /* 10 CGL context create/destroy cycles */
    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAColorSize, 32,
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        0
    };
    CGLPixelFormatObj pf = NULL;
    int npix = 0;
    CGLChoosePixelFormat(attrs, &pf, &npix);
    for (int i = 0; i < 10; i++) {
        CGLContextObj c = NULL;
        if (CGLCreateContext(pf, NULL, &c) != kCGLNoError) {
            check_fail("STRESS_100_CYCLES", "CGLCreateContext failed during stress");
            CGLDestroyPixelFormat(pf);
            if (vconn) IOServiceClose(vconn);
            return;
        }
        CGLDestroyContext(c);
    }
    CGLDestroyPixelFormat(pf);

    /* Verify 0 leaked IOSurface handles and 0 leaked VirtIO resources */
    IOSurfaceRef leak_check = IOSurfaceLookup(last_sid);
    int surf_leaked = (leak_check != NULL);
    if (leak_check) CFRelease(leak_check);

    uint64_t res_after = res_before;
    if (has_vio && vconn) {
        uint64_t feat1[6] = {0};
        cnt = 6;
        if (IOConnectCallScalarMethod(vconn, VIO_SEL_GET_FEATURES,
                                      NULL, 0, feat1, &cnt) == KERN_SUCCESS && cnt >= 6) {
            res_after = feat1[4];
        }
    }
    if (vconn) IOServiceClose(vconn);

    char msg[160];
    snprintf(msg, sizeof(msg),
             "cycles=100 blob_cycles=%d cgl_cycles=10 vio_res_before=%llu vio_res_after=%llu surf_leaked=%d",
             blob_cycles, (unsigned long long)res_before, (unsigned long long)res_after, surf_leaked);
    if (!surf_leaked && res_after == res_before)
        check_pass("STRESS_100_CYCLES", msg);
    else
        check_fail("STRESS_100_CYCLES", msg);
}

/* =========================================================================
 * Mode: --icd-override-check
 * ========================================================================= */

static int run_icd_override_check(void)
{
    const char *env = getenv("EDEN_VK_ICD");
    const char *name = eden_vk_loader_selected_icd_name();
    const char *path = eden_vk_loader_selected_icd_path();
    uint32_t ver = eden_vk_loader_icd_version();
    int venus_hw = eden_vk_loader_venus_available();

    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "icd-override-check",
        .apiVersion = VK_API_VERSION_1_2,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
    };
    VkInstance inst = VK_NULL_HANDLE;
    VkResult res = vkCreateInstance(&ici, NULL, &inst);
    uint32_t pd_cnt = 0;
    char dev_name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = "none";
    if (res == VK_SUCCESS && inst != VK_NULL_HANDLE) {
        if (vkEnumeratePhysicalDevices(inst, &pd_cnt, NULL) == VK_SUCCESS && pd_cnt > 0) {
            VkPhysicalDevice pd = VK_NULL_HANDLE;
            uint32_t one = 1;
            if (vkEnumeratePhysicalDevices(inst, &one, &pd) == VK_SUCCESS) {
                VkPhysicalDeviceProperties props;
                vkGetPhysicalDeviceProperties(pd, &props);
                snprintf(dev_name, sizeof(dev_name), "%s", props.deviceName);
            }
        }
        vkDestroyInstance(inst, NULL);
    }

    printf("ICD_OVERRIDE_RESULT env=%s selected=%s path=%s icd_ver=%u venus_hw=%d vk_res=%d pdevs=%u dev=\"%s\"\n",
           env ? env : "", name ? name : "none", path ? path : "",
           ver, venus_hw, (int)res, pd_cnt, dev_name);
    fflush(stdout);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--icd-override-check") == 0)
        return run_icd_override_check();

    if (argc >= 4 && strcmp(argv[1], "--child-surface") == 0) {
        IOSurfaceID sid = (IOSurfaceID)strtoul(argv[2], NULL, 10);
        uint32_t exp_crc = (uint32_t)strtoul(argv[3], NULL, 10);
        return run_child_surface_check(sid, exp_crc);
    }

    int venus_hw = eden_vk_loader_venus_available();
    const char *icd_name = eden_vk_loader_selected_icd_name();
    const char *icd_path = eden_vk_loader_selected_icd_path();
    uint32_t icd_ver = eden_vk_loader_icd_version();

    VkCtx vc;
    int rc = vkctx_init(&vc);
    if (rc != 0) {
        char err[128];
        snprintf(err, sizeof(err), "vkctx_init rc=%d icd=%s path=%s", rc, icd_name, icd_path);
        check_fail("VK_ICD_ENUM", err);
        printf("HB_P8_VIRTIO_GPU_3D_PROBE_DONE fails=%d\n", g_fails);
        return 1;
    }

    /* Refresh selected ICD in case auto-fallback occurred during vkCreateInstance */
    icd_name = eden_vk_loader_selected_icd_name();
    icd_path = eden_vk_loader_selected_icd_path();

    char msg[256];
    snprintf(msg, sizeof(msg),
             "icd=%s path=%s icd_ver=%u venus_hw=%d dev=\"%s\" type=%u api=%u.%u.%u",
             icd_name, icd_path, icd_ver, venus_hw, vc.props.deviceName,
             (unsigned)vc.props.deviceType,
             VK_VERSION_MAJOR(vc.props.apiVersion),
             VK_VERSION_MINOR(vc.props.apiVersion),
             VK_VERSION_PATCH(vc.props.apiVersion));
    if (venus_hw && strcmp(icd_name, "venus") != 0)
        check_fail("VK_ICD_ENUM", msg);
    else if (!venus_hw && strcmp(icd_name, "swiftshader") != 0 && strcmp(icd_name, "lavapipe") != 0)
        check_fail("VK_ICD_ENUM", msg);
    else
        check_pass("VK_ICD_ENUM", msg);

    test_vk_compute(&vc);
    test_vk_triangle(&vc);
    test_cross_process_iosurface(argv[0]);
    test_stress_100_cycles(&vc);

    vkctx_fini(&vc);
    printf("HB_P8_VIRTIO_GPU_3D_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return g_fails ? 1 : 0;
}
