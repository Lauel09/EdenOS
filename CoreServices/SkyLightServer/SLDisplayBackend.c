/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLDisplayBackend.c - Common EdenGPUInterface display backend for
 * SkyLightServer (`GPU-6`).
 */

#include "SLDisplayBackend.h"

#include <stdio.h>
#include <string.h>

#ifndef SL_DISPLAY_HOST_MOCK
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

static int iokit_open_service(void *ctx, const char *service_name, uint32_t uc_type,
                              io_connect_t *out_conn) {
    (void)ctx;
    if (service_name == NULL || out_conn == NULL)
        return -1;
    *out_conn = MACH_PORT_NULL;
    CFMutableDictionaryRef match = IOServiceMatching(service_name);
    if (match == NULL)
        return -1;
    io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault, match);
    if (svc == MACH_PORT_NULL)
        return -1;
    io_connect_t conn = MACH_PORT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), uc_type, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS || conn == MACH_PORT_NULL)
        return -1;
    *out_conn = conn;
    return 0;
}

static void iokit_close_service(void *ctx, io_connect_t conn) {
    (void)ctx;
    if (conn != MACH_PORT_NULL) {
        (void)IOServiceClose(conn);
    }
}

static int iokit_call_scalar(void *ctx, io_connect_t conn, uint32_t selector,
                             const uint64_t *in_scalars, uint32_t in_cnt, uint64_t *out_scalars,
                             uint32_t *in_out_cnt) {
    (void)ctx;
    if (conn == MACH_PORT_NULL)
        return -1;
    kern_return_t kr =
        IOConnectCallScalarMethod(conn, selector, in_scalars, in_cnt, out_scalars, in_out_cnt);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static int iokit_call_method(void *ctx, io_connect_t conn, uint32_t selector,
                             const uint64_t *in_scalars, uint32_t in_cnt, const void *in_struct,
                             size_t in_struct_sz, uint64_t *out_scalars, uint32_t *in_out_cnt,
                             void *out_struct, size_t *in_out_struct_sz) {
    (void)ctx;
    if (conn == MACH_PORT_NULL)
        return -1;
    kern_return_t kr =
        IOConnectCallMethod(conn, selector, in_scalars, in_cnt, in_struct, in_struct_sz,
                            out_scalars, in_out_cnt, out_struct, in_out_struct_sz);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static const sl_display_io_ops_t g_default_iokit_ops = {
    .open_service = iokit_open_service,
    .close_service = iokit_close_service,
    .call_scalar = iokit_call_scalar,
    .call_method = iokit_call_method,
};
#endif

static const sl_display_io_ops_t *backend_ops(const sl_display_backend_t *be) {
    if (be->io_ops != NULL)
        return be->io_ops;
#ifndef SL_DISPLAY_HOST_MOCK
    return &g_default_iokit_ops;
#else
    return NULL;
#endif
}

static void set_name(sl_display_backend_t *be, const char *name) {
    (void)snprintf(be->service_name, sizeof(be->service_name), "%s", name != NULL ? name : "");
}

void sl_display_backend_init(sl_display_backend_t *be, const sl_display_io_ops_t *ops, void *ctx) {
    if (be == NULL)
        return;
    memset(be, 0, sizeof(*be));
    be->conn = MACH_PORT_NULL;
    be->vendor = EDEN_GPU_VENDOR_UNKNOWN;
    be->io_ops = ops;
    be->io_ctx = ctx;
    set_name(be, "firmware-fb");
}

void sl_display_backend_close(sl_display_backend_t *be) {
    if (be == NULL)
        return;
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (be->conn != MACH_PORT_NULL && ops != NULL && ops->close_service != NULL) {
        ops->close_service(be->io_ctx, be->conn);
    }
    be->conn = MACH_PORT_NULL;
    be->refresh_suppressed = 0;
}

void sl_display_backend_fallback_to_firmware(sl_display_backend_t *be) {
    if (be == NULL)
        return;
    if (be->conn != MACH_PORT_NULL) {
        sl_display_backend_close(be);
        be->fallback_count++;
    }
    be->probed = 1;
    be->fallback_active = 1;
    be->vendor = EDEN_GPU_VENDOR_FIRMWARE;
    be->priority = EDEN_GPU_PRIORITY_FIRMWARE;
    be->caps = EDEN_GPU_CAP_FIRMWARE_FB;
    set_name(be, EDEN_GPU_SERVICE_GOP);
}

static int probe_provider_candidate(sl_display_backend_t *be, const sl_display_io_ops_t *ops,
                                    const char *svc_name, uint32_t default_vendor,
                                    uint32_t default_prio, uint64_t default_caps) {
    io_connect_t conn = MACH_PORT_NULL;
    if (ops->open_service(be->io_ctx, svc_name, EDEN_GPU_USERCLIENT_DISPLAY, &conn) != 0 ||
        conn == MACH_PORT_NULL) {
        return -1;
    }

    uint32_t vendor = default_vendor;
    uint32_t prio = default_prio;
    uint64_t caps = default_caps;

    if (ops->call_scalar != NULL) {
        uint64_t cap_out[6] = {0, 0, 0, 0, 0, 0};
        uint32_t cap_cnt = 6u;
        if (ops->call_scalar(be->io_ctx, conn, kEdenGPUSelectorGetCapabilities, NULL, 0u, cap_out,
                             &cap_cnt) == 0 &&
            cap_cnt >= 3u) {
            vendor = (uint32_t)cap_out[0];
            prio = (uint32_t)cap_out[1];
            caps = cap_out[2];
        } else if (strcmp(svc_name, EDEN_GPU_SERVICE_DRMKPI) == 0) {
            /* EdenDRMKPI with no active registered GPU provider should not mask
             * IOVirtIOGPU or GOP fallback. */
            if (ops->close_service != NULL)
                ops->close_service(be->io_ctx, conn);
            return -1;
        }
    }

    be->conn = conn;
    be->vendor = vendor;
    be->priority = prio;
    be->caps = caps;
    be->fallback_active = 0;
    set_name(be, svc_name);

    /* Suppress periodic dirty-hash refresh timer while SkyLight owns present */
    if (ops->call_scalar != NULL) {
        uint64_t suppress = 1ULL;
        uint64_t prev = 0ULL;
        uint32_t prev_cnt = 1u;
        if (ops->call_scalar(be->io_ctx, conn, kEdenGPUSelectorSetRefreshSuppression, &suppress, 1u,
                             &prev, &prev_cnt) == 0) {
            be->refresh_suppressed = 1;
        }
    }
    return 0;
}

int sl_display_backend_ensure_open(sl_display_backend_t *be) {
    if (be == NULL)
        return -1;
    if (be->conn != MACH_PORT_NULL)
        return 0;
    if (be->probed)
        return -1;
    be->probed = 1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->open_service == NULL) {
        sl_display_backend_fallback_to_firmware(be);
        return -1;
    }

    /* Probe strictly in hardware priority order:
     *   1) Native Intel Gen11 hardware (EdenIntelGfx)
     *   2) Common GPU driver registry (EdenDRMKPI) when a provider is active
     *   3) Paravirtualized VirtIO-GPU (IOVirtIOGPU — preserves VM behavior)
     *   4) Firmware framebuffer fallback (/dev/fb / IOGOPFramebuffer) */
    if (probe_provider_candidate(be, ops, EDEN_GPU_SERVICE_INTEL, EDEN_GPU_VENDOR_INTEL,
                                 EDEN_GPU_PRIORITY_NATIVE_HW,
                                 EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                                     EDEN_GPU_CAP_HW_CURSOR | EDEN_GPU_CAP_BACKLIGHT) == 0) {
        return 0;
    }
    if (probe_provider_candidate(be, ops, EDEN_GPU_SERVICE_DRMKPI, EDEN_GPU_VENDOR_UNKNOWN,
                                 EDEN_GPU_PRIORITY_VIRTIO,
                                 EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT) == 0) {
        return 0;
    }
    if (probe_provider_candidate(be, ops, EDEN_GPU_SERVICE_VIRTIO, EDEN_GPU_VENDOR_VIRTIO,
                                 EDEN_GPU_PRIORITY_VIRTIO,
                                 EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                                     EDEN_GPU_CAP_HW_CURSOR | EDEN_GPU_CAP_SCANOUT_BLOB) == 0) {
        return 0;
    }

    sl_display_backend_fallback_to_firmware(be);
    return -1;
}

int sl_display_backend_set_mode(sl_display_backend_t *be, uint32_t width, uint32_t height,
                                uint32_t *out_w, uint32_t *out_h, uint32_t *out_stride) {
    if (be == NULL || width == 0u || height == 0u)
        return -1;
    if (sl_display_backend_ensure_open(be) != 0)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[2] = {(uint64_t)width, (uint64_t)height};
    uint64_t out[3] = {0, 0, 0};
    uint32_t out_cnt = 3u;
    int rc = ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorSetMode, in, 2u, out, &out_cnt);
    if (rc == 0) {
        if (out_w != NULL)
            *out_w = (out_cnt >= 1u && out[0] > 0u) ? (uint32_t)out[0] : width;
        if (out_h != NULL)
            *out_h = (out_cnt >= 2u && out[1] > 0u) ? (uint32_t)out[1] : height;
        if (out_stride != NULL)
            *out_stride = (out_cnt >= 3u) ? (uint32_t)out[2] : (width * 4u);
        return 0;
    }
    return -1;
}

void sl_display_backend_flush_rect(sl_display_backend_t *be, int x, int y, int w, int h) {
    if (be == NULL || be->conn == MACH_PORT_NULL || w <= 0 || h <= 0)
        return;
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return;

    uint64_t in[4] = {(uint64_t)(x < 0 ? 0 : x), (uint64_t)(y < 0 ? 0 : y), (uint64_t)w,
                      (uint64_t)h};
    (void)ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorFlush, in, 4u, NULL, NULL);
}

int sl_display_backend_cursor_update(sl_display_backend_t *be, uint32_t x, uint32_t y,
                                     uint32_t hot_x, uint32_t hot_y, int visible) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[5] = {(uint64_t)x, (uint64_t)y, (uint64_t)hot_x, (uint64_t)hot_y,
                      visible ? 1ULL : 0ULL};
    return ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorUpdateCursor, in, 5u, NULL, NULL);
}

int sl_display_backend_cursor_move(sl_display_backend_t *be, uint32_t x, uint32_t y) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[2] = {(uint64_t)x, (uint64_t)y};
    return ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorMoveCursor, in, 2u, NULL, NULL);
}

int sl_display_backend_cursor_set_image(sl_display_backend_t *be, const uint32_t *bgra_pixels,
                                        uint32_t width, uint32_t height) {
    if (be == NULL || be->conn == MACH_PORT_NULL || bgra_pixels == NULL || width == 0u ||
        height == 0u || width > EDEN_GPU_CURSOR_DIM || height > EDEN_GPU_CURSOR_DIM) {
        return -1;
    }
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_method == NULL)
        return -1;

    uint64_t in[4] = {(uint64_t)width, (uint64_t)height, 0ULL, 0ULL};
    size_t sz = (size_t)width * (size_t)height * sizeof(uint32_t);
    return ops->call_method(be->io_ctx, be->conn, kEdenGPUSelectorSetCursorImage, in, 4u,
                            bgra_pixels, sz, NULL, NULL, NULL, NULL);
}

int sl_display_backend_get_brightness(sl_display_backend_t *be,
                                      eden_gpu_brightness_info_t *out_info) {
    if (be == NULL || out_info == NULL)
        return -1;
    memset(out_info, 0, sizeof(*out_info));
    if (sl_display_backend_ensure_open(be) != 0)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_BACKLIGHT) == 0ULL)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t out[3] = {0, 0, 0};
    uint32_t out_cnt = 3u;
    if (ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorGetBrightness, NULL, 0u, out,
                         &out_cnt) != 0 ||
        out_cnt < 3u) {
        return -1;
    }
    out_info->current_level = (uint32_t)out[0];
    out_info->max_level = (uint32_t)out[1];
    out_info->normalized = (uint32_t)out[2];
    out_info->supported = 1u;
    return 0;
}

int sl_display_backend_set_brightness(sl_display_backend_t *be, uint32_t normalized_level) {
    if (be == NULL)
        return -1;
    if (sl_display_backend_ensure_open(be) != 0)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_BACKLIGHT) == 0ULL)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    if (normalized_level > EDEN_GPU_BRIGHTNESS_MAX_NORM)
        normalized_level = EDEN_GPU_BRIGHTNESS_MAX_NORM;
    uint64_t in[1] = {(uint64_t)normalized_level};
    return ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorSetBrightness, in, 1u, NULL,
                            NULL);
}

int sl_display_backend_has_gpu(const sl_display_backend_t *be) {
    return (be != NULL && be->conn != MACH_PORT_NULL) ? 1 : 0;
}

int sl_display_backend_is_firmware_fallback(const sl_display_backend_t *be) {
    return (be == NULL || be->conn == MACH_PORT_NULL || be->fallback_active) ? 1 : 0;
}

io_connect_t sl_display_backend_raw_conn(const sl_display_backend_t *be) {
    return (be != NULL) ? be->conn : MACH_PORT_NULL;
}

const char *sl_display_backend_name(const sl_display_backend_t *be) {
    return (be != NULL && be->service_name[0] != '\0') ? be->service_name : "firmware-fb";
}

uint64_t sl_display_backend_caps(const sl_display_backend_t *be) {
    return (be != NULL) ? be->caps : 0ULL;
}
