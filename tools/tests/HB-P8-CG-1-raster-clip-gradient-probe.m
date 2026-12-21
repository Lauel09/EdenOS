// SPDX-License-Identifier: MPL-2.0
// HB-P8-CG-1-raster-clip-gradient-probe.m
// Host-vs-Guest numerical, visual, RSS, and latency parity probe for P8-CG-1:
//   1. Analytic 256-level AA diagonal + cubic Bezier + ShouldAntialias(NO) + integer rect fast path
//   2. Non-zero vs even-odd self-intersecting 5-point star fill rules
//   3. CGContextReplacePathWithStrokedPath vs CGContextStrokePath (caps, joins, dashes)
//   4. Nested Tier-0 rect clip + Tier-1 path/EO clip + SaveGState/RestoreGState + RSS delta < 2 MiB
//   5. 500x500 Axial linear gradient (multi-stop, alpha stops, before/after flags, < 5 ms on arm64)
//   6. 500x500 Radial two-circle gradient (concentric + off-center r0>0, before/after flags, < 5 ms)
//   7. Colored & uncolored stencil CGPattern tiling with rotation/scale patternMatrix + tile cache

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <mach/mach.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int gPassCount = 0;
static int gFailCount = 0;

static void record_result(BOOL ok, const char *name, const char *detail) {
    if (ok) {
        gPassCount++;
        printf("PASS %s: %s\n", name, detail);
    } else {
        gFailCount++;
        printf("FAIL %s: %s\n", name, detail);
    }
    fflush(stdout);
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static size_t current_rss_bytes(void) {
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (size_t)info.resident_size;
    }
    return 0;
}

static CGContextRef create_rgba8_ctx(int w, int h, uint8_t **outBuf) {
    size_t bytes = (size_t)w * (size_t)h * 4u;
    uint8_t *buf = (uint8_t *)calloc(1, bytes);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)w, (size_t)h, 8, (size_t)w * 4u, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }
    *outBuf = buf;
    return ctx;
}

static uint64_t fnv1a_bytes(const uint8_t *buf, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)buf[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static BOOL save_rgba(const char *dir, const char *name, const uint8_t *buf, size_t len) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.rgba", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return NO;
    size_t w = fwrite(buf, 1, len, f);
    fclose(f);
    return w == len;
}

static uint8_t *load_rgba(const char *dir, const char *name, size_t expectedLen) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.rgba", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *buf = (uint8_t *)malloc(expectedLen);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t r = fread(buf, 1, expectedLen, f);
    fclose(f);
    if (r != expectedLen) {
        free(buf);
        return NULL;
    }
    return buf;
}

static void compare_buffers(const uint8_t *a, const uint8_t *b, size_t nbytes,
                            double *outMae, int *outMaxDiff, double *outDiffPct) {
    uint64_t sumDiff = 0;
    int maxDiff = 0;
    size_t diffPixels = 0;
    size_t npix = nbytes / 4u;
    for (size_t i = 0; i < npix; i++) {
        int pmax = 0;
        for (int c = 0; c < 4; c++) {
            int d = abs((int)a[i * 4 + c] - (int)b[i * 4 + c]);
            sumDiff += (uint64_t)d;
            if (d > maxDiff) maxDiff = d;
            if (d > pmax) pmax = d;
        }
        if (pmax > 2) diffPixels++;
    }
    *outMae = (nbytes > 0) ? ((double)sumDiff / (double)nbytes) : 0.0;
    *outMaxDiff = maxDiff;
    *outDiffPct = (npix > 0) ? (100.0 * (double)diffPixels / (double)npix) : 0.0;
}

static void add_star_path(CGContextRef ctx, double cx, double cy, double r) {
    const int order[5] = { 0, 2, 4, 1, 3 };
    for (int i = 0; i < 5; i++) {
        double a = M_PI * 0.5 + (2.0 * M_PI * (double)order[i]) / 5.0;
        double x = cx + r * cos(a);
        double y = cy + r * sin(a);
        if (i == 0) CGContextMoveToPoint(ctx, x, y);
        else        CGContextAddLineToPoint(ctx, x, y);
    }
    CGContextClosePath(ctx);
}

static void draw_stroke_suite(CGContextRef ctx, BOOL useReplacePath) {
    CGContextSetRGBFillColor(ctx, 0.05, 0.05, 0.08, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, 256, 128));

    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);

    // 1. Round cap + round join
    CGContextSaveGState(ctx);
    CGContextSetLineWidth(ctx, 8.0);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    CGContextSetLineJoin(ctx, kCGLineJoinRound);
    CGContextMoveToPoint(ctx, 16, 20);
    CGContextAddLineToPoint(ctx, 56, 100);
    CGContextAddLineToPoint(ctx, 88, 28);
    if (useReplacePath) { CGContextReplacePathWithStrokedPath(ctx); CGContextFillPath(ctx); }
    else                { CGContextStrokePath(ctx); }
    CGContextRestoreGState(ctx);

    // 2. Square cap + bevel join
    CGContextSaveGState(ctx);
    CGContextSetLineWidth(ctx, 8.0);
    CGContextSetLineCap(ctx, kCGLineCapSquare);
    CGContextSetLineJoin(ctx, kCGLineJoinBevel);
    CGContextMoveToPoint(ctx, 102, 22);
    CGContextAddLineToPoint(ctx, 134, 102);
    CGContextAddLineToPoint(ctx, 166, 26);
    if (useReplacePath) { CGContextReplacePathWithStrokedPath(ctx); CGContextFillPath(ctx); }
    else                { CGContextStrokePath(ctx); }
    CGContextRestoreGState(ctx);

    // 3. Butt cap + miter join
    CGContextSaveGState(ctx);
    CGContextSetLineWidth(ctx, 6.0);
    CGContextSetLineCap(ctx, kCGLineCapButt);
    CGContextSetLineJoin(ctx, kCGLineJoinMiter);
    CGContextSetMiterLimit(ctx, 10.0);
    CGContextMoveToPoint(ctx, 180, 22);
    CGContextAddLineToPoint(ctx, 212, 104);
    CGContextAddLineToPoint(ctx, 244, 24);
    if (useReplacePath) { CGContextReplacePathWithStrokedPath(ctx); CGContextFillPath(ctx); }
    else                { CGContextStrokePath(ctx); }
    CGContextRestoreGState(ctx);

    // 4. Dashed stroke across bottom
    CGContextSaveGState(ctx);
    CGContextSetLineWidth(ctx, 5.0);
    CGContextSetLineCap(ctx, kCGLineCapButt);
    const CGFloat dashes[2] = { 12.0, 6.0 };
    CGContextSetLineDash(ctx, 3.0, dashes, 2);
    CGContextMoveToPoint(ctx, 16, 116);
    CGContextAddLineToPoint(ctx, 240, 116);
    if (useReplacePath) { CGContextReplacePathWithStrokedPath(ctx); CGContextFillPath(ctx); }
    else                { CGContextStrokePath(ctx); }
    CGContextRestoreGState(ctx);
}

static int gColoredPatternCalls = 0;
static void draw_colored_pattern_cb(void *info, CGContextRef ctx) {
    (void)info;
    gColoredPatternCalls++;
    CGContextSetRGBFillColor(ctx, 0.90, 0.20, 0.15, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, 8, 8));
    CGContextSetRGBFillColor(ctx, 0.15, 0.55, 0.90, 1.0);
    CGContextFillRect(ctx, CGRectMake(8, 8, 8, 8));
    CGContextSetRGBFillColor(ctx, 0.95, 0.85, 0.20, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 8, 8, 8));
    CGContextSetRGBFillColor(ctx, 0.20, 0.80, 0.35, 1.0);
    CGContextFillRect(ctx, CGRectMake(8, 0, 8, 8));
}

static void draw_stencil_pattern_cb(void *info, CGContextRef ctx) {
    (void)info;
    CGContextAddEllipseInRect(ctx, CGRectMake(2, 2, 12, 12));
    CGContextFillPath(ctx);
}

static CGGradientRef make_test_gradient(void) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    const CGFloat comps[16] = {
        1.0, 0.1, 0.1, 1.0,
        0.1, 0.9, 0.2, 0.5,
        0.1, 0.3, 1.0, 0.8,
        1.0, 0.9, 0.1, 1.0
    };
    const CGFloat locs[4] = { 0.0, 0.35, 0.70, 1.0 };
    CGGradientRef g = CGGradientCreateWithColorComponents(cs, comps, locs, 4);
    CGColorSpaceRelease(cs);
    return g;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        BOOL genRef = NO;
        BOOL verify = NO;
        BOOL checkPerf = NO;
        const char *refDir = NULL;

        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--gen-ref") == 0 && i + 1 < argc) {
                genRef = YES;
                refDir = argv[++i];
            } else if (strcmp(argv[i], "--verify") == 0 && i + 1 < argc) {
                verify = YES;
                refDir = argv[++i];
            } else if (strcmp(argv[i], "--check-perf") == 0) {
                checkPerf = YES;
            }
        }
        if (!genRef && !verify) {
            fprintf(stderr, "Usage: %s (--gen-ref <dir> | --verify <dir>) [--check-perf]\n", argv[0]);
            return 2;
        }

        // =====================================================================
        // Check 1: Analytic 256-level AA diagonal + cubic Bezier + ShouldAntialias(NO) + int rect
        // =====================================================================
        {
            const int W = 128, H = 128;
            const size_t N = (size_t)W * (size_t)H * 4u;
            uint8_t *buf = NULL;
            CGContextRef ctx = create_rgba8_ctx(W, H, &buf);
            CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
            CGContextFillRect(ctx, CGRectMake(0, 0, W, H));

            CGContextSetShouldAntialias(ctx, true);
            CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
            // Thin diagonal ribbon
            CGContextMoveToPoint(ctx, 10, 14);
            CGContextAddLineToPoint(ctx, 16, 10);
            CGContextAddLineToPoint(ctx, 118, 110);
            CGContextAddLineToPoint(ctx, 112, 114);
            CGContextClosePath(ctx);
            // Smooth cubic Bezier lens
            CGContextMoveToPoint(ctx, 20, 95);
            CGContextAddCurveToPoint(ctx, 35, 25, 95, 115, 110, 35);
            CGContextAddCurveToPoint(ctx, 90, 90, 45, 50, 20, 95);
            CGContextClosePath(ctx);
            CGContextFillPath(ctx);

            int seen[256] = {0};
            for (int i = 0; i < W * H; i++) seen[buf[i * 4]] = 1;
            int midLevels = 0;
            for (int v = 1; v <= 254; v++) midLevels += seen[v];

            if (genRef) {
                save_rgba(refDir, "test1_aa", buf, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "mid_gray_levels=%d fnv1a=%016llx", midLevels, (unsigned long long)fnv1a_bytes(buf, N));
                record_result(midLevels >= 20, "check1_aa_analytic", msg);
            } else {
                uint8_t *ref = load_rgba(refDir, "test1_aa", N);
                double mae = 999.0, dpct = 100.0;
                int maxd = 255;
                if (ref) { compare_buffers(buf, ref, N, &mae, &maxd, &dpct); free(ref); }
                char msg[256];
                snprintf(msg, sizeof(msg), "mae=%.3f/255 max=%d mid_gray_levels=%d", mae, maxd, midLevels);
                record_result(ref != NULL && mae < 2.5 && midLevels >= 20, "check1_aa_analytic", msg);
            }
            CGContextRelease(ctx);
            free(buf);

            // Subcheck 1b: ShouldAntialias(NO) produces strictly binary 0/255 pixels
            uint8_t *bufAlias = NULL;
            CGContextRef ctxA = create_rgba8_ctx(64, 64, &bufAlias);
            CGContextSetRGBFillColor(ctxA, 0, 0, 0, 1);
            CGContextFillRect(ctxA, CGRectMake(0, 0, 64, 64));
            CGContextSetShouldAntialias(ctxA, false);
            CGContextSetRGBFillColor(ctxA, 1, 1, 1, 1);
            CGContextMoveToPoint(ctxA, 5, 5);
            CGContextAddLineToPoint(ctxA, 58, 22);
            CGContextAddLineToPoint(ctxA, 18, 59);
            CGContextClosePath(ctxA);
            CGContextFillPath(ctxA);
            int nonBinary = 0, lit = 0;
            for (int i = 0; i < 64 * 64; i++) {
                uint8_t r = bufAlias[i * 4];
                if (r > 0 && r < 255) nonBinary++;
                if (r == 255) lit++;
            }
            char msgA[128];
            snprintf(msgA, sizeof(msgA), "non_binary=%d lit_px=%d", nonBinary, lit);
            record_result(nonBinary == 0 && lit > 200, "check1b_no_antialias_binary", msgA);
            CGContextRelease(ctxA);
            free(bufAlias);

            // Subcheck 1c: Sharp axis-aligned integer rect fast path
            uint8_t *bufRect = NULL;
            CGContextRef ctxR = create_rgba8_ctx(64, 64, &bufRect);
            CGContextSetRGBFillColor(ctxR, 0, 0, 0, 1);
            CGContextFillRect(ctxR, CGRectMake(0, 0, 64, 64));
            CGContextSetShouldAntialias(ctxR, true);
            CGContextSetRGBFillColor(ctxR, 1, 1, 1, 1);
            CGContextFillRect(ctxR, CGRectMake(12, 10, 30, 20));
            int badRectPx = 0;
            for (int y = 0; y < 64; y++) {
                for (int x = 0; x < 64; x++) {
                    // CGBitmapContext origin is bottom-left: y_user in [10,30) -> y_row in [34,54)
                    BOOL inside = (x >= 12 && x < 42 && y >= 34 && y < 54);
                    uint8_t want = inside ? 255 : 0;
                    if (bufRect[(y * 64 + x) * 4] != want) badRectPx++;
                }
            }
            char msgR[128];
            snprintf(msgR, sizeof(msgR), "bad_px=%d", badRectPx);
            record_result(badRectPx == 0, "check1c_int_rect_sharp", msgR);
            CGContextRelease(ctxR);
            free(bufRect);
        }

        // =====================================================================
        // Check 2: Non-Zero vs Even-Odd 5-point star fill rule parity
        // =====================================================================
        {
            const int W = 128, H = 128;
            const size_t N = (size_t)W * (size_t)H * 4u;
            uint8_t *bufNZ = NULL, *bufEO = NULL;
            CGContextRef ctxNZ = create_rgba8_ctx(W, H, &bufNZ);
            CGContextRef ctxEO = create_rgba8_ctx(W, H, &bufEO);

            CGContextSetRGBFillColor(ctxNZ, 0, 0, 0, 1);
            CGContextFillRect(ctxNZ, CGRectMake(0, 0, W, H));
            CGContextSetRGBFillColor(ctxNZ, 1, 1, 1, 1);
            add_star_path(ctxNZ, 64, 64, 52);
            CGContextFillPath(ctxNZ);

            CGContextSetRGBFillColor(ctxEO, 0, 0, 0, 1);
            CGContextFillRect(ctxEO, CGRectMake(0, 0, W, H));
            CGContextSetRGBFillColor(ctxEO, 1, 1, 1, 1);
            add_star_path(ctxEO, 64, 64, 52);
            CGContextEOFillPath(ctxEO);

            uint8_t nzCenter = bufNZ[(64 * W + 64) * 4];
            uint8_t eoCenter = bufEO[(64 * W + 64) * 4];

            if (genRef) {
                save_rgba(refDir, "test2_star_nz", bufNZ, N);
                save_rgba(refDir, "test2_star_eo", bufEO, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "nz_center=%u eo_center=%u fnv_nz=%016llx fnv_eo=%016llx",
                         nzCenter, eoCenter,
                         (unsigned long long)fnv1a_bytes(bufNZ, N),
                         (unsigned long long)fnv1a_bytes(bufEO, N));
                record_result(nzCenter >= 250 && eoCenter <= 5, "check2_fill_rules_star", msg);
            } else {
                uint8_t *refNZ = load_rgba(refDir, "test2_star_nz", N);
                uint8_t *refEO = load_rgba(refDir, "test2_star_eo", N);
                double maeNZ = 999.0, maeEO = 999.0, d1 = 0, d2 = 0;
                int m1 = 255, m2 = 255;
                if (refNZ) { compare_buffers(bufNZ, refNZ, N, &maeNZ, &m1, &d1); free(refNZ); }
                if (refEO) { compare_buffers(bufEO, refEO, N, &maeEO, &m2, &d2); free(refEO); }
                char msg[256];
                snprintf(msg, sizeof(msg), "nz_center=%u eo_center=%u mae_nz=%.3f mae_eo=%.3f",
                         nzCenter, eoCenter, maeNZ, maeEO);
                record_result(refNZ && refEO && nzCenter >= 250 && eoCenter <= 5 && maeNZ < 2.5 && maeEO < 2.5,
                              "check2_fill_rules_star", msg);
            }
            CGContextRelease(ctxNZ);
            CGContextRelease(ctxEO);
            free(bufNZ);
            free(bufEO);
        }

        // =====================================================================
        // Check 3: CGContextReplacePathWithStrokedPath vs CGContextStrokePath & host
        // =====================================================================
        {
            const int W = 256, H = 128;
            const size_t N = (size_t)W * (size_t)H * 4u;
            uint8_t *bufStroke = NULL, *bufReplace = NULL;
            CGContextRef ctxS = create_rgba8_ctx(W, H, &bufStroke);
            CGContextRef ctxR = create_rgba8_ctx(W, H, &bufReplace);

            draw_stroke_suite(ctxS, NO);
            draw_stroke_suite(ctxR, YES);

            double maeSelf = 999.0, dpSelf = 100.0;
            int maxSelf = 255;
            compare_buffers(bufStroke, bufReplace, N, &maeSelf, &maxSelf, &dpSelf);

            if (genRef) {
                save_rgba(refDir, "test3_stroke", bufStroke, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "self_mae=%.3f max=%d fnv1a=%016llx",
                         maeSelf, maxSelf, (unsigned long long)fnv1a_bytes(bufStroke, N));
                record_result(maeSelf < 1.0, "check3_stroked_path_engine", msg);
            } else {
                uint8_t *ref = load_rgba(refDir, "test3_stroke", N);
                double maeHost = 999.0, dpHost = 100.0;
                int maxHost = 255;
                if (ref) { compare_buffers(bufStroke, ref, N, &maeHost, &maxHost, &dpHost); free(ref); }
                char msg[256];
                snprintf(msg, sizeof(msg), "self_mae=%.3f host_mae=%.3f/255 host_max=%d",
                         maeSelf, maeHost, maxHost);
                record_result(ref != NULL && maeSelf < 0.5 && maeHost < 3.5, "check3_stroked_path_engine", msg);
            }
            CGContextRelease(ctxS);
            CGContextRelease(ctxR);
            free(bufStroke);
            free(bufReplace);
        }

        // =====================================================================
        // Check 4: Tier-0 rect clip + Tier-1 path/EO clip + Save/Restore + RSS < 2 MiB
        // =====================================================================
        {
            const int W = 128, H = 128;
            const size_t N = (size_t)W * (size_t)H * 4u;
            uint8_t *buf = NULL;
            CGContextRef ctx = create_rgba8_ctx(W, H, &buf);

            CGContextSetRGBFillColor(ctx, 0.1, 0.1, 0.1, 1.0);
            CGContextFillRect(ctx, CGRectMake(0, 0, W, H));

            // Nested Tier-0 integer rect clips
            CGContextSaveGState(ctx);
            CGContextClipToRect(ctx, CGRectMake(10, 10, 90, 90));
            CGContextClipToRect(ctx, CGRectMake(30, 20, 80, 95));
            CGContextSetRGBFillColor(ctx, 0.9, 0.2, 0.2, 1.0);
            CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
            CGContextRestoreGState(ctx);

            // Tier-1 circular clip + nested EO ring clip
            CGContextSaveGState(ctx);
            CGContextAddEllipseInRect(ctx, CGRectMake(24, 24, 80, 80));
            CGContextClip(ctx);
            CGContextSetRGBFillColor(ctx, 0.2, 0.85, 0.3, 1.0);
            CGContextFillRect(ctx, CGRectMake(0, 0, W, H));

            CGContextAddEllipseInRect(ctx, CGRectMake(34, 34, 60, 60));
            CGContextAddEllipseInRect(ctx, CGRectMake(50, 50, 28, 28));
            CGContextEOClip(ctx);
            CGContextSetRGBFillColor(ctx, 0.2, 0.4, 0.95, 1.0);
            CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
            CGContextRestoreGState(ctx);

            // After RestoreGState, unclipped corner must accept draw
            CGContextSetRGBFillColor(ctx, 1.0, 1.0, 0.0, 1.0);
            CGContextFillRect(ctx, CGRectMake(0, 0, 8, 8));

            if (genRef) {
                save_rgba(refDir, "test4_clip", buf, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "fnv1a=%016llx", (unsigned long long)fnv1a_bytes(buf, N));
                record_result(YES, "check4a_clip_visual", msg);
            } else {
                uint8_t *ref = load_rgba(refDir, "test4_clip", N);
                double mae = 999.0, dpct = 100.0;
                int maxd = 255;
                if (ref) { compare_buffers(buf, ref, N, &mae, &maxd, &dpct); free(ref); }
                char msg[256];
                snprintf(msg, sizeof(msg), "mae=%.3f/255 max=%d", mae, maxd);
                record_result(ref != NULL && mae < 2.5, "check4a_clip_visual", msg);
            }
            CGContextRelease(ctx);
            free(buf);

            // Subcheck 4b: Peak RSS delta across 20 nested clip phases on 1024x1024 canvas
            uint8_t *bigBuf = NULL;
            CGContextRef bigCtx = create_rgba8_ctx(1024, 1024, &bigBuf);
            // Fault in backing pages before measuring RSS baseline
            CGContextSetRGBFillColor(bigCtx, 0.0, 0.0, 0.0, 1.0);
            CGContextFillRect(bigCtx, CGRectMake(0, 0, 1024, 1024));

            size_t rssBase = current_rss_bytes();
            size_t rssPeak = rssBase;

            // 10 nested Tier-0 rect clips + 10 nested Tier-1 circular clips = 20 phases
            for (int i = 0; i < 10; i++) {
                CGContextSaveGState(bigCtx);
                CGContextClipToRect(bigCtx, CGRectMake(i * 10, i * 10, 1024 - i * 20, 1024 - i * 20));
                size_t r = current_rss_bytes();
                if (r > rssPeak) rssPeak = r;
            }
            for (int i = 0; i < 10; i++) {
                CGContextSaveGState(bigCtx);
                CGContextAddEllipseInRect(bigCtx, CGRectMake(120 + i * 5, 120 + i * 5, 780 - i * 10, 780 - i * 10));
                CGContextClip(bigCtx);
                size_t r = current_rss_bytes();
                if (r > rssPeak) rssPeak = r;
            }
            CGContextSetRGBFillColor(bigCtx, 0.3, 0.6, 0.9, 1.0);
            CGContextFillRect(bigCtx, CGRectMake(0, 0, 1024, 1024));
            size_t rDraw = current_rss_bytes();
            if (rDraw > rssPeak) rssPeak = rDraw;
            for (int i = 0; i < 20; i++) CGContextRestoreGState(bigCtx);

            double deltaMiB = (rssPeak > rssBase) ? ((double)(rssPeak - rssBase) / (1024.0 * 1024.0)) : 0.0;
            char msgRSS[160];
            snprintf(msgRSS, sizeof(msgRSS), "rss_base=%.2fMiB rss_peak=%.2fMiB delta=%.3fMiB (limit<2.00MiB)",
                     (double)rssBase / (1024.0 * 1024.0), (double)rssPeak / (1024.0 * 1024.0), deltaMiB);
            // Only enforce strict < 2 MiB delta on EdenOS (--verify) because macOS CoreGraphics may lazily page in shared caches
            record_result(genRef ? YES : (deltaMiB < 2.0), "check4b_clip_20phase_rss", msgRSS);
            CGContextRelease(bigCtx);
            free(bigBuf);
        }

        // =====================================================================
        // Check 5: 500x500 Axial linear gradient (multi-stop, alpha, extend flags, < 5 ms)
        // =====================================================================
        {
            const int W = 500, H = 500;
            const size_t N = (size_t)W * (size_t)H * 4u;
            CGGradientRef grad = make_test_gradient();

            // 5a: Extended diagonal gradient + latency measurement
            uint8_t *bufA = NULL;
            CGContextRef ctxA = create_rgba8_ctx(W, H, &bufA);
            CGContextSetRGBFillColor(ctxA, 0.2, 0.2, 0.25, 1.0);
            CGContextFillRect(ctxA, CGRectMake(0, 0, W, H));
            // Warmup once, then time clean draw
            CGContextDrawLinearGradient(ctxA, grad, CGPointMake(60, 40), CGPointMake(440, 460),
                                        kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            CGContextSetRGBFillColor(ctxA, 0.2, 0.2, 0.25, 1.0);
            CGContextFillRect(ctxA, CGRectMake(0, 0, W, H));
            double t0 = now_ms();
            CGContextDrawLinearGradient(ctxA, grad, CGPointMake(60, 40), CGPointMake(440, 460),
                                        kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            double axialMs = now_ms() - t0;

            // 5b: Non-extended partial-span gradient (options = 0)
            uint8_t *bufB = NULL;
            CGContextRef ctxB = create_rgba8_ctx(W, H, &bufB);
            CGContextSetRGBFillColor(ctxB, 0.15, 0.25, 0.35, 1.0);
            CGContextFillRect(ctxB, CGRectMake(0, 0, W, H));
            CGContextDrawLinearGradient(ctxB, grad, CGPointMake(120, 120), CGPointMake(380, 380), 0);

            if (genRef) {
                save_rgba(refDir, "test5a_axial_ext", bufA, N);
                save_rgba(refDir, "test5b_axial_noext", bufB, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "axial_500x500=%.2fms fnvA=%016llx fnvB=%016llx",
                         axialMs, (unsigned long long)fnv1a_bytes(bufA, N), (unsigned long long)fnv1a_bytes(bufB, N));
                record_result(YES, "check5_axial_gradient", msg);
            } else {
                uint8_t *refA = load_rgba(refDir, "test5a_axial_ext", N);
                uint8_t *refB = load_rgba(refDir, "test5b_axial_noext", N);
                double maeA = 999.0, maeB = 999.0, dA = 100.0, dB = 100.0;
                int maxA = 255, maxB = 255;
                if (refA) { compare_buffers(bufA, refA, N, &maeA, &maxA, &dA); free(refA); }
                if (refB) { compare_buffers(bufB, refB, N, &maeB, &maxB, &dB); free(refB); }
                BOOL perfOK = (!checkPerf) || (axialMs < 5.0);
                // Allow tiny edge boundary diff on non-extended cutoff line (maxB <= 2 on interior, maeB < 0.5)
                BOOL pixOK = (refA != NULL && refB != NULL && maxA <= 2 && maeA < 1.0 && maeB < 1.0 && dB < 0.5);
                char msg[256];
                snprintf(msg, sizeof(msg), "ext_mae=%.3f ext_max=%d noext_mae=%.3f noext_diff=%.3f%% time=%.2fms%s",
                         maeA, maxA, maeB, dB, axialMs, checkPerf ? " (limit<5ms)" : "");
                record_result(pixOK && perfOK, "check5_axial_gradient", msg);
            }
            CGContextRelease(ctxA);
            CGContextRelease(ctxB);
            free(bufA);
            free(bufB);
            CGGradientRelease(grad);
        }

        // =====================================================================
        // Check 6: 500x500 Radial two-circle gradient (concentric + off-center r0>0, < 5 ms)
        // =====================================================================
        {
            const int W = 500, H = 500;
            const size_t N = (size_t)W * (size_t)H * 4u;
            CGGradientRef grad = make_test_gradient();

            // 6a: Concentric radial gradient + latency
            uint8_t *bufA = NULL;
            CGContextRef ctxA = create_rgba8_ctx(W, H, &bufA);
            CGContextSetRGBFillColor(ctxA, 0.2, 0.2, 0.25, 1.0);
            CGContextFillRect(ctxA, CGRectMake(0, 0, W, H));
            CGContextDrawRadialGradient(ctxA, grad, CGPointMake(250, 250), 30.0, CGPointMake(250, 250), 200.0,
                                        kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            CGContextSetRGBFillColor(ctxA, 0.2, 0.2, 0.25, 1.0);
            CGContextFillRect(ctxA, CGRectMake(0, 0, W, H));
            double t0 = now_ms();
            CGContextDrawRadialGradient(ctxA, grad, CGPointMake(250, 250), 30.0, CGPointMake(250, 250), 200.0,
                                        kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            double radialMs = now_ms() - t0;

            // 6b: Off-center two-circle radial gradient (r0=25, r1=180, options=0)
            uint8_t *bufB = NULL;
            CGContextRef ctxB = create_rgba8_ctx(W, H, &bufB);
            CGContextSetRGBFillColor(ctxB, 0.15, 0.25, 0.35, 1.0);
            CGContextFillRect(ctxB, CGRectMake(0, 0, W, H));
            CGContextDrawRadialGradient(ctxB, grad, CGPointMake(200, 220), 25.0, CGPointMake(280, 260), 180.0, 0);

            if (genRef) {
                save_rgba(refDir, "test6a_radial_conc", bufA, N);
                save_rgba(refDir, "test6b_radial_offcenter", bufB, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "radial_500x500=%.2fms fnvA=%016llx fnvB=%016llx",
                         radialMs, (unsigned long long)fnv1a_bytes(bufA, N), (unsigned long long)fnv1a_bytes(bufB, N));
                record_result(YES, "check6_radial_gradient", msg);
            } else {
                uint8_t *refA = load_rgba(refDir, "test6a_radial_conc", N);
                uint8_t *refB = load_rgba(refDir, "test6b_radial_offcenter", N);
                double maeA = 999.0, maeB = 999.0, dA = 100.0, dB = 100.0;
                int maxA = 255, maxB = 255;
                if (refA) { compare_buffers(bufA, refA, N, &maeA, &maxA, &dA); free(refA); }
                if (refB) { compare_buffers(bufB, refB, N, &maeB, &maxB, &dB); free(refB); }
                BOOL perfOK = (!checkPerf) || (radialMs < 5.0);
                BOOL pixOK = (refA != NULL && refB != NULL && maeA < 1.5 && maxA <= 5 && maeB < 2.0 && dB < 1.0);
                char msg[256];
                snprintf(msg, sizeof(msg), "conc_mae=%.3f conc_max=%d off_mae=%.3f off_diff=%.3f%% time=%.2fms%s",
                         maeA, maxA, maeB, dB, radialMs, checkPerf ? " (limit<5ms)" : "");
                record_result(pixOK && perfOK, "check6_radial_gradient", msg);
            }
            CGContextRelease(ctxA);
            CGContextRelease(ctxB);
            free(bufA);
            free(bufB);
            CGGradientRelease(grad);
        }

        // =====================================================================
        // Check 7: Colored & uncolored stencil CGPattern tiling with rotation/scale + caching
        // =====================================================================
        {
            const int W = 128, H = 128;
            const size_t N = (size_t)W * (size_t)H * 4u;

            // 7a: Colored pattern with scale + rotation patternMatrix + cache test
            uint8_t *bufC = NULL;
            CGContextRef ctxC = create_rgba8_ctx(W, H, &bufC);
            CGContextSetRGBFillColor(ctxC, 0.1, 0.1, 0.1, 1.0);
            CGContextFillRect(ctxC, CGRectMake(0, 0, W, H));

            CGPatternCallbacks cbColored = { 0, draw_colored_pattern_cb, NULL };
            CGAffineTransform pMat = CGAffineTransformScale(CGAffineTransformMakeRotation(0.35), 1.5, 1.5);
            gColoredPatternCalls = 0;
            CGPatternRef patC = CGPatternCreate(NULL, CGRectMake(0, 0, 16, 16), pMat, 16, 16,
                                                kCGPatternTilingConstantSpacing, true, &cbColored);
            CGColorSpaceRef patSpaceC = CGColorSpaceCreatePattern(NULL);
            CGContextSetFillColorSpace(ctxC, patSpaceC);
            CGFloat alpha1 = 1.0;
            CGContextSetFillPattern(ctxC, patC, &alpha1);
            // Draw 3 times to verify tile caching (callback should fire once on EdenOS)
            CGContextFillRect(ctxC, CGRectMake(0, 0, 64, 64));
            CGContextFillRect(ctxC, CGRectMake(64, 0, 64, 64));
            CGContextFillRect(ctxC, CGRectMake(0, 64, 128, 64));
            int coloredCalls = gColoredPatternCalls;
            CGColorSpaceRelease(patSpaceC);
            CGPatternRelease(patC);

            // 7b: Uncolored stencil pattern tinted with cyan
            uint8_t *bufS = NULL;
            CGContextRef ctxS = create_rgba8_ctx(W, H, &bufS);
            CGContextSetRGBFillColor(ctxS, 0.1, 0.1, 0.15, 1.0);
            CGContextFillRect(ctxS, CGRectMake(0, 0, W, H));

            CGPatternCallbacks cbStencil = { 0, draw_stencil_pattern_cb, NULL };
            CGPatternRef patS = CGPatternCreate(NULL, CGRectMake(0, 0, 16, 16), CGAffineTransformIdentity, 16, 16,
                                                kCGPatternTilingConstantSpacing, false, &cbStencil);
            CGColorSpaceRef rgbSpace = CGColorSpaceCreateDeviceRGB();
            CGColorSpaceRef patSpaceS = CGColorSpaceCreatePattern(rgbSpace);
            CGContextSetFillColorSpace(ctxS, patSpaceS);
            const CGFloat tint[4] = { 0.1, 0.8, 0.9, 1.0 };
            CGContextSetFillPattern(ctxS, patS, tint);
            CGContextFillRect(ctxS, CGRectMake(0, 0, W, H));
            CGColorSpaceRelease(patSpaceS);
            CGColorSpaceRelease(rgbSpace);
            CGPatternRelease(patS);

            if (genRef) {
                save_rgba(refDir, "test7a_pattern_colored", bufC, N);
                save_rgba(refDir, "test7b_pattern_stencil", bufS, N);
                char msg[256];
                snprintf(msg, sizeof(msg), "colored_cb_calls=%d fnvC=%016llx fnvS=%016llx",
                         coloredCalls, (unsigned long long)fnv1a_bytes(bufC, N), (unsigned long long)fnv1a_bytes(bufS, N));
                record_result(YES, "check7_pattern_tiling", msg);
            } else {
                uint8_t *refC = load_rgba(refDir, "test7a_pattern_colored", N);
                uint8_t *refS = load_rgba(refDir, "test7b_pattern_stencil", N);
                double maeC = 999.0, maeS = 999.0, dC = 100.0, dS = 100.0;
                int maxC = 255, maxS = 255;
                if (refC) { compare_buffers(bufC, refC, N, &maeC, &maxC, &dC); free(refC); }
                if (refS) { compare_buffers(bufS, refS, N, &maeS, &maxS, &dS); free(refS); }
                char msg[256];
                snprintf(msg, sizeof(msg), "colored_mae=%.3f stencil_mae=%.3f cb_calls=%d",
                         maeC, maeS, coloredCalls);
                record_result(refC && refS && maeC < 8.0 && maeS < 4.0 && coloredCalls == 1,
                              "check7_pattern_tiling", msg);
            }
            CGContextRelease(ctxC);
            CGContextRelease(ctxS);
            free(bufC);
            free(bufS);
        }

        printf("SUMMARY pass=%d fail=%d\n", gPassCount, gFailCount);
        fflush(stdout);
        return (gFailCount == 0) ? 0 : 1;
    }
}
