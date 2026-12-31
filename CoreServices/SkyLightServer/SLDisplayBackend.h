/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLDisplayBackend.h - Driver-neutral SkyLightServer display backend.
 *
 * Discovers display providers via IORegistry EdenDisplay / EdenGPUPriority
 * properties (no hardcoded service names), routes modeset, rect flush,
 * atomic page-flip, VBlank, and hardware cursor through EdenGPUInterface
 * with capability gating, negative-origin rect clipping, and wired runtime
 * fallback to firmware /dev/fb. Brightness belongs to IODisplay only.
 */

#ifndef SL_DISPLAY_BACKEND_H
#define SL_DISPLAY_BACKEND_H

#include <stddef.h>
#include <stdint.h>

#include <eden/EdenGPUInterface.h>

#ifndef SL_DISPLAY_HOST_MOCK
#include <IOKit/IOKitLib.h>
#else
typedef uint32_t io_connect_t;
#ifndef MACH_PORT_NULL
#define MACH_PORT_NULL ((io_connect_t)0)
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SL_DISPLAY_MAX_CANDIDATES         16u
#define SL_DISPLAY_FALLBACK_ERR_THRESHOLD 2u

typedef struct sl_display_candidate {
    char name[64];
    uint32_t priority;
    uint32_t vendor;
    uint64_t caps;
    uint32_t uc_type;
    void *provider_handle;
} sl_display_candidate_t;

typedef struct sl_display_io_ops {
    /* Optional override check for eden_gpu=off (returns non-zero if GPU disabled). */
    int (*is_gpu_disabled)(void *ctx);
    /* Enumerate IORegistry EdenDisplay providers into out_list[0..max_count). */
    size_t (*enumerate_displays)(void *ctx, sl_display_candidate_t *out_list, size_t max_count);
    /* Open an IOUserClient connection for a discovered candidate. */
    int (*open_candidate)(void *ctx, const sl_display_candidate_t *cand, io_connect_t *out_conn);
    /* Optional cleanup for provider_handle entries returned by enumerate_displays. */
    void (*release_candidates)(void *ctx, sl_display_candidate_t *list, size_t count);
    void (*close_service)(void *ctx, io_connect_t conn);
    int (*call_scalar)(void *ctx, io_connect_t conn, uint32_t selector, const uint64_t *in_scalars,
                       uint32_t in_cnt, uint64_t *out_scalars, uint32_t *in_out_cnt);
    int (*call_method)(void *ctx, io_connect_t conn, uint32_t selector, const uint64_t *in_scalars,
                       uint32_t in_cnt, const void *in_struct, size_t in_struct_sz,
                       uint64_t *out_scalars, uint32_t *in_out_cnt, void *out_struct,
                       size_t *in_out_struct_sz);
} sl_display_io_ops_t;

typedef struct sl_display_backend {
    int probed;
    int fallback_active;
    int refresh_suppressed;
    io_connect_t conn;
    uint32_t vendor;
    uint32_t priority;
    uint64_t caps;
    uint32_t active_width;
    uint32_t active_height;
    uint32_t active_stride;
    char service_name[64];
    const sl_display_io_ops_t *io_ops;
    void *io_ctx;
    uint32_t consecutive_errors;
    uint32_t fallback_count;
} sl_display_backend_t;

#define SL_DISPLAY_BACKEND_INIT                                                                    \
    {                                                                                              \
        .probed = 0,                                                                               \
        .fallback_active = 0,                                                                      \
        .refresh_suppressed = 0,                                                                   \
        .conn = MACH_PORT_NULL,                                                                    \
        .vendor = EDEN_GPU_VENDOR_UNKNOWN,                                                         \
        .priority = 0u,                                                                            \
        .caps = 0ULL,                                                                              \
        .active_width = 0u,                                                                        \
        .active_height = 0u,                                                                       \
        .active_stride = 0u,                                                                       \
        .service_name = "firmware-fb",                                                             \
        .io_ops = NULL,                                                                            \
        .io_ctx = NULL,                                                                            \
        .consecutive_errors = 0u,                                                                  \
        .fallback_count = 0u,                                                                      \
    }

void sl_display_backend_init(sl_display_backend_t *be, const sl_display_io_ops_t *ops, void *ctx);
void sl_display_backend_close(sl_display_backend_t *be);

/* Probe and open the highest-priority EdenDisplay provider via IORegistry.
 * Returns 0 if a GPU display driver was opened, or -1 on firmware /dev/fb fallback. */
int sl_display_backend_ensure_open(sl_display_backend_t *be);

/* Display operations routed through EdenGPUInterface selectors (capability-gated). */
int sl_display_backend_set_mode(sl_display_backend_t *be, uint32_t width, uint32_t height,
                                uint32_t *out_w, uint32_t *out_h, uint32_t *out_stride);
int sl_display_backend_flush_rect(sl_display_backend_t *be, int x, int y, int w, int h);
int sl_display_backend_page_flip(sl_display_backend_t *be, const eden_gpu_page_flip_req_t *req,
                                 eden_gpu_vblank_info_t *out_vblank);
int sl_display_backend_wait_vblank(sl_display_backend_t *be, uint32_t scanout_id,
                                   uint32_t timeout_ms, eden_gpu_vblank_info_t *out_vblank);
int sl_display_backend_cursor_update(sl_display_backend_t *be, uint32_t x, uint32_t y,
                                     uint32_t hot_x, uint32_t hot_y, int visible);
int sl_display_backend_cursor_move(sl_display_backend_t *be, uint32_t x, uint32_t y);
int sl_display_backend_cursor_set_image(sl_display_backend_t *be, const uint32_t *bgra_pixels,
                                        uint32_t width, uint32_t height);

/* Demote failed hardware backend and fall back to firmware framebuffer. */
void sl_display_backend_fallback_to_firmware(sl_display_backend_t *be);

/* Inspection helpers (raw_conn and brightness intentionally omitted). */
int sl_display_backend_has_gpu(const sl_display_backend_t *be);
int sl_display_backend_is_firmware_fallback(const sl_display_backend_t *be);
const char *sl_display_backend_name(const sl_display_backend_t *be);
uint64_t sl_display_backend_caps(const sl_display_backend_t *be);
uint32_t sl_display_backend_priority(const sl_display_backend_t *be);

#ifdef __cplusplus
}
#endif

#endif /* SL_DISPLAY_BACKEND_H */
