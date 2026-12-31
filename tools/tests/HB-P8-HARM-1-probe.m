/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-HARM-1-probe.m -- Functional + 2x Retina Visual Contact Sheet Probe for
 * Phase 8.0 P8-HARM-1 (PlutoVG/PlutoSVG + HarmonySymbols.pack + HarmonyTheme.car).
 *
 * Usage:
 *   HB-P8-HARM-1-probe --check
 *   HB-P8-HARM-1-probe --showcase light|dark [--hold <seconds>]
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreUI/CoreUI.h>
#import <CoreUI/CoreUISymbols.h>
#import <CoreUI/HarmonyTheme.h>
#import <CoreUI/lzfse.h>

#include "HB-P8-HARM-1-lzfse-fixture.h"

#ifndef HOST_MODE
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"
#import "CARenderProto.h"
#endif

#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

/* ========================================================================= */
/* Helpers                                                                   */
/* ========================================================================= */

static uint64_t image_stats(CGImageRef img,
                            size_t *out_nz_alpha,
                            size_t *out_chromatic,
                            uint8_t *out_max_a) {
    if (!img) return 0;
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    if (!dp) return 0;
    CFDataRef data = CGDataProviderCopyData(dp);
    if (!data) return 0;
    const uint8_t *b = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);

    uint64_t hash = 0xcbf29ce484222325ULL;
    size_t nz = 0, chrom = 0;
    uint8_t ma = 0;
    for (CFIndex i = 0; i + 3 < len; i += 4) {
        uint8_t r = b[i + 0], g = b[i + 1], bl = b[i + 2], a = b[i + 3];
        if (a > 8) {
            nz++;
            int mx = r > g ? (r > bl ? r : bl) : (g > bl ? g : bl);
            int mn = r < g ? (r < bl ? r : bl) : (g < bl ? g : bl);
            if (mx - mn > 16) chrom++;
        }
        if (a > ma) ma = a;
        hash ^= (uint64_t)r; hash *= 0x100000001b3ULL;
        hash ^= (uint64_t)g; hash *= 0x100000001b3ULL;
        hash ^= (uint64_t)bl; hash *= 0x100000001b3ULL;
        hash ^= (uint64_t)a; hash *= 0x100000001b3ULL;
    }
    CFRelease(data);
    if (out_nz_alpha) *out_nz_alpha = nz;
    if (out_chromatic) *out_chromatic = chrom;
    if (out_max_a) *out_max_a = ma;
    return hash;
}

static double srgb_to_lin(double c) {
    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);
}

static double rel_luma(double r, double g, double b) {
    return 0.2126 * srgb_to_lin(r) + 0.7152 * srgb_to_lin(g) + 0.0722 * srgb_to_lin(b);
}

static double contrast_ratio(double r1, double g1, double b1, double r2, double g2, double b2) {
    double l1 = rel_luma(r1, g1, b1);
    double l2 = rel_luma(r2, g2, b2);
    double hi = (l1 >= l2) ? l1 : l2;
    double lo = (l1 >= l2) ? l2 : l1;
    return (hi + 0.05) / (lo + 0.05);
}

/* ========================================================================= */
/* Functional Checks                                                         */
/* ========================================================================= */

typedef struct {
    int tid;
    CFArrayRef names;
    int fails;
} stress_ctx_t;

static void *stress_worker(void *arg) {
    stress_ctx_t *ctx = (stress_ctx_t *)arg;
    CFIndex total = CFArrayGetCount(ctx->names);
    for (int i = 0; i < 140; i++) {
        CFIndex idx = (CFIndex)((ctx->tid * 137 + i * 3) % (int)total);
        CFStringRef sym = (CFStringRef)CFArrayGetValueAtIndex(ctx->names, idx);
        double pt = (i % 3 == 0) ? 24.0 : ((i % 3 == 1) ? 32.0 : 48.0);
        double sc = 2.0;
        CGImageRef img = CUICopySystemSymbolImage(sym, pt, sc);
        if (!img) {
            ctx->fails++;
        } else {
            size_t want = (size_t)llround(pt * sc);
            if (CGImageGetWidth(img) != want || CGImageGetHeight(img) != want) {
                ctx->fails++;
            }
            CGImageRelease(img);
        }
    }
    return NULL;
}

/* Decode one reference stream; returns a bit per failed expectation. */
static int lzfse_stream_fails(const uint8_t *src, size_t src_len, size_t plain_len) {
    int bad = 0;
    size_t got = 0;
    uint8_t *want = malloc(plain_len);
    uint8_t *out = calloc(1, plain_len + 64);
    if (!want || !out) {
        free(want);
        free(out);
        return 0x100;
    }
    harm1_lzfse_plain(want, plain_len);
    if (cui_lzfse_decode(src, src_len, out, plain_len + 64, &got) != CUI_COMP_OK) bad |= 1;
    if (got != plain_len || memcmp(out, want, plain_len) != 0) bad |= 2;
    if (cui_lzfse_decode(src, src_len, out, plain_len, &got) != CUI_COMP_OK || got != plain_len) bad |= 4;
    if (cui_lzfse_decode(src, src_len, out, plain_len - 1, &got) == CUI_COMP_OK) bad |= 8;
    if (cui_lzfse_decode(src, src_len / 2, out, plain_len + 64, &got) == CUI_COMP_OK) bad |= 16;
    free(want);
    free(out);
    return bad;
}

static int run_functional_checks(void) {
    int fails = 0;

    /* 1. Pack size (< 1 MB) & Catalog count (>= 450) & Sources */
    size_t packBytes = CUIGetSymbolPackSize();
    size_t symCount  = CUIGetSymbolCount();
    CFArrayRef allNames = CUICopyAllSystemSymbolNames();
    CFIndex arrayCount = allNames ? CFArrayGetCount(allNames) : 0;

    const char *mustExist[] = {
        "eden.leaf", "wifi", "gearshape", "gearshape.fill", "folder", "folder.fill",
        "heart", "heart.fill", "star", "star.fill", "bell", "shield", "lock",
        "magnifyingglass", "terminal", "command", "option", "eject",
        "person.circle", "play.fill", "pause.fill", "trash", "doc.text",
        "exclamationmark.triangle", "checkmark.circle.fill", "xmark.circle.fill"
    };
    int missing = 0;
    for (size_t i = 0; i < sizeof(mustExist) / sizeof(mustExist[0]); i++) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, mustExist[i], kCFStringEncodingUTF8);
        if (!CUISystemSymbolExists(s)) {
            fprintf(stderr, "  MISSING required symbol: %s\n", mustExist[i]);
            missing++;
        }
        CFRelease(s);
    }
    bool strictBogus = !CUISystemSymbolExists(CFSTR("nonexistent.harmony.symbol.xyz")) &&
                       !CUISystemSymbolExists(CFSTR("")) &&
                       !CUISystemSymbolExists(NULL);
    bool aliasOk = CUISystemSymbolExists(CFSTR("gear")) &&
                   CUISystemSymbolExists(CFSTR("apple.logo"));

    if (packBytes > 0 && packBytes < 1024 * 1024 &&
        symCount >= 450 && arrayCount == (CFIndex)symCount &&
        missing == 0 && strictBogus && aliasOk) {
        printf("CHECK PACK_AND_CATALOG: PASS (pack=%zu bytes < 1MB, symbols=%zu, lucide+eden+aliases=ok)\n",
               packBytes, symCount);
    } else {
        printf("CHECK PACK_AND_CATALOG: FAIL (pack=%zu symbols=%zu missing=%d strictBogus=%d alias=%d)\n",
               packBytes, symCount, missing, (int)strictBogus, (int)aliasOk);
        fails++;
    }

    /* 2. Vector Optical Weights & @1x/@2x DPI Rasterization */
    double weights[] = { -0.60, -0.35, 0.0, 0.45 };
    uint64_t whashes[5] = {0};
    int weightOk = 1;
    for (int wi = 0; wi < 4; wi++) {
        CGImageRef img = CUICopySystemSymbolImageEx(CFSTR("star"), 24.0, 2.0, weights[wi],
                                                    CUISymbolRenderModeMonochrome, NULL, 0);
        size_t nz = 0;
        if (!img || CGImageGetWidth(img) != 48 || CGImageGetHeight(img) != 48) {
            weightOk = 0;
        } else {
            whashes[wi] = image_stats(img, &nz, NULL, NULL);
            if (nz < 40) weightOk = 0;
        }
        if (img) CGImageRelease(img);
    }
    /* .fill auto-mapping */
    CGImageRef fillImg = CUICopySystemSymbolImage(CFSTR("star.fill"), 24.0, 2.0);
    size_t fillNz = 0;
    if (!fillImg || CGImageGetWidth(fillImg) != 48) {
        weightOk = 0;
    } else {
        whashes[4] = image_stats(fillImg, &fillNz, NULL, NULL);
        if (fillNz < 100) weightOk = 0;
    }
    if (fillImg) CGImageRelease(fillImg);

    /* Ensure all 5 weights rendered distinct rasterized bitmaps */
    for (int i = 0; i < 5; i++) {
        for (int j = i + 1; j < 5; j++) {
            if (whashes[i] == whashes[j]) weightOk = 0;
        }
    }
    /* @1x vs @2x exact dimensions */
    CGImageRef img1x = CUICopySystemSymbolImage(CFSTR("eden.leaf"), 20.0, 1.0);
    CGImageRef img2x = CUICopySystemSymbolImage(CFSTR("eden.leaf"), 20.0, 2.0);
    size_t nz1 = 0, nz2 = 0;
    if (!img1x || !img2x ||
        CGImageGetWidth(img1x) != 20 || CGImageGetWidth(img2x) != 40) {
        weightOk = 0;
    } else {
        image_stats(img1x, &nz1, NULL, NULL);
        image_stats(img2x, &nz2, NULL, NULL);
        if (nz1 < 15 || nz2 < 60) weightOk = 0;
    }
    if (img1x) CGImageRelease(img1x);
    if (img2x) CGImageRelease(img2x);

    if (weightOk) {
        printf("CHECK VECTOR_WEIGHTS_AND_DPI: PASS (5 distinct weights thin..fill, 1x=20px/2x=40px)\n");
    } else {
        printf("CHECK VECTOR_WEIGHTS_AND_DPI: FAIL\n");
        fails++;
    }

    /* 3. Duotone Hierarchical & Palette Multi-Color Tinting */
    const double palColors[8] = {
        0.059, 0.463, 0.431, 1.0,  /* Primary: Eden Teal #0F766E */
        0.706, 0.325, 0.035, 1.0   /* Secondary: Eden Amber #B45309 */
    };
    CGImageRef hImg = CUICopySystemSymbolImageEx(CFSTR("bell"), 24.0, 2.0, 0.0,
                                                 CUISymbolRenderModeHierarchical, palColors, 1);
    CGImageRef pImg = CUICopySystemSymbolImageEx(CFSTR("bell"), 24.0, 2.0, 0.0,
                                                 CUISymbolRenderModePalette, palColors, 2);
    size_t hNz = 0, pNz = 0, pChrom = 0;
    uint64_t hHash = hImg ? image_stats(hImg, &hNz, NULL, NULL) : 0;
    uint64_t pHash = pImg ? image_stats(pImg, &pNz, &pChrom, NULL) : 0;
    if (hImg) CGImageRelease(hImg);
    if (pImg) CGImageRelease(pImg);

    if (hNz > 80 && pNz > 80 && pChrom > 80 && hHash != pHash) {
        printf("CHECK DUOTONE_HIERARCHICAL_PALETTE: PASS (hierNz=%zu palNz=%zu palChrom=%zu distinct=yes)\n",
               hNz, pNz, pChrom);
    } else {
        printf("CHECK DUOTONE_HIERARCHICAL_PALETTE: FAIL (hierNz=%zu palNz=%zu palChrom=%zu)\n",
               hNz, pNz, pChrom);
        fails++;
    }

    /* 4. Deterministic 3-Stage Fallback */
    CGImageRef fbUnknown = CUICopySystemSymbolImage(CFSTR("totally.unmapped.harmony.xyz"), 20.0, 2.0);
    CGImageRef fbStripped = CUICopySystemSymbolImage(CFSTR("heart.square.fill"), 20.0, 2.0);
    size_t fbNz1 = 0, fbNz2 = 0;
    if (fbUnknown) { image_stats(fbUnknown, &fbNz1, NULL, NULL); CGImageRelease(fbUnknown); }
    if (fbStripped) { image_stats(fbStripped, &fbNz2, NULL, NULL); CGImageRelease(fbStripped); }

    if (!CUISystemSymbolExists(CFSTR("totally.unmapped.harmony.xyz")) && fbNz1 > 20 && fbNz2 > 20) {
        printf("CHECK FALLBACK_DETERMINISTIC: PASS (unknownNz=%zu strippedNz=%zu)\n", fbNz1, fbNz2);
    } else {
        printf("CHECK FALLBACK_DETERMINISTIC: FAIL (unknownNz=%zu strippedNz=%zu)\n", fbNz1, fbNz2);
        fails++;
    }

    /* 5. Original EdenOS App Icons (Modern + Classic) */
    const char *appIds[] = {
        "eden-leaf", "atlas", "beacon", "pulse", "settings", "console", "disk-utility", "installer"
    };
    int appFails = 0;
    for (size_t i = 0; i < sizeof(appIds) / sizeof(appIds[0]); i++) {
        CFStringRef cid = CFStringCreateWithCString(kCFAllocatorDefault, appIds[i], kCFStringEncodingUTF8);
        CGImageRef mod = CUICopyHarmonyAppIcon(cid, CUIHarmonyThemeFamilyModern, 64.0, 2.0);
        CGImageRef cls = CUICopyHarmonyAppIcon(cid, CUIHarmonyThemeFamilyClassic, 64.0, 2.0);
        CFRelease(cid);
        size_t mNz = 0, mChrom = 0, cNz = 0, cChrom = 0;
        uint64_t mh = mod ? image_stats(mod, &mNz, &mChrom, NULL) : 0;
        uint64_t ch = cls ? image_stats(cls, &cNz, &cChrom, NULL) : 0;
        if (!mod || !cls ||
            CGImageGetWidth(mod) != 128 || CGImageGetWidth(cls) != 128 ||
            mNz < 2000 || cNz < 2000 || mChrom < 500 || cChrom < 500 || mh == ch) {
            fprintf(stderr, "  APP ICON FAIL %s: mod(nz=%zu,ch=%zu) cls(nz=%zu,ch=%zu)\n",
                    appIds[i], mNz, mChrom, cNz, cChrom);
            appFails++;
        }
        if (mod) CGImageRelease(mod);
        if (cls) CGImageRelease(cls);
    }
    if (appFails == 0) {
        printf("CHECK EDEN_APP_ICONS_MODERN_CLASSIC: PASS (8 icons x 2 styles @ 128x128 chromatic & distinct)\n");
    } else {
        printf("CHECK EDEN_APP_ICONS_MODERN_CLASSIC: FAIL (appFails=%d)\n", appFails);
        fails++;
    }

    /* 6. HarmonyTheme.car Dual-Theme Tokens, Metrics & WCAG AA Math */
    uint32_t tokCount = CUIHarmonyThemeGetTokenCount();
    uint32_t metCount = CUIHarmonyThemeGetMetricCount();
    uint32_t accCount = CUIHarmonyThemeGetAccentCount();
    bool modDefBlur = CUIHarmonyThemeDefaultBackdropBlurForId("modern");
    bool clsDefBlur = CUIHarmonyThemeDefaultBackdropBlurForId("classic");
    bool modOptBlur = CUIHarmonyThemeSupportsOptionForId("modern", "backdropBlur");
    bool clsOptBlur = CUIHarmonyThemeSupportsOptionForId("classic", "backdropBlur");
    bool modBevel = CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamilyModern);
    bool clsBevel = CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamilyClassic);

    double modWinRad = 0, clsWinRad = 0, clsBevelDepth = 0.0;
    bool metOk = CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamilyModern, "windowCornerRadius", &modWinRad) &&
                 CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamilyClassic, "windowCornerRadius", &clsWinRad) &&
                 CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamilyClassic, "bevelStrength", &clsBevelDepth);

    int wcagFails = 0;
    for (int f = 0; f < 2; f++) {
        for (int a = 0; a < 4; a++) {
            double lr, lg, lb, la, sr, sg, sb, sa, br, bg, bb, ba;
            if (!CUIHarmonyThemeCopyColor((CUIHarmonyThemeFamily)f, (CUIHarmonyAppearance)a,
                                          CUIHarmonyAccentTeal, "labelColor", &lr, &lg, &lb, &la) ||
                !CUIHarmonyThemeCopyColor((CUIHarmonyThemeFamily)f, (CUIHarmonyAppearance)a,
                                          CUIHarmonyAccentTeal, "secondaryLabelColor", &sr, &sg, &sb, &sa) ||
                !CUIHarmonyThemeCopyColor((CUIHarmonyThemeFamily)f, (CUIHarmonyAppearance)a,
                                          CUIHarmonyAccentTeal, "windowBackgroundColor", &br, &bg, &bb, &ba)) {
                wcagFails++;
                continue;
            }
            if (contrast_ratio(lr, lg, lb, br, bg, bb) < 4.5) wcagFails++;
            if (contrast_ratio(sr, sg, sb, br, bg, bb) < 4.5) wcagFails++;
        }
    }
    for (int acc = 0; acc < 6; acc++) {
        for (int a = 0; a < 4; a++) {
            double r, g, b, al;
            if (!CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)acc, (CUIHarmonyAppearance)a,
                                               true, &r, &g, &b, &al)) {
                wcagFails++;
                continue;
            }
            if (contrast_ratio(1.0, 1.0, 1.0, r, g, b) < 4.5) wcagFails++;
        }
    }
    CGColorRef cgCol = CUIHarmonyThemeCreateCGColor(CUIHarmonyThemeFamilyModern,
                                                    CUIHarmonyAppearanceLight,
                                                    CUIHarmonyAccentTeal,
                                                    "controlAccentColor");
    bool cgOk = (cgCol != NULL);
    if (cgCol) CGColorRelease(cgCol);

    if (tokCount >= 100 && metCount >= 20 && accCount == 6 &&
        modDefBlur && !clsDefBlur && modOptBlur && !clsOptBlur &&
        !modBevel && clsBevel && metOk &&
        modWinRad > clsWinRad && clsBevelDepth > 0.0 &&
        wcagFails == 0 && cgOk) {
        printf("CHECK HARMONY_THEME_WCAG_AND_METRICS: PASS (tokens=%u metrics=%u accents=%u blur=modern:true,classic:false wcag=AA)\n",
               tokCount, metCount, accCount);
    } else {
        printf("CHECK HARMONY_THEME_WCAG_AND_METRICS: FAIL (tok=%u met=%u acc=%u blur=%d/%d opt=%d/%d bevel=%d/%d wcagFails=%d cg=%d)\n",
               tokCount, metCount, accCount, (int)modDefBlur, (int)clsDefBlur,
               (int)modOptBlur, (int)clsOptBlur, (int)modBevel, (int)clsBevel, wcagFails, (int)cgOk);
        fails++;
    }

    /* 7. Bounded 256-slot & 4 MB LRU Cache Under 4-Thread Stress */
    pthread_t th[4];
    stress_ctx_t ctxs[4];
    for (int t = 0; t < 4; t++) {
        ctxs[t].tid = t;
        ctxs[t].names = allNames;
        ctxs[t].fails = 0;
        pthread_create(&th[t], NULL, stress_worker, &ctxs[t]);
    }
    int threadFails = 0;
    for (int t = 0; t < 4; t++) {
        pthread_join(th[t], NULL);
        threadFails += ctxs[t].fails;
    }
    size_t cEntries = 0, cBytes = 0, cBudget = 0;
    CUIGetSymbolCacheStats(&cEntries, &cBytes, &cBudget);

    if (threadFails == 0 && cEntries > 0 && cEntries <= 256 &&
        cBytes > 0 && cBytes <= 4u * 1024u * 1024u && cBudget == 4u * 1024u * 1024u) {
        printf("CHECK LRU_CACHE_4MB_CAP_AND_THREADS: PASS (entries=%zu/256 bytes=%zu/%zu threads=4)\n",
               cEntries, cBytes, cBudget);
    } else {
        printf("CHECK LRU_CACHE_4MB_CAP_AND_THREADS: FAIL (threadFails=%d entries=%zu bytes=%zu budget=%zu)\n",
               threadFails, cEntries, cBytes, cBudget);
        fails++;
    }

    /* 8. LZFSE + LZVN Decoder (compressed Assets.car payloads) */
    int bvx2Bad = lzfse_stream_fails(harm1_lzfse_bvx2, sizeof(harm1_lzfse_bvx2), HARM1_LZFSE_PLAIN_BVX2);
    int bvxnBad = lzfse_stream_fails(harm1_lzfse_bvxn, sizeof(harm1_lzfse_bvxn), HARM1_LZFSE_PLAIN_BVXN);
    if (bvx2Bad == 0 && bvxnBad == 0) {
        printf("CHECK LZFSE_DECODE_REFERENCE: PASS (bvx2=%u bvxn=%u bytes exact, truncated+short dst rejected)\n",
               HARM1_LZFSE_PLAIN_BVX2, HARM1_LZFSE_PLAIN_BVXN);
    } else {
        printf("CHECK LZFSE_DECODE_REFERENCE: FAIL (bvx2Bad=0x%x bvxnBad=0x%x)\n", bvx2Bad, bvxnBad);
        fails++;
    }

    if (allNames) CFRelease(allNames);
    printf("=== SUMMARY: FAILS=%d ===\n", fails);
    return (fails == 0) ? 0 : 1;
}

/* ========================================================================= */
/* 2x Visual Contact Sheet Renderer (SkyLight IOSurface)                     */
/* ========================================================================= */

#ifndef HOST_MODE

static inline uint32_t bgra_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void fill_rect(uint32_t *fb, int fbw, int fbh, int x, int y, int rw, int rh,
                      uint8_t r, uint8_t g, uint8_t b) {
    uint32_t px = bgra_pack(r, g, b, 255);
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + rw > fbw ? fbw : x + rw;
    int y1 = y + rh > fbh ? fbh : y + rh;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = fb + (size_t)yy * (size_t)fbw;
        for (int xx = x0; xx < x1; xx++) row[xx] = px;
    }
}

static void fill_rounded_rect(uint32_t *fb, int fbw, int fbh, int x, int y, int rw, int rh,
                              int rad, uint8_t r, uint8_t g, uint8_t b,
                              bool border, uint8_t br, uint8_t bg, uint8_t bb) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + rw > fbw ? fbw : x + rw;
    int y1 = y + rh > fbh ? fbh : y + rh;
    for (int yy = y0; yy < y1; yy++) {
        for (int xx = x0; xx < x1; xx++) {
            int lx = xx - x, ly = yy - y;
            int dx = 0, dy = 0;
            if (lx < rad) dx = rad - lx;
            else if (lx >= rw - rad) dx = lx - (rw - rad - 1);
            if (ly < rad) dy = rad - ly;
            else if (ly >= rh - rad) dy = ly - (rh - rad - 1);
            double d = hypot((double)dx, (double)dy);
            if (d > (double)rad + 0.5) continue;
            bool is_brd = border && (lx == 0 || ly == 0 || lx == rw - 1 || ly == rh - 1 ||
                                     (d > (double)rad - 1.2 && (dx > 0 || dy > 0)));
            fb[(size_t)yy * (size_t)fbw + (size_t)xx] =
                is_brd ? bgra_pack(br, bg, bb, 255) : bgra_pack(r, g, b, 255);
        }
    }
}

static void blit_cgimage(uint32_t *fb, int fbw, int fbh, int dx, int dy, CGImageRef img) {
    if (!img) return;
    int iw = (int)CGImageGetWidth(img);
    int ih = (int)CGImageGetHeight(img);
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    CFDataRef data = dp ? CGDataProviderCopyData(dp) : NULL;
    if (!data) return;
    const uint8_t *src = CFDataGetBytePtr(data);
    for (int y = 0; y < ih; y++) {
        int yy = dy + y;
        if (yy < 0 || yy >= fbh) continue;
        for (int x = 0; x < iw; x++) {
            int xx = dx + x;
            if (xx < 0 || xx >= fbw) continue;
            const uint8_t *p = src + ((size_t)y * (size_t)iw + (size_t)x) * 4u;
            uint8_t sa = p[3];
            if (sa == 0) continue;
            uint32_t dst = fb[(size_t)yy * (size_t)fbw + (size_t)xx];
            uint8_t db = (uint8_t)(dst & 0xFF);
            uint8_t dg = (uint8_t)((dst >> 8) & 0xFF);
            uint8_t dr = (uint8_t)((dst >> 16) & 0xFF);
            uint32_t inv = 255u - (uint32_t)sa;
            uint32_t or_ = (uint32_t)p[0] + (dr * inv + 127u) / 255u;
            uint32_t og_ = (uint32_t)p[1] + (dg * inv + 127u) / 255u;
            uint32_t ob_ = (uint32_t)p[2] + (db * inv + 127u) / 255u;
            if (or_ > 255u) or_ = 255u;
            if (og_ > 255u) og_ = 255u;
            if (ob_ > 255u) ob_ = 255u;
            fb[(size_t)yy * (size_t)fbw + (size_t)xx] = bgra_pack((uint8_t)or_, (uint8_t)og_, (uint8_t)ob_, 255);
        }
    }
    CFRelease(data);
}

static uint8_t u8c(double v) {
    if (v <= 0.0) return 0;
    if (v >= 1.0) return 255;
    return (uint8_t)llround(v * 255.0);
}

static void theme_rgb(CUIHarmonyThemeFamily fam, CUIHarmonyAppearance app,
                      CUIHarmonyAccent acc, const char *tok,
                      uint8_t *r, uint8_t *g, uint8_t *b) {
    double dr = 0.5, dg = 0.5, db = 0.5, da = 1.0;
    CUIHarmonyThemeCopyColor(fam, app, acc, tok, &dr, &dg, &db, &da);
    *r = u8c(dr); *g = u8c(dg); *b = u8c(db);
}

static IOSurfaceRef create_contact_sheet_surface(int w, int h, bool dark) {
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt); CFRelease(dict);
    if (!surf) return NULL;

    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint32_t *fb = (uint32_t *)IOSurfaceGetBaseAddress(surf);
        CUIHarmonyAppearance app = dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;

        uint8_t bgR, bgG, bgB, cardR, cardG, cardB, brdR, brdG, brdB;
        uint8_t lblR, lblG, lblB;
        theme_rgb(CUIHarmonyThemeFamilyModern, app, CUIHarmonyAccentTeal, "windowBackgroundColor", &bgR, &bgG, &bgB);
        theme_rgb(CUIHarmonyThemeFamilyModern, app, CUIHarmonyAccentTeal, "controlBackgroundColor", &cardR, &cardG, &cardB);
        theme_rgb(CUIHarmonyThemeFamilyModern, app, CUIHarmonyAccentTeal, "separatorColor", &brdR, &brdG, &brdB);
        theme_rgb(CUIHarmonyThemeFamilyModern, app, CUIHarmonyAccentTeal, "labelColor", &lblR, &lblG, &lblB);

        fill_rect(fb, w, h, 0, 0, w, h, bgR, bgG, bgB);

        /* ---- Row 1 Card: 8 EdenOS Icons in Harmony Modern (top) & Harmony Classic (bottom) ---- */
        fill_rounded_rect(fb, w, h, 24, 20, w - 48, 240, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);
        const char *appIds[8] = {
            "eden-leaf", "atlas", "beacon", "pulse", "settings", "console", "disk-utility", "installer"
        };
        for (int i = 0; i < 8; i++) {
            int cx = 56 + i * 132;
            CFStringRef cid = CFStringCreateWithCString(kCFAllocatorDefault, appIds[i], kCFStringEncodingUTF8);
            CGImageRef mod = CUICopyHarmonyAppIcon(cid, CUIHarmonyThemeFamilyModern, 48.0, 2.0);
            CGImageRef cls = CUICopyHarmonyAppIcon(cid, CUIHarmonyThemeFamilyClassic, 48.0, 2.0);
            CFRelease(cid);
            blit_cgimage(fb, w, h, cx, 36, mod);
            blit_cgimage(fb, w, h, cx, 148, cls);
            if (mod) CGImageRelease(mod);
            if (cls) CGImageRelease(cls);
        }

        /* ---- Row 2 Card: Vector Weight Ramp (Thin..Fill) + Hierarchical & Palette Duotone ---- */
        fill_rounded_rect(fb, w, h, 24, 276, w - 48, 210, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);
        double lblRgba[4] = { lblR / 255.0, lblG / 255.0, lblB / 255.0, 1.0 };
        const char *rampSyms[4] = { "star", "heart", "bell", "folder" };
        double rampWeights[4] = { -0.60, -0.35, 0.0, 0.45 };
        int rx = 48;
        for (int s = 0; s < 4; s++) {
            CFStringRef base = CFStringCreateWithCString(kCFAllocatorDefault, rampSyms[s], kCFStringEncodingUTF8);
            for (int wi = 0; wi < 4; wi++) {
                CGImageRef img = CUICopySystemSymbolImageEx(base, 20.0, 2.0, rampWeights[wi],
                                                            CUISymbolRenderModeMonochrome, lblRgba, 1);
                blit_cgimage(fb, w, h, rx, 298, img);
                if (img) CGImageRelease(img);
                rx += 50;
            }
            NSString *fillName = [NSString stringWithFormat:@"%s.fill", rampSyms[s]];
            CGImageRef fimg = CUICopySystemSymbolImageEx((__bridge CFStringRef)fillName, 20.0, 2.0, NAN,
                                                         CUISymbolRenderModeMonochrome, lblRgba, 1);
            blit_cgimage(fb, w, h, rx, 298, fimg);
            if (fimg) CGImageRelease(fimg);
            rx += 66;
            CFRelease(base);
        }

        /* Bottom sub-row of Row 2: Hierarchical & Palette Duotone + Lucide + Eden Leaf */
        const char *duoSyms[12] = {
            "shield", "bell", "folder", "heart", "gearshape", "lock",
            "wifi", "sun.max", "command", "option", "eject", "eden.leaf"
        };
        double duoPal[8] = {
            0.059, 0.463, 0.431, 1.0,  /* Eden Teal */
            0.706, 0.325, 0.035, 1.0   /* Eden Amber */
        };
        double duoPal2[8] = {
            0.263, 0.220, 0.792, 1.0,  /* Eden Indigo */
            0.761, 0.255, 0.047, 1.0   /* Eden Terracotta */
        };
        for (int i = 0; i < 12; i++) {
            CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, duoSyms[i], kCFStringEncodingUTF8);
            CGImageRef img = NULL;
            if (i < 4) {
                img = CUICopySystemSymbolImageEx(cs, 24.0, 2.0, 0.0, CUISymbolRenderModePalette, duoPal, 2);
            } else if (i < 8) {
                img = CUICopySystemSymbolImageEx(cs, 24.0, 2.0, 0.0, CUISymbolRenderModePalette, duoPal2, 2);
            } else {
                img = CUICopySystemSymbolImageEx(cs, 24.0, 2.0, 0.0, CUISymbolRenderModeMonochrome, lblRgba, 1);
            }
            blit_cgimage(fb, w, h, 52 + i * 88, 392, img);
            if (img) CGImageRelease(img);
            CFRelease(cs);
        }

        /* ---- Row 3 Card: 6 Eden Accents + Semantic Status Tokens from HarmonyTheme.car ---- */
        fill_rounded_rect(fb, w, h, 24, 502, w - 48, 156, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);
        const char *accSyms[6] = {
            "eden.leaf", "leaf", "sun.max.fill", "flame.fill", "sparkles", "gearshape.fill"
        };
        for (int acc = 0; acc < 6; acc++) {
            double r, g, b, a;
            CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)acc, app, true, &r, &g, &b, &a);
            int bx = 48 + acc * 178;
            fill_rounded_rect(fb, w, h, bx, 524, 158, 56, 12, u8c(r), u8c(g), u8c(b), false, 0, 0, 0);
            CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, accSyms[acc], kCFStringEncodingUTF8);
            CGImageRef img = CUICopySystemSymbolImage(cs, 18.0, 2.0);
            CFRelease(cs);
            blit_cgimage(fb, w, h, bx + 61, 534, img);
            if (img) CGImageRelease(img);
        }

        /* Semantic status swatches (Green, Orange, Red, Blue) + Classic Bevel Preview */
        const char *statusToks[4] = {
            "systemGreenColor", "systemOrangeColor", "systemRedColor", "systemBlueColor"
        };
        const char *statusSyms[4] = {
            "checkmark.circle.fill", "exclamationmark.triangle.fill", "xmark.circle.fill", "info.circle.fill"
        };
        for (int i = 0; i < 4; i++) {
            uint8_t sr, sg, sb;
            theme_rgb(CUIHarmonyThemeFamilyModern, app, CUIHarmonyAccentTeal, statusToks[i], &sr, &sg, &sb);
            int bx = 48 + i * 178;
            fill_rounded_rect(fb, w, h, bx, 596, 158, 44, 10, sr, sg, sb, false, 0, 0, 0);
            CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, statusSyms[i], kCFStringEncodingUTF8);
            CGImageRef img = CUICopySystemSymbolImage(cs, 16.0, 2.0);
            CFRelease(cs);
            blit_cgimage(fb, w, h, bx + 63, 602, img);
            if (img) CGImageRelease(img);
        }

        /* Classic bevel button preview swatch on bottom right */
        uint8_t cBgR, cBgG, cBgB, cHiR, cHiG, cHiB, cShR, cShG, cShB;
        theme_rgb(CUIHarmonyThemeFamilyClassic, app, CUIHarmonyAccentTeal, "controlBackgroundColor", &cBgR, &cBgG, &cBgB);
        theme_rgb(CUIHarmonyThemeFamilyClassic, app, CUIHarmonyAccentTeal, "classicBevelHighlightColor", &cHiR, &cHiG, &cHiB);
        theme_rgb(CUIHarmonyThemeFamilyClassic, app, CUIHarmonyAccentTeal, "classicBevelShadowColor", &cShR, &cShG, &cShB);
        fill_rounded_rect(fb, w, h, 760, 596, 336, 44, 6, cBgR, cBgG, cBgB, true, cShR, cShG, cShB);
        fill_rect(fb, w, h, 762, 597, 332, 2, cHiR, cHiG, cHiB);
        /* 3-segment Classic beveled toolbar preview with crisp symbols */
        fill_rect(fb, w, h, 872, 600, 1, 36, cShR, cShG, cShB);
        fill_rect(fb, w, h, 873, 600, 1, 36, cHiR, cHiG, cHiB);
        fill_rect(fb, w, h, 984, 600, 1, 36, cShR, cShG, cShB);
        fill_rect(fb, w, h, 985, 600, 1, 36, cHiR, cHiG, cHiB);
        const char *bevelSyms[3] = { "terminal", "folder.fill", "gearshape.fill" };
        for (int i = 0; i < 3; i++) {
            CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, bevelSyms[i], kCFStringEncodingUTF8);
            CGImageRef img = CUICopySystemSymbolImageEx(cs, 15.0, 2.0, 0.0,
                                                        CUISymbolRenderModeMonochrome, lblRgba, 1);
            CFRelease(cs);
            blit_cgimage(fb, w, h, 801 + i * 112, 603, img);
            if (img) CGImageRelease(img);
        }

        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static int run_showcase(bool dark, int hold_s) {
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    CGSConnectionID cid = SLSMainConnectionID();
    if (!cid) {
        fprintf(stderr, "HARM1_SHOWCASE FAIL: no SkyLight connection\n");
        return 1;
    }

    int x = 60, y = 60, W = 1160, H = 680;
    CGRect frame = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)W, (CGFloat)H);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&frame, &rgn) != 0 || !rgn) {
        fprintf(stderr, "HARM1_SHOWCASE FAIL: SLSNewRegionWithRect failed\n");
        SLSReleaseConnection(cid);
        return 1;
    }

    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        fprintf(stderr, "HARM1_SHOWCASE FAIL: SLSNewWindow failed\n");
        SLSReleaseRegion(rgn);
        SLSReleaseConnection(cid);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = create_contact_sheet_surface(W, H, dark);
    if (!surf) {
        fprintf(stderr, "HARM1_SHOWCASE FAIL: IOSurface creation failed\n");
        SLSReleaseWindow(cid, wid);
        SLSReleaseConnection(cid);
        return 1;
    }

    SLSSetWindowSurface(cid, wid, surf);
    const char *title = dark ? "EdenOS Harmony Design System - Dark (2x)"
                             : "EdenOS Harmony Design System - Light (2x)";
    CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
    if (cfTitle) {
        SLSSetWindowTitle(cid, wid, cfTitle);
        CFRelease(cfTitle);
    }
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    printf("HARM1_SHOWCASE_READY mode=%s wid=%u pid=%d\n",
           dark ? "dark" : "light", (unsigned)wid, (int)getpid());
    fflush(stdout);

    for (int i = 0; i < hold_s * 10 && !g_stop; i++) {
        usleep(100000);
    }

    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    SLSReleaseConnection(cid);
    return 0;
}

#endif /* !HOST_MODE */

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2 || strcmp(argv[1], "--check") == 0) {
            return run_functional_checks();
        }
#ifndef HOST_MODE
        if (strcmp(argv[1], "--showcase") == 0) {
            bool dark = (argc >= 3 && strcmp(argv[2], "dark") == 0);
            int hold_s = 30;
            for (int i = 3; i + 1 < argc; i++) {
                if (strcmp(argv[i], "--hold") == 0) hold_s = atoi(argv[i + 1]);
            }
            return run_showcase(dark, hold_s);
        }
#endif
        fprintf(stderr, "usage: %s --check | --showcase light|dark [--hold N]\n", argv[0]);
        return 2;
    }
}
