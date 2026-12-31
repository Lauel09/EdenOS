/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for SLDisplayBackend (PR 7 / #450, #451):
 *   - IORegistry EdenDisplay / EdenGPUPriority discovery (no hardcoded names)
 *   - eden_gpu=off firmware fallback
 *   - Capability gating (modeset, flush, page-flip, VBlank, HW cursor)
 *   - Negative-origin and active-bounds rect clipping + flush error return
 *   - Atomic page-flip & VBlank wait
 *   - Wired runtime fallback on modeset error and repeated flush/flip failures
 */

#define SL_DISPLAY_HOST_MOCK 1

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

typedef struct mock_display_env {
    int gpu_disabled;
    size_t cand_count;
    sl_display_candidate_t cands[8];
    int open_fail_idx;
    int fail_set_mode;
    int fail_flush;
    int fail_flip;
    int close_calls;
    int release_calls;
    int flush_calls;
    uint64_t last_flush[4];
    int flip_calls;
    uint32_t last_flip_sel;
    int vblank_calls;
    int cursor_calls;
    uint64_t cap_override;
    int use_cap_override;
} mock_display_env_t;

static int mock_is_gpu_disabled(void *ctx) {
    mock_display_env_t *e = (mock_display_env_t *)ctx;
    return e->gpu_disabled;
}

static size_t mock_enumerate_displays(void *ctx, sl_display_candidate_t *out_list,
                                      size_t max_count) {
    mock_display_env_t *e = (mock_display_env_t *)ctx;
    size_t n = e->cand_count < max_count ? e->cand_count : max_count;
    for (size_t i = 0; i < n; i++)
        out_list[i] = e->cands[i];
    return n;
}

static int mock_open_candidate(void *ctx, const sl_display_candidate_t *cand,
                               io_connect_t *out_conn) {
    mock_display_env_t *e = (mock_display_env_t *)ctx;
    uintptr_t idx = (uintptr_t)cand->provider_handle;
    if (e->open_fail_idx > 0 && (int)idx == e->open_fail_idx)
        return -1;
    *out_conn = (io_connect_t)(0x100u + idx);
    return 0;
}

static void mock_release_candidates(void *ctx, sl_display_candidate_t *list, size_t count) {
    (void)list;
    (void)count;
    ((mock_display_env_t *)ctx)->release_calls++;
}

static void mock_close_service(void *ctx, io_connect_t conn) {
    (void)conn;
    ((mock_display_env_t *)ctx)->close_calls++;
}

static int mock_call_scalar(void *ctx, io_connect_t conn, uint32_t selector,
                            const uint64_t *in_scalars, uint32_t in_cnt, uint64_t *out_scalars,
                            uint32_t *in_out_cnt) {
    (void)conn;
    mock_display_env_t *e = (mock_display_env_t *)ctx;
    switch (selector) {
    case kEdenGPUSelectorGetCapabilities:
        if (e->use_cap_override && out_scalars && in_out_cnt && *in_out_cnt >= 6u) {
            out_scalars[0] = EDEN_GPU_VENDOR_INTEL;
            out_scalars[1] = EDEN_GPU_PRIORITY_NATIVE_HW;
            out_scalars[2] = e->cap_override;
            out_scalars[3] = 1920u;
            out_scalars[4] = 1080u;
            out_scalars[5] = 1920u * 4u;
            *in_out_cnt = 6u;
            return 0;
        }
        return -1;
    case kEdenGPUSelectorSetRefreshSuppression:
        if (out_scalars && in_out_cnt && *in_out_cnt >= 1u) {
            out_scalars[0] = 0u;
            *in_out_cnt = 1u;
        }
        return 0;
    case kEdenGPUSelectorSetMode:
        if (e->fail_set_mode)
            return -1;
        if (out_scalars && in_out_cnt && *in_out_cnt >= 3u && in_cnt >= 2u) {
            out_scalars[0] = in_scalars[0];
            out_scalars[1] = in_scalars[1];
            out_scalars[2] = in_scalars[0] * 4u;
            *in_out_cnt = 3u;
        }
        return 0;
    case kEdenGPUSelectorFlush:
        e->flush_calls++;
        if (in_cnt >= 4u)
            memcpy(e->last_flush, in_scalars, sizeof(e->last_flush));
        return e->fail_flush ? -1 : 0;
    case kEdenGPUSelectorPageFlip:
    case kEdenGPUSelectorSetScanoutBlob:
        e->flip_calls++;
        e->last_flip_sel = selector;
        if (e->fail_flip)
            return -1;
        if (selector == kEdenGPUSelectorPageFlip && out_scalars && in_out_cnt && *in_out_cnt >= 2u) {
            out_scalars[0] = 42u;
            out_scalars[1] = 16666667ULL;
            *in_out_cnt = 2u;
        }
        return 0;
    case kEdenGPUSelectorWaitVBlank:
        e->vblank_calls++;
        if (out_scalars && in_out_cnt && *in_out_cnt >= 2u) {
            out_scalars[0] = 43u;
            out_scalars[1] = 33333334ULL;
            *in_out_cnt = 2u;
        }
        return 0;
    case kEdenGPUSelectorUpdateCursor:
    case kEdenGPUSelectorMoveCursor:
        e->cursor_calls++;
        return 0;
    default:
        return -1;
    }
}

static int mock_call_method(void *ctx, io_connect_t conn, uint32_t selector,
                            const uint64_t *in_scalars, uint32_t in_cnt, const void *in_struct,
                            size_t in_struct_sz, uint64_t *out_scalars, uint32_t *in_out_cnt,
                            void *out_struct, size_t *in_out_struct_sz) {
    (void)conn; (void)in_scalars; (void)in_cnt; (void)in_struct; (void)in_struct_sz;
    (void)out_scalars; (void)in_out_cnt; (void)out_struct; (void)in_out_struct_sz;
    if (selector == kEdenGPUSelectorSetCursorImage) {
        ((mock_display_env_t *)ctx)->cursor_calls++;
        return 0;
    }
    return -1;
}

static const sl_display_io_ops_t kMockOps = {
    .is_gpu_disabled = mock_is_gpu_disabled,
    .enumerate_displays = mock_enumerate_displays,
    .open_candidate = mock_open_candidate,
    .release_candidates = mock_release_candidates,
    .close_service = mock_close_service,
    .call_scalar = mock_call_scalar,
    .call_method = mock_call_method,
};

static sl_display_candidate_t make_cand(const char *name, uint32_t prio, uint32_t vendor,
                                        uint64_t caps, uintptr_t handle) {
    sl_display_candidate_t c;
    memset(&c, 0, sizeof(c));
    snprintf(c.name, sizeof(c.name), "%s", name);
    c.priority = prio;
    c.vendor = vendor;
    c.caps = caps;
    c.uc_type = EDEN_GPU_USERCLIENT_DISPLAY;
    c.provider_handle = (void *)handle;
    return c;
}

static void test_priority_discovery(void) {
    mock_display_env_t env;
    memset(&env, 0, sizeof(env));
    env.cand_count = 3;
    env.cands[0] = make_cand("FirmwareGOP", EDEN_GPU_PRIORITY_FIRMWARE, EDEN_GPU_VENDOR_FIRMWARE,
                             EDEN_GPU_CAP_FIRMWARE_FB, 1);
    env.cands[1] = make_cand("VirtDisplay", EDEN_GPU_PRIORITY_VIRTIO, EDEN_GPU_VENDOR_VIRTIO,
                             EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT, 2);
    env.cands[2] = make_cand("CustomNativeDRM", EDEN_GPU_PRIORITY_NATIVE_HW, EDEN_GPU_VENDOR_INTEL,
                             EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                                 EDEN_GPU_CAP_PAGE_FLIP | EDEN_GPU_CAP_VBLANK |
                                 EDEN_GPU_CAP_HW_CURSOR, 3);

    sl_display_backend_t be;
    sl_display_backend_init(&be, &kMockOps, &env);
    CHECK(sl_display_backend_ensure_open(&be) == 0, "priority discovery opens highest priority");
    CHECK(strcmp(sl_display_backend_name(&be), "CustomNativeDRM") == 0, "selected native provider");
    CHECK(sl_display_backend_priority(&be) == EDEN_GPU_PRIORITY_NATIVE_HW, "priority == 100");
    CHECK(sl_display_backend_has_gpu(&be) == 1, "has_gpu == 1");
    CHECK(env.release_calls == 1, "candidates released");
    sl_display_backend_close(&be);
    CHECK(env.close_calls == 1, "connection closed");

    /* If highest priority fails open, falls through to next priority */
    env.open_fail_idx = 3;
    sl_display_backend_init(&be, &kMockOps, &env);
    CHECK(sl_display_backend_ensure_open(&be) == 0, "falls through to VirtDisplay");
    CHECK(strcmp(sl_display_backend_name(&be), "VirtDisplay") == 0, "selected VirtDisplay");
    sl_display_backend_close(&be);
}

static void test_eden_gpu_off(void) {
    mock_display_env_t env;
    memset(&env, 0, sizeof(env));
    env.gpu_disabled = 1;
    env.cand_count = 1;
    env.cands[0] = make_cand("CustomNativeDRM", EDEN_GPU_PRIORITY_NATIVE_HW, EDEN_GPU_VENDOR_INTEL,
                             EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT, 1);

    sl_display_backend_t be;
    sl_display_backend_init(&be, &kMockOps, &env);
    CHECK(sl_display_backend_ensure_open(&be) == -1, "eden_gpu=off skips hardware display");
    CHECK(sl_display_backend_is_firmware_fallback(&be) == 1, "firmware fallback active");
    CHECK(strcmp(sl_display_backend_name(&be), "firmware-fb") == 0, "name is firmware-fb");
}

static void test_clipping_and_capabilities(void) {
    mock_display_env_t env;
    memset(&env, 0, sizeof(env));
    env.cand_count = 1;
    env.cands[0] = make_cand("ClipDisplay", EDEN_GPU_PRIORITY_VIRTIO, EDEN_GPU_VENDOR_VIRTIO,
                             EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT, 1);

    sl_display_backend_t be;
    sl_display_backend_init(&be, &kMockOps, &env);
    uint32_t rw = 0, rh = 0, rs = 0;
    CHECK(sl_display_backend_set_mode(&be, 1280, 800, &rw, &rh, &rs) == 0, "set_mode ok");
    CHECK(rw == 1280 && rh == 800 && rs == 5120, "mode geometry returned");

    /* Negative-origin rect: (-10, -20, 100, 80) -> clipped to (0, 0, 90, 60) */
    CHECK(sl_display_backend_flush_rect(&be, -10, -20, 100, 80) == 0, "neg-origin flush ok");
    CHECK(env.flush_calls == 1, "flush invoked once");
    CHECK(env.last_flush[0] == 0 && env.last_flush[1] == 0 &&
          env.last_flush[2] == 90 && env.last_flush[3] == 60,
          "negative origin clipped width/height accurately");

    /* Completely off-screen negative rect is a no-op returning 0 */
    CHECK(sl_display_backend_flush_rect(&be, -50, 10, 40, 20) == 0, "offscreen rect ok");
    CHECK(env.flush_calls == 1, "offscreen rect skipped hardware flush");

    /* Right/bottom bounds clipping against 1280x800 */
    CHECK(sl_display_backend_flush_rect(&be, 1200, 750, 200, 100) == 0, "right/bottom clip ok");
    CHECK(env.last_flush[0] == 1200 && env.last_flush[1] == 750 &&
          env.last_flush[2] == 80 && env.last_flush[3] == 50,
          "bounds clipped to 1280x800");

    /* Capability gating: HW cursor, page-flip, VBlank rejected when caps absent */
    CHECK(sl_display_backend_cursor_move(&be, 10, 10) == -1, "cursor gated when cap absent");
    CHECK(sl_display_backend_wait_vblank(&be, 0, 100, NULL) == -1, "vblank gated when cap absent");
    eden_gpu_page_flip_req_t freq = {0, 1, 1280, 800, 1, 5120, 0};
    CHECK(sl_display_backend_page_flip(&be, &freq, NULL) == -1, "page_flip gated when cap absent");
    CHECK(env.cursor_calls == 0 && env.vblank_calls == 0 && env.flip_calls == 0,
          "gated ops never reached kernel");
    sl_display_backend_close(&be);
}

static void test_page_flip_vblank_and_fallback(void) {
    mock_display_env_t env;
    memset(&env, 0, sizeof(env));
    env.cand_count = 1;
    env.cands[0] = make_cand("FlipDisplay", EDEN_GPU_PRIORITY_NATIVE_HW, EDEN_GPU_VENDOR_INTEL,
                             EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT |
                                 EDEN_GPU_CAP_PAGE_FLIP | EDEN_GPU_CAP_VBLANK |
                                 EDEN_GPU_CAP_HW_CURSOR, 1);

    sl_display_backend_t be;
    sl_display_backend_init(&be, &kMockOps, &env);
    CHECK(sl_display_backend_ensure_open(&be) == 0, "open FlipDisplay");

    eden_gpu_page_flip_req_t freq = {0, 7, 1920, 1080, 1, 7680, 0};
    eden_gpu_vblank_info_t vb;
    CHECK(sl_display_backend_page_flip(&be, &freq, &vb) == 0, "page_flip succeeded");
    CHECK(env.last_flip_sel == kEdenGPUSelectorPageFlip, "used PageFlip selector");
    CHECK(vb.sequence == 42u && vb.timestamp_ns == 16666667ULL, "page_flip vblank info");

    CHECK(sl_display_backend_wait_vblank(&be, 0, 50, &vb) == 0, "wait_vblank succeeded");
    CHECK(vb.sequence == 43u && vb.timestamp_ns == 33333334ULL, "wait_vblank info");

    /* Runtime fallback after consecutive flush errors */
    env.fail_flush = 1;
    CHECK(sl_display_backend_flush_rect(&be, 0, 0, 64, 64) == -1, "1st flush error returned -1");
    CHECK(sl_display_backend_has_gpu(&be) == 1, "still active after 1st transient error");
    CHECK(sl_display_backend_flush_rect(&be, 0, 0, 64, 64) == -1, "2nd flush error returned -1");
    CHECK(sl_display_backend_is_firmware_fallback(&be) == 1,
          "runtime fallback engaged after 2 consecutive flush errors");
    CHECK(be.fallback_count == 1u, "fallback_count incremented");

    /* Modeset failure triggers immediate fallback */
    env.fail_flush = 0;
    env.fail_set_mode = 1;
    sl_display_backend_init(&be, &kMockOps, &env);
    CHECK(sl_display_backend_set_mode(&be, 1920, 1080, NULL, NULL, NULL) == -1,
          "modeset error returned -1");
    CHECK(sl_display_backend_is_firmware_fallback(&be) == 1,
          "modeset failure triggered immediate firmware fallback");
}

int main(void) {
    test_priority_discovery();
    test_eden_gpu_off();
    test_clipping_and_capabilities();
    test_page_flip_vblank_and_fallback();

    printf("gpu6_display_backend_test: %d checks, %d failures\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
