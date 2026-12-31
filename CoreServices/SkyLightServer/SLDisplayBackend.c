/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLDisplayBackend.c - Driver-neutral EdenGPUInterface display backend for
 * SkyLightServer.
 */

#include "SLDisplayBackend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SL_DISPLAY_HOST_MOCK
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <sys/sysctl.h>

static int iokit_is_gpu_disabled(void *ctx) {
    (void)ctx;
    const char *env = getenv("EDEN_GPU");
    if (env != NULL && (strcmp(env, "off") == 0 || strcmp(env, "0") == 0))
        return 1;

    char bootargs[512];
    size_t len = sizeof(bootargs) - 1u;
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        bootargs[len] = '\0';
        if (strstr(bootargs, "eden_gpu=off") != NULL || strstr(bootargs, "eden_gpu=0") != NULL)
            return 1;
    }
    return 0;
}

static uint64_t read_cf_uint64_prop(io_service_t svc, CFStringRef key, uint64_t def_val) {
    CFTypeRef ref = IORegistryEntryCreateCFProperty(svc, key, kCFAllocatorDefault, 0);
    if (ref == NULL)
        return def_val;
    uint64_t val = def_val;
    if (CFGetTypeID(ref) == CFNumberGetTypeID()) {
        int64_t tmp = 0;
        if (CFNumberGetValue((CFNumberRef)ref, kCFNumberSInt64Type, &tmp) && tmp >= 0)
            val = (uint64_t)tmp;
    }
    CFRelease(ref);
    return val;
}

static size_t iokit_enumerate_displays(void *ctx, sl_display_candidate_t *out_list,
                                       size_t max_count) {
    (void)ctx;
    if (out_list == NULL || max_count == 0u)
        return 0u;

    CFMutableDictionaryRef match = IOServiceMatching("IOService");
    if (match == NULL)
        return 0u;
    CFMutableDictionaryRef prop_match = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (prop_match == NULL) {
        CFRelease(match);
        return 0u;
    }
    CFDictionarySetValue(prop_match, CFSTR(EDEN_GPU_PROP_DISPLAY), kCFBooleanTrue);
    CFDictionarySetValue(match, CFSTR(kIOPropertyMatchKey), prop_match);
    CFRelease(prop_match);

    io_iterator_t iter = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter);
    if (kr != KERN_SUCCESS || iter == IO_OBJECT_NULL)
        return 0u;

    size_t count = 0u;
    io_service_t svc = IO_OBJECT_NULL;
    while (count < max_count && (svc = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
        sl_display_candidate_t *c = &out_list[count];
        memset(c, 0, sizeof(*c));
        io_name_t cls_name;
        cls_name[0] = '\0';
        if (IOObjectGetClass(svc, cls_name) == KERN_SUCCESS && cls_name[0] != '\0') {
            (void)snprintf(c->name, sizeof(c->name), "%s", cls_name);
        } else {
            (void)snprintf(c->name, sizeof(c->name), "EdenDisplay");
        }
        c->priority = (uint32_t)read_cf_uint64_prop(svc, CFSTR(EDEN_GPU_PROP_PRIORITY), 0ULL);
        c->vendor = (uint32_t)read_cf_uint64_prop(svc, CFSTR(EDEN_GPU_PROP_VENDOR),
                                                  EDEN_GPU_VENDOR_UNKNOWN);
        c->caps = read_cf_uint64_prop(svc, CFSTR(EDEN_GPU_PROP_CAPS), 0ULL);
        c->uc_type = EDEN_GPU_USERCLIENT_DISPLAY;
        c->provider_handle = (void *)(uintptr_t)svc;
        count++;
    }
    IOObjectRelease(iter);
    return count;
}

static int iokit_open_candidate(void *ctx, const sl_display_candidate_t *cand,
                                io_connect_t *out_conn) {
    (void)ctx;
    if (cand == NULL || out_conn == NULL || cand->provider_handle == NULL)
        return -1;
    *out_conn = MACH_PORT_NULL;
    io_service_t svc = (io_service_t)(uintptr_t)cand->provider_handle;
    io_connect_t conn = MACH_PORT_NULL;
    uint32_t uc_type = cand->uc_type ? cand->uc_type : EDEN_GPU_USERCLIENT_DISPLAY;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), uc_type, &conn);
    if (kr != KERN_SUCCESS || conn == MACH_PORT_NULL)
        return -1;
    *out_conn = conn;
    return 0;
}

static void iokit_release_candidates(void *ctx, sl_display_candidate_t *list, size_t count) {
    (void)ctx;
    if (list == NULL)
        return;
    for (size_t i = 0u; i < count; i++) {
        if (list[i].provider_handle != NULL) {
            IOObjectRelease((io_service_t)(uintptr_t)list[i].provider_handle);
            list[i].provider_handle = NULL;
        }
    }
}

static void iokit_close_service(void *ctx, io_connect_t conn) {
    (void)ctx;
    if (conn != MACH_PORT_NULL)
        (void)IOServiceClose(conn);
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
    .is_gpu_disabled = iokit_is_gpu_disabled,
    .enumerate_displays = iokit_enumerate_displays,
    .open_candidate = iokit_open_candidate,
    .release_candidates = iokit_release_candidates,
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

static int check_gpu_disabled(const sl_display_backend_t *be, const sl_display_io_ops_t *ops) {
    if (ops != NULL && ops->is_gpu_disabled != NULL)
        return ops->is_gpu_disabled(be->io_ctx) ? 1 : 0;
    const char *env = getenv("EDEN_GPU");
    if (env != NULL && (strcmp(env, "off") == 0 || strcmp(env, "0") == 0))
        return 1;
    return 0;
}

static void record_hw_error(sl_display_backend_t *be, int immediate_fallback) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return;
    be->consecutive_errors++;
    if (immediate_fallback || be->consecutive_errors >= SL_DISPLAY_FALLBACK_ERR_THRESHOLD)
        sl_display_backend_fallback_to_firmware(be);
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
    if (be->conn != MACH_PORT_NULL && ops != NULL && ops->close_service != NULL)
        ops->close_service(be->io_ctx, be->conn);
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
    be->consecutive_errors = 0u;
    be->vendor = EDEN_GPU_VENDOR_FIRMWARE;
    be->priority = EDEN_GPU_PRIORITY_FIRMWARE;
    be->caps = EDEN_GPU_CAP_FIRMWARE_FB;
    set_name(be, "firmware-fb");
}

static void sort_candidates_desc(sl_display_candidate_t *list, size_t count) {
    for (size_t i = 1u; i < count; i++) {
        sl_display_candidate_t key = list[i];
        size_t j = i;
        while (j > 0u && list[j - 1u].priority < key.priority) {
            list[j] = list[j - 1u];
            j--;
        }
        list[j] = key;
    }
}

static int probe_candidate(sl_display_backend_t *be, const sl_display_io_ops_t *ops,
                           const sl_display_candidate_t *cand) {
    if (cand->priority <= EDEN_GPU_PRIORITY_FIRMWARE)
        return -1;

    io_connect_t conn = MACH_PORT_NULL;
    if (ops->open_candidate(be->io_ctx, cand, &conn) != 0 || conn == MACH_PORT_NULL)
        return -1;

    uint32_t vendor = cand->vendor;
    uint32_t prio = cand->priority;
    uint64_t caps = cand->caps;
    uint32_t active_w = 0u;
    uint32_t active_h = 0u;
    uint32_t active_stride = 0u;

    if (ops->call_scalar != NULL) {
        uint64_t cap_out[6] = {0, 0, 0, 0, 0, 0};
        uint32_t cap_cnt = 6u;
        if (ops->call_scalar(be->io_ctx, conn, kEdenGPUSelectorGetCapabilities, NULL, 0u, cap_out,
                             &cap_cnt) == 0 &&
            cap_cnt >= 3u) {
            vendor = (uint32_t)cap_out[0];
            prio = (uint32_t)cap_out[1];
            caps = cap_out[2];
            if (cap_cnt >= 6u) {
                active_w = (uint32_t)cap_out[3];
                active_h = (uint32_t)cap_out[4];
                active_stride = (uint32_t)cap_out[5];
            }
        }
    }

    be->conn = conn;
    be->vendor = vendor;
    be->priority = prio;
    be->caps = caps;
    be->active_width = active_w;
    be->active_height = active_h;
    be->active_stride = active_stride;
    be->fallback_active = 0;
    be->consecutive_errors = 0u;
    set_name(be, cand->name);

    /* Suppress periodic dirty-hash refresh timer while SkyLight owns present. */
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
    if (check_gpu_disabled(be, ops)) {
        sl_display_backend_fallback_to_firmware(be);
        return -1;
    }
    if (ops == NULL || ops->enumerate_displays == NULL || ops->open_candidate == NULL) {
        sl_display_backend_fallback_to_firmware(be);
        return -1;
    }

    sl_display_candidate_t candidates[SL_DISPLAY_MAX_CANDIDATES];
    memset(candidates, 0, sizeof(candidates));
    size_t count = ops->enumerate_displays(be->io_ctx, candidates, SL_DISPLAY_MAX_CANDIDATES);
    if (count > SL_DISPLAY_MAX_CANDIDATES)
        count = SL_DISPLAY_MAX_CANDIDATES;

    sort_candidates_desc(candidates, count);

    int opened = -1;
    for (size_t i = 0u; i < count; i++) {
        if (probe_candidate(be, ops, &candidates[i]) == 0) {
            opened = 0;
            break;
        }
    }

    if (ops->release_candidates != NULL)
        ops->release_candidates(be->io_ctx, candidates, count);

    if (opened != 0)
        sl_display_backend_fallback_to_firmware(be);
    return opened;
}

int sl_display_backend_set_mode(sl_display_backend_t *be, uint32_t width, uint32_t height,
                                uint32_t *out_w, uint32_t *out_h, uint32_t *out_stride) {
    if (be == NULL || width == 0u || height == 0u)
        return -1;
    if (sl_display_backend_ensure_open(be) != 0)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_MODESET) == 0ULL)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[2] = {(uint64_t)width, (uint64_t)height};
    uint64_t out[3] = {0, 0, 0};
    uint32_t out_cnt = 3u;
    int rc = ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorSetMode, in, 2u, out, &out_cnt);
    if (rc == 0) {
        uint32_t rw = (out_cnt >= 1u && out[0] > 0u) ? (uint32_t)out[0] : width;
        uint32_t rh = (out_cnt >= 2u && out[1] > 0u) ? (uint32_t)out[1] : height;
        uint32_t rs = (out_cnt >= 3u && out[2] > 0u) ? (uint32_t)out[2] : (rw * 4u);
        be->active_width = rw;
        be->active_height = rh;
        be->active_stride = rs;
        be->consecutive_errors = 0u;
        if (out_w != NULL)
            *out_w = rw;
        if (out_h != NULL)
            *out_h = rh;
        if (out_stride != NULL)
            *out_stride = rs;
        return 0;
    }

    /* Failed modeset triggers immediate runtime fallback to firmware framebuffer. */
    record_hw_error(be, 1);
    return -1;
}

int sl_display_backend_flush_rect(sl_display_backend_t *be, int x, int y, int w, int h) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_FLUSH_RECT) == 0ULL)
        return -1;
    if (w <= 0 || h <= 0)
        return 0;

    /* Clip negative origin while shrinking width/height accordingly. */
    if (x < 0) {
        if (w <= -x)
            return 0;
        w += x;
        x = 0;
    }
    if (y < 0) {
        if (h <= -y)
            return 0;
        h += y;
        y = 0;
    }

    /* Clip against active mode bounds when known. */
    if (be->active_width > 0u) {
        if ((uint32_t)x >= be->active_width)
            return 0;
        uint32_t max_w = be->active_width - (uint32_t)x;
        if ((uint32_t)w > max_w)
            w = (int)max_w;
    }
    if (be->active_height > 0u) {
        if ((uint32_t)y >= be->active_height)
            return 0;
        uint32_t max_h = be->active_height - (uint32_t)y;
        if ((uint32_t)h > max_h)
            h = (int)max_h;
    }
    if (w <= 0 || h <= 0)
        return 0;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[4] = {(uint64_t)x, (uint64_t)y, (uint64_t)w, (uint64_t)h};
    int rc = ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorFlush, in, 4u, NULL, NULL);
    if (rc == 0) {
        be->consecutive_errors = 0u;
        return 0;
    }
    record_hw_error(be, 0);
    return -1;
}

int sl_display_backend_page_flip(sl_display_backend_t *be, const eden_gpu_page_flip_req_t *req,
                                 eden_gpu_vblank_info_t *out_vblank) {
    if (be == NULL || req == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    if (req->resource_id == 0u || req->width == 0u || req->height == 0u || req->stride == 0u)
        return -1;

    int has_flip = (be->caps & EDEN_GPU_CAP_PAGE_FLIP) != 0ULL;
    int has_blob = (be->caps & EDEN_GPU_CAP_SCANOUT_BLOB) != 0ULL;
    if (!has_flip && !has_blob)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[6] = {
        (uint64_t)req->scanout_id, (uint64_t)req->resource_id, (uint64_t)req->width,
        (uint64_t)req->height,     (uint64_t)req->format,      (uint64_t)req->stride,
    };
    uint64_t out[2] = {0, 0};
    uint32_t out_cnt = has_flip ? 2u : 0u;
    uint32_t sel = has_flip ? kEdenGPUSelectorPageFlip : kEdenGPUSelectorSetScanoutBlob;
    int rc = ops->call_scalar(be->io_ctx, be->conn, sel, in, 6u, has_flip ? out : NULL,
                              has_flip ? &out_cnt : NULL);
    if (rc == 0) {
        be->consecutive_errors = 0u;
        if (out_vblank != NULL) {
            memset(out_vblank, 0, sizeof(*out_vblank));
            out_vblank->scanout_id = req->scanout_id;
            if (has_flip && out_cnt >= 2u) {
                out_vblank->sequence = out[0];
                out_vblank->timestamp_ns = out[1];
            }
        }
        return 0;
    }

    record_hw_error(be, 0);
    return -1;
}

int sl_display_backend_wait_vblank(sl_display_backend_t *be, uint32_t scanout_id,
                                   uint32_t timeout_ms, eden_gpu_vblank_info_t *out_vblank) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_VBLANK) == 0ULL)
        return -1;

    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_scalar == NULL)
        return -1;

    uint64_t in[2] = {(uint64_t)scanout_id, (uint64_t)timeout_ms};
    uint64_t out[2] = {0, 0};
    uint32_t out_cnt = 2u;
    int rc = ops->call_scalar(be->io_ctx, be->conn, kEdenGPUSelectorWaitVBlank, in, 2u, out,
                              &out_cnt);
    if (rc == 0 && out_cnt >= 2u) {
        be->consecutive_errors = 0u;
        if (out_vblank != NULL) {
            memset(out_vblank, 0, sizeof(*out_vblank));
            out_vblank->scanout_id = scanout_id;
            out_vblank->sequence = out[0];
            out_vblank->timestamp_ns = out[1];
        }
        return 0;
    }
    return -1;
}

int sl_display_backend_cursor_update(sl_display_backend_t *be, uint32_t x, uint32_t y,
                                     uint32_t hot_x, uint32_t hot_y, int visible) {
    if (be == NULL || be->conn == MACH_PORT_NULL)
        return -1;
    if ((be->caps & EDEN_GPU_CAP_HW_CURSOR) == 0ULL)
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
    if ((be->caps & EDEN_GPU_CAP_HW_CURSOR) == 0ULL)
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
    if ((be->caps & EDEN_GPU_CAP_HW_CURSOR) == 0ULL)
        return -1;
    const sl_display_io_ops_t *ops = backend_ops(be);
    if (ops == NULL || ops->call_method == NULL)
        return -1;

    uint64_t in[4] = {(uint64_t)width, (uint64_t)height, 0ULL, 0ULL};
    size_t sz = (size_t)width * (size_t)height * sizeof(uint32_t);
    return ops->call_method(be->io_ctx, be->conn, kEdenGPUSelectorSetCursorImage, in, 4u,
                            bgra_pixels, sz, NULL, NULL, NULL, NULL);
}

int sl_display_backend_has_gpu(const sl_display_backend_t *be) {
    return (be != NULL && be->conn != MACH_PORT_NULL) ? 1 : 0;
}

int sl_display_backend_is_firmware_fallback(const sl_display_backend_t *be) {
    return (be == NULL || be->conn == MACH_PORT_NULL || be->fallback_active) ? 1 : 0;
}

const char *sl_display_backend_name(const sl_display_backend_t *be) {
    return (be != NULL && be->service_name[0] != '\0') ? be->service_name : "firmware-fb";
}

uint64_t sl_display_backend_caps(const sl_display_backend_t *be) {
    return (be != NULL) ? be->caps : 0ULL;
}

uint32_t sl_display_backend_priority(const sl_display_backend_t *be) {
    return (be != NULL) ? be->priority : 0u;
}
