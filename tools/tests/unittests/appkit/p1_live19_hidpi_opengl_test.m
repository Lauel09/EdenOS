/* SPDX-License-Identifier: MPL-2.0
 * Regression test for P1-LIVE-19 (QA-35) / P0-LIVE-11 (2x HiDPI OpenGL
 * Alacritty viewport) and P0-LIVE-5 (OpenGL blit bounds & teardown safety):
 * - 1x and 2x backingScaleFactor OpenGL backing-size calculation & clamping
 * - _edenBlitGLContext: destination content rect (titled vs borderless, 1x/2x)
 * - CGLBlitBGRABottomUp 1:1, 1x->2x upscale, 2x->1x downscale, bottom-up flip,
 *   canary-guarded zero-OOB verification, and invalid-input rejection
 * - NSOpenGLView wantsBestResolutionOpenGLSurface & NSOpenGLContext nil safety
 */

#import <AppKit/NSOpenGLView.h>
#import <AppKit/NSWindow.h>
#import <Foundation/Foundation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void _appkit_gl_compute_backing_size(double logicalW, double logicalH, double backingScale,
                                            BOOL bestResolution, int *outW, int *outH);
extern BOOL _appkit_gl_compute_blit_rect(int surfW, int surfH, int stridePx, unsigned styleMask,
                                         double backingScale, int *outX, int *outY, int *outW,
                                         int *outH);
extern int CGLBlitBGRABottomUp(const uint32_t *src, int src_w, int src_h, uint32_t *dst, int dst_w,
                               int dst_h, int dst_stride_px);

static int g_fails = 0;

static void check_cond(int cond, const char *name) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL: %s\n", name);
        g_fails++;
    }
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. _appkit_gl_compute_backing_size: 1x and 2x Retina + clamping */
    int bw = 0, bh = 0;
    _appkit_gl_compute_backing_size(800.0, 600.0, 1.0, YES, &bw, &bh);
    check_cond(bw == 800 && bh == 600, "backing_size_800x600_1x");

    _appkit_gl_compute_backing_size(1280.0, 800.0, 1.0, YES, &bw, &bh);
    check_cond(bw == 1280 && bh == 800, "backing_size_1280x800_1x");

    _appkit_gl_compute_backing_size(1920.0, 1080.0, 1.0, YES, &bw, &bh);
    check_cond(bw == 1920 && bh == 1080, "backing_size_1920x1080_1x");

    _appkit_gl_compute_backing_size(800.0, 600.0, 2.0, YES, &bw, &bh);
    check_cond(bw == 1600 && bh == 1200, "backing_size_800x600_2x_fills_retina");

    _appkit_gl_compute_backing_size(1280.0, 800.0, 2.0, YES, &bw, &bh);
    check_cond(bw == 2560 && bh == 1600, "backing_size_2560x1600_2x_fullscreen");

    /* Explicit wantsBestResolutionOpenGLSurface = NO keeps logical 1x backing */
    _appkit_gl_compute_backing_size(800.0, 600.0, 2.0, NO, &bw, &bh);
    check_cond(bw == 800 && bh == 600, "backing_size_opt_out_best_res_stays_1x");

    /* Degenerate / zero / negative / oversized inputs clamped safely */
    _appkit_gl_compute_backing_size(0.0, -50.0, 2.0, YES, &bw, &bh);
    check_cond(bw == 1 && bh == 1, "backing_size_zero_negative_clamped_to_1x1");

    _appkit_gl_compute_backing_size(5000.0, 3000.0, 2.0, YES, &bw, &bh);
    check_cond(bw == 4096 && bh == 4096, "backing_size_oversized_clamped_to_4096");

    _appkit_gl_compute_backing_size(800.0, 600.0, 0.0, YES, &bw, &bh);
    check_cond(bw == 800 && bh == 600, "backing_size_zero_scale_defaults_to_1x");

    /* 2. _appkit_gl_compute_blit_rect: titled & borderless at 1x and 2x */
    int dx = -1, dy = -1, dw = -1, dh = -1;

    /* Titled 800x632 logical at 1x (P2-LIVE-48: top=32, left=0) -> content (0, 32, 800, 600) */
    BOOL ok =
        _appkit_gl_compute_blit_rect(800, 632, 800, NSTitledWindowMask, 1.0, &dx, &dy, &dw, &dh);
    check_cond(ok && dx == 0 && dy == 32 && dw == 800 && dh == 600,
               "blit_rect_titled_1x_preserves_titlebar_and_fills_content");

    /* Titled 800x632 logical at 2x (1600x1264 px): top=64, left=0 -> (0, 64, 1600, 1200) */
    ok =
        _appkit_gl_compute_blit_rect(1600, 1264, 1600, NSTitledWindowMask, 2.0, &dx, &dy, &dw, &dh);
    check_cond(ok && dx == 0 && dy == 64 && dw == 1600 && dh == 1200,
               "blit_rect_titled_2x_preserves_64px_titlebar_and_fills_1600x1200");

    /* Borderless 2560x1600 at 2x: (0, 0, 2560, 1600) */
    ok = _appkit_gl_compute_blit_rect(2560, 1600, 2560, NSBorderlessWindowMask, 2.0, &dx, &dy, &dw,
                                      &dh);
    check_cond(ok && dx == 0 && dy == 0 && dw == 2560 && dh == 1600,
               "blit_rect_borderless_2x_fills_full_surface");

    /* Invalid / zero / stride < width / titlebar-only height rejected cleanly */
    ok = _appkit_gl_compute_blit_rect(0, 600, 800, NSTitledWindowMask, 1.0, &dx, &dy, &dw, &dh);
    check_cond(!ok, "blit_rect_rejects_zero_width");

    ok = _appkit_gl_compute_blit_rect(800, 600, 400, NSTitledWindowMask, 1.0, &dx, &dy, &dw, &dh);
    check_cond(!ok, "blit_rect_rejects_stride_smaller_than_width");

    ok = _appkit_gl_compute_blit_rect(800, 32, 800, NSTitledWindowMask, 1.0, &dx, &dy, &dw, &dh);
    check_cond(ok && dy == 0 && dh == 32, "blit_rect_clamps_degenerate_titlebar_height_safely");

    ok = _appkit_gl_compute_blit_rect(800, -10, 800, NSTitledWindowMask, 1.0, &dx, &dy, &dw, &dh);
    check_cond(!ok, "blit_rect_rejects_negative_height");

    /* 3. CGLBlitBGRABottomUp: 1:1 flip, 1x->2x upscale, 2x->1x downscale, zero OOB */
    const uint32_t CANARY = 0xDEADBEEFu;

    /* 3a. 1:1 bottom-up copy (4x4 -> 4x4) with canary padding */
    uint32_t src4[16];
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            src4[y * 4 + x] = 0xFF000000u | ((uint32_t)y << 8) | (uint32_t)x;
        }
    }
    uint32_t dst_buf[64];
    for (int i = 0; i < 64; i++)
        dst_buf[i] = CANARY;
    /* Place 4x4 dst inside stride=6 buffer at row offset 1, col offset 1 */
    int rc = CGLBlitBGRABottomUp(src4, 4, 4, dst_buf + 6 + 1, 4, 4, 6);
    int flip_ok = (rc == 0);
    for (int y = 0; y < 4 && flip_ok; y++) {
        for (int x = 0; x < 4 && flip_ok; x++) {
            uint32_t got = dst_buf[(1 + y) * 6 + (1 + x)];
            uint32_t expect = src4[(3 - y) * 4 + x];
            if (got != expect)
                flip_ok = 0;
        }
    }
    int canary_ok = 1;
    for (int i = 0; i < 6; i++) {
        if (dst_buf[i] != CANARY)
            canary_ok = 0; /* top guard row */
        if (dst_buf[5 * 6 + i] != CANARY)
            canary_ok = 0; /* bottom guard row */
    }
    for (int r = 1; r <= 4; r++) {
        if (dst_buf[r * 6 + 0] != CANARY)
            canary_ok = 0; /* left guard col */
        if (dst_buf[r * 6 + 5] != CANARY)
            canary_ok = 0; /* right guard col */
    }
    check_cond(flip_ok && canary_ok, "cgl_blit_1to1_bottom_up_and_zero_oob");

    /* 3b. 1x -> 2x upscale (4x4 -> 8x8) fills 100% of 8x8 with zero OOB */
    uint32_t up_buf[12 * 10];
    for (int i = 0; i < 12 * 10; i++)
        up_buf[i] = CANARY;
    rc = CGLBlitBGRABottomUp(src4, 4, 4, up_buf + 12 + 2, 8, 8, 12);
    int up_ok = (rc == 0);
    for (int y = 0; y < 8 && up_ok; y++) {
        int sy = 3 - (y / 2);
        for (int x = 0; x < 8 && up_ok; x++) {
            int sx = x / 2;
            uint32_t got = up_buf[(1 + y) * 12 + (2 + x)];
            uint32_t expect = src4[sy * 4 + sx];
            if (got != expect)
                up_ok = 0;
        }
    }
    int up_canary = 1;
    for (int x = 0; x < 12; x++) {
        if (up_buf[x] != CANARY || up_buf[9 * 12 + x] != CANARY)
            up_canary = 0;
    }
    for (int r = 1; r <= 8; r++) {
        if (up_buf[r * 12 + 0] != CANARY || up_buf[r * 12 + 1] != CANARY ||
            up_buf[r * 12 + 10] != CANARY || up_buf[r * 12 + 11] != CANARY) {
            up_canary = 0;
        }
    }
    check_cond(up_ok && up_canary, "cgl_blit_1x_to_2x_upscale_fills_100pct_zero_oob");

    /* 3c. 2x -> 1x downscale (8x8 -> 4x4) with zero OOB */
    uint32_t src8[64];
    for (int i = 0; i < 64; i++)
        src8[i] = 0xFF112200u | (uint32_t)i;
    for (int i = 0; i < 64; i++)
        dst_buf[i] = CANARY;
    rc = CGLBlitBGRABottomUp(src8, 8, 8, dst_buf + 6 + 1, 4, 4, 6);
    int down_ok = (rc == 0);
    for (int r = 1; r <= 4 && down_ok; r++) {
        if (dst_buf[r * 6 + 0] != CANARY || dst_buf[r * 6 + 5] != CANARY)
            down_ok = 0;
        for (int c = 1; c <= 4 && down_ok; c++) {
            if (dst_buf[r * 6 + c] == CANARY)
                down_ok = 0;
        }
    }
    check_cond(down_ok, "cgl_blit_2x_to_1x_downscale_zero_oob");

    /* 3d. Invalid / OOB / NULL inputs rejected cleanly */
    check_cond(CGLBlitBGRABottomUp(NULL, 4, 4, dst_buf, 4, 4, 4) == -1,
               "cgl_blit_rejects_null_src");
    check_cond(CGLBlitBGRABottomUp(src4, 4, 4, NULL, 4, 4, 4) == -1, "cgl_blit_rejects_null_dst");
    check_cond(CGLBlitBGRABottomUp(src4, 0, 4, dst_buf, 4, 4, 4) == -1,
               "cgl_blit_rejects_zero_src");
    check_cond(CGLBlitBGRABottomUp(src4, 4, 4, dst_buf, 8, 4, 4) == -1,
               "cgl_blit_rejects_stride_lt_dst_w");
    check_cond(CGLBlitBGRABottomUp(src4, 8192, 4, dst_buf, 4, 4, 4) == -1,
               "cgl_blit_rejects_oversized_src");

    /* 4. NSOpenGLView wantsBestResolutionOpenGLSurface & nil context safety */
    NSOpenGLView *glView = [[NSOpenGLView alloc] initWithFrame:NSMakeRect(0, 0, 800, 600)];
    check_cond(glView != nil && [glView wantsBestResolutionOpenGLSurface] == YES,
               "nsopenglview_defaults_to_best_resolution_yes");
    [glView setWantsBestResolutionOpenGLSurface:NO];
    check_cond([glView wantsBestResolutionOpenGLSurface] == NO,
               "nsopenglview_toggle_best_resolution_no");
    [glView setWantsBestResolutionOpenGLSurface:YES];
    check_cond([glView wantsBestResolutionOpenGLSurface] == YES,
               "nsopenglview_toggle_best_resolution_yes");
    [glView update];
    [glView release];

    [pool release];
    printf("SUMMARY: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
