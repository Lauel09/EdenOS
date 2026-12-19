/*
 * eden_vkmetal.h - Vulkan 1.x + Khronos glslang backend for EdenOS Metal.framework
 *
 * Thin C ABI bridging Objective-C Metal.framework to any standard Vulkan 1.x ICD
 * (SwiftShader, Mesa Lavapipe, or VirtIO-GPU Venus) and Khronos glslang SPIR-V.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDEN_VKM_MAX_BUFFERS   16
#define EDEN_VKM_MAX_TEXTURES   8

typedef struct eden_vkm_device          eden_vkm_device_t;
typedef struct eden_vkm_buffer          eden_vkm_buffer_t;
typedef struct eden_vkm_texture         eden_vkm_texture_t;
typedef struct eden_vkm_sampler         eden_vkm_sampler_t;
typedef struct eden_vkm_render_pipe     eden_vkm_render_pipe_t;
typedef struct eden_vkm_compute_pipe    eden_vkm_compute_pipe_t;

typedef enum {
    EDEN_VKM_STAGE_VERTEX   = 0,
    EDEN_VKM_STAGE_FRAGMENT = 1,
    EDEN_VKM_STAGE_COMPUTE  = 2,
} eden_vkm_stage_t;

typedef enum {
    EDEN_VKM_FMT_BGRA8_UNORM     = 44,  /* VK_FORMAT_B8G8R8A8_UNORM */
    EDEN_VKM_FMT_RGBA8_UNORM     = 37,  /* VK_FORMAT_R8G8R8A8_UNORM */
    EDEN_VKM_FMT_RGBA32_FLOAT    = 109, /* VK_FORMAT_R32G32B32A32_SFLOAT */
    EDEN_VKM_FMT_R32_FLOAT       = 100, /* VK_FORMAT_R32_SFLOAT */
    EDEN_VKM_FMT_R8_UNORM        = 9,   /* VK_FORMAT_R8_UNORM */
} eden_vkm_format_t;

typedef enum {
    EDEN_VKM_LOAD_DONT_CARE = 0,
    EDEN_VKM_LOAD_LOAD      = 1,
    EDEN_VKM_LOAD_CLEAR     = 2,
} eden_vkm_load_action_t;

typedef enum {
    EDEN_VKM_PRIM_POINT          = 0,
    EDEN_VKM_PRIM_LINE           = 1,
    EDEN_VKM_PRIM_LINE_STRIP     = 2,
    EDEN_VKM_PRIM_TRIANGLE       = 3,
    EDEN_VKM_PRIM_TRIANGLE_STRIP = 4,
} eden_vkm_prim_t;

typedef struct {
    char     device_name[256];
    char     icd_path[256];
    uint32_t api_version;
    uint32_t driver_version;
    uint32_t vendor_id;
    uint32_t device_id;
    uint32_t max_workgroup_size[3];
    uint32_t max_workgroup_invocations;
} eden_vkm_device_info_t;

typedef struct {
    eden_vkm_buffer_t *buffer;
    uint64_t           offset;
    uint64_t           length;
} eden_vkm_buffer_binding_t;

typedef struct {
    eden_vkm_texture_t *texture;
    eden_vkm_sampler_t *sampler;
} eden_vkm_texture_binding_t;

typedef struct {
    eden_vkm_render_pipe_t    *pipeline;
    eden_vkm_buffer_binding_t  vertex_buffers[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_buffer_binding_t  fragment_buffers[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_texture_binding_t fragment_textures[EDEN_VKM_MAX_TEXTURES];
    eden_vkm_prim_t            primitive_type;
    uint32_t                   vertex_start;
    uint32_t                   vertex_count;
    uint32_t                   instance_count;
    float                      vp_x, vp_y, vp_w, vp_h, vp_znear, vp_zfar;
    int                        has_viewport;
} eden_vkm_draw_call_t;

typedef struct {
    eden_vkm_texture_t    *color_target;
    eden_vkm_load_action_t load_action;
    float                  clear_color[4];
    int                    store_result;
    const eden_vkm_draw_call_t *draws;
    uint32_t               draw_count;
} eden_vkm_render_pass_t;

typedef struct {
    eden_vkm_compute_pipe_t   *pipeline;
    eden_vkm_buffer_binding_t  buffers[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_texture_binding_t textures[EDEN_VKM_MAX_TEXTURES];
    uint32_t                   group_count_x;
    uint32_t                   group_count_y;
    uint32_t                   group_count_z;
    uint32_t                   threads_per_group_x;
    uint32_t                   threads_per_group_y;
    uint32_t                   threads_per_group_z;
} eden_vkm_compute_dispatch_t;

/* Device */
eden_vkm_device_t *eden_vkm_device_create(char *err_buf, size_t err_cap);
void               eden_vkm_device_destroy(eden_vkm_device_t *dev);
int                eden_vkm_device_get_info(eden_vkm_device_t *dev, eden_vkm_device_info_t *out);

/* Buffers (host-visible, coherent VkBuffer) */
eden_vkm_buffer_t *eden_vkm_buffer_create(eden_vkm_device_t *dev, size_t length, const void *initial_data);
void               eden_vkm_buffer_destroy(eden_vkm_device_t *dev, eden_vkm_buffer_t *buf);
void              *eden_vkm_buffer_contents(eden_vkm_buffer_t *buf);
size_t             eden_vkm_buffer_length(eden_vkm_buffer_t *buf);

/* Textures (VkImage + VkImageView, optional external IOSurface host backing) */
eden_vkm_texture_t *eden_vkm_texture_create(eden_vkm_device_t *dev,
                                            uint32_t width, uint32_t height,
                                            eden_vkm_format_t fmt,
                                            void *external_ptr, size_t external_stride);
void                eden_vkm_texture_destroy(eden_vkm_device_t *dev, eden_vkm_texture_t *tex);
int                 eden_vkm_texture_upload(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                            uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                            const void *src, size_t bytes_per_row);
int                 eden_vkm_texture_readback(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                              uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                              void *dst, size_t bytes_per_row);

/* Samplers */
eden_vkm_sampler_t *eden_vkm_sampler_create(eden_vkm_device_t *dev,
                                            int linear_min, int linear_mag,
                                            int clamp_s, int clamp_t);
void                eden_vkm_sampler_destroy(eden_vkm_device_t *dev, eden_vkm_sampler_t *samp);

/* Shader compilation (MSL -> GLSL 450 -> Khronos glslang -> SPIR-V, or raw SPIR-V / MTLB) */
int  eden_vkm_compile_shader(const char *source, const char *entry_name,
                             eden_vkm_stage_t stage,
                             uint32_t **out_words, size_t *out_word_count,
                             char *err_buf, size_t err_cap);
int  eden_vkm_load_binary_shader(const void *data, size_t len, const char *entry_name,
                                 eden_vkm_stage_t stage,
                                 uint32_t **out_words, size_t *out_word_count,
                                 char *err_buf, size_t err_cap);
void eden_vkm_free_spirv(uint32_t *words);

/* Pipelines */
eden_vkm_render_pipe_t *eden_vkm_render_pipeline_create(eden_vkm_device_t *dev,
                                                        const uint32_t *vs_words, size_t vs_count,
                                                        const uint32_t *fs_words, size_t fs_count,
                                                        eden_vkm_format_t color_fmt,
                                                        int blend_enable,
                                                        char *err_buf, size_t err_cap);
void eden_vkm_render_pipeline_destroy(eden_vkm_device_t *dev, eden_vkm_render_pipe_t *pipe);

eden_vkm_compute_pipe_t *eden_vkm_compute_pipeline_create(eden_vkm_device_t *dev,
                                                          const uint32_t *cs_words, size_t cs_count,
                                                          char *err_buf, size_t err_cap);
void eden_vkm_compute_pipeline_destroy(eden_vkm_device_t *dev, eden_vkm_compute_pipe_t *pipe);

/* Execution */
int eden_vkm_execute_render(eden_vkm_device_t *dev, const eden_vkm_render_pass_t *pass,
                            char *err_buf, size_t err_cap);
int eden_vkm_execute_compute(eden_vkm_device_t *dev, const eden_vkm_compute_dispatch_t *dispatch,
                             char *err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif
