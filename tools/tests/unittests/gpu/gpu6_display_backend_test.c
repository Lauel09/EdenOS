/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * gpu6_display_backend_test.c - Host ASan+UBSan unit tests for SkyLightServer's
 * SLDisplayBackend (`GPU-6`): verifies Intel -> EdenDRMKPI -> IOVirtIOGPU ->
 * IOGOPFramebuffer priority probing, exact VirtIO-GPU selector parity, hardware
 * cursor forwarding, brightness passthrough, and automatic firmware fallback.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SL_DISPLAY_HOST_MOCK 1
#include "SLDisplayBackend.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (cond) {                                                                                \
            g_pass++;                                                                              \
        } else {                                                                                   \
            g_fail++;                                                                              \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);                        \
        }                                                                                          \
    } while (0)

typedef struct mock_iokit_env {
    int has_intel;
    int has_drmkpi;
    int drmkpi_has_provider;
    int has_virtio;
    int fail_set_mode;
    uint32_t open_calls;
    uint32_t close_calls;
    uint32_t last_selector;
    uint32_t mode_w;
    uint32_t mode_h;
    uint32_t flush_calls;
    uint32_t flush_x, flush_y, flush_w, flush_h;
    uint32_t cursor_moves;
    uint32_t cursor_updates;
    uint32_t cursor_imgs;
    int refresh_suppressed;
    uint32_t brightness_norm;
} mock_iokit_env_t;

static int mock_open(void *ctx, const char *svc, uint32_t uc_type, io_connect_t *out_conn) {
    mock_iokit_env_t *env = (mock_iokit_env_t *)ctx;
    env->open_calls++;
    if (uc_type != EDEN_GPU_USERCLIENT_DISPLAY)
        return -1;
    if (strcmp(svc, EDEN_GPU_SERVICE_INTEL) == 0 && env->has_intel) {
        *out_conn = 101u;
        return 0;
    }
    if (strcmp(svc, EDEN_GPU_SERVICE_DRMKPI) == 0 && env->has_drmkpi) {
        *out_conn = 102u;
        return 0;
    }
    if (strcmp(svc, EDEN_GPU_SERVICE_VIRTIO) == 0 && env->has_virtio) {
        *out_conn = 103u;
        return 0;
    }
    return -1;
}

static void mock_close(void *ctx, io_connect_t conn) {
    mock_iokit_env_t *env = (mock_iokit_env_t *)ctx;
    (void)conn;
    env->close_calls++;
}

static int mock_call_scalar(void *ctx, io_connect_t conn, uint32_t sel, const uint64_t *in_s,
                            uint32_t in_c, uint64_t *out_s, uint32_t *out_c) {
    mock_iokit_env_t *env = (mock_iokit_env_t *)ctx;
    env->last_selector = sel;

    switch (sel) {
    case kEdenGPUSelectorGetCapabilities:
        if (conn == 102u && !env->drmkpi_has_provider)
            return -1;
        if (out_s != NULL && out_c != NULL && *out_c >= 6u) {
            if (conn == 101u) {
                out_s[0] = EDEN_GPU_VENDOR_INTEL;
                out_s[1] = EDEN_GPU_PRIORITY_NATIVE_HW;
                out_s[2] = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                           EDEN_GPU_CAP_BACKLIGHT;
            } else {
                out_s[0] = EDEN_GPU_VENDOR_VIRTIO;
                out_s[1] = EDEN_GPU_PRIORITY_VIRTIO;
                out_s[2] = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                           EDEN_GPU_CAP_SCANOUT_BLOB;
            }
            out_s[3] = env->mode_w;
            out_s[4] = env->mode_h;
            out_s[5] = env->mode_w * 4u;
            *out_c = 6u;
        }
        return 0;
    case kEdenGPUSelectorSetRefreshSuppression:
        if (in_c < 1u)
            return -1;
        if (out_s != NULL && out_c != NULL && *out_c >= 1u)
            out_s[0] = (uint64_t)env->refresh_suppressed;
        env->refresh_suppressed = (in_s[0] != 0ULL) ? 1 : 0;
        return 0;
    case kEdenGPUSelectorSetMode:
        if (env->fail_set_mode || in_c < 2u)
            return -1;
        env->mode_w = (uint32_t)in_s[0];
        env->mode_h = (uint32_t)in_s[1];
        if (out_s != NULL && out_c != NULL && *out_c >= 3u) {
            out_s[0] = env->mode_w;
            out_s[1] = env->mode_h;
            out_s[2] = env->mode_w * 4u;
        }
        return 0;
    case kEdenGPUSelectorFlush:
        if (in_c < 4u)
            return -1;
        env->flush_calls++;
        env->flush_x = (uint32_t)in_s[0];
        env->flush_y = (uint32_t)in_s[1];
        env->flush_w = (uint32_t)in_s[2];
        env->flush_h = (uint32_t)in_s[3];
        return 0;
    case kEdenGPUSelectorUpdateCursor:
        if (in_c < 5u)
            return -1;
        env->cursor_updates++;
        return 0;
    case kEdenGPUSelectorMoveCursor:
        if (in_c < 2u)
            return -1;
        env->cursor_moves++;
        return 0;
    case kEdenGPUSelectorGetBrightness:
        if (conn != 101u || out_s == NULL || out_c == NULL || *out_c < 3u)
            return -1;
        out_s[0] = env->brightness_norm / 10u;
        out_s[1] = 1000u;
        out_s[2] = env->brightness_norm;
        *out_c = 3u;
        return 0;
    case kEdenGPUSelectorSetBrightness:
        if (conn != 101u || in_c < 1u)
            return -1;
        env->brightness_norm = (uint32_t)in_s[0];
        return 0;
    default:
        return -1;
    }
}

static int mock_call_method(void *ctx, io_connect_t conn, uint32_t sel, const uint64_t *in_s,
                            uint32_t in_c, const void *in_st, size_t in_sz, uint64_t *out_s,
                            uint32_t *out_c, void *out_st, size_t *out_sz) {
    mock_iokit_env_t *env = (mock_iokit_env_t *)ctx;
    (void)conn;
    (void)out_s;
    (void)out_c;
    (void)out_st;
    (void)out_sz;
    env->last_selector = sel;
    if (sel == kEdenGPUSelectorSetCursorImage && in_c >= 2u && in_st != NULL &&
        in_sz == (size_t)in_s[0] * (size_t)in_s[1] * 4u) {
        env->cursor_imgs++;
        return 0;
    }
    return -1;
}

static const sl_display_io_ops_t g_mock_ops = {
    .open_service = mock_open,
    .close_service = mock_close,
    .call_scalar = mock_call_scalar,
    .call_method = mock_call_method,
};

static void test_virtio_vm_parity(void) {
    /* QEMU VM scenario: empty EdenDRMKPI + live IOVirtIOGPU -> picks VirtIO */
    mock_iokit_env_t env = {.has_intel = 0,
                            .has_drmkpi = 1,
                            .drmkpi_has_provider = 0,
                            .has_virtio = 1,
                            .mode_w = 1280u,
                            .mode_h = 800u};
    sl_display_backend_t be;
    sl_display_backend_init(&be, &g_mock_ops, &env);

    CHECK(sl_display_backend_ensure_open(&be) == 0, "VM opens IOVirtIOGPU");
    CHECK(strcmp(sl_display_backend_name(&be), EDEN_GPU_SERVICE_VIRTIO) == 0,
          "VM backend name is IOVirtIOGPU");
    CHECK(sl_display_backend_raw_conn(&be) == 103u, "VM raw conn preserved");
    CHECK(be.refresh_suppressed == 1 && env.refresh_suppressed == 1,
          "VM refresh suppression enabled on open");
    CHECK(env.close_calls == 1u, "empty EdenDRMKPI handle closed cleanly");

    uint32_t w = 0u, h = 0u, s = 0u;
    CHECK(sl_display_backend_set_mode(&be, 2560u, 1600u, &w, &h, &s) == 0, "VM Retina modeset");
    CHECK(w == 2560u && h == 1600u && s == 2560u * 4u, "VM modeset output dims");

    sl_display_backend_flush_rect(&be, -10, 20, 300, 200);
    CHECK(env.flush_calls == 1u && env.flush_x == 0u && env.flush_y == 20u && env.flush_w == 300u &&
              env.flush_h == 200u,
          "VM flush clamps negative origin");

    CHECK(sl_display_backend_cursor_move(&be, 100u, 200u) == 0, "VM cursor move");
    CHECK(sl_display_backend_cursor_update(&be, 100u, 200u, 2u, 2u, 1) == 0, "VM cursor update");
    uint32_t img[64 * 64];
    memset(img, 0xAA, sizeof(img));
    CHECK(sl_display_backend_cursor_set_image(&be, img, 64u, 64u) == 0, "VM cursor image");
    CHECK(env.cursor_moves == 1u && env.cursor_updates == 1u && env.cursor_imgs == 1u,
          "VM cursor call counts");

    /* VirtIO does not expose backlight */
    eden_gpu_brightness_info_t bi;
    CHECK(sl_display_backend_get_brightness(&be, &bi) == -1, "VirtIO brightness unsupported");

    sl_display_backend_close(&be);
}

static void test_intel_priority_and_brightness(void) {
    /* Hardware laptop scenario: Intel + VirtIO both present -> Intel wins */
    mock_iokit_env_t env = {.has_intel = 1,
                            .has_drmkpi = 1,
                            .drmkpi_has_provider = 1,
                            .has_virtio = 1,
                            .mode_w = 1920u,
                            .mode_h = 1080u,
                            .brightness_norm = 6000u};
    sl_display_backend_t be;
    sl_display_backend_init(&be, &g_mock_ops, &env);

    CHECK(sl_display_backend_ensure_open(&be) == 0, "Intel opens first");
    CHECK(strcmp(sl_display_backend_name(&be), EDEN_GPU_SERVICE_INTEL) == 0,
          "Intel preempts EdenDRMKPI and VirtIO");
    CHECK(be.vendor == EDEN_GPU_VENDOR_INTEL, "Intel vendor detected");

    eden_gpu_brightness_info_t bi;
    CHECK(sl_display_backend_get_brightness(&be, &bi) == 0, "Intel get brightness");
    CHECK(bi.normalized == 6000u && bi.supported == 1u, "Intel brightness value matches");
    CHECK(sl_display_backend_set_brightness(&be, 25000u) == 0, "Intel set brightness clamps");
    CHECK(env.brightness_norm == EDEN_GPU_BRIGHTNESS_MAX_NORM, "Intel brightness clamped to 10000");

    /* Explicit fallback to firmware GOP */
    sl_display_backend_fallback_to_firmware(&be);
    CHECK(sl_display_backend_is_firmware_fallback(&be) == 1, "fallback flag active");
    CHECK(sl_display_backend_has_gpu(&be) == 0, "GPU conn closed on fallback");
    CHECK(strcmp(sl_display_backend_name(&be), EDEN_GPU_SERVICE_GOP) == 0,
          "fallback name is IOGOPFramebuffer");
    CHECK(be.fallback_count == 1u, "fallback count incremented");
}

static void test_firmware_only_fallback(void) {
    /* No PCI GPU present: clean fallback to /dev/fb / IOGOPFramebuffer */
    mock_iokit_env_t env = {0};
    sl_display_backend_t be;
    sl_display_backend_init(&be, &g_mock_ops, &env);

    CHECK(sl_display_backend_ensure_open(&be) == -1,
          "no GPU returns -1 and selects firmware fallback");
    CHECK(sl_display_backend_is_firmware_fallback(&be) == 1, "firmware fallback active");
    CHECK(strcmp(sl_display_backend_name(&be), EDEN_GPU_SERVICE_GOP) == 0,
          "firmware fallback service name");
    /* Flush is safe no-op in firmware mode */
    sl_display_backend_flush_rect(&be, 0, 0, 1024, 768);
    CHECK(env.flush_calls == 0u, "firmware flush does not issue IOConnect");
}

int main(void) {
    test_virtio_vm_parity();
    test_intel_priority_and_brightness();
    test_firmware_only_fallback();
    printf("=== GPU-6 SLDisplayBackend host test: pass=%d fail=%d ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
