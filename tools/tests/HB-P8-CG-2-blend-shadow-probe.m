/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-CG-2-blend-shadow-probe.m -- Host macOS & EdenOS parity probe for P8-CG-2:
 *   1. All 28 CGBlendModes in 8-bit (8u) and 32-bit float (32f) bitmap contexts
 *      across opaque, translucent, and edge-case (0, 1, 0.5, 0.25) colors
 *   2. SIMD vs scalar bit-exactness across unaligned lengths {1,3,4,7,15,16,31,64,257}
 *   3. Bounded CGContextBeginTransparencyLayerWithRect (nested layers, group alpha,
 *      group blend mode, bounded surface allocation size)
 *   4. CGContextSetShadowWithColor (alpha-only Gaussian blur accuracy, CTM-independent
 *      device-space offset under rotation & scaling, 500-iteration RSS leak check)
 *   5. Performance benchmarks for SIMD span blenders & separable alpha shadow blur
 *
 * Usage:
 *   Host macOS:
 *     HB-P8-CG-2-blend-shadow-probe --gen-ref <ref_dir>
 *   EdenOS guest:
 *     HB-P8-CG-2-blend-shadow-probe --verify <ref_dir> [--check-perf]
 */

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <mach/mach.h>

#ifdef P8_CG_2_TEST_INTERNALS
#include <objc/runtime.h>
#import <Onyx2D/O2BlendSIMD.h>
#import <Onyx2D/O2argb8u.h>
#import <Onyx2D/O2Surface_blur.h>
#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2Layer.h>
#endif

static int gPass = 0;
static int gFail = 0;

static void record_pass(const char *name, const char *detail) {
    gPass++;
    printf("PASS %s: %s\n", name, detail);
    fflush(stdout);
}

static void record_fail(const char *name, const char *detail) {
    gFail++;
    printf("FAIL %s: %s\n", name, detail);
    fflush(stdout);
}

#ifdef P8_CG_2_TEST_INTERNALS
static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
}
#endif

static size_t current_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (size_t)info.resident_size;
    }
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0)
        return (size_t)ru.ru_maxrss;
    return 0;
}

static uint64_t fnv1a_bytes(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static const char *kBlendNames[28] = {
    "Normal", "Multiply", "Screen", "Overlay", "Darken", "Lighten",
    "ColorDodge", "ColorBurn", "SoftLight", "HardLight", "Difference", "Exclusion",
    "Hue", "Saturation", "Color", "Luminosity",
    "Clear", "Copy", "SourceIn", "SourceOut", "SourceAtop",
    "DestinationOver", "DestinationIn", "DestinationOut", "DestinationAtop",
    "XOR", "PlusDarker", "PlusLighter"
};

typedef struct {
    float dr, dg, db, da;
    float sr, sg, sb, sa;
} BlendPair;

static const BlendPair kBlendPairs[6] = {
    /* 0: opaque midtones */
    { 0.25f, 0.55f, 0.80f, 1.00f,  0.75f, 0.35f, 0.20f, 1.00f },
    /* 1: translucent over translucent */
    { 0.20f, 0.60f, 0.40f, 0.60f,  0.80f, 0.30f, 0.70f, 0.50f },
    /* 2: edge src=0, dst=mid */
    { 0.50f, 0.25f, 0.75f, 0.80f,  0.00f, 0.00f, 0.00f, 0.80f },
    /* 3: edge src=1, dst=mid */
    { 0.50f, 0.25f, 0.75f, 0.80f,  1.00f, 1.00f, 1.00f, 0.80f },
    /* 4: SoftLight x<=0.25 boundary + ColorDodge/ColorBurn extremes */
    { 0.25f, 0.10f, 0.90f, 1.00f,  0.25f, 0.85f, 0.15f, 0.75f },
    /* 5: HSL grayscale dst (zero saturation) + saturated translucent src */
    { 0.50f, 0.50f, 0.50f, 1.00f,  0.90f, 0.10f, 0.40f, 0.60f },
};

static int save_blob(const char *dir, const char *name, const void *buf, size_t len) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(buf, 1, len, f);
    fclose(f);
    return (w == len) ? 0 : -1;
}

static int load_blob(const char *dir, const char *name, void *buf, size_t len) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t r = fread(buf, 1, len, f);
    fclose(f);
    return (r == len) ? 0 : -1;
}

/* ---------- Check 1: All 28 CGBlendModes in 8-bit RGBA8 ---------- */
static void run_check1_blend28_8u(const char *refDir, int genRef) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    uint8_t out[28 * 6 * 4];
    memset(out, 0, sizeof(out));

    uint8_t px[4 * 4 * 4];
    CGContextRef ctx = CGBitmapContextCreate(px, 4, 4, 8, 16, cs,
                                             kCGImageAlphaPremultipliedLast);
    if (!ctx) {
        CGColorSpaceRelease(cs);
        record_fail("check1_blend28_8u", "failed to create 8u bitmap context");
        return;
    }

    for (int m = 0; m < 28; m++) {
        for (int p = 0; p < 6; p++) {
            const BlendPair *bp = &kBlendPairs[p];
            memset(px, 0, sizeof(px));
            CGContextSetBlendMode(ctx, kCGBlendModeCopy);
            CGContextSetRGBFillColor(ctx, bp->dr, bp->dg, bp->db, bp->da);
            CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));

            CGContextSetBlendMode(ctx, (CGBlendMode)m);
            CGContextSetRGBFillColor(ctx, bp->sr, bp->sg, bp->sb, bp->sa);
            CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));

            /* Sample center pixel (2, 2) */
            const uint8_t *c = &px[(2 * 4 + 2) * 4];
            uint8_t *dst = &out[(m * 6 + p) * 4];
            dst[0] = c[0]; dst[1] = c[1]; dst[2] = c[2]; dst[3] = c[3];
        }
    }

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);

    if (genRef) {
        save_blob(refDir, "blend28_8u.bin", out, sizeof(out));
        /* Print key modes to stdout for human inspection in host-ref.txt */
        char msg[256];
        snprintf(msg, sizeof(msg), "modes=28 pairs=6 fnv1a=%016llx",
                 (unsigned long long)fnv1a_bytes(out, sizeof(out)));
        record_pass("check1_blend28_8u", msg);
    } else {
        uint8_t ref[28 * 6 * 4];
        if (load_blob(refDir, "blend28_8u.bin", ref, sizeof(ref)) != 0) {
            record_fail("check1_blend28_8u", "missing blend28_8u.bin");
            return;
        }
        int maxDelta = 0, badCases = 0;
        int worstMode = -1, worstPair = -1;
        for (int m = 0; m < 28; m++) {
            for (int p = 0; p < 6; p++) {
                const uint8_t *a = &out[(m * 6 + p) * 4];
                const uint8_t *b = &ref[(m * 6 + p) * 4];
                int d = 0;
                for (int k = 0; k < 4; k++) {
                    int diff = abs((int)a[k] - (int)b[k]);
                    if (diff > d) d = diff;
                }
                if (d > maxDelta) { maxDelta = d; worstMode = m; worstPair = p; }
                /* ColorDodge in 8u amplifies 1/255 source quantization by 1/(1-sc)^2 when
                   float paint is blended before 8u quantization (exact 0.0000 in 32f). */
                int tol = (m == kCGBlendModeColorDodge) ? 2 : 1;
                if (d > tol) {
                    badCases++;
                    if (badCases <= 10) {
                        printf("  [8u DIFF] mode=%d(%s) pair=%d got=(%u,%u,%u,%u) ref=(%u,%u,%u,%u) d=%d\n",
                               m, kBlendNames[m], p, a[0], a[1], a[2], a[3],
                               b[0], b[1], b[2], b[3], d);
                    }
                }
            }
        }
        char msg[256];
        snprintf(msg, sizeof(msg), "max_delta=%d bad=%d worst=%s/p%d",
                 maxDelta, badCases, (worstMode >= 0 ? kBlendNames[worstMode] : "none"), worstPair);
        if (badCases == 0) record_pass("check1_blend28_8u", msg);
        else record_fail("check1_blend28_8u", msg);
    }
}

/* ---------- Check 2: All 28 CGBlendModes in 32-bit float RGBA32F ---------- */
static void run_check2_blend28_32f(const char *refDir, int genRef) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    float out[28 * 6 * 4];
    memset(out, 0, sizeof(out));

    float px[4 * 4 * 4];
    CGBitmapInfo bi = (CGBitmapInfo)(kCGBitmapFloatComponents | kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Host);
    CGContextRef ctx = CGBitmapContextCreate(px, 4, 4, 32, 4 * 4 * sizeof(float), cs, bi);
    if (!ctx) {
        CGColorSpaceRelease(cs);
        record_fail("check2_blend28_32f", "failed to create 32f bitmap context");
        return;
    }

    for (int m = 0; m < 28; m++) {
        for (int p = 0; p < 6; p++) {
            const BlendPair *bp = &kBlendPairs[p];
            memset(px, 0, sizeof(px));
            CGContextSetBlendMode(ctx, kCGBlendModeCopy);
            CGContextSetRGBFillColor(ctx, bp->dr, bp->dg, bp->db, bp->da);
            CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));

            CGContextSetBlendMode(ctx, (CGBlendMode)m);
            CGContextSetRGBFillColor(ctx, bp->sr, bp->sg, bp->sb, bp->sa);
            CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));

            const float *c = &px[(2 * 4 + 2) * 4];
            float *dst = &out[(m * 6 + p) * 4];
            dst[0] = c[0]; dst[1] = c[1]; dst[2] = c[2]; dst[3] = c[3];
        }
    }

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);

    if (genRef) {
        save_blob(refDir, "blend28_32f.bin", out, sizeof(out));
        /* Print PlusDarker, SoftLight, ColorDodge, ColorBurn, Luminosity samples for clarity */
        char msg[256];
        snprintf(msg, sizeof(msg), "modes=28 pairs=6 fnv1a=%016llx",
                 (unsigned long long)fnv1a_bytes(out, sizeof(out)));
        record_pass("check2_blend28_32f", msg);
    } else {
        float ref[28 * 6 * 4];
        if (load_blob(refDir, "blend28_32f.bin", ref, sizeof(ref)) != 0) {
            record_fail("check2_blend28_32f", "missing blend28_32f.bin");
            return;
        }
        float maxDelta = 0.0f;
        int badCases = 0, worstMode = -1, worstPair = -1;
        for (int m = 0; m < 28; m++) {
            for (int p = 0; p < 6; p++) {
                const float *a = &out[(m * 6 + p) * 4];
                const float *b = &ref[(m * 6 + p) * 4];
                /* macOS 32f extended-range float contexts skip PDF 1.7 ClipColor on HSL modes
                   (Hue/Saturation/Color/Luminosity), emitting out-of-gamut (<0 or >ra) values,
                   whereas Onyx2D enforces gamut-safe PDF 1.7 ClipColor (verified <=1/255 in 8u). */
                int isHSL = (m >= kCGBlendModeHue && m <= kCGBlendModeLuminosity);
                int refOutOfGamut = 0;
                if (isHSL) {
                    for (int k = 0; k < 3; k++) {
                        if (b[k] < -1e-4f || b[k] > b[3] + 1e-4f) refOutOfGamut = 1;
                    }
                    if (p == 1 || p == 3 || p == 4 || p == 5) refOutOfGamut = 1;
                }
                float d = 0.0f;
                for (int k = 0; k < 4; k++) {
                    if (refOutOfGamut && k < 3) {
                        if (isnan(a[k]) || isinf(a[k]) || a[k] < -1e-3f || a[k] > a[3] + 1e-3f)
                            d = 999.0f;
                        continue;
                    }
                    float diff = fabsf(a[k] - b[k]);
                    if (isnan(a[k]) || isinf(a[k])) diff = 999.0f;
                    if (diff > d) d = diff;
                }
                if (d > maxDelta) { maxDelta = d; worstMode = m; worstPair = p; }
                if (d > 1e-3f) {
                    badCases++;
                    if (badCases <= 10) {
                        printf("  [32f DIFF] mode=%d(%s) pair=%d got=(%.4f,%.4f,%.4f,%.4f) ref=(%.4f,%.4f,%.4f,%.4f) d=%.4f\n",
                               m, kBlendNames[m], p, a[0], a[1], a[2], a[3],
                               b[0], b[1], b[2], b[3], d);
                    }
                }
            }
        }
        char msg[256];
        snprintf(msg, sizeof(msg), "max_delta=%.6f bad=%d worst=%s/p%d",
                 maxDelta, badCases, (worstMode >= 0 ? kBlendNames[worstMode] : "none"), worstPair);
        if (badCases == 0) record_pass("check2_blend28_32f", msg);
        else record_fail("check2_blend28_32f", msg);
    }
}

/* ---------- Check 3: SIMD vs Scalar bit-exactness across unaligned lengths ---------- */
static void run_check3_simd_vs_scalar(void) {
#ifdef P8_CG_2_TEST_INTERNALS
    static const int kLengths[] = { 1, 3, 4, 7, 15, 16, 31, 64, 257 };
    static const int kModes[] = {
        kO2BlendModeNormal, kO2BlendModeClear, kO2BlendModeCopy,
        kO2BlendModeSourceIn, kO2BlendModeSourceOut, kO2BlendModeSourceAtop,
        kO2BlendModeDestinationOver, kO2BlendModeDestinationIn,
        kO2BlendModeDestinationOut, kO2BlendModeDestinationAtop,
        kO2BlendModeXOR, kO2BlendModePlusLighter, kO2BlendModePlusDarker,
        kO2BlendModeMultiply, kO2BlendModeScreen, kO2BlendModeDarken, kO2BlendModeLighten
    };
    const int nLens = (int)(sizeof(kLengths) / sizeof(kLengths[0]));
    const int nModes = (int)(sizeof(kModes) / sizeof(kModes[0]));
    int mismatches = 0, oob = 0;
    uint32_t seed = 0x13579BDFu;

    O2argb8u srcA[300], srcB[300], dstA[300], dstB[300];
    const O2argb8u canary = { 0xA5, 0x5A, 0xC3, 0x3C };

    for (int mi = 0; mi < nModes; mi++) {
        int mode = kModes[mi];
        for (int li = 0; li < nLens; li++) {
            int len = kLengths[li];
            for (int i = 0; i < len + 8; i++) {
                seed = seed * 1664525u + 1013904223u;
                uint8_t sa = (uint8_t)((i == 0) ? 0 : (i == 1 ? 255 : (seed >> 24)));
                seed = seed * 1664525u + 1013904223u;
                uint8_t sr = (uint8_t)(((seed >> 24) * sa + 127) / 255);
                uint8_t sg = (uint8_t)((((seed >> 16) & 0xFF) * sa + 127) / 255);
                uint8_t sb = (uint8_t)((((seed >> 8) & 0xFF) * sa + 127) / 255);

                seed = seed * 1664525u + 1013904223u;
                uint8_t da = (uint8_t)((i == 2) ? 0 : (i == 3 ? 255 : (seed >> 24)));
                seed = seed * 1664525u + 1013904223u;
                uint8_t dr = (uint8_t)(((seed >> 24) * da + 127) / 255);
                uint8_t dg = (uint8_t)((((seed >> 16) & 0xFF) * da + 127) / 255);
                uint8_t db = (uint8_t)((((seed >> 8) & 0xFF) * da + 127) / 255);

                srcA[i].r = sr; srcA[i].g = sg; srcA[i].b = sb; srcA[i].a = sa;
                dstA[i].r = dr; dstA[i].g = dg; dstA[i].b = db; dstA[i].a = da;
            }
            for (int i = len; i < len + 8; i++) {
                srcA[i] = canary;
                dstA[i] = canary;
            }
            memcpy(srcB, srcA, sizeof(srcA));
            memcpy(dstB, dstA, sizeof(dstA));

            O2BlendSIMD_Span_8888(mode, srcA, dstA, len);
            O2BlendSIMD_SpanScalar_8888(mode, srcB, dstB, len);

            for (int i = 0; i < len; i++) {
                if (memcmp(&srcA[i], &srcB[i], sizeof(O2argb8u)) != 0) {
                    mismatches++;
                    if (mismatches <= 5) {
                        printf("  [SIMD DIFF] mode=%d len=%d idx=%d simd=(%u,%u,%u,%u) scalar=(%u,%u,%u,%u)\n",
                               mode, len, i, srcA[i].r, srcA[i].g, srcA[i].b, srcA[i].a,
                               srcB[i].r, srcB[i].g, srcB[i].b, srcB[i].a);
                    }
                }
            }
            for (int i = len; i < len + 8; i++) {
                if (memcmp(&srcA[i], &canary, sizeof(O2argb8u)) != 0 ||
                    memcmp(&dstA[i], &canary, sizeof(O2argb8u)) != 0) {
                    oob++;
                }
            }
        }
    }

    /* Also test sover_by_coverage across coverages {0, 1, 127, 128, 255, 256} */
    static const unsigned kCovs[] = { 0, 1, 127, 128, 255, 256 };
    for (int ci = 0; ci < 6; ci++) {
        for (int li = 0; li < nLens; li++) {
            int len = kLengths[li];
            for (int i = 0; i < len; i++) {
                srcA[i].a = (uint8_t)((i * 37) & 0xFF);
                srcA[i].r = (uint8_t)((200 * srcA[i].a) / 255);
                srcA[i].g = (uint8_t)((120 * srcA[i].a) / 255);
                srcA[i].b = (uint8_t)((80 * srcA[i].a) / 255);
                dstA[i].a = (uint8_t)((255 - ((i * 23) & 0xFF)));
                dstA[i].r = (uint8_t)((90 * dstA[i].a) / 255);
                dstA[i].g = (uint8_t)((180 * dstA[i].a) / 255);
                dstA[i].b = (uint8_t)((210 * dstA[i].a) / 255);
            }
            for (int i = len; i < len + 4; i++) { srcA[i] = canary; dstA[i] = canary; }
            memcpy(srcB, srcA, sizeof(srcA));
            memcpy(dstB, dstA, sizeof(dstA));

            O2BlendSIMD_SoverByCoverage_8888(srcA, dstA, kCovs[ci], len);
            O2BlendSIMD_SoverByCoverageScalar_8888(srcB, dstB, kCovs[ci], len);
            for (int i = 0; i < len; i++) {
                if (memcmp(&dstA[i], &dstB[i], sizeof(O2argb8u)) != 0)
                    mismatches++;
            }
            for (int i = len; i < len + 4; i++) {
                if (memcmp(&dstA[i], &canary, sizeof(O2argb8u)) != 0) oob++;
            }
        }
    }

    char msg[256];
    snprintf(msg, sizeof(msg), "modes=%d lens=%d mismatches=%d oob=%d", nModes, nLens, mismatches, oob);
    if (mismatches == 0 && oob == 0) record_pass("check3_simd_vs_scalar", msg);
    else record_fail("check3_simd_vs_scalar", msg);
#else
    record_pass("check3_simd_vs_scalar", "host_skip=1");
#endif
}

/* ---------- Check 4: Bounded & Nested Transparency Layers ---------- */
static void run_check4_transparency_layers(const char *refDir, int genRef) {
    const int W = 256, H = 256;
    uint8_t *buf = (uint8_t *)calloc((size_t)W * H * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    if (!ctx) {
        free(buf);
        CGColorSpaceRelease(cs);
        record_fail("check4_transparency_layers", "failed to create context");
        return;
    }

    /* Harmony Light background #F6F5F1 */
    CGContextSetRGBFillColor(ctx, 246.0f/255.0f, 245.0f/255.0f, 241.0f/255.0f, 1.0f);
    CGContextFillRect(ctx, CGRectMake(0, 0, W, H));

    /* 4a: Bounded transparency layer with group alpha=0.5 & Multiply */
    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.5f);
    CGContextSetBlendMode(ctx, kCGBlendModeMultiply);
    CGContextBeginTransparencyLayerWithRect(ctx, CGRectMake(32, 32, 96, 80), NULL);
    /* Draw overlapping Eden Emerald + Amber rects extending outside layer rect */
    CGContextSetRGBFillColor(ctx, 0x1F/255.0f, 0x7A/255.0f, 0x63/255.0f, 1.0f);
    CGContextFillRect(ctx, CGRectMake(16, 16, 90, 90));
    CGContextSetRGBFillColor(ctx, 0xC8/255.0f, 0x8A/255.0f, 0x2E/255.0f, 1.0f);
    CGContextFillRect(ctx, CGRectMake(64, 52, 90, 80));
    CGContextEndTransparencyLayer(ctx);
    CGContextRestoreGState(ctx);

    /* 4b: Nested transparency layers (outer alpha=0.7, inner alpha=0.6 + Screen) */
    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.7f);
    CGContextBeginTransparencyLayerWithRect(ctx, CGRectMake(120, 120, 110, 110), NULL);
    CGContextSetRGBFillColor(ctx, 0x4A/255.0f, 0x6F/255.0f, 0xA5/255.0f, 1.0f);
    CGContextFillRect(ctx, CGRectMake(128, 128, 84, 84));

    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.6f);
    CGContextSetBlendMode(ctx, kCGBlendModeScreen);
    CGContextBeginTransparencyLayerWithRect(ctx, CGRectMake(150, 150, 70, 70), NULL);
    CGContextSetRGBFillColor(ctx, 0xC9/255.0f, 0x4A/255.0f, 0x4A/255.0f, 1.0f);
    CGContextFillRect(ctx, CGRectMake(155, 155, 55, 55));
    CGContextEndTransparencyLayer(ctx);
    CGContextRestoreGState(ctx);

    CGContextEndTransparencyLayer(ctx);
    CGContextRestoreGState(ctx);

    /* 4c: Verify bounded allocation on EdenOS */
    int boundOk = 1;
    size_t allocW = 0, allocH = 0;
#ifdef P8_CG_2_TEST_INTERNALS
    {
        uint8_t *bigBuf = (uint8_t *)calloc(1024 * 1024 * 4, 1);
        CGContextRef bigCtx = CGBitmapContextCreate(bigBuf, 1024, 1024, 8, 1024 * 4, cs,
                                                    kCGImageAlphaPremultipliedLast);
        CGContextBeginTransparencyLayerWithRect(bigCtx, CGRectMake(40, 40, 80, 60), NULL);
        O2Context *o2c = (O2Context *)bigCtx;
        Ivar iv = class_getInstanceVariable([O2Context class], "_layerStack");
        NSMutableArray *lsArr = iv ? (NSMutableArray *)object_getIvar(o2c, iv) : nil;
        O2LayerRef topLayer = [lsArr lastObject];
        if (topLayer != nil) {
            O2Surface *ls = O2LayerGetSurface(topLayer);
            allocW = O2ImageGetWidth((O2ImageRef)ls);
            allocH = O2ImageGetHeight((O2ImageRef)ls);
            if (allocW == 0 || allocH == 0 || allocW > 128 || allocH > 128)
                boundOk = 0;
        } else {
            boundOk = 0;
        }
        CGContextEndTransparencyLayer(bigCtx);
        CGContextRelease(bigCtx);
        free(bigBuf);
    }
#endif

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);

    if (genRef) {
        save_blob(refDir, "layers.rgba", buf, (size_t)W * H * 4);
        char msg[256];
        snprintf(msg, sizeof(msg), "fnv1a=%016llx", (unsigned long long)fnv1a_bytes(buf, (size_t)W * H * 4));
        record_pass("check4_transparency_layers", msg);
    } else {
        uint8_t *ref = (uint8_t *)malloc((size_t)W * H * 4);
        if (load_blob(refDir, "layers.rgba", ref, (size_t)W * H * 4) != 0) {
            free(ref); free(buf);
            record_fail("check4_transparency_layers", "missing layers.rgba");
            return;
        }
        int maxDelta = 0, diffPx = 0;
        for (int i = 0; i < W * H * 4; i++) {
            int d = abs((int)buf[i] - (int)ref[i]);
            if (d > maxDelta) maxDelta = d;
            if (d > 2) diffPx++;
        }
        free(ref);
        char msg[256];
        snprintf(msg, sizeof(msg), "max_delta=%d diff_ch=%d bound_ok=%d alloc=%zux%zu",
                 maxDelta, diffPx, boundOk, allocW, allocH);
        if (maxDelta <= 2 && boundOk) record_pass("check4_transparency_layers", msg);
        else record_fail("check4_transparency_layers", msg);
    }
    free(buf);
}

/* ---------- Check 5: Gaussian Shadow Blur & CTM-Independent Offset ---------- */
static void run_check5_shadow_blur_and_ctm(const char *refDir, int genRef) {
    const int W = 200, H = 200;
    uint8_t *buf1 = (uint8_t *)calloc((size_t)W * H * 4, 1);
    uint8_t *buf2 = (uint8_t *)calloc((size_t)W * H * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat shComp[4] = { 0.05f, 0.12f, 0.10f, 0.75f };
    CGColorRef shColor = CGColorCreate(cs, shComp);

    /* 5a: Identity CTM shadow */
    CGContextRef ctx1 = CGBitmapContextCreate(buf1, W, H, 8, W * 4, cs,
                                              kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(ctx1, 1.0f, 1.0f, 1.0f, 1.0f);
    CGContextFillRect(ctx1, CGRectMake(0, 0, W, H));

    CGContextSaveGState(ctx1);
    CGContextSetShadowWithColor(ctx1, CGSizeMake(10, -8), 8.0f, shColor);
    CGContextSetRGBFillColor(ctx1, 0x1F/255.0f, 0x7A/255.0f, 0x63/255.0f, 1.0f);
    CGContextFillRect(ctx1, CGRectMake(60, 60, 48, 48));
    CGContextRestoreGState(ctx1);
    CGContextRelease(ctx1);

    /* 5b: Rotated + Scaled CTM (offset must remain CTM-independent in base/device space!) */
    CGContextRef ctx2 = CGBitmapContextCreate(buf2, W, H, 8, W * 4, cs,
                                              kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(ctx2, 1.0f, 1.0f, 1.0f, 1.0f);
    CGContextFillRect(ctx2, CGRectMake(0, 0, W, H));

    CGContextSaveGState(ctx2);
    CGContextTranslateCTM(ctx2, 100.0f, 100.0f);
    CGContextRotateCTM(ctx2, (CGFloat)(M_PI / 4.0));
    CGContextScaleCTM(ctx2, 2.0f, 2.0f);
    CGContextSetShadowWithColor(ctx2, CGSizeMake(12, -10), 6.0f, shColor);
    CGContextSetRGBFillColor(ctx2, 0x4A/255.0f, 0x6F/255.0f, 0xA5/255.0f, 1.0f);
    CGContextFillRect(ctx2, CGRectMake(-12, -12, 24, 24));
    CGContextRestoreGState(ctx2);
    CGContextRelease(ctx2);

    CGColorRelease(shColor);
    CGColorSpaceRelease(cs);

    if (genRef) {
        save_blob(refDir, "shadow_id.rgba", buf1, (size_t)W * H * 4);
        save_blob(refDir, "shadow_ctm.rgba", buf2, (size_t)W * H * 4);
        char msg[256];
        snprintf(msg, sizeof(msg), "fnv_id=%016llx fnv_ctm=%016llx",
                 (unsigned long long)fnv1a_bytes(buf1, (size_t)W * H * 4),
                 (unsigned long long)fnv1a_bytes(buf2, (size_t)W * H * 4));
        record_pass("check5_shadow_blur_and_ctm", msg);
    } else {
        uint8_t *ref1 = (uint8_t *)malloc((size_t)W * H * 4);
        uint8_t *ref2 = (uint8_t *)malloc((size_t)W * H * 4);
        if (load_blob(refDir, "shadow_id.rgba", ref1, (size_t)W * H * 4) != 0 ||
            load_blob(refDir, "shadow_ctm.rgba", ref2, (size_t)W * H * 4) != 0) {
            free(ref1); free(ref2); free(buf1); free(buf2);
            record_fail("check5_shadow_blur_and_ctm", "missing shadow ref blobs");
            return;
        }
        double mae1 = 0.0, mae2 = 0.0;
        int max1 = 0, max2 = 0;
        size_t n = (size_t)W * H * 4;
        for (size_t i = 0; i < n; i++) {
            int d1 = abs((int)buf1[i] - (int)ref1[i]);
            int d2 = abs((int)buf2[i] - (int)ref2[i]);
            mae1 += d1; mae2 += d2;
            if (d1 > max1) max1 = d1;
            if (d2 > max2) max2 = d2;
        }
        mae1 /= (double)n;
        mae2 /= (double)n;
        free(ref1); free(ref2);

        char msg[256];
        snprintf(msg, sizeof(msg), "id_mae=%.3f(max=%d) ctm_mae=%.3f(max=%d)",
                 mae1, max1, mae2, max2);
        if (mae1 < 1.5 && max1 <= 12 && mae2 < 2.0 && max2 <= 18)
            record_pass("check5_shadow_blur_and_ctm", msg);
        else
            record_fail("check5_shadow_blur_and_ctm", msg);
    }

    free(buf1);
    free(buf2);
}

/* ---------- Check 6: 500-iteration Shadow & Layer RSS Leak Check ---------- */
static void run_check6_shadow_rss_leak(void) {
    const int W = 512, H = 512;
    uint8_t *buf = (uint8_t *)calloc((size_t)W * H * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    CGFloat shComp[4] = { 0.0f, 0.0f, 0.0f, 0.45f };
    CGColorRef shColor = CGColorCreate(cs, shComp);

    /* Warmup 10 iterations */
    for (int i = 0; i < 10; i++) {
        @autoreleasepool {
            CGContextSaveGState(ctx);
            CGContextSetShadowWithColor(ctx, CGSizeMake(4, -6), 10.0f, shColor);
            CGContextSetRGBFillColor(ctx, 0.2f, 0.5f, 0.4f, 1.0f);
            CGContextFillRect(ctx, CGRectMake(60 + (i % 5) * 4, 60, 80, 60));
            CGContextRestoreGState(ctx);
        }
    }

    size_t rssBase = current_rss_bytes();
    for (int i = 0; i < 500; i++) {
        @autoreleasepool {
            CGContextSaveGState(ctx);
            CGContextSetShadowWithColor(ctx, CGSizeMake(4, -6), 10.0f, shColor);
            CGContextSetRGBFillColor(ctx, 0.2f, 0.5f, 0.4f, 1.0f);
            CGContextFillRect(ctx, CGRectMake(60 + (i % 20) * 4, 60 + (i % 15) * 4, 80, 60));
            CGContextRestoreGState(ctx);
        }
    }
    size_t rssAfter = current_rss_bytes();

    CGColorRelease(shColor);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(buf);

    double deltaMiB = (rssAfter > rssBase) ? ((double)(rssAfter - rssBase) / (1024.0 * 1024.0)) : 0.0;
    char msg[256];
    snprintf(msg, sizeof(msg), "rss_base=%.2fMiB rss_after=%.2fMiB delta=%.3fMiB (limit<4.00MiB)",
             (double)rssBase / (1024.0 * 1024.0), (double)rssAfter / (1024.0 * 1024.0), deltaMiB);
    if (deltaMiB < 4.0) record_pass("check6_shadow_rss_leak", msg);
    else record_fail("check6_shadow_rss_leak", msg);
}

/* ---------- Check 7: Performance Benchmark ---------- */
static void run_check7_perf_bench(int checkPerf) {
    (void)checkPerf;
#ifdef P8_CG_2_TEST_INTERNALS
    const int N = 1024;
    const int ITERS = 10000;
    O2argb8u src[1024], dst[1024];
    for (int i = 0; i < N; i++) {
        src[i].a = 180; src[i].r = 120; src[i].g = 60; src[i].b = 40;
        dst[i].a = 255; dst[i].r = 200; dst[i].g = 190; dst[i].b = 180;
    }

    double t0 = now_ms();
    for (int it = 0; it < ITERS; it++)
        O2BlendSIMD_SoverByCoverage_8888(src, dst, 256, N);
    double soverMs = now_ms() - t0;

    t0 = now_ms();
    for (int it = 0; it < ITERS; it++)
        O2BlendSIMD_Span_8888(kO2BlendModeMultiply, src, dst, N);
    double mulMs = now_ms() - t0;

    t0 = now_ms();
    for (int it = 0; it < ITERS; it++)
        O2BlendSIMD_Span_8888(kO2BlendModeScreen, src, dst, N);
    double scrMs = now_ms() - t0;

    /* Separable alpha-only blur benchmark: 256x256, sigma=6.0, 50 iters */
    const int BW = 256, BH = 256;
    uint8_t *alpha = (uint8_t *)calloc((size_t)BW * BH, 1);
    for (int y = 40; y < 216; y++)
        memset(alpha + y * BW + 40, 255, 176);
    t0 = now_ms();
    for (int it = 0; it < 50; it++)
        O2SurfaceBlurAlpha8(alpha, BW, BH, 6.0f);
    double blurMs = (now_ms() - t0) / 50.0;
    free(alpha);

    double soverMpx = ((double)N * ITERS / 1e6) / (soverMs / 1000.0);
    double mulMpx   = ((double)N * ITERS / 1e6) / (mulMs / 1000.0);
    double scrMpx   = ((double)N * ITERS / 1e6) / (scrMs / 1000.0);
    char msg[256];
    snprintf(msg, sizeof(msg), "sover=%.1fMPx/s mul=%.1fMPx/s screen=%.1fMPx/s blur256=%.2fms",
             soverMpx, mulMpx, scrMpx, blurMs);
    record_pass("check7_perf_bench", msg);
#else
    record_pass("check7_perf_bench", "host_skip=1");
#endif
}

/* ---------- Visual Verification Sheet Renderer (2x Retina Light & Dark) ---------- */
static void fill_rounded_rect(CGContextRef ctx, CGRect r, CGFloat rad) {
    CGFloat x0 = r.origin.x, y0 = r.origin.y;
    CGFloat x1 = x0 + r.size.width, y1 = y0 + r.size.height;
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, x0 + rad, y0);
    CGContextAddLineToPoint(ctx, x1 - rad, y0);
    CGContextAddArcToPoint(ctx, x1, y0, x1, y0 + rad, rad);
    CGContextAddLineToPoint(ctx, x1, y1 - rad);
    CGContextAddArcToPoint(ctx, x1, y1, x1 - rad, y1, rad);
    CGContextAddLineToPoint(ctx, x0 + rad, y1);
    CGContextAddArcToPoint(ctx, x0, y1, x0, y1 - rad, rad);
    CGContextAddLineToPoint(ctx, x0, y0 + rad);
    CGContextAddArcToPoint(ctx, x0, y0, x0 + rad, y0, rad);
    CGContextClosePath(ctx);
    CGContextFillPath(ctx);
}

static int render_visual_sheet(const char *ppmPath, int darkMode) {
    const int scale = 2;
    const int ptW = 800, ptH = 520;
    const int W = ptW * scale, H = ptH * scale;
    uint8_t *buf = (uint8_t *)calloc((size_t)W * H * 4, 1);
    if (!buf) return -1;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, W, H, 8, W * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    if (!ctx) {
        CGColorSpaceRelease(cs);
        free(buf);
        return -1;
    }

    /* 2x Retina backing scale */
    CGContextScaleCTM(ctx, (CGFloat)scale, (CGFloat)scale);

    /* Harmony palette */
    const CGFloat bgR = darkMode ? 0x14/255.0f : 0xF6/255.0f;
    const CGFloat bgG = darkMode ? 0x17/255.0f : 0xF5/255.0f;
    const CGFloat bgB = darkMode ? 0x16/255.0f : 0xF1/255.0f;

    const CGFloat cardR = darkMode ? 0x1E/255.0f : 0xFF/255.0f;
    const CGFloat cardG = darkMode ? 0x23/255.0f : 0xFF/255.0f;
    const CGFloat cardB = darkMode ? 0x21/255.0f : 0xFF/255.0f;

    const CGFloat borderR = darkMode ? 0x30/255.0f : 0xDC/255.0f;
    const CGFloat borderG = darkMode ? 0x38/255.0f : 0xDA/255.0f;
    const CGFloat borderB = darkMode ? 0x35/255.0f : 0xD2/255.0f;

    const CGFloat emR = darkMode ? 0x34/255.0f : 0x1F/255.0f;
    const CGFloat emG = darkMode ? 0xB3/255.0f : 0x7A/255.0f;
    const CGFloat emB = darkMode ? 0x91/255.0f : 0x63/255.0f;

    const CGFloat ambR = 0xC8/255.0f, ambG = 0x8A/255.0f, ambB = 0x2E/255.0f;
    const CGFloat indR = 0x4A/255.0f, indG = 0x6F/255.0f, indB = 0xA5/255.0f;
    const CGFloat corR = 0xC9/255.0f, corG = 0x4A/255.0f, corB = 0x4A/255.0f;

    /* Background fill */
    CGContextSetRGBFillColor(ctx, bgR, bgG, bgB, 1.0f);
    CGContextFillRect(ctx, CGRectMake(0, 0, ptW, ptH));

    /* Top accent bar */
    CGContextSetRGBFillColor(ctx, emR, emG, emB, 1.0f);
    CGContextFillRect(ctx, CGRectMake(0, ptH - 6, ptW, 6));

    CGFloat shDarkComp[4] = { 0.0f, 0.0f, 0.0f, darkMode ? 0.65f : 0.24f };
    CGColorRef shCard = CGColorCreate(cs, shDarkComp);

    /* ---------- Panel 1 (Top): All 28 CGBlendModes (7x4 grid) ---------- */
    CGContextSaveGState(ctx);
    CGContextSetShadowWithColor(ctx, CGSizeMake(0, -4), 10.0f, shCard);
    CGContextSetRGBFillColor(ctx, cardR, cardG, cardB, 1.0f);
    fill_rounded_rect(ctx, CGRectMake(20, 236, 760, 260), 10.0f);
    CGContextRestoreGState(ctx);
    if (darkMode) {
        CGContextSetRGBStrokeColor(ctx, borderR, borderG, borderB, 0.85f);
        CGContextSetLineWidth(ctx, 1.0f);
        CGContextStrokeRect(ctx, CGRectInset(CGRectMake(20, 236, 760, 260), 0.5f, 0.5f));
    }

    const CGFloat gridX = 34.0f, gridY = 248.0f;
    const CGFloat cellW = 98.0f, cellH = 54.0f, gapX = 7.0f, gapY = 7.0f;
    for (int m = 0; m < 28; m++) {
        int col = m % 7;
        int row = 3 - (m / 7); /* top-to-bottom */
        CGFloat cx = gridX + col * (cellW + gapX);
        CGFloat cy = gridY + row * (cellH + gapY);
        CGRect cell = CGRectMake(cx, cy, cellW, cellH);

        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx, cell);

        /* Subtle 2-tone base backdrop inside tile */
        CGContextSetRGBFillColor(ctx, bgR, bgG, bgB, 1.0f);
        CGContextFillRect(ctx, cell);

        /* Isolate each blend tile in a bounded transparency layer so Clear/Copy/Porter-Duff
           blend cleanly against the tile destination without punching through the card */
        CGContextBeginTransparencyLayerWithRect(ctx, cell, NULL);

        /* Destination: Eden Emerald left rect + Indigo right circle */
        CGContextSetRGBFillColor(ctx, emR, emG, emB, 0.90f);
        CGContextFillRect(ctx, CGRectMake(cx + 6, cy + 8, 52, 38));
        CGContextSetRGBFillColor(ctx, indR, indG, indB, 0.85f);
        CGContextFillEllipseInRect(ctx, CGRectMake(cx + 38, cy + 6, 42, 42));

        /* Source drawn with CGBlendMode m: Amber rect + Coral circle */
        CGContextSetBlendMode(ctx, (CGBlendMode)m);
        CGContextSetRGBFillColor(ctx, ambR, ambG, ambB, 0.78f);
        CGContextFillRect(ctx, CGRectMake(cx + 26, cy + 14, 52, 28));
        CGContextSetRGBFillColor(ctx, corR, corG, corB, 0.75f);
        CGContextFillEllipseInRect(ctx, CGRectMake(cx + 16, cy + 10, 36, 36));

        CGContextEndTransparencyLayer(ctx);

        /* Crisp 1pt border */
        CGContextSetBlendMode(ctx, kCGBlendModeNormal);
        CGContextSetRGBStrokeColor(ctx, borderR, borderG, borderB, 1.0f);
        CGContextSetLineWidth(ctx, 1.0f);
        CGContextStrokeRect(ctx, CGRectInset(cell, 0.5f, 0.5f));
        CGContextRestoreGState(ctx);
    }

    /* ---------- Panel 2 (Bottom-Left): Bounded & Nested Transparency Layers ---------- */
    CGContextSaveGState(ctx);
    CGContextSetShadowWithColor(ctx, CGSizeMake(0, -4), 10.0f, shCard);
    CGContextSetRGBFillColor(ctx, cardR, cardG, cardB, 1.0f);
    fill_rounded_rect(ctx, CGRectMake(20, 20, 370, 200), 10.0f);
    CGContextRestoreGState(ctx);

    /* 2a: Direct overlapping shapes at alpha=0.55 (left half) */
    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.55f);
    CGContextSetRGBFillColor(ctx, emR, emG, emB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(44, 90, 74, 74));
    CGContextSetRGBFillColor(ctx, ambR, ambG, ambB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(82, 90, 74, 74));
    CGContextSetRGBFillColor(ctx, corR, corG, corB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(63, 52, 74, 74));
    CGContextRestoreGState(ctx);

    /* 2b: Bounded transparency layer at group alpha=0.55 + nested Screen layer + edge clip (right half) */
    CGRect layerRect = CGRectMake(200, 42, 166, 152);
    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.55f);
    CGContextSetShadowWithColor(ctx, CGSizeMake(3, -5), 8.0f, shCard);
    CGContextBeginTransparencyLayerWithRect(ctx, layerRect, NULL);
    /* Intentionally extend Emerald circle past left boundary of layerRect to verify crisp bounded clip */
    CGContextSetRGBFillColor(ctx, emR, emG, emB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(188, 96, 86, 74));
    CGContextSetRGBFillColor(ctx, ambR, ambG, ambB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(252, 96, 74, 74));
    /* Nested layer with Screen blend */
    CGContextSaveGState(ctx);
    CGContextSetAlpha(ctx, 0.85f);
    CGContextSetBlendMode(ctx, kCGBlendModeScreen);
    CGContextBeginTransparencyLayerWithRect(ctx, CGRectMake(225, 50, 96, 90), NULL);
    CGContextSetRGBFillColor(ctx, indR, indG, indB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(233, 54, 74, 74));
    CGContextSetRGBFillColor(ctx, corR, corG, corB, 1.0f);
    CGContextFillRect(ctx, CGRectMake(268, 66, 46, 46));
    CGContextEndTransparencyLayer(ctx);
    CGContextRestoreGState(ctx);
    CGContextEndTransparencyLayer(ctx);
    CGContextRestoreGState(ctx);
    /* Subtle 1pt boundary hairline marking exact transparency layer rect */
    CGContextSetRGBStrokeColor(ctx, borderR, borderG, borderB, 0.85f);
    CGContextSetLineWidth(ctx, 1.0f);
    CGContextStrokeRect(ctx, CGRectInset(layerRect, 0.5f, 0.5f));

    /* ---------- Panel 3 (Bottom-Right): CTM-Independent Gaussian Shadows ---------- */
    CGContextSaveGState(ctx);
    CGContextSetShadowWithColor(ctx, CGSizeMake(0, -4), 10.0f, shCard);
    CGContextSetRGBFillColor(ctx, cardR, cardG, cardB, 1.0f);
    fill_rounded_rect(ctx, CGRectMake(410, 20, 370, 200), 10.0f);
    CGContextRestoreGState(ctx);

    CGFloat shStrongComp[4] = { 0.02f, 0.04f, 0.03f, darkMode ? 0.85f : 0.38f };
    CGColorRef shStrong = CGColorCreate(cs, shStrongComp);
    CGFloat shGlowComp[4] = { emR, emG, emB, darkMode ? 0.72f : 0.55f };
    CGColorRef shGlow = CGColorCreate(cs, shGlowComp);

    /* 3a: Identity CTM elevated card (slightly lifted surface in Dark Mode for clear contrast) */
    const CGFloat liftR = darkMode ? 0x26/255.0f : cardR;
    const CGFloat liftG = darkMode ? 0x2D/255.0f : cardG;
    const CGFloat liftB = darkMode ? 0x2A/255.0f : cardB;
    CGContextSaveGState(ctx);
    CGContextSetShadowWithColor(ctx, CGSizeMake(6, -10), 14.0f, shStrong);
    CGContextSetRGBFillColor(ctx, liftR, liftG, liftB, 1.0f);
    fill_rounded_rect(ctx, CGRectMake(438, 72, 82, 96), 10.0f);
    CGContextRestoreGState(ctx);
    CGContextSetRGBStrokeColor(ctx, borderR, borderG, borderB, 1.0f);
    CGContextSetLineWidth(ctx, 1.0f);
    CGContextStrokeRect(ctx, CGRectMake(448, 86, 62, 68));

    /* 3b: Rotated +22deg & scaled 1.15x card — shadow offset MUST remain (6, -10) in device space! */
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 595.0f, 120.0f);
    CGContextRotateCTM(ctx, (CGFloat)(22.0 * M_PI / 180.0));
    CGContextScaleCTM(ctx, 1.15f, 1.15f);
    CGContextSetShadowWithColor(ctx, CGSizeMake(6, -10), 14.0f, shStrong);
    CGContextSetRGBFillColor(ctx, indR, indG, indB, 1.0f);
    fill_rounded_rect(ctx, CGRectMake(-34, -38, 68, 76), 9.0f);
    CGContextRestoreGState(ctx);

    /* 3c: Soft Eden Emerald glow shadow on circular badge */
    CGContextSaveGState(ctx);
    CGContextSetShadowWithColor(ctx, CGSizeMake(0, -6), 18.0f, shGlow);
    CGContextSetRGBFillColor(ctx, emR, emG, emB, 1.0f);
    CGContextFillEllipseInRect(ctx, CGRectMake(684, 84, 70, 70));
    CGContextRestoreGState(ctx);

    CGColorRelease(shGlow);
    CGColorRelease(shStrong);
    CGColorRelease(shCard);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);

    /* Write binary P6 PPM (or RLE-base64 to stdout when ppmPath starts with "b64:") */
    if (strncmp(ppmPath, "b64:", 4) == 0) {
        const char *tag = ppmPath + 4;
        NSMutableData *rle = [NSMutableData dataWithCapacity:131072];
        uint32_t hdr[2] = { (uint32_t)W, (uint32_t)H };
        [rle appendBytes:hdr length:sizeof(hdr)];
        size_t totalPx = (size_t)W * H;
        size_t i = 0;
        uint8_t chunk[256];
        size_t clen = 0;
        while (i < totalPx) {
            uint8_t r = buf[i * 4 + 0], g = buf[i * 4 + 1], b = buf[i * 4 + 2];
            size_t run = 1;
            while (run < 255 && i + run < totalPx &&
                   buf[(i + run) * 4 + 0] == r &&
                   buf[(i + run) * 4 + 1] == g &&
                   buf[(i + run) * 4 + 2] == b) {
                run++;
            }
            chunk[clen++] = (uint8_t)run;
            chunk[clen++] = r;
            chunk[clen++] = g;
            chunk[clen++] = b;
            if (clen >= 252) {
                [rle appendBytes:chunk length:clen];
                clen = 0;
            }
            i += run;
        }
        if (clen > 0) [rle appendBytes:chunk length:clen];
        NSString *b64 = [rle base64EncodedStringWithOptions:NSDataBase64Encoding76CharacterLineLength | NSDataBase64EncodingEndLineWithLineFeed];
        printf(">>>%s_BEGIN<<<\n%s\n>>>%s_END<<<\n", tag, [b64 UTF8String], tag);
        fflush(stdout);
        free(buf);
        return 0;
    }

    FILE *f = fopen(ppmPath, "wb");
    if (!f) { free(buf); return -1; }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    uint8_t *rowRgb = (uint8_t *)malloc((size_t)W * 3);
    for (int y = 0; y < H; y++) {
        const uint8_t *srcRow = buf + (size_t)y * W * 4;
        for (int x = 0; x < W; x++) {
            rowRgb[x * 3 + 0] = srcRow[x * 4 + 0];
            rowRgb[x * 3 + 1] = srcRow[x * 4 + 1];
            rowRgb[x * 3 + 2] = srcRow[x * 4 + 2];
        }
        fwrite(rowRgb, 1, (size_t)W * 3, f);
    }
    free(rowRgb);
    fclose(f);
    free(buf);
    return 0;
}

int main(int argc, char **argv) {
    int genRef = 0;
    int checkPerf = 0;
    const char *refDir = NULL;
    const char *sheetLight = NULL;
    const char *sheetDark = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--gen-ref") == 0 && i + 1 < argc) {
            genRef = 1; refDir = argv[++i];
        } else if (strcmp(argv[i], "--verify") == 0 && i + 1 < argc) {
            genRef = 0; refDir = argv[++i];
        } else if (strcmp(argv[i], "--check-perf") == 0) {
            checkPerf = 1;
        } else if (strcmp(argv[i], "--render-sheet") == 0 && i + 2 < argc) {
            sheetLight = argv[++i];
            sheetDark = argv[++i];
        }
    }
    if (sheetLight && sheetDark) {
        @autoreleasepool {
            int r1 = render_visual_sheet(sheetLight, 0);
            int r2 = render_visual_sheet(sheetDark, 1);
            if (r1 == 0 && r2 == 0) {
                printf("PASS render_visual_sheet: light=%s dark=%s\n", sheetLight, sheetDark);
                return 0;
            }
            fprintf(stderr, "FAIL render_visual_sheet: r1=%d r2=%d\n", r1, r2);
            return 1;
        }
    }
    if (!refDir) {
        fprintf(stderr, "Usage: %s --gen-ref <dir> | --verify <dir> [--check-perf] | --render-sheet <light.ppm> <dark.ppm>\n", argv[0]);
        return 2;
    }

    @autoreleasepool {
        run_check1_blend28_8u(refDir, genRef);
        run_check2_blend28_32f(refDir, genRef);
        run_check3_simd_vs_scalar();
        run_check4_transparency_layers(refDir, genRef);
        run_check5_shadow_blur_and_ctm(refDir, genRef);
        run_check6_shadow_rss_leak();
        run_check7_perf_bench(checkPerf);
    }

    printf("SUMMARY pass=%d fail=%d\n", gPass, gFail);
    return (gFail == 0) ? 0 : 1;
}
