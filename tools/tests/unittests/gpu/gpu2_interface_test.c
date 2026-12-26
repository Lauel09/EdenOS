/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * gpu2_interface_test.c - Host ASan+UBSan unit test suite for EdenDRMKPI
 * (`GPU-2`): multi-vendor provider priority, automatic fallback to GOP
 * firmware framebuffer, mode validation, scanout flush clamping, cursor,
 * backlight clamping, GEM refcounting/export/import, execbuf + fence sync,
 * and GPU hang reset / fallback recovery.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eden_drm_core.h"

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

typedef struct mock_gpu_hw {
    const char *tag;
    eden_gpu_mode_t mode;
    uint32_t brightness_norm;
    int fail_set_mode;
    int fail_reset;
    int refresh_suppressed;
    uint32_t flush_count;
    eden_gpu_rect_t last_flush;
    uint32_t cursor_moves;
    uint32_t cursor_x;
    uint32_t cursor_y;
    uint32_t cursor_img_uploads;
    uint32_t gem_allocs;
    uint32_t gem_frees;
    uint64_t next_va;
    uint32_t exec_count;
    uint64_t last_batch_va;
    uint64_t hw_completed_seqno;
    uint32_t reset_calls;
} mock_gpu_hw_t;

static int mock_get_modes(void *ctx, eden_gpu_mode_t *modes, uint32_t max_modes,
                          uint32_t *out_count) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    if (max_modes < 1u)
        return EDEN_GPU_ERR_INVAL;
    modes[0] = hw->mode;
    *out_count = 1u;
    if (max_modes >= 2u) {
        modes[1] = hw->mode;
        modes[1].width = 1920u;
        modes[1].height = 1080u;
        modes[1].stride = 1920u * 4u;
        modes[1].flags = EDEN_GPU_MODE_FLAG_PREFERRED;
        *out_count = 2u;
    }
    return EDEN_GPU_OK;
}

static int mock_set_mode(void *ctx, uint32_t w, uint32_t h, eden_gpu_mode_t *out_active) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    if (hw->fail_set_mode)
        return EDEN_GPU_ERR_IO;
    hw->mode.width = w;
    hw->mode.height = h;
    hw->mode.stride = w * 4u;
    hw->mode.bpp = 32u;
    hw->mode.refresh_mhz = 60000u;
    hw->mode.pixel_format = EDEN_GPU_FMT_BGRX8888;
    *out_active = hw->mode;
    return EDEN_GPU_OK;
}

static int mock_flush_rect(void *ctx, const eden_gpu_rect_t *rect) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    hw->flush_count++;
    hw->last_flush = *rect;
    return EDEN_GPU_OK;
}

static int mock_set_refresh_suppression(void *ctx, int suppress, int *out_prev) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    if (out_prev)
        *out_prev = hw->refresh_suppressed;
    hw->refresh_suppressed = suppress;
    return EDEN_GPU_OK;
}

static int mock_cursor_update(void *ctx, const eden_gpu_cursor_state_t *st) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    hw->cursor_x = st->x;
    hw->cursor_y = st->y;
    return EDEN_GPU_OK;
}

static int mock_cursor_move(void *ctx, uint32_t x, uint32_t y) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    hw->cursor_moves++;
    hw->cursor_x = x;
    hw->cursor_y = y;
    return EDEN_GPU_OK;
}

static int mock_cursor_set_image(void *ctx, const uint32_t *px, uint32_t w, uint32_t h) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    (void)px;
    (void)w;
    (void)h;
    hw->cursor_img_uploads++;
    return EDEN_GPU_OK;
}

static int mock_get_brightness(void *ctx, eden_gpu_brightness_info_t *info) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    info->max_level = 1000u;
    info->current_level = hw->brightness_norm / 10u;
    info->normalized = hw->brightness_norm;
    info->supported = 1u;
    return EDEN_GPU_OK;
}

static int mock_set_brightness(void *ctx, uint32_t norm) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    hw->brightness_norm = norm;
    return EDEN_GPU_OK;
}

static int mock_gem_alloc(void *ctx, uint64_t aligned_size, uint32_t flags, uint64_t *out_gpu_va,
                          void **out_priv) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    (void)flags;
    hw->gem_allocs++;
    *out_gpu_va = hw->next_va;
    hw->next_va += aligned_size;
    *out_priv = (void *)(uintptr_t)hw->gem_allocs;
    return EDEN_GPU_OK;
}

static void mock_gem_free(void *ctx, void *priv, uint64_t va, uint64_t size) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    (void)priv;
    (void)va;
    (void)size;
    hw->gem_frees++;
}

static int mock_execbuf(void *ctx, const eden_gpu_execbuf_req_t *req, uint64_t batch_va,
                        uint64_t fence_seqno) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    (void)req;
    (void)fence_seqno;
    hw->exec_count++;
    hw->last_batch_va = batch_va;
    return EDEN_GPU_OK;
}

static int mock_poll_fence(void *ctx, uint64_t *out_completed) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    *out_completed = hw->hw_completed_seqno;
    return EDEN_GPU_OK;
}

static int mock_reset_engine(void *ctx) {
    mock_gpu_hw_t *hw = (mock_gpu_hw_t *)ctx;
    hw->reset_calls++;
    return hw->fail_reset ? EDEN_GPU_ERR_IO : EDEN_GPU_OK;
}

static void test_provider_priority_and_fallback(void) {
    eden_drm_core_t core;
    eden_drm_core_init(&core);

    mock_gpu_hw_t gop = {.tag = "GOP",
                         .mode = {1024, 768, 60000, 1024 * 4, 32, EDEN_GPU_FMT_BGRX8888, 0, 0}};
    mock_gpu_hw_t virtio = {.tag = "VirtIO",
                            .mode = {1280, 800, 60000, 1280 * 4, 32, EDEN_GPU_FMT_BGRX8888, 0, 0}};
    mock_gpu_hw_t intel = {.tag = "Intel",
                           .mode = {1920, 1080, 60000, 1920 * 4, 32, EDEN_GPU_FMT_BGRX8888,
                                    EDEN_GPU_MODE_FLAG_PREFERRED, 0},
                           .brightness_norm = 7500u,
                           .next_va = 0x200000ULL};

    eden_gpu_driver_ops_t gop_ops = {
        .get_modes = mock_get_modes,
    };
    eden_gpu_driver_ops_t virtio_ops = {
        .get_modes = mock_get_modes,
        .set_mode = mock_set_mode,
        .flush_rect = mock_flush_rect,
        .set_refresh_suppression = mock_set_refresh_suppression,
        .cursor_update = mock_cursor_update,
        .cursor_move = mock_cursor_move,
        .cursor_set_image = mock_cursor_set_image,
    };
    eden_gpu_driver_ops_t intel_ops = virtio_ops;
    intel_ops.get_brightness = mock_get_brightness;
    intel_ops.set_brightness = mock_set_brightness;
    intel_ops.gem_alloc = mock_gem_alloc;
    intel_ops.gem_free = mock_gem_free;
    intel_ops.execbuf = mock_execbuf;
    intel_ops.poll_fence = mock_poll_fence;
    intel_ops.reset_engine = mock_reset_engine;

    eden_gpu_provider_desc_t gop_desc = {
        .name = EDEN_GPU_SERVICE_GOP,
        .vendor = EDEN_GPU_VENDOR_FIRMWARE,
        .priority = EDEN_GPU_PRIORITY_FIRMWARE,
        .caps = EDEN_GPU_CAP_FIRMWARE_FB,
        .initial_mode = gop.mode,
        .ops = &gop_ops,
        .ctx = &gop,
    };
    eden_gpu_provider_desc_t virtio_desc = {
        .name = EDEN_GPU_SERVICE_VIRTIO,
        .vendor = EDEN_GPU_VENDOR_VIRTIO,
        .pci_vendor_id = 0x1AF4u,
        .pci_device_id = 0x1050u,
        .priority = EDEN_GPU_PRIORITY_VIRTIO,
        .caps = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                EDEN_GPU_CAP_SCANOUT_BLOB,
        .initial_mode = virtio.mode,
        .ops = &virtio_ops,
        .ctx = &virtio,
    };
    eden_gpu_provider_desc_t intel_desc = {
        .name = EDEN_GPU_SERVICE_INTEL,
        .vendor = EDEN_GPU_VENDOR_INTEL,
        .pci_vendor_id = 0x8086u,
        .pci_device_id = 0x8A56u,
        .priority = EDEN_GPU_PRIORITY_NATIVE_HW,
        .caps = EDEN_GPU_CAP_MODESET | EDEN_GPU_CAP_FLUSH_RECT | EDEN_GPU_CAP_HW_CURSOR |
                EDEN_GPU_CAP_BACKLIGHT | EDEN_GPU_CAP_GEM_MEMORY | EDEN_GPU_CAP_EXECBUF |
                EDEN_GPU_CAP_FENCE_SYNC | EDEN_GPU_CAP_GPU_RESET,
        .initial_mode = intel.mode,
        .ops = &intel_ops,
        .ctx = &intel,
    };

    uint32_t gop_id = 0u, virtio_id = 0u, intel_id = 0u;
    CHECK(eden_drm_register_provider(&core, &gop_desc, &gop_id) == EDEN_GPU_OK, "register GOP");
    CHECK(eden_drm_get_active_provider_id(&core) == gop_id, "GOP active first");

    CHECK(eden_drm_register_provider(&core, &virtio_desc, &virtio_id) == EDEN_GPU_OK,
          "register VirtIO");
    CHECK(eden_drm_get_active_provider_id(&core) == virtio_id, "VirtIO preempts GOP");

    CHECK(eden_drm_register_provider(&core, &intel_desc, &intel_id) == EDEN_GPU_OK,
          "register Intel");
    CHECK(eden_drm_get_active_provider_id(&core) == intel_id, "Intel preempts VirtIO");

    eden_gpu_capabilities_t caps;
    CHECK(eden_drm_get_active_capabilities(&core, &caps) == EDEN_GPU_OK, "get active caps");
    CHECK(caps.vendor == EDEN_GPU_VENDOR_INTEL, "active vendor is Intel");
    CHECK(caps.pci_device_id == 0x8A56u, "active PCI device is ICL 8A56");
    CHECK(strcmp(caps.name, EDEN_GPU_SERVICE_INTEL) == 0, "active name is EdenIntelGfx");

    /* Display mode validation & flush clamping */
    CHECK(eden_drm_validate_mode(100u, 100u, 32u) == EDEN_GPU_ERR_INVAL, "reject tiny mode");
    CHECK(eden_drm_validate_mode(1920u, 1080u, 32u) == EDEN_GPU_OK, "accept 1080p");

    eden_gpu_mode_t active;
    CHECK(eden_drm_set_mode(&core, 1920u, 1080u, &active) == EDEN_GPU_OK, "set mode on Intel");
    CHECK(active.width == 1920u && active.height == 1080u, "active mode updated");

    eden_gpu_rect_t over = {1900u, 1060u, 100u, 100u};
    CHECK(eden_drm_flush_rect(&core, &over) == EDEN_GPU_OK, "clamped flush succeeds");
    CHECK(intel.last_flush.width == 20u && intel.last_flush.height == 20u,
          "flush rect clamped to active framebuffer");

    /* Cursor & refresh suppression */
    int prev = -1;
    CHECK(eden_drm_set_refresh_suppression(&core, 1, &prev) == EDEN_GPU_OK, "suppress refresh");
    CHECK(prev == 0 && intel.refresh_suppressed == 1, "refresh suppression state updated");
    CHECK(eden_drm_cursor_move(&core, 120u, 240u) == EDEN_GPU_OK, "cursor move");
    CHECK(intel.cursor_x == 120u && intel.cursor_y == 240u, "cursor coords forwarded");
    uint32_t cur_img[64 * 64];
    memset(cur_img, 0xFF, sizeof(cur_img));
    CHECK(eden_drm_cursor_set_image(&core, cur_img, 64u, 64u) == EDEN_GPU_OK,
          "cursor image upload");
    CHECK(intel.cursor_img_uploads == 1u, "cursor image upload count");

    /* Backlight clamping */
    eden_gpu_brightness_info_t binfo;
    CHECK(eden_drm_get_brightness(&core, &binfo) == EDEN_GPU_OK, "get brightness");
    CHECK(binfo.normalized == 7500u, "initial brightness 75%");
    CHECK(eden_drm_set_brightness(&core, 15000u) == EDEN_GPU_OK, "set brightness over max clamps");
    CHECK(intel.brightness_norm == EDEN_GPU_BRIGHTNESS_MAX_NORM, "brightness clamped to 10000");

    /* GEM alloc/map/export/import/refcount/free */
    eden_gpu_gem_alloc_req_t greq = {5000u, EDEN_GPU_GEM_CPU_MAPPABLE | EDEN_GPU_GEM_BATCH, 0u};
    eden_gpu_gem_alloc_resp_t gresp;
    CHECK(eden_drm_gem_alloc(&core, 1u, &greq, &gresp) == EDEN_GPU_OK, "gem alloc");
    CHECK(gresp.aligned_size == 8192u, "gem size page-aligned");
    CHECK(gresp.gpu_va == 0x200000ULL, "gem va from driver");

    uint64_t map_va = 0ULL, map_sz = 0ULL;
    CHECK(eden_drm_gem_map(&core, 1u, gresp.handle, &map_va, &map_sz) == EDEN_GPU_OK, "gem map");
    CHECK(map_va == gresp.gpu_va && map_sz == 8192u, "gem map returns va+sz");
    CHECK(eden_drm_gem_unmap(&core, 1u, gresp.handle) == EDEN_GPU_OK, "gem unmap");

    uint32_t gname = 0u, imported_h = 0u;
    uint64_t imported_sz = 0ULL;
    CHECK(eden_drm_gem_export(&core, 1u, gresp.handle, &gname) == EDEN_GPU_OK, "gem export");
    CHECK(eden_drm_gem_import(&core, 2u, gname, &imported_h, &imported_sz) == EDEN_GPU_OK,
          "gem import increments refcount");
    CHECK(imported_h == gresp.handle && imported_sz == 8192u, "imported handle matches");

    /* Context + execbuf + fence sync */
    uint32_t ctx_id = 0u;
    CHECK(eden_drm_ctx_create(&core, 1u, 0u, &ctx_id) == EDEN_GPU_OK, "ctx create");
    eden_gpu_execbuf_req_t ereq = {ctx_id, gresp.handle, 64u, 256u, 0u, 0u};
    eden_gpu_execbuf_resp_t eresp;
    CHECK(eden_drm_execbuf(&core, 1u, &ereq, &eresp) == EDEN_GPU_OK, "execbuf");
    CHECK(eresp.fence_seqno == 1ULL, "first fence seqno is 1");
    CHECK(intel.last_batch_va == gresp.gpu_va + 64ULL, "batch va + offset");

    eden_gpu_execbuf_req_t oob = {ctx_id, gresp.handle, 8000u, 512u, 0u, 0u};
    CHECK(eden_drm_execbuf(&core, 1u, &oob, &eresp) == EDEN_GPU_ERR_INVAL,
          "reject out-of-bounds batch");

    eden_gpu_fence_status_t fst;
    CHECK(eden_drm_fence_poll(&core, 1ULL, &fst) == EDEN_GPU_OK, "poll unsignaled fence");
    CHECK(fst.signaled == 0u, "fence not yet signaled");

    intel.hw_completed_seqno = 1ULL;
    CHECK(eden_drm_fence_poll(&core, 1ULL, &fst) == EDEN_GPU_OK, "poll signaled fence");
    CHECK(fst.signaled == 1u && fst.completed_seqno == 1ULL, "fence signaled via hw poll");

    /* GPU hang + reset recovery */
    CHECK(eden_drm_report_hang_and_reset(&core) == EDEN_GPU_OK, "recoverable GPU reset");
    CHECK(intel.reset_calls == 1u, "driver reset called");

    /* Refcounted free: first free decrements refcount, second destroys BO */
    CHECK(eden_drm_gem_free(&core, 1u, gresp.handle) == EDEN_GPU_OK,
          "first gem free drops ref 2->1");
    CHECK(intel.gem_frees == 0u, "BO still alive with refcount 1");
    CHECK(eden_drm_gem_free(&core, 1u, gresp.handle) == EDEN_GPU_OK, "second gem free releases BO");
    CHECK(intel.gem_frees == 1u, "BO freed in driver");

    /* Fatal mode-set failure on Intel falls back automatically to VirtIO */
    intel.fail_set_mode = 1;
    CHECK(eden_drm_set_mode(&core, 1280u, 800u, &active) == EDEN_GPU_OK,
          "fatal Intel modeset falls back cleanly");
    CHECK(eden_drm_get_active_provider_id(&core) == virtio_id,
          "active provider fell back to VirtIO");

    /* Unregistering VirtIO falls back automatically to firmware GOP */
    CHECK(eden_drm_unregister_provider(&core, virtio_id) == EDEN_GPU_OK, "unregister VirtIO");
    CHECK(eden_drm_get_active_provider_id(&core) == gop_id,
          "active provider fell back to GOP firmware");

    eden_gpu_reset_stats_t rs;
    CHECK(eden_drm_get_reset_stats(&core, &rs) == EDEN_GPU_OK, "get reset stats");
    CHECK(rs.reset_count == 1u && rs.fallback_count == 2u, "reset & fallback counters accurate");

    eden_drm_core_destroy(&core);
}

static void test_client_cleanup_and_limits(void) {
    eden_drm_core_t core;
    eden_drm_core_init(&core);

    mock_gpu_hw_t hw = {.tag = "AppleOrNvidia",
                        .mode = {2560, 1440, 60000, 2560 * 4, 32, EDEN_GPU_FMT_BGRA8888, 0, 0},
                        .next_va = 0x100000ULL};
    eden_gpu_driver_ops_t ops = {
        .gem_alloc = mock_gem_alloc,
        .gem_free = mock_gem_free,
        .execbuf = mock_execbuf,
    };
    eden_gpu_provider_desc_t desc = {
        .name = "EdenFutureGPU",
        .vendor = EDEN_GPU_VENDOR_APPLE,
        .priority = EDEN_GPU_PRIORITY_NATIVE_HW,
        .caps = EDEN_GPU_CAP_GEM_MEMORY | EDEN_GPU_CAP_EXECBUF,
        .initial_mode = hw.mode,
        .ops = &ops,
        .ctx = &hw,
    };
    CHECK(eden_drm_register_provider(&core, &desc, NULL) == EDEN_GPU_OK,
          "register future Apple/Nvidia vendor");

    eden_gpu_gem_alloc_req_t req = {4096u, EDEN_GPU_GEM_CPU_MAPPABLE, 0u};
    eden_gpu_gem_alloc_resp_t r1, r2;
    CHECK(eden_drm_gem_alloc(&core, 42u, &req, &r1) == EDEN_GPU_OK, "client 42 alloc 1");
    CHECK(eden_drm_gem_alloc(&core, 42u, &req, &r2) == EDEN_GPU_OK, "client 42 alloc 2");
    uint32_t cid = 0u;
    CHECK(eden_drm_ctx_create(&core, 42u, 0u, &cid) == EDEN_GPU_OK, "client 42 ctx");

    eden_drm_cleanup_client(&core, 42u);
    CHECK(hw.gem_frees == 2u, "client cleanup frees all owned GEM BOs");
    CHECK(eden_drm_ctx_destroy(&core, 42u, cid) == EDEN_GPU_ERR_NOENT,
          "client cleanup destroys owned contexts");

    /* Unaligned alignment and >MAX_BO_SIZE rejected */
    eden_gpu_gem_alloc_req_t bad_align = {4096u, 0u, 3000u};
    CHECK(eden_drm_gem_alloc(&core, 7u, &bad_align, &r1) == EDEN_GPU_ERR_INVAL,
          "reject non-power-of-two alignment");
    eden_gpu_gem_alloc_req_t huge = {EDEN_GPU_MAX_BO_SIZE + 4096ULL, 0u, 0u};
    CHECK(eden_drm_gem_alloc(&core, 7u, &huge, &r1) == EDEN_GPU_ERR_INVAL, "reject oversized BO");

    eden_drm_core_destroy(&core);
}

int main(void) {
    test_provider_priority_and_fallback();
    test_client_cleanup_and_limits();
    printf("=== GPU-2 EdenDRMKPI host test: pass=%d fail=%d ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
