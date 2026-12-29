/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLDisplayBackend.h - SkyLightServer display driver abstraction (`GPU-6`).
 *
 * Decouples CARenderServerCore.c from IOVirtIOGPU by routing display modeset,
 * scanout flush, refresh suppression, hardware cursor, and brightness through
 * the common EdenGPUInterface ABI (`GPU-2`), probing providers in priority
 * order (EdenIntelGfx -> EdenDRMKPI -> IOVirtIOGPU) and falling back cleanly
 * to the firmware framebuffer (/dev/fb / IOGOPFramebuffer).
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

typedef struct sl_display_io_ops {
    /* Open an IOUserClient connection for the given IOKit service name.
     * Returns 0 on success with *out_conn != MACH_PORT_NULL, negative on error. */
    int (*open_service)(void *ctx, const char *service_name, uint32_t uc_type,
                        io_connect_t *out_conn);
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
    char service_name[32];
    const sl_display_io_ops_t *io_ops;
    void *io_ctx;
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
        .service_name = "firmware-fb",                                                             \
        .io_ops = NULL,                                                                            \
        .io_ctx = NULL,                                                                            \
        .fallback_count = 0u,                                                                      \
    }

void sl_display_backend_init(sl_display_backend_t *be, const sl_display_io_ops_t *ops, void *ctx);
void sl_display_backend_close(sl_display_backend_t *be);

/* Probe and open the highest-priority available GPU display provider.
 * Returns 0 if a GPU driver was opened, or -1 when running on firmware /dev/fb. */
int sl_display_backend_ensure_open(sl_display_backend_t *be);

/* Display operations routed through EdenGPUInterface selectors */
int sl_display_backend_set_mode(sl_display_backend_t *be, uint32_t width, uint32_t height,
                                uint32_t *out_w, uint32_t *out_h, uint32_t *out_stride);
void sl_display_backend_flush_rect(sl_display_backend_t *be, int x, int y, int w, int h);
int sl_display_backend_cursor_update(sl_display_backend_t *be, uint32_t x, uint32_t y,
                                     uint32_t hot_x, uint32_t hot_y, int visible);
int sl_display_backend_cursor_move(sl_display_backend_t *be, uint32_t x, uint32_t y);
int sl_display_backend_cursor_set_image(sl_display_backend_t *be, const uint32_t *bgra_pixels,
                                        uint32_t width, uint32_t height);

/* Backlight control (returns 0 on supported native panels, -1 otherwise) */
int sl_display_backend_get_brightness(sl_display_backend_t *be,
                                      eden_gpu_brightness_info_t *out_info);
int sl_display_backend_set_brightness(sl_display_backend_t *be, uint32_t normalized_level);

/* Demote failed hardware backend and fall back to firmware framebuffer */
void sl_display_backend_fallback_to_firmware(sl_display_backend_t *be);

/* Inspection helpers */
int sl_display_backend_has_gpu(const sl_display_backend_t *be);
int sl_display_backend_is_firmware_fallback(const sl_display_backend_t *be);
io_connect_t sl_display_backend_raw_conn(const sl_display_backend_t *be);
const char *sl_display_backend_name(const sl_display_backend_t *be);
uint64_t sl_display_backend_caps(const sl_display_backend_t *be);

#ifdef __cplusplus
}
#endif

#endif /* SL_DISPLAY_BACKEND_H */
