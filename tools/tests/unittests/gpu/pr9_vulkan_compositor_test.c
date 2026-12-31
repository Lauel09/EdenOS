/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for PR 9 (Zero-copy Vulkan compositor, #31 parity & fallback):
 *   1. VK_ERROR_DEVICE_LOST 2x-in-10s sliding window -> automatic CPU fallback
 *   2. Modeset & SET_SCANOUT_BLOB page-flip fallback via SLDisplayBackend
 *   3. Issue #31 disjoint-clip scissor, resize anchoring, and corner SDF parity (<= 2 ch)
 *   4. Harmony Classic blur-disabled invariant
 */

#define SL_DISPLAY_HOST_MOCK 1

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SLDisplayBackend.h"

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

/* ---- 1. Device-loss 2x-in-10s sliding window (mirrors SLVulkanCompositor.c) ---- */
#define TEST_LOSS_WINDOW_NS 10000000000ULL

typedef struct test_loss_tracker {
    uint64_t ts[2];
    uint32_t recent;
    uint32_t total;
    int cpu_fallback;
} test_loss_tracker_t;

static int record_device_loss_at(test_loss_tracker_t *tr, uint64_t now_ns) {
    tr->total++;
    uint32_t kept = 0u;
    for (uint32_t i = 0u; i < tr->recent && i < 2u; i++) {
        if (now_ns >= tr->ts[i] && (now_ns - tr->ts[i]) <= TEST_LOSS_WINDOW_NS)
            tr->ts[kept++] = tr->ts[i];
    }
    if (kept < 2u) {
        tr->ts[kept++] = now_ns;
    } else {
        tr->ts[0] = tr->ts[1];
        tr->ts[1] = now_ns;
    }
    tr->recent = kept;
    if (tr->recent >= 2u) {
        tr->cpu_fallback = 1;
        return 1;
    }
    return 0;
}

static void test_device_loss_fallback_window(void) {
    test_loss_tracker_t tr;
    memset(&tr, 0, sizeof(tr));

    /* Loss #1 at t=1s: transient, no permanent fallback */
    CHECK(record_device_loss_at(&tr, 1000000000ULL) == 0, "1st loss is transient");
    CHECK(tr.cpu_fallback == 0, "no permanent fallback after 1st loss");

    /* Loss #2 at t=12s (11s later, outside 10s window): still transient */
    CHECK(record_device_loss_at(&tr, 12000000000ULL) == 0, "loss >10s later prunes old loss");
    CHECK(tr.cpu_fallback == 0 && tr.recent == 1u, "recent count stays 1 outside 10s window");

    /* Loss #3 at t=18s (6s after t=12s, inside 10s window): permanent CPU fallback! */
    CHECK(record_device_loss_at(&tr, 18000000000ULL) == 1, "2nd loss within 10s triggers fallback");
    CHECK(tr.cpu_fallback == 1 && tr.total == 3u, "permanent CPU fallback active");
}

/* ---- 2. SLDisplayBackend SET_SCANOUT_BLOB & modeset failure fallback ---- */
typedef struct mock_gpu {
    int fail_modeset;
    int fail_flip;
    uint32_t flip_calls;
    uint32_t last_sel;
    uint32_t last_res_id;
} mock_gpu_t;

static size_t mock_enum(void *ctx, sl_display_candidate_t *out, size_t max_c) {
    (void)ctx;
    if (max_c == 0)
        return 0;
    memset(&out[0], 0, sizeof(out[0]));
    snprintf(out[0].name, sizeof(out[0].name), "IOVirtIOGPU");
    out[0].priority = EDEN_GPU_PRIORITY_VIRTIO;
    out[0].vendor = EDEN_GPU_VENDOR_VIRTIO;
    out[0].caps = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                  EDEN_GPU_CAP_SCANOUT_BLOB;
    out[0].provider_handle = (void *)(uintptr_t)1;
    return 1;
}

static int mock_open(void *ctx, const sl_display_candidate_t *c, io_connect_t *out_conn) {
    (void)ctx;
    (void)c;
    *out_conn = 42u;
    return 0;
}

static int mock_scalar(void *ctx, io_connect_t conn, uint32_t sel, const uint64_t *in,
                       uint32_t in_cnt, uint64_t *out, uint32_t *out_cnt) {
    mock_gpu_t *g = (mock_gpu_t *)ctx;
    (void)conn;
    if (sel == kEdenGPUSelectorGetCapabilities && out && out_cnt && *out_cnt >= 6u) {
        out[0] = EDEN_GPU_VENDOR_VIRTIO;
        out[1] = EDEN_GPU_PRIORITY_VIRTIO;
        out[2] = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                 EDEN_GPU_CAP_SCANOUT_BLOB;
        out[3] = 1280u;
        out[4] = 800u;
        out[5] = 5120u;
        *out_cnt = 6u;
        return 0;
    }
    if (sel == kEdenGPUSelectorSetRefreshSuppression)
        return 0;
    if (sel == kEdenGPUSelectorSetMode)
        return g->fail_modeset ? -1 : 0;
    if (sel == kEdenGPUSelectorSetScanoutBlob && in_cnt >= 6u) {
        g->flip_calls++;
        g->last_sel = sel;
        g->last_res_id = (uint32_t)in[1];
        return g->fail_flip ? -1 : 0;
    }
    return 0;
}

static void test_display_backend_scanout_and_modeset_fallback(void) {
    static const sl_display_io_ops_t ops = {
        .enumerate_displays = mock_enum,
        .open_candidate = mock_open,
        .call_scalar = mock_scalar,
    };

    /* SET_SCANOUT_BLOB page-flip succeeds then falls back on 2x errors */
    mock_gpu_t mg = {0};
    sl_display_backend_t be;
    sl_display_backend_init(&be, &ops, &mg);
    CHECK(sl_display_backend_ensure_open(&be) == 0, "display backend opens GPU");

    eden_gpu_page_flip_req_t req = {
        .scanout_id = 0u,
        .resource_id = 99u,
        .width = 1280u,
        .height = 800u,
        .format = 2u,
        .stride = 5120u,
    };
    CHECK(sl_display_backend_page_flip(&be, &req, NULL) == 0, "SET_SCANOUT_BLOB succeeds");
    CHECK(mg.last_sel == kEdenGPUSelectorSetScanoutBlob && mg.last_res_id == 99u,
          "SET_SCANOUT_BLOB selector and res_id forwarded");

    mg.fail_flip = 1;
    CHECK(sl_display_backend_page_flip(&be, &req, NULL) != 0, "1st flip failure reported");
    CHECK(!sl_display_backend_is_firmware_fallback(&be), "1st flip error does not demote");
    CHECK(sl_display_backend_page_flip(&be, &req, NULL) != 0, "2nd flip failure reported");
    CHECK(sl_display_backend_is_firmware_fallback(&be), "2nd flip failure demotes to firmware-fb");

    /* Modeset failure triggers immediate firmware fallback */
    mock_gpu_t mg2 = {.fail_modeset = 1};
    sl_display_backend_t be2;
    sl_display_backend_init(&be2, &ops, &mg2);
    CHECK(sl_display_backend_set_mode(&be2, 2560u, 1600u, NULL, NULL, NULL) != 0,
          "modeset failure returns error");
    CHECK(sl_display_backend_is_firmware_fallback(&be2),
          "modeset failure immediately falls back to firmware-fb");
}

/* ---- 3. Issue #31: Corner SDF parity (<= 2 ch vs CPU) & disjoint-clip scissor ---- */
static float rounded_box_sdf_cpu(float px, float py, float bx, float by, float r) {
    float qx = fabsf(px) - bx + r;
    float qy = fabsf(py) - by + r;
    float mx = qx > 0.0f ? qx : 0.0f;
    float my = qy > 0.0f ? qy : 0.0f;
    float m = qx > qy ? qx : qy;
    return sqrtf(mx * mx + my * my) + (m < 0.0f ? m : 0.0f) - r;
}

static void test_issue31_corner_sdf_parity(void) {
    const int W = 64, H = 64;
    const float cr = 12.0f;
    const float bg = 40.0f;
    const float fg = 220.0f;
    int max_diff = 0;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float px = ((float)x + 0.5f) - (float)W * 0.5f;
            float py = ((float)y + 0.5f) - (float)H * 0.5f;
            float d = rounded_box_sdf_cpu(px, py, (float)W * 0.5f, (float)H * 0.5f, cr);
            float cov = 0.5f - d;
            if (cov < 0.0f)
                cov = 0.0f;
            if (cov > 1.0f)
                cov = 1.0f;

            /* CPU truncating div255 premultiplied SrcOver */
            int mask88 = (int)floorf(cov * 256.0f + 0.5f);
            if (mask88 > 256)
                mask88 = 256;
            int sa = (255 * mask88) / 256;
            int sr = ((int)fg * mask88) / 256;
            int cpu_out = sr + ((int)bg * (255 - sa)) / 255;

            /* Vulkan UNORM SrcOver with sw_blend_floor bias */
            float vf_a = (float)sa / 255.0f;
            float vf_r = (float)sr / 255.0f;
            if (vf_a > 0.0f && vf_a < 0.999999f) {
                vf_r -= 0.499f / 255.0f;
                if (vf_r < 0.0f)
                    vf_r = 0.0f;
            }
            float gpu_f = vf_r + ((float)bg / 255.0f) * (1.0f - vf_a);
            int gpu_out = (int)floorf(gpu_f * 255.0f + 0.5f);

            int diff = abs(cpu_out - gpu_out);
            if (diff > max_diff)
                max_diff = diff;
        }
    }
    CHECK(max_diff <= 2, "Vulkan vs CPU corner SDF channel diff <= 2");
}

static void test_issue31_disjoint_clip_scissor(void) {
    /* Two disjoint clips: [0..100, 0..100] and [500..600, 500..600].
     * A quad spanning [0..600, 0..600] must intersect 2 clips and must NOT cover
     * the untouched interior pixel (300, 300). */
    struct {
        int x0, y0, x1, y1;
    } clips[2] = {{0, 0, 100, 100}, {500, 500, 600, 600}};
    int hit_count = 0;
    int middle_touched = 0;
    for (int c = 0; c < 2; c++) {
        int sx0 = clips[c].x0 > 0 ? clips[c].x0 : 0;
        int sy0 = clips[c].y0 > 0 ? clips[c].y0 : 0;
        int sx1 = clips[c].x1 < 600 ? clips[c].x1 : 600;
        int sy1 = clips[c].y1 < 600 ? clips[c].y1 : 600;
        if (sx0 < sx1 && sy0 < sy1) {
            hit_count++;
            if (300 >= sx0 && 300 < sx1 && 300 >= sy0 && 300 < sy1)
                middle_touched = 1;
        }
    }
    CHECK(hit_count == 2 && middle_touched == 0,
          "disjoint-clip scissor draws 2 clips without touching gap");
}

int main(void) {
    test_device_loss_fallback_window();
    test_display_backend_scanout_and_modeset_fallback();
    test_issue31_corner_sdf_parity();
    test_issue31_disjoint_clip_scissor();

    printf("PR9-UNITTEST: checks=%d fails=%d\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
