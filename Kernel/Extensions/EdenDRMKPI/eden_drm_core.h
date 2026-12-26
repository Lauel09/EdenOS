/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_drm_core.h - Hardware-independent GPU provider registry, fallback
 * coordinator, GEM object table, and fence synchronization engine (`GPU-2`).
 */

#ifndef EDEN_DRM_CORE_H
#define EDEN_DRM_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "eden/EdenGPUInterface.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eden_gpu_driver_ops {
    /* Display operations */
    int (*get_modes)(void *ctx, eden_gpu_mode_t *modes, uint32_t max_modes,
                     uint32_t *out_count);
    int (*set_mode)(void *ctx, uint32_t width, uint32_t height,
                    eden_gpu_mode_t *out_active);
    int (*flush_rect)(void *ctx, const eden_gpu_rect_t *rect);
    int (*set_refresh_suppression)(void *ctx, int suppress, int *out_prev);
    int (*cursor_update)(void *ctx, const eden_gpu_cursor_state_t *state);
    int (*cursor_move)(void *ctx, uint32_t x, uint32_t y);
    int (*cursor_set_image)(void *ctx, const uint32_t *bgra_pixels,
                            uint32_t width, uint32_t height);

    /* Backlight operations (optional) */
    int (*get_brightness)(void *ctx, eden_gpu_brightness_info_t *out_info);
    int (*set_brightness)(void *ctx, uint32_t normalized_level);

    /* GEM & command submission hooks (optional; core tracks handles/fences) */
    int (*gem_alloc)(void *ctx, uint64_t aligned_size, uint32_t flags,
                     uint64_t *out_gpu_va, void **out_priv);
    void (*gem_free)(void *ctx, void *priv, uint64_t gpu_va, uint64_t size);
    int (*execbuf)(void *ctx, const eden_gpu_execbuf_req_t *req,
                   uint64_t batch_gpu_va, uint64_t fence_seqno);
    int (*poll_fence)(void *ctx, uint64_t *out_completed_seqno);
    int (*reset_engine)(void *ctx);
} eden_gpu_driver_ops_t;

typedef struct eden_gpu_provider_desc {
    const char                 *name;
    eden_gpu_vendor_t           vendor;
    uint32_t                    pci_vendor_id;
    uint32_t                    pci_device_id;
    uint32_t                    priority;
    uint64_t                    caps;
    eden_gpu_mode_t             initial_mode;
    const eden_gpu_driver_ops_t *ops;
    void                       *ctx;
} eden_gpu_provider_desc_t;

typedef struct eden_drm_provider_slot {
    int                     in_use;
    int                     healthy;
    uint32_t                provider_id;
    eden_gpu_capabilities_t info;
    eden_gpu_mode_t         active_mode;
    eden_gpu_driver_ops_t   ops;
    void                   *ctx;
    uint32_t                reset_count;
    uint32_t                active_hangs;
    uint32_t                consecutive_errors;
} eden_drm_provider_slot_t;

typedef struct eden_drm_gem_object {
    int      in_use;
    uint32_t handle;
    uint32_t global_name;
    uint32_t refcount;
    uint32_t map_count;
    uint32_t flags;
    uint32_t owner_client;
    uint32_t provider_id;
    uint64_t size;
    uint64_t gpu_va;
    void    *driver_priv;
} eden_drm_gem_object_t;

typedef struct eden_drm_context {
    int      in_use;
    uint32_t ctx_id;
    uint32_t owner_client;
    uint32_t flags;
    uint32_t provider_id;
} eden_drm_context_t;

typedef struct eden_drm_core {
    eden_drm_provider_slot_t providers[EDEN_GPU_MAX_PROVIDERS];
    uint32_t                 next_provider_id;
    int32_t                  active_index; /* -1 when none registered */
    uint32_t                 fallback_count;

    eden_drm_gem_object_t    gems[EDEN_GPU_MAX_GEM_HANDLES];
    uint32_t                 next_gem_handle;
    uint32_t                 next_global_name;
    uint64_t                 next_fallback_va;

    eden_drm_context_t       contexts[EDEN_GPU_MAX_CONTEXTS];
    uint32_t                 next_ctx_id;

    uint64_t                 last_submitted_seqno;
    uint64_t                 last_completed_seqno;
} eden_drm_core_t;

/* Lifecycle */
void eden_drm_core_init(eden_drm_core_t *core);
void eden_drm_core_destroy(eden_drm_core_t *core);

/* Provider registration & active/fallback selection */
int eden_drm_register_provider(eden_drm_core_t *core,
                               const eden_gpu_provider_desc_t *desc,
                               uint32_t *out_provider_id);
int eden_drm_unregister_provider(eden_drm_core_t *core, uint32_t provider_id);
int eden_drm_mark_provider_failed(eden_drm_core_t *core, uint32_t provider_id);
int eden_drm_get_active_capabilities(const eden_drm_core_t *core,
                                     eden_gpu_capabilities_t *out_caps);
uint32_t eden_drm_get_active_provider_id(const eden_drm_core_t *core);

/* Display & backlight dispatch (with automatic fallback on fatal mode error) */
int eden_drm_validate_mode(uint32_t width, uint32_t height, uint32_t bpp);
int eden_drm_get_modes(eden_drm_core_t *core, eden_gpu_mode_t *modes,
                       uint32_t max_modes, uint32_t *out_count);
int eden_drm_set_mode(eden_drm_core_t *core, uint32_t width, uint32_t height,
                      eden_gpu_mode_t *out_active);
int eden_drm_flush_rect(eden_drm_core_t *core, const eden_gpu_rect_t *rect);
int eden_drm_set_refresh_suppression(eden_drm_core_t *core, int suppress,
                                     int *out_prev);
int eden_drm_cursor_update(eden_drm_core_t *core,
                           const eden_gpu_cursor_state_t *state);
int eden_drm_cursor_move(eden_drm_core_t *core, uint32_t x, uint32_t y);
int eden_drm_cursor_set_image(eden_drm_core_t *core,
                              const uint32_t *bgra_pixels, uint32_t width,
                              uint32_t height);
int eden_drm_get_brightness(eden_drm_core_t *core,
                            eden_gpu_brightness_info_t *out_info);
int eden_drm_set_brightness(eden_drm_core_t *core, uint32_t normalized_level);

/* GEM buffer memory management */
int eden_drm_gem_alloc(eden_drm_core_t *core, uint32_t owner_client,
                       const eden_gpu_gem_alloc_req_t *req,
                       eden_gpu_gem_alloc_resp_t *out_resp);
int eden_drm_gem_free(eden_drm_core_t *core, uint32_t owner_client,
                      uint32_t handle);
int eden_drm_gem_map(eden_drm_core_t *core, uint32_t owner_client,
                     uint32_t handle, uint64_t *out_gpu_va, uint64_t *out_size);
int eden_drm_gem_unmap(eden_drm_core_t *core, uint32_t owner_client,
                       uint32_t handle);
int eden_drm_gem_export(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t handle, uint32_t *out_global_name);
int eden_drm_gem_import(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t global_name, uint32_t *out_handle,
                        uint64_t *out_size);

/* Render contexts, command submission, fences & reset */
int eden_drm_ctx_create(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t flags, uint32_t *out_ctx_id);
int eden_drm_ctx_destroy(eden_drm_core_t *core, uint32_t owner_client,
                         uint32_t ctx_id);
int eden_drm_execbuf(eden_drm_core_t *core, uint32_t owner_client,
                     const eden_gpu_execbuf_req_t *req,
                     eden_gpu_execbuf_resp_t *out_resp);
void eden_drm_signal_fence(eden_drm_core_t *core, uint64_t completed_seqno);
int eden_drm_fence_poll(eden_drm_core_t *core, uint64_t seqno,
                        eden_gpu_fence_status_t *out_status);
int eden_drm_report_hang_and_reset(eden_drm_core_t *core);
int eden_drm_get_reset_stats(const eden_drm_core_t *core,
                             eden_gpu_reset_stats_t *out_stats);
void eden_drm_cleanup_client(eden_drm_core_t *core, uint32_t owner_client);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_DRM_CORE_H */
