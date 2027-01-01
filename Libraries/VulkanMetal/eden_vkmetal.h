/*
 * eden_vkmetal.h - Upstream Darling Indium + Iridium (0BSD) Vulkan 1.3 bridge
 *                  for EdenOS Metal.framework
 *
 * Exposes a stable C ABI wrapping Darling Indium (Vulkan 1.3 Metal runtime with
 * timeline semaphores, dynamic rendering, heaps, depth/stencil, argument buffers)
 * and Darling Iridium (Apple MTLB/AIR LLVM bitcode -> SPIR-V 1.6 translator with
 * SHA-256 disk/memory cache), plus runtime MSL -> Indium SPIR-V lowering.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDEN_VKM_MAX_BUFFERS    31
#define EDEN_VKM_MAX_TEXTURES   31
#define EDEN_VKM_MAX_SAMPLERS   16
#define EDEN_VKM_MAX_VERT_ATTRS 31
#define EDEN_VKM_MAX_VERT_BUFS  31

typedef struct eden_vkm_device          eden_vkm_device_t;
typedef struct eden_vkm_buffer          eden_vkm_buffer_t;
typedef struct eden_vkm_texture         eden_vkm_texture_t;
typedef struct eden_vkm_sampler         eden_vkm_sampler_t;
typedef struct eden_vkm_depth_stencil   eden_vkm_depth_stencil_t;
typedef struct eden_vkm_heap            eden_vkm_heap_t;
typedef struct eden_vkm_library         eden_vkm_library_t;
typedef struct eden_vkm_function        eden_vkm_function_t;
typedef struct eden_vkm_arg_encoder     eden_vkm_arg_encoder_t;
typedef struct eden_vkm_render_pipe     eden_vkm_render_pipe_t;
typedef struct eden_vkm_compute_pipe    eden_vkm_compute_pipe_t;
typedef struct eden_vkm_cmd_queue       eden_vkm_cmd_queue_t;
typedef struct eden_vkm_cmd_buf         eden_vkm_cmd_buf_t;
typedef struct eden_vkm_render_enc      eden_vkm_render_enc_t;
typedef struct eden_vkm_compute_enc     eden_vkm_compute_enc_t;
typedef struct eden_vkm_blit_enc        eden_vkm_blit_enc_t;
typedef struct eden_vkm_event           eden_vkm_event_t;

typedef enum {
    EDEN_VKM_STAGE_VERTEX   = 1,
    EDEN_VKM_STAGE_FRAGMENT = 2,
    EDEN_VKM_STAGE_COMPUTE  = 3,
} eden_vkm_stage_t;

/* Matches Metal MTLPixelFormat values directly */
typedef enum {
    EDEN_VKM_FMT_INVALID        = 0,
    EDEN_VKM_FMT_R8_UNORM       = 10,
    EDEN_VKM_FMT_R32_FLOAT      = 55,
    EDEN_VKM_FMT_RGBA8_UNORM    = 70,
    EDEN_VKM_FMT_RGBA8_SRGB     = 71,
    EDEN_VKM_FMT_BGRA8_UNORM    = 80,
    EDEN_VKM_FMT_BGRA8_SRGB     = 81,
    EDEN_VKM_FMT_RGBA16_FLOAT   = 115,
    EDEN_VKM_FMT_RGBA32_FLOAT   = 125,
    EDEN_VKM_FMT_DEPTH32_FLOAT    = 252,
    EDEN_VKM_FMT_STENCIL8         = 253,
    EDEN_VKM_FMT_DEPTH24_STENCIL8 = 255,
    EDEN_VKM_FMT_DEPTH32_STENCIL8 = 260,
} eden_vkm_format_t;

typedef enum {
    EDEN_VKM_LOAD_DONT_CARE = 0,
    EDEN_VKM_LOAD_LOAD      = 1,
    EDEN_VKM_LOAD_CLEAR     = 2,
} eden_vkm_load_action_t;

typedef enum {
    EDEN_VKM_STORE_DONT_CARE = 0,
    EDEN_VKM_STORE_STORE     = 1,
} eden_vkm_store_action_t;

typedef enum {
    EDEN_VKM_PRIM_POINT          = 0,
    EDEN_VKM_PRIM_LINE           = 1,
    EDEN_VKM_PRIM_LINE_STRIP     = 2,
    EDEN_VKM_PRIM_TRIANGLE       = 3,
    EDEN_VKM_PRIM_TRIANGLE_STRIP = 4,
} eden_vkm_prim_t;

typedef enum {
    EDEN_VKM_COMPARE_NEVER         = 0,
    EDEN_VKM_COMPARE_LESS          = 1,
    EDEN_VKM_COMPARE_EQUAL         = 2,
    EDEN_VKM_COMPARE_LESS_EQUAL    = 3,
    EDEN_VKM_COMPARE_GREATER       = 4,
    EDEN_VKM_COMPARE_NOT_EQUAL     = 5,
    EDEN_VKM_COMPARE_GREATER_EQUAL = 6,
    EDEN_VKM_COMPARE_ALWAYS        = 7,
} eden_vkm_compare_fn_t;

typedef enum {
    EDEN_VKM_INDEX_UINT16 = 0,
    EDEN_VKM_INDEX_UINT32 = 1,
} eden_vkm_index_type_t;

typedef enum {
    EDEN_VKM_STORAGE_SHARED  = 0,
    EDEN_VKM_STORAGE_MANAGED = 1,
    EDEN_VKM_STORAGE_PRIVATE = 2,
} eden_vkm_storage_mode_t;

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
    uint64_t memory_hits;
    uint64_t disk_hits;
    uint64_t translations;
    uint64_t stored;
} eden_vkm_cache_stats_t;

typedef struct {
    uint32_t index;        /* Metal [[attribute(index)]] */
    uint32_t format;       /* Metal MTLVertexFormat enum value */
    uint32_t offset;
    uint32_t buffer_index;
} eden_vkm_vertex_attr_t;

typedef struct {
    uint32_t buffer_index;
    uint32_t stride;
    uint32_t step_function; /* 0=Constant, 1=PerVertex, 2=PerInstance */
    uint32_t step_rate;
} eden_vkm_vertex_layout_t;

#define EDEN_VKM_MAX_COLOR_ATTACHMENTS 8

/* Blend factors, operations and the write mask are Metal enum values. */
typedef struct {
    eden_vkm_format_t format;   /* EDEN_VKM_FMT_INVALID: no attachment */
    int               blend_enable;
    uint32_t          src_rgb, dst_rgb, op_rgb;
    uint32_t          src_alpha, dst_alpha, op_alpha;
    uint32_t          write_mask;
} eden_vkm_pipe_color_t;

typedef struct {
    eden_vkm_function_t *vs_fn;
    eden_vkm_function_t *fs_fn;
    eden_vkm_pipe_color_t colors[EDEN_VKM_MAX_COLOR_ATTACHMENTS];
    eden_vkm_format_t    depth_fmt;
    eden_vkm_format_t    stencil_fmt;
    uint32_t             attr_count;
    const eden_vkm_vertex_attr_t   *attrs;
    uint32_t             layout_count;
    const eden_vkm_vertex_layout_t *layouts;
} eden_vkm_render_pipe_desc_t;

typedef struct {
    eden_vkm_texture_t      *target;    /* NULL: no attachment */
    eden_vkm_load_action_t   load;
    eden_vkm_store_action_t  store;
    double                   clear[4];
    uint32_t                 level;
    uint32_t                 slice;
} eden_vkm_pass_color_t;

typedef struct {
    eden_vkm_pass_color_t    colors[EDEN_VKM_MAX_COLOR_ATTACHMENTS];

    eden_vkm_texture_t      *depth_target;
    eden_vkm_load_action_t   depth_load;
    eden_vkm_store_action_t  depth_store;
    double                   clear_depth;
    uint32_t                 depth_level;
    uint32_t                 depth_slice;

    eden_vkm_texture_t      *stencil_target;
    eden_vkm_load_action_t   stencil_load;
    eden_vkm_store_action_t  stencil_store;
    uint32_t                 clear_stencil;
    uint32_t                 stencil_level;
    uint32_t                 stencil_slice;

    eden_vkm_buffer_t       *visibility_result_buf;
} eden_vkm_render_pass_desc_t;

typedef void (*eden_vkm_completed_cb_t)(void *ctx);

/* Device & Cache Stats */
eden_vkm_device_t *eden_vkm_device_create(char *err_buf, size_t err_cap);
void               eden_vkm_device_destroy(eden_vkm_device_t *dev);
int                eden_vkm_device_get_info(eden_vkm_device_t *dev, eden_vkm_device_info_t *out);
void               eden_vkm_get_cache_stats(eden_vkm_cache_stats_t *out);

/* Buffers */
eden_vkm_buffer_t *eden_vkm_buffer_create(eden_vkm_device_t *dev, size_t length,
                                          const void *initial_data,
                                          eden_vkm_storage_mode_t storage_mode);
void               eden_vkm_buffer_destroy(eden_vkm_device_t *dev, eden_vkm_buffer_t *buf);
void              *eden_vkm_buffer_contents(eden_vkm_buffer_t *buf);
size_t             eden_vkm_buffer_length(eden_vkm_buffer_t *buf);

/* Textures (optional external IOSurface CPU backing pointer) */
eden_vkm_texture_t *eden_vkm_texture_create(eden_vkm_device_t *dev,
                                            uint32_t width, uint32_t height,
                                            eden_vkm_format_t fmt,
                                            uint32_t usage_flags,
                                            eden_vkm_storage_mode_t storage_mode,
                                            void *external_ptr, size_t external_stride);
eden_vkm_texture_t *eden_vkm_texture_create_ex(eden_vkm_device_t *dev,
                                               uint32_t texture_type,
                                               uint32_t width, uint32_t height, uint32_t depth,
                                               uint32_t mipmap_level_count, uint32_t array_length,
                                               eden_vkm_format_t fmt,
                                               uint32_t usage_flags,
                                               eden_vkm_storage_mode_t storage_mode,
                                               void *external_ptr, size_t external_stride);
void                eden_vkm_texture_destroy(eden_vkm_device_t *dev, eden_vkm_texture_t *tex);
int                 eden_vkm_texture_upload(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                            uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                            const void *src, size_t bytes_per_row);
int                 eden_vkm_texture_upload_ex(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                               uint32_t level, uint32_t slice,
                                               uint32_t x, uint32_t y, uint32_t z,
                                               uint32_t w, uint32_t h, uint32_t d,
                                               const void *src, size_t bytes_per_row,
                                               size_t bytes_per_image);
int                 eden_vkm_texture_readback(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                              uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                              void *dst, size_t bytes_per_row);
int                 eden_vkm_texture_readback_ex(eden_vkm_device_t *dev, eden_vkm_texture_t *tex,
                                                 uint32_t level, uint32_t slice,
                                                 uint32_t x, uint32_t y, uint32_t z,
                                                 uint32_t w, uint32_t h, uint32_t d,
                                                 void *dst, size_t bytes_per_row,
                                                 size_t bytes_per_image);
int                 eden_vkm_texture_sync_external(eden_vkm_device_t *dev, eden_vkm_texture_t *tex);

/* Zero-copy IOSurface <-> Metal texture bridge (Mach-port sharing + EdenSyncObj) */
eden_vkm_texture_t *eden_vkm_texture_create_from_iosurface(eden_vkm_device_t *dev,
                                                           void *iosurface_ref,
                                                           uint32_t usage_flags);
eden_vkm_texture_t *eden_vkm_texture_create_from_iosurface_mach_port(eden_vkm_device_t *dev,
                                                                     uint32_t mach_port,
                                                                     uint32_t usage_flags);
int                 eden_vkm_texture_is_zero_copy(eden_vkm_texture_t *tex);
uint32_t            eden_vkm_texture_get_virtio_res_id(eden_vkm_texture_t *tex);
uint32_t            eden_vkm_texture_get_sync_id(eden_vkm_texture_t *tex);
int                 eden_vkm_texture_signal_iosurface(eden_vkm_device_t *dev,
                                                      eden_vkm_texture_t *tex,
                                                      uint64_t fence_seq);
int                 eden_vkm_texture_wait_iosurface(eden_vkm_device_t *dev,
                                                    eden_vkm_texture_t *tex,
                                                    uint64_t target_seq,
                                                    uint32_t timeout_ms);
void                eden_vkm_shared_event_bind_eden_sync(eden_vkm_event_t *ev, uint32_t sync_id);
uint32_t            eden_vkm_shared_event_get_eden_sync_id(eden_vkm_event_t *ev);
uint32_t            eden_vkm_shared_event_export_sync_id(eden_vkm_event_t *ev);
eden_vkm_event_t   *eden_vkm_shared_event_import(eden_vkm_device_t *dev, uint32_t sync_id);

/* Samplers */
eden_vkm_sampler_t *eden_vkm_sampler_create(eden_vkm_device_t *dev,
                                            int linear_min, int linear_mag,
                                            int clamp_s, int clamp_t,
                                            int normalized_coords);
void                eden_vkm_sampler_destroy(eden_vkm_device_t *dev, eden_vkm_sampler_t *samp);

/* DepthStencilState */
typedef struct {
    int      enabled;
    uint32_t compare_fn;
    uint32_t stencil_fail_op;
    uint32_t depth_fail_op;
    uint32_t depth_stencil_pass_op;
    uint32_t read_mask;
    uint32_t write_mask;
} eden_vkm_stencil_desc_t;

eden_vkm_depth_stencil_t *eden_vkm_depth_stencil_create(eden_vkm_device_t *dev,
                                                        eden_vkm_compare_fn_t compare_fn,
                                                        int depth_write_enabled);
eden_vkm_depth_stencil_t *eden_vkm_depth_stencil_create_ex(eden_vkm_device_t *dev,
                                                           eden_vkm_compare_fn_t compare_fn,
                                                           int depth_write_enabled,
                                                           const eden_vkm_stencil_desc_t *front,
                                                           const eden_vkm_stencil_desc_t *back);
void                      eden_vkm_depth_stencil_destroy(eden_vkm_device_t *dev,
                                                         eden_vkm_depth_stencil_t *ds);

/* Heaps */
eden_vkm_heap_t    *eden_vkm_heap_create(eden_vkm_device_t *dev, size_t size,
                                         eden_vkm_storage_mode_t storage_mode);
void                eden_vkm_heap_destroy(eden_vkm_device_t *dev, eden_vkm_heap_t *heap);
size_t              eden_vkm_heap_size(eden_vkm_heap_t *heap);
size_t              eden_vkm_heap_used_size(eden_vkm_heap_t *heap);
eden_vkm_buffer_t  *eden_vkm_heap_new_buffer(eden_vkm_device_t *dev, eden_vkm_heap_t *heap,
                                             size_t length, eden_vkm_storage_mode_t storage_mode);
eden_vkm_texture_t *eden_vkm_heap_new_texture(eden_vkm_device_t *dev, eden_vkm_heap_t *heap,
                                              uint32_t width, uint32_t height,
                                              eden_vkm_format_t fmt, uint32_t usage_flags,
                                              eden_vkm_storage_mode_t storage_mode);

/* Libraries & Functions (.metallib AIR via Iridium + runtime MSL) */
eden_vkm_library_t  *eden_vkm_library_create_from_metallib(eden_vkm_device_t *dev,
                                                           const void *data, size_t len,
                                                           char *err_buf, size_t err_cap);
eden_vkm_library_t  *eden_vkm_library_create_from_source(eden_vkm_device_t *dev, const char *source,
                                                         const char *const *macro_names,
                                                         const char *const *macro_values, size_t macro_count,
                                                         char *err_buf, size_t err_cap);
void                 eden_vkm_library_destroy(eden_vkm_library_t *lib);
size_t               eden_vkm_library_function_count(eden_vkm_library_t *lib);
const char          *eden_vkm_library_function_name_at(eden_vkm_library_t *lib, size_t idx);
eden_vkm_function_t *eden_vkm_library_new_function(eden_vkm_library_t *lib,
                                                   const char *name,
                                                   char *err_buf, size_t err_cap);

/* A function constant's value. name NULL: set by index. type is an MTLDataType, bytes holds a value of it. */
typedef struct {
    const char *name;
    size_t      index;
    uint32_t    type;
    const void *bytes;
} eden_vkm_constant_t;
eden_vkm_function_t *eden_vkm_library_new_function_with_constants(eden_vkm_library_t *lib, const char *name,
                                                                  const eden_vkm_constant_t *constants, size_t count,
                                                                  char *err_buf, size_t err_cap);
void                 eden_vkm_function_destroy(eden_vkm_function_t *fn);
const char          *eden_vkm_function_name(eden_vkm_function_t *fn);
eden_vkm_stage_t     eden_vkm_function_stage(eden_vkm_function_t *fn);

/* ArgumentEncoder */
eden_vkm_arg_encoder_t *eden_vkm_arg_encoder_create(eden_vkm_function_t *fn, size_t buffer_index);
void                    eden_vkm_arg_encoder_destroy(eden_vkm_arg_encoder_t *enc);
size_t                  eden_vkm_arg_encoder_encoded_length(eden_vkm_arg_encoder_t *enc);
size_t                  eden_vkm_arg_encoder_alignment(eden_vkm_arg_encoder_t *enc);
void                    eden_vkm_arg_encoder_set_arg_buffer(eden_vkm_arg_encoder_t *enc,
                                                            eden_vkm_buffer_t *buf, size_t offset);
void                    eden_vkm_arg_encoder_set_buffer(eden_vkm_arg_encoder_t *enc,
                                                        eden_vkm_buffer_t *buf, size_t offset, size_t index);
void                    eden_vkm_arg_encoder_set_texture(eden_vkm_arg_encoder_t *enc,
                                                         eden_vkm_texture_t *tex, size_t index);
void                    eden_vkm_arg_encoder_set_sampler(eden_vkm_arg_encoder_t *enc,
                                                         eden_vkm_sampler_t *samp, size_t index);
void                   *eden_vkm_arg_encoder_constant_data(eden_vkm_arg_encoder_t *enc, size_t index);

/* Pipelines */
eden_vkm_render_pipe_t  *eden_vkm_render_pipeline_create(eden_vkm_device_t *dev,
                                                         const eden_vkm_render_pipe_desc_t *desc,
                                                         char *err_buf, size_t err_cap);
void                     eden_vkm_render_pipeline_destroy(eden_vkm_render_pipe_t *pipe);

eden_vkm_compute_pipe_t *eden_vkm_compute_pipeline_create(eden_vkm_device_t *dev,
                                                          eden_vkm_function_t *cs_fn,
                                                          char *err_buf, size_t err_cap);
void                     eden_vkm_compute_pipeline_destroy(eden_vkm_compute_pipe_t *pipe);
size_t                   eden_vkm_compute_pipeline_max_threads(eden_vkm_compute_pipe_t *pipe);

/* CommandQueue & CommandBuffer (async timeline semaphore completion) */
eden_vkm_cmd_queue_t *eden_vkm_queue_create(eden_vkm_device_t *dev);
void                  eden_vkm_queue_destroy(eden_vkm_cmd_queue_t *q);

eden_vkm_cmd_buf_t   *eden_vkm_cmdbuf_create(eden_vkm_cmd_queue_t *q);
void                  eden_vkm_cmdbuf_destroy(eden_vkm_cmd_buf_t *cb);
void                  eden_vkm_cmdbuf_add_completed_handler(eden_vkm_cmd_buf_t *cb,
                                                            eden_vkm_completed_cb_t cb_fn,
                                                            void *ctx);
void                  eden_vkm_cmdbuf_commit(eden_vkm_cmd_buf_t *cb);
void                  eden_vkm_cmdbuf_wait_until_completed(eden_vkm_cmd_buf_t *cb);
int                   eden_vkm_cmdbuf_encode_signal_event(eden_vkm_cmd_buf_t *cb,
                                                          eden_vkm_event_t *ev,
                                                          uint64_t value,
                                                          char *err_buf, size_t err_cap);
int                   eden_vkm_cmdbuf_encode_wait_event(eden_vkm_cmd_buf_t *cb,
                                                        eden_vkm_event_t *ev,
                                                        uint64_t value,
                                                        char *err_buf, size_t err_cap);

/* Events & SharedEvents (Vulkan timeline semaphores) */
typedef void (*eden_vkm_event_notify_cb_t)(void *ctx, uint64_t value);
eden_vkm_event_t *eden_vkm_event_create(eden_vkm_device_t *dev);
eden_vkm_event_t *eden_vkm_shared_event_create(eden_vkm_device_t *dev);
void              eden_vkm_event_destroy(eden_vkm_event_t *ev);
uint64_t          eden_vkm_shared_event_get_value(eden_vkm_event_t *ev);
void              eden_vkm_shared_event_set_value(eden_vkm_event_t *ev, uint64_t value);
int               eden_vkm_shared_event_wait(eden_vkm_event_t *ev, uint64_t value, uint64_t timeout_ms);
void              eden_vkm_shared_event_notify(eden_vkm_event_t *ev, uint64_t value,
                                               eden_vkm_event_notify_cb_t cb, void *ctx);

/* RenderCommandEncoder */
eden_vkm_render_enc_t *eden_vkm_render_enc_begin(eden_vkm_cmd_buf_t *cb,
                                                 const eden_vkm_render_pass_desc_t *desc,
                                                 char *err_buf, size_t err_cap);
void eden_vkm_render_enc_set_pipeline(eden_vkm_render_enc_t *enc, eden_vkm_render_pipe_t *pipe);
void eden_vkm_render_enc_set_depth_stencil(eden_vkm_render_enc_t *enc, eden_vkm_depth_stencil_t *ds);
void eden_vkm_render_enc_set_viewport(eden_vkm_render_enc_t *enc,
                                      double x, double y, double w, double h,
                                      double znear, double zfar);
void eden_vkm_render_enc_set_scissor(eden_vkm_render_enc_t *enc,
                                     uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void eden_vkm_render_enc_set_cull_mode(eden_vkm_render_enc_t *enc, uint32_t cull_mode);
void eden_vkm_render_enc_set_front_facing_winding(eden_vkm_render_enc_t *enc, uint32_t winding);
void eden_vkm_render_enc_set_triangle_fill_mode(eden_vkm_render_enc_t *enc, uint32_t fill_mode);
void eden_vkm_render_enc_set_depth_clip_mode(eden_vkm_render_enc_t *enc, uint32_t depth_clip_mode);
void eden_vkm_render_enc_set_depth_bias(eden_vkm_render_enc_t *enc,
                                        float depth_bias, float slope_scale, float clamp);
void eden_vkm_render_enc_set_blend_color(eden_vkm_render_enc_t *enc,
                                         float r, float g, float b, float a);
void eden_vkm_render_enc_set_stencil_ref(eden_vkm_render_enc_t *enc,
                                         uint32_t front, uint32_t back);
void eden_vkm_render_enc_set_visibility_result_mode(eden_vkm_render_enc_t *enc,
                                                    uint32_t mode, size_t offset);
void eden_vkm_render_enc_set_vertex_buffer(eden_vkm_render_enc_t *enc,
                                           eden_vkm_buffer_t *buf, size_t offset, size_t index);
void eden_vkm_render_enc_set_vertex_bytes(eden_vkm_render_enc_t *enc,
                                          const void *bytes, size_t length, size_t index);
void eden_vkm_render_enc_set_vertex_texture(eden_vkm_render_enc_t *enc,
                                            eden_vkm_texture_t *tex, size_t index);
void eden_vkm_render_enc_set_vertex_sampler(eden_vkm_render_enc_t *enc,
                                            eden_vkm_sampler_t *samp, size_t index);
void eden_vkm_render_enc_set_vertex_sampler_lod(eden_vkm_render_enc_t *enc,
                                                eden_vkm_sampler_t *samp,
                                                float lod_min, float lod_max, size_t index);
void eden_vkm_render_enc_set_fragment_buffer(eden_vkm_render_enc_t *enc,
                                             eden_vkm_buffer_t *buf, size_t offset, size_t index);
void eden_vkm_render_enc_set_fragment_bytes(eden_vkm_render_enc_t *enc,
                                            const void *bytes, size_t length, size_t index);
void eden_vkm_render_enc_set_fragment_texture(eden_vkm_render_enc_t *enc,
                                              eden_vkm_texture_t *tex, size_t index);
void eden_vkm_render_enc_set_fragment_sampler(eden_vkm_render_enc_t *enc,
                                              eden_vkm_sampler_t *samp, size_t index);
void eden_vkm_render_enc_set_fragment_sampler_lod(eden_vkm_render_enc_t *enc,
                                                  eden_vkm_sampler_t *samp,
                                                  float lod_min, float lod_max, size_t index);
void eden_vkm_render_enc_use_buffer(eden_vkm_render_enc_t *enc,
                                    eden_vkm_buffer_t *buf, uint32_t usage, uint32_t stages);
void eden_vkm_render_enc_use_texture(eden_vkm_render_enc_t *enc,
                                     eden_vkm_texture_t *tex, uint32_t usage, uint32_t stages);
void eden_vkm_render_enc_draw(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                              size_t vertex_start, size_t vertex_count, size_t instance_count,
                              size_t base_instance);
void eden_vkm_render_enc_draw_indexed(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                      size_t index_count, eden_vkm_index_type_t index_type,
                                      eden_vkm_buffer_t *index_buf, size_t index_offset,
                                      size_t instance_count, int64_t base_vertex, size_t base_instance);
void eden_vkm_render_enc_draw_indirect(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                       eden_vkm_buffer_t *indirect_buf, size_t indirect_offset);
void eden_vkm_render_enc_draw_indexed_indirect(eden_vkm_render_enc_t *enc, eden_vkm_prim_t prim,
                                               eden_vkm_index_type_t index_type,
                                               eden_vkm_buffer_t *index_buf, size_t index_offset,
                                               eden_vkm_buffer_t *indirect_buf, size_t indirect_offset);
void eden_vkm_render_enc_end(eden_vkm_render_enc_t *enc);

/* ComputeCommandEncoder */
eden_vkm_compute_enc_t *eden_vkm_compute_enc_begin(eden_vkm_cmd_buf_t *cb);
void eden_vkm_compute_enc_set_pipeline(eden_vkm_compute_enc_t *enc, eden_vkm_compute_pipe_t *pipe);
void eden_vkm_compute_enc_set_buffer(eden_vkm_compute_enc_t *enc,
                                     eden_vkm_buffer_t *buf, size_t offset, size_t index);
void eden_vkm_compute_enc_set_bytes(eden_vkm_compute_enc_t *enc,
                                    const void *bytes, size_t length, size_t index);
void eden_vkm_compute_enc_set_texture(eden_vkm_compute_enc_t *enc,
                                      eden_vkm_texture_t *tex, size_t index);
void eden_vkm_compute_enc_dispatch_threadgroups(eden_vkm_compute_enc_t *enc,
                                                size_t gx, size_t gy, size_t gz,
                                                size_t tx, size_t ty, size_t tz);
void eden_vkm_compute_enc_dispatch_threads(eden_vkm_compute_enc_t *enc,
                                           size_t gx, size_t gy, size_t gz,
                                           size_t tx, size_t ty, size_t tz);
void eden_vkm_compute_enc_end(eden_vkm_compute_enc_t *enc);

/* BlitCommandEncoder */
eden_vkm_blit_enc_t *eden_vkm_blit_enc_begin(eden_vkm_cmd_buf_t *cb);
void eden_vkm_blit_enc_copy_buffer(eden_vkm_blit_enc_t *enc,
                                   eden_vkm_buffer_t *src, size_t src_off,
                                   eden_vkm_buffer_t *dst, size_t dst_off,
                                   size_t size);
void eden_vkm_blit_enc_copy_texture(eden_vkm_blit_enc_t *enc,
                                    eden_vkm_texture_t *src, uint32_t sx, uint32_t sy,
                                    eden_vkm_texture_t *dst, uint32_t dx, uint32_t dy,
                                    uint32_t w, uint32_t h);
void eden_vkm_blit_enc_copy_texture_ex(eden_vkm_blit_enc_t *enc,
                                       eden_vkm_texture_t *src, uint32_t src_slice, uint32_t src_level,
                                       uint32_t sx, uint32_t sy, uint32_t sz,
                                       uint32_t w, uint32_t h, uint32_t d,
                                       eden_vkm_texture_t *dst, uint32_t dst_slice, uint32_t dst_level,
                                       uint32_t dx, uint32_t dy, uint32_t dz);
void eden_vkm_blit_enc_copy_buffer_to_texture(eden_vkm_blit_enc_t *enc,
                                              eden_vkm_buffer_t *src, size_t src_off,
                                              size_t src_bpr, size_t src_bpi,
                                              uint32_t w, uint32_t h, uint32_t d,
                                              eden_vkm_texture_t *dst, uint32_t dst_slice, uint32_t dst_level,
                                              uint32_t dx, uint32_t dy, uint32_t dz,
                                              uint32_t options);
void eden_vkm_blit_enc_copy_texture_to_buffer(eden_vkm_blit_enc_t *enc,
                                              eden_vkm_texture_t *src, uint32_t src_slice, uint32_t src_level,
                                              uint32_t sx, uint32_t sy, uint32_t sz,
                                              uint32_t w, uint32_t h, uint32_t d,
                                              eden_vkm_buffer_t *dst, size_t dst_off,
                                              size_t dst_bpr, size_t dst_bpi,
                                              uint32_t options);
void eden_vkm_blit_enc_fill_buffer(eden_vkm_blit_enc_t *enc,
                                   eden_vkm_buffer_t *buf, size_t offset, size_t length,
                                   uint8_t value);
void eden_vkm_blit_enc_generate_mipmaps(eden_vkm_blit_enc_t *enc, eden_vkm_texture_t *tex);
void eden_vkm_blit_enc_synchronize_buffer(eden_vkm_blit_enc_t *enc, eden_vkm_buffer_t *buf);
void eden_vkm_blit_enc_synchronize_texture(eden_vkm_blit_enc_t *enc, eden_vkm_texture_t *tex);
void eden_vkm_blit_enc_end(eden_vkm_blit_enc_t *enc);

#ifdef __cplusplus
}
#endif
