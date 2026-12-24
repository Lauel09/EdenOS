/* SPDX-License-Identifier: MPL-2.0
 * p1_live67_perf_reset_test.c -- Host ASan/UBSan regression test for P1-LIVE-67:
 * verifies SkyLightServer per-scenario NEON-CA perf counter reset, 512-frame p99
 * ring isolation, stage timing breakdown accuracy, and pre-fix boot contamination.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static void test_pre_fix_boot_contamination_proof(void) {
    ca_perf_counters_t p;
    memset(&p, 0, sizeof(p));

    /* Simulate boot-time full-screen frames (e.g. 55ms, 48ms, 42ms). */
    ca_perf_counters_record_frame(&p, 55000ULL, 100ULL, 48000ULL, 6900ULL, 1u, 2560, 1600);
    ca_perf_counters_record_frame(&p, 48000ULL, 80ULL, 41000ULL, 6920ULL, 1u, 2560, 1600);
    ca_perf_counters_record_frame(&p, 42000ULL, 70ULL, 35000ULL, 6930ULL, 1u, 2560, 1600);

    /* Without reset, 20 fast 3.0 ms scenario frames remain contaminated by boot. */
    for (int i = 0; i < 20; i++) {
        ca_perf_counters_record_frame(&p, 3000ULL, 20ULL, 2400ULL, 580ULL, 1u, 600, 400);
    }

    uint64_t avg_us = ca_perf_counters_avg_us(&p);
    uint64_t p99_us = ca_perf_counters_compute_p99_us(&p);
    assert(p.frames == 23ULL);
    assert(p.max_us == 55000ULL);
    assert(avg_us > 8000ULL);
    assert(p99_us >= 48000ULL);
    printf("PRE_FIX_PROOF: without reset, 20x 3.0ms frames stay contaminated "
           "(avg_us=%llu p99_us=%llu max_us=%llu)\n",
           (unsigned long long)avg_us, (unsigned long long)p99_us, (unsigned long long)p.max_us);
}

static void test_reset_clears_all_counters_and_ring(void) {
    ca_perf_counters_t p;
    memset(&p, 0, sizeof(p));

    /* Populate counters, stage accumulators, and ring with boot spikes. */
    for (int i = 0; i < 64; i++) {
        ca_perf_counters_record_frame(&p, 50000ULL, 500ULL, 42000ULL, 7500ULL, 3u, 64, 64);
    }
    p.full_flushes = 7ULL;
    assert(p.frames == 64ULL);
    assert(p.ring_count == 63u);
    assert(p.max_us == 50000ULL);

    /* Reset for isolated scenario. */
    ca_perf_counters_reset(&p, "window_drag");

    assert(p.scenario_active == 1);
    assert(strcmp(p.scenario, "window_drag") == 0);
    assert(p.frames == 0ULL);
    assert(p.total_us == 0ULL);
    assert(p.max_us == 0ULL);
    assert(p.last_us == 0ULL);
    assert(p.cursor_frames == 0ULL);
    assert(p.cursor_total_us == 0ULL);
    assert(p.ring_idx == 0u);
    assert(p.ring_count == 0u);
    assert(p.last_dirty_rects == 0u);
    assert(p.max_dirty_rects == 0u);
    assert(p.total_dirty_rects == 0ULL);
    assert(p.full_flushes == 0ULL);
    assert(p.lock_wait_total_us == 0ULL);
    assert(p.comp_total_us == 0ULL);
    assert(p.fb_present_total_us == 0ULL);
    assert(p.lock_wait_max_us == 0ULL);
    assert(p.comp_max_us == 0ULL);
    assert(p.fb_present_max_us == 0ULL);
    for (uint32_t i = 0u; i < CA_PERF_RING_CAP; i++) {
        assert(p.ring_us[i] == 0ULL);
    }
    assert(ca_perf_counters_avg_us(&p) == 0ULL);
    assert(ca_perf_counters_compute_p99_us(&p) == 0ULL);
}

static void test_isolated_scenario_accuracy_and_stages(void) {
    ca_perf_counters_t p;
    memset(&p, 0, sizeof(p));

    /* Boot spikes before reset. */
    ca_perf_counters_record_frame(&p, 90000ULL, 1000ULL, 70000ULL, 19000ULL, 4u, 2560, 1600);
    ca_perf_counters_record_frame(&p, 80000ULL, 900ULL, 60000ULL, 19100ULL, 4u, 2560, 1600);

    ca_perf_counters_reset(&p, "dock_sweep");

    /* Record 100 frames: 99 at 2500 us + 1 at 6000 us. */
    for (int i = 0; i < 99; i++) {
        ca_perf_counters_record_frame(&p, 2500ULL, 50ULL, 1800ULL, 650ULL, 1u, 300, 120);
    }
    ca_perf_counters_record_frame(&p, 6000ULL, 200ULL, 4500ULL, 1300ULL, 2u, 400, 140);

    assert(p.frames == 100ULL);
    assert(p.ring_count == 100u); /* Scenario mode records frame 1 as well. */
    assert(p.max_us == 6000ULL);
    assert(p.last_us == 6000ULL);
    assert(ca_perf_counters_avg_us(&p) == (99ULL * 2500ULL + 6000ULL) / 100ULL);
    assert(ca_perf_counters_compute_p99_us(&p) == 6000ULL);

    /* Stage breakdown averages and maxes. */
    uint64_t lock_avg = ca_perf_stage_avg_us(p.lock_wait_total_us, p.frames);
    uint64_t comp_avg = ca_perf_stage_avg_us(p.comp_total_us, p.frames);
    uint64_t fb_avg = ca_perf_stage_avg_us(p.fb_present_total_us, p.frames);
    assert(lock_avg == (99ULL * 50ULL + 200ULL) / 100ULL);
    assert(comp_avg == (99ULL * 1800ULL + 4500ULL) / 100ULL);
    assert(fb_avg == (99ULL * 650ULL + 1300ULL) / 100ULL);
    assert(p.lock_wait_max_us == 200ULL);
    assert(p.comp_max_us == 4500ULL);
    assert(p.fb_present_max_us == 1300ULL);
}

static void test_ring_wraparound_evicts_old_spikes(void) {
    ca_perf_counters_t p;
    memset(&p, 0, sizeof(p));
    ca_perf_counters_reset(&p, "scrolling");

    for (int i = 0; i < 10; i++) {
        ca_perf_counters_record_frame(&p, 20000ULL, 100ULL, 15000ULL, 4900ULL, 1u, 800, 600);
    }
    for (uint32_t i = 0u; i < CA_PERF_RING_CAP; i++) {
        ca_perf_counters_record_frame(&p, 2000ULL, 10ULL, 1500ULL, 490ULL, 1u, 800, 600);
    }

    assert(p.frames == (uint64_t)(CA_PERF_RING_CAP + 10u));
    assert(p.ring_count == CA_PERF_RING_CAP);
    assert(ca_perf_counters_compute_p99_us(&p) == 2000ULL);
    assert(p.max_us == 20000ULL);
}

static void test_scenario_name_sanitization(void) {
    char out[CA_PERF_SCENARIO_MAX];
    ca_perf_sanitize_scenario("  window_resize\n", out, sizeof(out));
    assert(strcmp(out, "window_resize") == 0);

    ca_perf_sanitize_scenario("menu-open!@# extra", out, sizeof(out));
    assert(strcmp(out, "menu-open") == 0);

    ca_perf_sanitize_scenario("   \n\t", out, sizeof(out));
    assert(strcmp(out, "unnamed") == 0);

    ca_perf_sanitize_scenario(NULL, out, sizeof(out));
    assert(strcmp(out, "unnamed") == 0);
}

static void test_opaque_span_blit_parity(void) {
    /* Verify vectorized ca_blit_opaque_span_bgra matches scalar | 0xff000000u
     * across unaligned lengths (0, 1, 3, 4, 7, 15, 16, 17, 35, 64). */
    const int32_t lengths[] = {0, 1, 2, 3, 4, 7, 15, 16, 17, 31, 35, 64};
    uint32_t src[64];
    uint32_t dst[64];
    for (int i = 0; i < 64; i++) {
        src[i] = ((uint32_t)(i * 7) << 24) | ((uint32_t)(i * 3 + 1) << 16) |
                 ((uint32_t)(i * 5 + 2) << 8) | (uint32_t)(i + 11);
    }
    for (size_t k = 0; k < sizeof(lengths) / sizeof(lengths[0]); k++) {
        int32_t n = lengths[k];
        memset(dst, 0xA5, sizeof(dst));
        ca_blit_opaque_span_bgra(dst, src, n);
        for (int32_t i = 0; i < n; i++) {
            assert(dst[i] == (src[i] | 0xff000000u));
        }
        for (int32_t i = n; i < 64; i++) {
            assert(dst[i] == 0xA5A5A5A5u);
        }
    }
}

static void test_safe_opaque_rect_and_subtract(void) {
    ca_dirty_rect_t occ;

    /* Normal opaque CSD window with 20px rounded corners insets top+bottom by 22px and sides by 1px. */
    assert(ca_window_safe_opaque_rect(100, 200, 800, 600, 1, 0, 1.0f, 0, 1, 20.0f, 1, 1, &occ) ==
           1);
    assert(occ.x0 == 101 && occ.x1 == 899);
    assert(occ.y0 == 222 && occ.y1 == 778);

    /* Translucent or backdrop windows never occlude. */
    assert(ca_window_safe_opaque_rect(100, 200, 800, 600, 1, 1, 1.0f, 0, 1, 20.0f, 1, 1, &occ) ==
           0);
    assert(ca_window_safe_opaque_rect(100, 200, 800, 600, 1, 0, 0.9f, 0, 1, 20.0f, 1, 1, &occ) ==
           0);
    assert(ca_window_safe_opaque_rect(100, 200, 800, 600, 0, 0, 1.0f, 0, 1, 20.0f, 1, 1, &occ) ==
           0);

    /* Fully occluded dirty rect yields 0 exposed strips (skips wallpaper + buried windows). */
    ca_dirty_rect_t out[4];
    ca_dirty_rect_t inner_dirty = {150, 250, 850, 750};
    assert(ca_rect_subtract(inner_dirty, occ, out) == 0);

    /* Dirty rect larger than occluder yields 4 non-overlapping exposed strips whose area + occ = dirty. */
    ca_dirty_rect_t big_dirty = {50, 150, 950, 850};
    int n = ca_rect_subtract(big_dirty, occ, out);
    assert(n == 4);
    int64_t area = (int64_t)(occ.x1 - occ.x0) * (int64_t)(occ.y1 - occ.y0);
    for (int i = 0; i < n; i++) {
        assert(out[i].x0 < out[i].x1 && out[i].y0 < out[i].y1);
        area += (int64_t)(out[i].x1 - out[i].x0) * (int64_t)(out[i].y1 - out[i].y0);
    }
    int64_t big_area =
        (int64_t)(big_dirty.x1 - big_dirty.x0) * (int64_t)(big_dirty.y1 - big_dirty.y0);
    assert(area == big_area);
}

static int channel_diff_ok(uint32_t a, uint32_t b, int max_delta) {
    for (int shift = 0; shift < 32; shift += 8) {
        int ca = (int)((a >> shift) & 0xffu);
        int cb = (int)((b >> shift) & 0xffu);
        int d = ca - cb;
        if (d < 0)
            d = -d;
        if (d > max_delta)
            return 0;
    }
    return 1;
}

static void test_blend_span_bgra_parity(void) {
    const int32_t lengths[] = {1, 2, 3, 4, 5, 7, 15, 16, 19, 31, 67};
    const uint32_t opacities[] = {0u, 1u, 64u, 128u, 200u, 255u};
    uint32_t src[67];
    uint32_t dst_vec[67];
    uint32_t dst_ref[67];

    for (size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); li++) {
        int32_t n = lengths[li];
        for (size_t oi = 0; oi < sizeof(opacities) / sizeof(opacities[0]); oi++) {
            uint32_t op = opacities[oi];
            for (int32_t i = 0; i < n; i++) {
                uint32_t a;
                if (i % 7 == 0)
                    a = 0u;
                else if (i % 7 == 1)
                    a = 255u;
                else
                    a = (uint32_t)((i * 37 + 19) & 0xff);
                /* Premultiplied channels <= a */
                uint32_t r = (uint32_t)(((i * 53 + 11) % (a + 1u)));
                uint32_t g = (uint32_t)(((i * 29 + 7) % (a + 1u)));
                uint32_t b = (uint32_t)(((i * 71 + 3) % (a + 1u)));
                src[i] = (a << 24) | (r << 16) | (g << 8) | b;
                uint32_t d = (0xffu << 24) | (((uint32_t)(i * 17 + 5) & 0xffu) << 16) |
                             (((uint32_t)(i * 41 + 9) & 0xffu) << 8) |
                             ((uint32_t)(i * 83 + 13) & 0xffu);
                dst_vec[i] = d;
                dst_ref[i] = d;
            }
            ca_blend_span_bgra(dst_vec, src, n, op);
            for (int32_t i = 0; i < n; i++) {
                dst_ref[i] = ca_composite_surface_pixel_bgra(dst_ref[i], src[i], 0, op);
                assert(channel_diff_ok(dst_vec[i], dst_ref[i], 1));
            }
        }
    }

    /* Fast-path transparent-only and opaque-only chunks */
    uint32_t zero_src[16];
    uint32_t opaq_src[16];
    uint32_t dst_t[16];
    for (int i = 0; i < 16; i++) {
        zero_src[i] = 0x00112233u;
        opaq_src[i] = 0xff000000u | (uint32_t)(i * 0x010203u);
        dst_t[i] = 0xffabcdefu;
    }
    ca_blend_span_bgra(dst_t, zero_src, 16, 255u);
    for (int i = 0; i < 16; i++)
        assert(dst_t[i] == 0xffabcdefu);
    ca_blend_span_bgra(dst_t, opaq_src, 16, 255u);
    for (int i = 0; i < 16; i++)
        assert(dst_t[i] == opaq_src[i]);
}

static void test_blend_solid_span_and_fb_copy(void) {
    uint32_t dst_vec[35];
    uint32_t dst_ref[35];
    const uint8_t alphas[] = {0u, 1u, 48u, 128u, 220u, 255u};
    for (size_t ai = 0; ai < sizeof(alphas) / sizeof(alphas[0]); ai++) {
        uint8_t sa = alphas[ai];
        uint8_t sr = (uint8_t)(sa / 2u);
        uint8_t sg = (uint8_t)(sa / 3u);
        uint8_t sb = (uint8_t)(sa / 4u);
        for (int i = 0; i < 35; i++) {
            uint32_t d = (0xffu << 24) | (((uint32_t)(i * 19 + 3) & 0xffu) << 16) |
                         (((uint32_t)(i * 31 + 7) & 0xffu) << 8) |
                         ((uint32_t)(i * 47 + 11) & 0xffu);
            dst_vec[i] = d;
            dst_ref[i] = d;
        }
        ca_blend_solid_span_bgra(dst_vec, 35, sr, sg, sb, sa);
        for (int i = 0; i < 35; i++) {
            uint32_t d = dst_ref[i];
            if (sa > 0u) {
                uint32_t ia = 255u - sa;
                uint32_t ob = sb + ((d & 0xffu) * ia + 127u) / 255u;
                uint32_t og = sg + (((d >> 8) & 0xffu) * ia + 127u) / 255u;
                uint32_t or_ = sr + (((d >> 16) & 0xffu) * ia + 127u) / 255u;
                uint32_t oa = sa + (((d >> 24) & 0xffu) * ia + 127u) / 255u;
                if (ob > 255u)
                    ob = 255u;
                if (og > 255u)
                    og = 255u;
                if (or_ > 255u)
                    or_ = 255u;
                if (oa > 255u)
                    oa = 255u;
                dst_ref[i] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
            }
            assert(channel_diff_ok(dst_vec[i], dst_ref[i], 1));
        }
    }

    uint8_t src_buf[197];
    uint8_t dst_buf[197];
    for (size_t i = 0; i < sizeof(src_buf); i++) {
        src_buf[i] = (uint8_t)((i * 29u + 7u) & 0xffu);
        dst_buf[i] = 0u;
    }
    ca_fb_copy_row(dst_buf, src_buf, sizeof(src_buf));
    assert(memcmp(dst_buf, src_buf, sizeof(src_buf)) == 0);
}

static void test_dirty_rect_coalescing_no_blowup(void) {
    ca_dirty_rect_t rects[16];
    int count = 0;

    /* Diagonal drag corner touches (old rect and new rect share only a small corner):
     * union would add ~50% dead area, so they must stay separate. */
    ca_dirty_rect_t r1 = {100, 100, 300, 300};
    ca_dirty_rect_t r2 = {295, 295, 495, 495};
    ca_dirty_rects_add(rects, &count, 16, r1, 16);
    ca_dirty_rects_add(rects, &count, 16, r2, 16);
    assert(count == 2);

    /* Dock + upper window update must stay separate (no full-screen bounding box). */
    count = 0;
    ca_dirty_rect_t win_r = {200, 80, 1000, 680};
    ca_dirty_rect_t dock_r = {800, 1480, 1760, 1600};
    ca_dirty_rects_add(rects, &count, 16, win_r, 16);
    ca_dirty_rects_add(rects, &count, 16, dock_r, 16);
    assert(count == 2);
    int64_t total_area = ca_dirty_rect_area(rects[0]) + ca_dirty_rect_area(rects[1]);
    assert(total_area == ca_dirty_rect_area(win_r) + ca_dirty_rect_area(dock_r));

    /* Adjacent/overlapping same-height strips (<= 25% waste) must coalesce into 1. */
    count = 0;
    ca_dirty_rects_add(rects, &count, 16, (ca_dirty_rect_t){100, 100, 300, 400}, 16);
    ca_dirty_rects_add(rects, &count, 16, (ca_dirty_rect_t){304, 100, 500, 400}, 16);
    assert(count == 1);
    assert(rects[0].x0 == 100 && rects[0].x1 == 500 && rects[0].y0 == 100 && rects[0].y1 == 400);
}

static uint32_t ref_blend_straight_over(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb,
                                        uint32_t sa) {
    if (sa == 0u)
        return dst;
    if (sa >= 255u)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t inv = 255u - sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t ob = ((sb * sa + db * inv + 128u) * 257u) >> 16;
    uint32_t og = ((sg * sa + dg * inv + 128u) * 257u) >> 16;
    uint32_t or_ = ((sr * sa + dr * inv + 128u) * 257u) >> 16;
    return (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

static void test_slice4_darken_and_straight_solid_parity(void) {
    enum { N = 131 };
    uint32_t dst_vec[N];
    uint32_t dst_ref[N];
    uint8_t sa_lut[N];

    uint32_t alphas[6] = {0u, 1u, 37u, 128u, 245u, 255u};
    for (int a = 0; a < 6; a++) {
        uint32_t sa = alphas[a];
        for (int i = 0; i < N; i++) {
            uint32_t px = 0xff000000u | (((uint32_t)(i * 19 + 5) & 0xffu) << 16) |
                          (((uint32_t)(i * 37 + 11) & 0xffu) << 8) |
                          ((uint32_t)(i * 53 + 23) & 0xffu);
            dst_vec[i] = px;
            dst_ref[i] = px;
        }
        ca_darken_span_bgra(dst_vec, N, sa);
        for (int i = 0; i < N; i++) {
            if (sa > 0u) {
                uint32_t inv = 255u - sa;
                uint32_t d = dst_ref[i];
                uint32_t db = (((d & 0xffu) * inv + 128u) * 257u) >> 16;
                uint32_t dg = ((((d >> 8) & 0xffu) * inv + 128u) * 257u) >> 16;
                uint32_t dr = ((((d >> 16) & 0xffu) * inv + 128u) * 257u) >> 16;
                dst_ref[i] = (255u << 24) | (dr << 16) | (dg << 8) | db;
            }
            assert(dst_vec[i] == dst_ref[i]);
        }
    }

    for (int i = 0; i < N; i++) {
        uint32_t px = 0xff000000u | (((uint32_t)(i * 13 + 9) & 0xffu) << 16) |
                      (((uint32_t)(i * 29 + 3) & 0xffu) << 8) | ((uint32_t)(i * 41 + 17) & 0xffu);
        dst_vec[i] = px;
        dst_ref[i] = px;
        sa_lut[i] = (uint8_t)((i % 7 == 0) ? 0 : ((i * 17) & 0xff));
    }
    ca_darken_span_lut_bgra(dst_vec, sa_lut, N);
    for (int i = 0; i < N; i++) {
        if (sa_lut[i] > 0u) {
            uint32_t inv = 255u - (uint32_t)sa_lut[i];
            uint32_t d = dst_ref[i];
            uint32_t db = (((d & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dg = ((((d >> 8) & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dr = ((((d >> 16) & 0xffu) * inv + 128u) * 257u) >> 16;
            dst_ref[i] = (255u << 24) | (dr << 16) | (dg << 8) | db;
        }
        assert(dst_vec[i] == dst_ref[i]);
    }

    for (int a = 0; a < 6; a++) {
        uint32_t sa = alphas[a];
        for (int i = 0; i < N; i++) {
            uint32_t px = 0xff000000u | (((uint32_t)(i * 23 + 7) & 0xffu) << 16) |
                          (((uint32_t)(i * 31 + 13) & 0xffu) << 8) |
                          ((uint32_t)(i * 59 + 29) & 0xffu);
            dst_vec[i] = px;
            dst_ref[i] = ref_blend_straight_over(px, 0xF3u, 0xEFu, 0xE6u, sa);
        }
        ca_blend_straight_solid_span_bgra(dst_vec, N, 0xF3u, 0xEFu, 0xE6u, sa);
        for (int i = 0; i < N; i++)
            assert(dst_vec[i] == dst_ref[i]);
    }
}

static void test_slice4_backdrop_tint_rounded_parity(void) {
    enum { W = 120, H = 80 };
    uint32_t fb_vec[W * H];
    uint32_t fb_ref[W * H];
    for (int i = 0; i < W * H; i++) {
        uint32_t px = 0xff000000u | (((uint32_t)(i * 7) & 0xffu) << 16) |
                      (((uint32_t)(i * 11) & 0xffu) << 8) | ((uint32_t)(i * 13) & 0xffu);
        fb_vec[i] = px;
        fb_ref[i] = px;
    }

    int32_t wx = 10, wy = 8, ww = 96, wh = 60;
    float cr = 18.0f;
    uint32_t tr = 0x1Fu, tg = 0x1Du, tb = 0x1Au, a_u8 = 242u;
    ca_dirty_rect_t dirty = {4, 4, 114, 74};
    ca_backdrop_tint_rounded_bgra((uint8_t *)fb_vec, W, H, W * 4u, dirty, wx, wy, ww, wh, cr, tr,
                                  tg, tb, a_u8);

    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    int32_t cr_band = (int32_t)ceilf(cr) + 2;
    for (int32_t py = wy; py < wy + wh; py++) {
        int in_y = ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
        for (int32_t px = wx; px < wx + ww; px++) {
            uint32_t pa = a_u8;
            if (in_y && ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                float d =
                    ca_rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
                if (d >= 0.5f)
                    continue;
                if (d > -0.5f) {
                    pa = (uint32_t)lroundf((float)pa * (0.5f - d));
                    if (pa == 0u)
                        continue;
                }
            }
            fb_ref[py * W + px] = ref_blend_straight_over(fb_ref[py * W + px], tr, tg, tb, pa);
        }
    }
    assert(memcmp(fb_vec, fb_ref, sizeof(fb_vec)) == 0);
}

static void ref_two_layer_shadow_scalar(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                        uint32_t stride, ca_dirty_rect_t dirty, int32_t wx,
                                        int32_t wy, int32_t ww, int32_t wh, float corner_radius,
                                        int focused, int custom, float std_dev, float density,
                                        int offset_x, int offset_y, float window_alpha,
                                        float scale) {
    float lut[256];
    for (int i = 0; i < 256; i++) {
        float t = (float)i / 255.0f;
        float g = expf(-3.8f * t * t);
        float fade = 1.0f;
        if (t > 0.72f) {
            float u = (1.0f - t) / 0.28f;
            fade = u * u * (3.0f - 2.0f * u);
        }
        lut[i] = g * fade;
    }
    float amb_r = (focused ? 38.0f : 28.0f) * scale;
    float amb_ox = 0.0f;
    float amb_oy = (focused ? 14.0f : 10.0f) * scale;
    float amb_a = focused ? 0.30f : 0.15f;
    float con_r = (focused ? 9.0f : 6.5f) * scale;
    float con_ox = 0.0f;
    float con_oy = (focused ? 3.0f : 2.0f) * scale;
    float con_a = focused ? 0.20f : 0.11f;
    if (custom) {
        float sd = ca_clampf(std_dev, 2.0f, 32.0f);
        float dens = ca_clampf(density, 0.0f, 1.0f);
        amb_r = ca_clampf(sd * 2.1f, 8.0f, 46.0f) * scale;
        amb_ox = (float)offset_x * scale;
        amb_oy = (float)offset_y * scale;
        amb_a = dens * 0.34f;
        con_r = ca_clampf(sd * 0.55f, 3.0f, 14.0f) * scale;
        con_ox = (float)offset_x * 0.25f * scale;
        con_oy = (float)offset_y * 0.25f * scale;
        con_a = dens * 0.22f;
    }
    int32_t pad_l = (int32_t)ceilf(amb_r + (amb_ox < 0 ? -amb_ox : 0)) + 2;
    int32_t pad_r = (int32_t)ceilf(amb_r + (amb_ox > 0 ? amb_ox : 0)) + 2;
    int32_t pad_t = (int32_t)ceilf(amb_r + (amb_oy < 0 ? -amb_oy : 0)) + 2;
    int32_t pad_b = (int32_t)ceilf(amb_r + (amb_oy > 0 ? amb_oy : 0)) + 2;
    int32_t vx0 = dirty.x0 > (wx - pad_l) ? dirty.x0 : (wx - pad_l);
    int32_t vy0 = dirty.y0 > (wy - pad_t) ? dirty.y0 : (wy - pad_t);
    int32_t vx1 = dirty.x1 < (wx + ww + pad_r) ? dirty.x1 : (wx + ww + pad_r);
    int32_t vy1 = dirty.y1 < (wy + wh + pad_b) ? dirty.y1 : (wy + wh + pad_b);
    if (vx0 < 0)
        vx0 = 0;
    if (vy0 < 0)
        vy0 = 0;
    if (vx1 > (int32_t)fb_w)
        vx1 = (int32_t)fb_w;
    if (vy1 > (int32_t)fb_h)
        vy1 = (int32_t)fb_h;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cx = (float)wx + hw;
    float cy = (float)wy + hh;
    float cr = ca_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);
    float inset = 2.0f * scale;
    float amb_hw = hw > inset ? (hw - inset) : hw;
    float amb_hh = hh > inset ? (hh - inset) : hh;
    float amb_cr = cr > inset ? (cr - inset) : cr;
    float amb_cx = cx + amb_ox;
    float amb_cy = cy + amb_oy;
    float con_cx = cx + con_ox;
    float con_cy = cy + con_oy;
    float win_a = ca_clampf(window_alpha, 0.0f, 1.0f);
    float inv_amb_r = 255.0f / amb_r;
    float inv_con_r = 255.0f / con_r;
    int32_t con_pad = (int32_t)ceilf(con_r) + 1;
    int32_t con_x0 = wx + (int32_t)con_ox - con_pad;
    int32_t con_x1 = wx + ww + (int32_t)con_ox + con_pad;
    int32_t con_y0 = wy + (int32_t)con_oy - con_pad;
    int32_t con_y1 = wy + wh + (int32_t)con_oy + con_pad;
    for (int32_t py = vy0; py < vy1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        float fpy = (float)py + 0.5f;
        int row_in_win = (py >= wy - 1 && py <= wy + wh);
        int row_in_con = (py >= con_y0 && py <= con_y1);
        for (int32_t px = vx0; px < vx1; px++) {
            uint32_t sa = ca_shadow_eval_pixel_sa(
                (float)px + 0.5f, fpy, row_in_win, px, wx, ww, cx, cy, hw, hh, cr, amb_cx, amb_cy,
                amb_hw, amb_hh, amb_cr, amb_r, inv_amb_r, amb_a, row_in_con, con_x0, con_x1, con_cx,
                con_cy, con_r, inv_con_r, con_a, win_a, lut);
            if (sa == 0u)
                continue;
            uint32_t inv = 255u - sa;
            uint32_t dst = drow[px];
            uint32_t db = (((dst & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dg = ((((dst >> 8) & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dr = ((((dst >> 16) & 0xffu) * inv + 128u) * 257u) >> 16;
            drow[px] = (255u << 24) | (dr << 16) | (dg << 8) | db;
        }
    }
}

static void test_slice4_two_layer_shadow_parity(void) {
    enum { W = 420, H = 340 };
    uint32_t *fb_vec = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
    uint32_t *fb_ref = (uint32_t *)malloc((size_t)W * H * sizeof(uint32_t));
    assert(fb_vec != NULL && fb_ref != NULL);

    struct {
        int focused;
        int custom;
        float sd;
        float dens;
        int ox;
        int oy;
        float scale;
        float cr;
    } cases[3] = {
        {1, 0, 0.0f, 0.0f, 0, 0, 2.0f, 24.0f},
        {0, 0, 0.0f, 0.0f, 0, 0, 1.0f, 12.0f},
        {1, 1, 14.0f, 0.7f, -4, 8, 2.0f, 18.0f},
    };

    for (int c = 0; c < 3; c++) {
        for (int i = 0; i < W * H; i++) {
            uint32_t px = 0xff000000u | (((uint32_t)(i * 17 + 40) & 0xffu) << 16) |
                          (((uint32_t)(i * 23 + 80) & 0xffu) << 8) |
                          ((uint32_t)(i * 31 + 120) & 0xffu);
            fb_vec[i] = px;
            fb_ref[i] = px;
        }
        ca_dirty_rect_t dirty = {0, 0, W, H};
        ca_draw_two_layer_shadow_bgra((uint8_t *)fb_vec, W, H, W * 4u, dirty, 100, 70, 220, 170,
                                      cases[c].cr, cases[c].focused, cases[c].custom, cases[c].sd,
                                      cases[c].dens, cases[c].ox, cases[c].oy, 0.95f,
                                      cases[c].scale);
        ref_two_layer_shadow_scalar((uint8_t *)fb_ref, W, H, W * 4u, dirty, 100, 70, 220, 170,
                                    cases[c].cr, cases[c].focused, cases[c].custom, cases[c].sd,
                                    cases[c].dens, cases[c].ox, cases[c].oy, 0.95f, cases[c].scale);
        assert(memcmp(fb_vec, fb_ref, (size_t)W * H * sizeof(uint32_t)) == 0);
    }

    free(fb_vec);
    free(fb_ref);
}

static void test_slice4_rounded_premul_blit_parity(void) {
    enum { W = 128, H = 96 };
    uint32_t dst_vec[W * H];
    uint32_t dst_ref[W * H];
    uint32_t src_buf[80 * 60];

    for (int i = 0; i < W * H; i++) {
        uint32_t px = 0xff000000u | (((uint32_t)(i * 9) & 0xffu) << 16) |
                      (((uint32_t)(i * 15) & 0xffu) << 8) | ((uint32_t)(i * 21) & 0xffu);
        dst_vec[i] = px;
        dst_ref[i] = px;
    }
    for (int i = 0; i < 80 * 60; i++) {
        uint32_t a = (uint32_t)((i % 5 == 0) ? 0 : ((i % 3 == 0) ? 255 : ((i * 29) & 0xff)));
        uint32_t r = ((uint32_t)((i * 13) & 0xff) * a) / 255u;
        uint32_t g = ((uint32_t)((i * 17) & 0xff) * a) / 255u;
        uint32_t b = ((uint32_t)((i * 19) & 0xff) * a) / 255u;
        src_buf[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }

    int32_t rx0 = 20, ry0 = 14, rw = 80, rh = 52;
    float cr = 14.0f, op = 0.85f;
    int32_t crop_top = 8;
    ca_dirty_rect_t clip = {22, 16, 98, 64};

    ca_blit_rounded_premul_bgra_buf((uint8_t *)dst_vec, W * 4u, clip, rx0, ry0, rw, rh,
                                    (const uint8_t *)src_buf, 80, 60, 80 * 4u, op, cr, 1, 1,
                                    crop_top, 0);

    size_t src_y0 = (size_t)(((int64_t)crop_top * 60 + rh / 2) / rh);
    size_t eff_sh = 60 - src_y0;
    float hw = (float)rw * 0.5f, hh = (float)rh * 0.5f;
    float cx = (float)rx0 + hw, cy = (float)ry0 + hh;
    int32_t cr_band = (int32_t)ceilf(cr) + 2;
    uint32_t op_u8 = (uint32_t)(op * 255.0f + 0.5f);
    for (int32_t y = clip.y0; y < clip.y1; y++) {
        size_t sy = src_y0 + (size_t)(((int64_t)(y - ry0) * (int64_t)eff_sh) / rh);
        if (sy >= 60)
            sy = 59;
        int in_y = ((y - ry0) < cr_band || (ry0 + rh - 1 - y) < cr_band);
        for (int32_t x = clip.x0; x < clip.x1; x++) {
            uint32_t mask_u8 = op_u8;
            if (in_y && ((x - rx0) < cr_band || (rx0 + rw - 1 - x) < cr_band)) {
                float d = ca_rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, cr);
                float cov = ca_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                mask_u8 = (uint32_t)(cov * op * 255.0f + 0.5f);
                if (mask_u8 == 0u)
                    continue;
            }
            uint32_t spx = src_buf[sy * 80 + (size_t)(x - rx0)];
            uint32_t sa = (spx >> 24) & 0xffu;
            if (sa == 0u)
                continue;
            uint32_t sb = spx & 0xffu;
            uint32_t sg = (spx >> 8) & 0xffu;
            uint32_t sr = (spx >> 16) & 0xffu;
            if (mask_u8 < 255u) {
                sb = ((sb * mask_u8 + 128u) * 257u) >> 16;
                sg = ((sg * mask_u8 + 128u) * 257u) >> 16;
                sr = ((sr * mask_u8 + 128u) * 257u) >> 16;
                sa = ((sa * mask_u8 + 128u) * 257u) >> 16;
            }
            if (sa == 0u)
                continue;
            if (sa >= 255u) {
                dst_ref[y * W + x] = (255u << 24) | (sr << 16) | (sg << 8) | sb;
            } else {
                uint32_t inv = 255u - sa;
                uint32_t d = dst_ref[y * W + x];
                uint32_t ob = sb + ((((d & 0xffu) * inv + 128u) * 257u) >> 16);
                uint32_t og = sg + (((((d >> 8) & 0xffu) * inv + 128u) * 257u) >> 16);
                uint32_t or_ = sr + (((((d >> 16) & 0xffu) * inv + 128u) * 257u) >> 16);
                if (ob > 255u)
                    ob = 255u;
                if (og > 255u)
                    og = 255u;
                if (or_ > 255u)
                    or_ = 255u;
                dst_ref[y * W + x] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
            }
        }
    }
    assert(memcmp(dst_vec, dst_ref, sizeof(dst_vec)) == 0);
}

int main(void) {
    test_pre_fix_boot_contamination_proof();
    test_reset_clears_all_counters_and_ring();
    test_isolated_scenario_accuracy_and_stages();
    test_ring_wraparound_evicts_old_spikes();
    test_scenario_name_sanitization();
    test_opaque_span_blit_parity();
    test_safe_opaque_rect_and_subtract();
    test_blend_span_bgra_parity();
    test_blend_solid_span_and_fb_copy();
    test_dirty_rect_coalescing_no_blowup();
    test_slice4_darken_and_straight_solid_parity();
    test_slice4_backdrop_tint_rounded_parity();
    test_slice4_two_layer_shadow_parity();
    test_slice4_rounded_premul_blit_parity();
    printf("PASS p1_live67_perf_reset_test\n");
    return 0;
}
