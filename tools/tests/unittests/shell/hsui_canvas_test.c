/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan unit tests for HSUICanvas:
 *   1. Canvas validation (NULL, zero dims, under-sized bytesPerRow, scale clamping).
 *   2. Premultiplied BGRA blit vs straight RGBA blit:
 *      - Proves zero double-premultiplication (50% premul red stays 50% red, not 25%).
 *      - Proves straight RGBA premultiplies BEFORE bilinear filtering (zero dark halo).
 *      - Proves defensive clamping of invalid premul source channels (r > a -> clamped).
 *   3. Strict 4-edge + clip-rect clipping under ASan/UBSan (negative x/y, overhang on
 *      left/top/right/bottom, completely offscreen, padded bytesPerRow).
 *   4. Continuous scales (1.0, 1.5, 2.0, 3.0, 4.0) for rounded rects, strokes, circles,
 *      hairlines, Classic bevel, checkmarks, chevrons, and shortcut glyphs.
 *   5. CoreText measurement, truncation with ellipsis ("...") and drawn-width bounds.
 *   6. Bounded 128-entry LRU symbol cache: hit, LRU promotion (touching oldest keeps it),
 *      and eviction of true least-recently-used entry.
 */

#include <CoreGraphics/CoreGraphics.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "HSUICanvas.h"
#include <eden/HarmonyMetrics.h>

#define HSUIColorMake HSUIColorFromRGBA8

/* Unit-test-only stub for CUICopyTintedSystemSymbolImage (tests inject fake_symbol_provider;
 * the offscreen render matrix links real CoreUISymbols.m per Correction G). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize,
                                          double scaleFactor, double r, double g, double b,
                                          double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scaleFactor;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

static uint32_t read_bgra_px(const HSUICanvas *c, int32_t x, int32_t y) {
    const uint32_t *row = (const uint32_t *)(c->pixels + (size_t)y * c->bytesPerRow);
    return row[x];
}

static void unpack_bgra(uint32_t px, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a) {
    *a = (uint8_t)((px >> 24) & 0xffu);
    *r = (uint8_t)((px >> 16) & 0xffu);
    *g = (uint8_t)((px >> 8) & 0xffu);
    *b = (uint8_t)(px & 0xffu);
}

static void test_init_validation(void) {
    uint8_t buf[64 * 64 * 4];
    HSUICanvas c;
    assert(!HSUICanvasInit(NULL, buf, 16, 16, 64, 1.0));
    assert(!HSUICanvasInit(&c, NULL, 16, 16, 64, 1.0));
    assert(!HSUICanvasInit(&c, buf, 0, 16, 64, 1.0));
    assert(!HSUICanvasInit(&c, buf, 16, -4, 64, 1.0));
    assert(!HSUICanvasInit(&c, buf, 16, 16, 60, 1.0)); /* bpr < width*4 */
    assert(HSUICanvasInit(&c, buf, 16, 16, 64, 0.25));
    assert(c.scale == 1.0);
    assert(HSUICanvasInit(&c, buf, 16, 16, 64, 9.0));
    assert(c.scale == 4.0);
    assert(HSUICanvasInit(&c, buf, 16, 16, 64, 1.5));
    assert(fabs(c.scale - 1.5) < 1e-9);
}

static void test_premul_no_double_premultiply(void) {
    const int32_t W = 16, H = 16;
    const size_t bpr = (size_t)W * 4u + 16u; /* Non-trivial padded bytesPerRow */
    uint8_t *dst = (uint8_t *)calloc((size_t)H, bpr);
    assert(dst != NULL);

    HSUICanvas c;
    assert(HSUICanvasInit(&c, dst, W, H, bpr, 1.0));
    /* Clear to opaque white (255, 255, 255, 255). */
    HSUICanvasClear(&c, HSUIColorMake(255, 255, 255, 255));

    /* 4x4 premultiplied BGRA source: 50% alpha red -> premul (R=128, G=0, B=0, A=128).
     * Over opaque white:
     *   Correct premul src-over: R = 128 + 255*(127/255) = 255, G = 127, B = 127, A = 255.
     *   Broken double-premul bug would produce R = 64 + 127 = 191 (dark muddy red!). */
    uint8_t srcPremul[4 * 4 * 4];
    for (int i = 0; i < 16; i++) {
        srcPremul[i * 4 + 0] = 0;   /* B */
        srcPremul[i * 4 + 1] = 0;   /* G */
        srcPremul[i * 4 + 2] = 128; /* R (already premultiplied!) */
        srcPremul[i * 4 + 3] = 128; /* A */
    }
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(4.0, 4.0, 4.0, 4.0), srcPremul, 4, 4, 16, 1.0);
    uint8_t r, g, b, a;
    unpack_bgra(read_bgra_px(&c, 5, 5), &r, &g, &b, &a);
    assert(a == 255);
    assert(r >= 253); /* Proves ZERO double-premultiplication! */
    assert(g >= 126 && g <= 128);
    assert(b >= 126 && b <= 128);

    /* Now test over transparent canvas: premul pixel must stay (128, 0, 0, 128). */
    HSUICanvasClear(&c, HSUIColorMake(0, 0, 0, 0));
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(2.0, 2.0, 4.0, 4.0), srcPremul, 4, 4, 16, 1.0);
    unpack_bgra(read_bgra_px(&c, 3, 3), &r, &g, &b, &a);
    assert(r == 128 && g == 0 && b == 0 && a == 128);

    /* Test defensive clamping of corrupt premul source (R=255 > A=64 -> clamped to 64). */
    uint8_t badPremul[4] = {255, 255, 255, 64}; /* BGRA */
    HSUICanvasClear(&c, HSUIColorMake(0, 0, 0, 0));
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(1.0, 1.0, 1.0, 1.0), badPremul, 1, 1, 4, 1.0);
    unpack_bgra(read_bgra_px(&c, 1, 1), &r, &g, &b, &a);
    assert(a == 64 && r <= a && g <= a && b <= a);

    /* Test straight RGBA bilinear upscale next to transparent black pixel:
     * Left pixel opaque white (255,255,255,255), right pixel transparent black (0,0,0,0).
     * Midpoint interpolated in premul space MUST have r == g == b == a (pure white at 50% alpha),
     * NOT dark grey (which happens if you interpolate straight RGB before premul!). */
    uint8_t straight2x1[8] = {
        255, 255, 255, 255, /* opaque white */
        0,   0,   0,   0    /* transparent black */
    };
    HSUICanvasClear(&c, HSUIColorMake(0, 0, 0, 0));
    HSUICanvasBlitStraightRGBA(&c, HSUIRectMake(0.0, 0.0, 8.0, 2.0), straight2x1, 2, 1, 8, 1.0);
    for (int32_t x = 0; x < 8; x++) {
        unpack_bgra(read_bgra_px(&c, x, 0), &r, &g, &b, &a);
        assert(abs((int)r - (int)a) <= 1);
        assert(abs((int)g - (int)a) <= 1);
        assert(abs((int)b - (int)a) <= 1);
    }

    free(dst);
}

static void test_blit_edge_clipping_and_clip_rect(void) {
    /* Exact-sized allocation so ASan immediately catches any 1-byte OOB write! */
    const int32_t W = 12, H = 10;
    const size_t bpr = (size_t)W * 4u;
    uint8_t *dst = (uint8_t *)malloc((size_t)H * bpr);
    uint8_t *src = (uint8_t *)malloc(8u * 8u * 4u);
    assert(dst && src);
    for (int i = 0; i < 64; i++) {
        src[i * 4 + 0] = 40;
        src[i * 4 + 1] = 180;
        src[i * 4 + 2] = 90;
        src[i * 4 + 3] = 255;
    }

    HSUICanvas c;
    assert(HSUICanvasInit(&c, dst, W, H, bpr, 1.0));
    HSUICanvasClear(&c, HSUIColorMake(0, 0, 0, 0));

    /* Overhang all 4 corners + completely offscreen on all 4 sides. */
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(-4.0, -4.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(8.0, -4.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(-4.0, 6.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(8.0, 6.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(-20.0, 0.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(30.0, 0.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(0.0, -20.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(0.0, 30.0, 8.0, 8.0), src, 8, 8, 32, 1.0);
    /* Also scaled overhang */
    HSUICanvasBlitPremulBGRA(&c, HSUIRectMake(-3.0, -3.0, 20.0, 20.0), src, 8, 8, 32, 0.5);

    /* Clip rect: clear to 0, restrict clip to [3..6, 3..6), fill entire canvas,
     * verify pixels outside clip remain 0 and pixels inside are painted. */
    HSUICanvasClear(&c, HSUIColorMake(0, 0, 0, 0));
    HSUICanvasSetClipRectPt(&c, HSUIRectMake(3.0, 3.0, 3.0, 3.0));
    HSUICanvasFillRoundedRectPt(&c, HSUIRectMake(0.0, 0.0, 12.0, 10.0), 2.0,
                                HSUIColorMake(200, 100, 50, 255));
    assert(read_bgra_px(&c, 0, 0) == 0u);
    assert(read_bgra_px(&c, 2, 3) == 0u);
    assert(read_bgra_px(&c, 6, 3) == 0u);
    assert(read_bgra_px(&c, 4, 4) != 0u);
    HSUICanvasClearClip(&c);

    free(src);
    free(dst);
}

static void test_shapes_and_continuous_scales(void) {
    const double scales[] = {1.0, 1.5, 2.0, 3.0, 4.0};
    for (size_t i = 0; i < sizeof(scales) / sizeof(scales[0]); i++) {
        double sc = scales[i];
        int32_t wPx = (int32_t)llround(80.0 * sc);
        int32_t hPx = (int32_t)llround(40.0 * sc);
        size_t bpr = (size_t)wPx * 4u;
        uint8_t *buf = (uint8_t *)calloc((size_t)hPx, bpr);
        assert(buf != NULL);

        HSUICanvas c;
        assert(HSUICanvasInit(&c, buf, wPx, hPx, bpr, sc));
        HSUICanvasClear(&c, HSUIColorMake(240, 240, 240, 255));
        HSUICanvasFillRoundedRectPt(&c, HSUIRectMake(4.0, 4.0, 72.0, 32.0), 8.0,
                                    HSUIColorMake(31, 122, 99, 255));
        HSUICanvasStrokeRoundedRectPt(&c, HSUIRectMake(4.0, 4.0, 72.0, 32.0), 8.0, 1.0,
                                      HSUIColorMake(255, 255, 255, 200));
        HSUICanvasFillCirclePt(&c, 20.0, 20.0, 8.0, HSUIColorMake(255, 255, 255, 255));
        HSUICanvasDrawHairlineH(&c, 6.0, 36.0, 68.0, HSUIColorMake(0, 0, 0, 40));
        HSUICanvasDrawHairlineV(&c, 40.0, 6.0, 28.0, HSUIColorMake(0, 0, 0, 40));
        HSUICanvasDrawClassicBevelPt(&c, HSUIRectMake(4.0, 4.0, 72.0, 32.0), 4.0,
                                     HSUIColorMake(255, 255, 255, 160), HSUIColorMake(0, 0, 0, 90));
        HSUICanvasDrawCheckmarkPt(&c, HSUIRectMake(46.0, 12.0, 12.0, 12.0),
                                  HSUIColorMake(255, 255, 255, 255));
        HSUICanvasDrawChevronRightPt(&c, HSUIRectMake(62.0, 12.0, 10.0, 12.0),
                                     HSUIColorMake(255, 255, 255, 255));

        /* Center of circle must be opaque white. */
        uint8_t r, g, b, a;
        unpack_bgra(read_bgra_px(&c, (int32_t)llround(20.0 * sc), (int32_t)llround(20.0 * sc)), &r,
                    &g, &b, &a);
        assert(r == 255 && g == 255 && b == 255 && a == 255);
        free(buf);
    }
}

static void test_text_measurement_and_truncation(void) {
    const double sc = 2.0;
    const int32_t W = 400, H = 80;
    uint8_t *buf = (uint8_t *)calloc((size_t)H, (size_t)W * 4u);
    assert(buf != NULL);

    HSUICanvas c;
    assert(HSUICanvasInit(&c, buf, W, H, (size_t)W * 4u, sc));
    HSUICanvasClear(&c, HSUIColorMake(255, 255, 255, 255));

    const char *longStr = "Very Long Network SSID Name That Must Truncate Cleanly With An Ellipsis";
    double fullW = HSUICanvasMeasureText(longStr, 13.0, HSUIFontStyleRegular, sc);
    double prefixW = HSUICanvasMeasureTextPrefix(longStr, 9, 13.0, HSUIFontStyleRegular, sc);
    assert(fullW > 180.0);
    assert(prefixW > 20.0 && prefixW < fullW);

    bool truncated = false;
    double drawnW = 0.0;
    HSUICanvasDrawText(&c, HSUIRectMake(8.0, 8.0, 90.0, 24.0), longStr, 13.0, HSUIFontStyleRegular,
                       HSUITextAlignLeft, HSUIColorMake(20, 20, 20, 255), true, &truncated,
                       &drawnW);
    assert(truncated == true);
    assert(drawnW > 0.0 && drawnW <= 91.0);

    /* Verify non-white pixels were actually rasterized in the text box. */
    int inkPixels = 0;
    for (int32_t y = 16; y < 64; y++) {
        for (int32_t x = 16; x < 196; x++) {
            uint8_t r, g, b, a;
            unpack_bgra(read_bgra_px(&c, x, y), &r, &g, &b, &a);
            if (r < 240 || g < 240 || b < 240) {
                inkPixels++;
            }
        }
    }
    assert(inkPixels > 40);

    /* Short text must NOT truncate. */
    bool shortTrunc = true;
    HSUICanvasDrawText(&c, HSUIRectMake(8.0, 8.0, 150.0, 24.0), "Wi-Fi", 13.0,
                       HSUIFontStyleSemibold, HSUITextAlignLeft, HSUIColorMake(20, 20, 20, 255),
                       true, &shortTrunc, &drawnW);
    assert(shortTrunc == false);
    assert(drawnW > 10.0 && drawnW < 80.0);

    /* Shortcut measurement & rendering with all 4 geometric modifier glyphs. */
    const char *scStr = "\xE2\x8C\x83\xE2\x8C\xA5\xE2\x87\xA7\xE2\x8C\x98"
                        "Q"; /* ⌃⌥⇧⌘Q */
    double scW = HSUICanvasMeasureShortcut(scStr, 12.0, sc);
    assert(scW >= 44.0);
    HSUICanvasDrawShortcut(&c, HSUIRectMake(100.0, 8.0, 80.0, 24.0), scStr, 12.0,
                           HSUITextAlignRight, HSUIColorMake(60, 60, 60, 255));

    free(buf);
}

typedef struct fake_sym_state {
    int calls;
    char lastName[64];
} fake_sym_state_t;

static bool fake_symbol_provider(const char *symbolName, double pointSize, double scale,
                                 HSUIColor tint, uint8_t **outPremulRGBA, size_t *outW,
                                 size_t *outH, size_t *outBpr, void *ctx) {
    fake_sym_state_t *st = (fake_sym_state_t *)ctx;
    st->calls++;
    strncpy(st->lastName, symbolName, sizeof(st->lastName) - 1);
    st->lastName[sizeof(st->lastName) - 1] = '\0';

    size_t dim = (size_t)llround(pointSize * scale);
    if (dim < 2) {
        dim = 2;
    }
    uint8_t *buf = (uint8_t *)malloc(dim * dim * 4u);
    if (!buf) {
        return false;
    }
    uint8_t pr = (uint8_t)(((uint32_t)tint.r8 * tint.a8 + 127u) / 255u);
    uint8_t pg = (uint8_t)(((uint32_t)tint.g8 * tint.a8 + 127u) / 255u);
    uint8_t pb = (uint8_t)(((uint32_t)tint.b8 * tint.a8 + 127u) / 255u);
    for (size_t i = 0; i < dim * dim; i++) {
        buf[i * 4 + 0] = pr;
        buf[i * 4 + 1] = pg;
        buf[i * 4 + 2] = pb;
        buf[i * 4 + 3] = tint.a8;
    }
    *outPremulRGBA = buf;
    *outW = dim;
    *outH = dim;
    *outBpr = dim * 4u;
    return true;
}

static void test_symbol_lru_cache(void) {
    uint8_t *buf = (uint8_t *)calloc(64u * 64u, 4u);
    assert(buf != NULL);
    HSUICanvas c;
    assert(HSUICanvasInit(&c, buf, 64, 64, 64u * 4u, 2.0));

    fake_sym_state_t st;
    memset(&st, 0, sizeof(st));
    HSUICanvasSetSymbolProvider(fake_symbol_provider, &st);

    HSUIColor white = HSUIColorMake(255, 255, 255, 255);
    /* Fill cache to exact capacity (128 entries): sym-0 .. sym-127. */
    char name[32];
    for (int i = 0; i < 128; i++) {
        snprintf(name, sizeof(name), "sym-%d", i);
        assert(HSUICanvasDrawSymbol(&c, 16.0, 16.0, name, 12.0, white));
    }
    HSUISymbolCacheStats stats;
    HSUICanvasGetSymbolCacheStats(&stats);
    assert(stats.capacity == 128);
    assert(stats.entries == 128);
    assert(stats.misses == 128);
    assert(stats.hits == 0);
    assert(stats.evictions == 0);
    assert(st.calls == 128);

    /* Touch sym-0 so it is promoted to MRU (making sym-1 the LRU!). */
    assert(HSUICanvasDrawSymbol(&c, 16.0, 16.0, "sym-0", 12.0, white));
    HSUICanvasGetSymbolCacheStats(&stats);
    assert(stats.hits == 1);
    assert(st.calls == 128);

    /* Insert sym-128 -> MUST evict sym-1 (true LRU), NOT sym-0! */
    assert(HSUICanvasDrawSymbol(&c, 16.0, 16.0, "sym-128", 12.0, white));
    HSUICanvasGetSymbolCacheStats(&stats);
    assert(stats.entries == 128);
    assert(stats.evictions == 1);
    assert(st.calls == 129);

    /* sym-0 must STILL be a cache hit! */
    assert(HSUICanvasDrawSymbol(&c, 16.0, 16.0, "sym-0", 12.0, white));
    HSUICanvasGetSymbolCacheStats(&stats);
    assert(stats.hits == 2);
    assert(st.calls == 129);

    /* sym-1 must be a cache miss (was evicted). */
    assert(HSUICanvasDrawSymbol(&c, 16.0, 16.0, "sym-1", 12.0, white));
    HSUICanvasGetSymbolCacheStats(&stats);
    assert(stats.misses == 130);
    assert(stats.evictions == 2);
    assert(st.calls == 130);

    HSUICanvasSetSymbolProvider(NULL, NULL);
    free(buf);
}

static void test_classic_bevel_corners_and_pixel_alignment(void) {
    const double scales[3] = {1.0, 1.5, 2.0};
    const double origins[2] = {12.0, 12.5};
    const double radii[3] = {12.0, 6.0, 0.0};

    /* Distinct fill, border, top highlight (green-tinted), and bottom shadow (blue-tinted)
     * so we can verify every pixel unambiguously at 1x, 1.5x, and 2x. */
    HSUIColor canvasBg = HSUIColorMake(20, 20, 20, 255);
    HSUIColor fillCol = HSUIColorMake(128, 128, 128, 255);
    HSUIColor borderCol = HSUIColorMake(40, 40, 40, 255);
    HSUIColor topHi = HSUIColorMake(128, 255, 128, 255); /* bright green delta */
    HSUIColor botSh = HSUIColorMake(128, 128, 255, 255); /* bright blue delta */

    for (int s = 0; s < 3; s++) {
        double sc = scales[s];
        int32_t insetPx = (int32_t)ceil(1.0 * sc);

        for (int o = 0; o < 2; o++) {
            for (int rIdx = 0; rIdx < 3; rIdx++) {
                double radPt = radii[rIdx];
                HSUIRectPt rect = HSUIRectMake(origins[o], origins[o] + 1.0, 100.0, 48.0);
                int32_t W = hm_pt_to_px(140.0, sc);
                int32_t H = hm_pt_to_px(80.0, sc);
                uint8_t *buf = (uint8_t *)calloc((size_t)H, (size_t)W * 4u);
                assert(buf != NULL);

                HSUICanvas c;
                assert(HSUICanvasInit(&c, buf, W, H, (size_t)W * 4u, sc));

                /* Test both draw orders: bevel-after-stroke (HSUIControls) and
                 * bevel-before-stroke (SUIAppearancePopover / SUIClockPopover). */
                for (int order = 0; order < 2; order++) {
                    HSUICanvasClear(&c, canvasBg);
                    HSUICanvasFillRoundedRectPt(&c, rect, radPt, fillCol);
                    if (order == 0) {
                        HSUICanvasStrokeRoundedRectPt(&c, rect, radPt, 1.0, borderCol);
                        HSUICanvasDrawClassicBevelPt(&c, rect, radPt, topHi, botSh);
                    } else {
                        HSUICanvasDrawClassicBevelPt(&c, rect, radPt, topHi, botSh);
                        HSUICanvasStrokeRoundedRectPt(&c, rect, radPt, 1.0, borderCol);
                    }

                    int32_t x0 = hm_pt_to_px(rect.x, sc);
                    int32_t y0 = hm_pt_to_px(rect.y, sc);
                    int32_t x1 = hm_pt_to_px(rect.x + rect.width, sc);
                    int32_t y1 = hm_pt_to_px(rect.y + rect.height, sc);
                    int32_t xMid = (x0 + x1) / 2;

                    /* 1. Outer 1pt border rows must remain borderCol (never overwritten by bevel). */
                    {
                        uint8_t r, g, b, a;
                        unpack_bgra(read_bgra_px(&c, xMid, y0), &r, &g, &b, &a);
                        assert(g < 80 && b < 80); /* dark border, not green topHi */
                        unpack_bgra(read_bgra_px(&c, xMid, y1 - 1), &r, &g, &b, &a);
                        assert(g < 80 && b < 80); /* dark border, not blue botSh */
                    }

                    /* 2. Inner bevel rows MUST be crisp and symmetric at exact insetPx. */
                    {
                        uint8_t r, g, b, a;
                        unpack_bgra(read_bgra_px(&c, xMid, y0 + insetPx), &r, &g, &b, &a);
                        assert(g > 220 && r < 160 && b < 160);
                        unpack_bgra(read_bgra_px(&c, xMid, y1 - 1 - insetPx), &r, &g, &b, &a);
                        assert(b > 220 && r < 160 && g < 160);
                    }

                    /* 3. For rounded corners, bevel MUST follow the curved corner quadrants
                     *    (inside x in [x0, x0 + radPx)) and never bleed outside the rounded box. */
                    if (radPt > 0.0) {
                        int32_t radPx = (int32_t)floor(radPt * sc);
                        int topLeftCornerHi = 0;
                        int topRightCornerHi = 0;
                        int botLeftCornerSh = 0;
                        int botRightCornerSh = 0;

                        for (int32_t y = y0; y < y0 + radPx; y++) {
                            for (int32_t x = x0; x < x0 + radPx; x++) {
                                uint8_t r, g, b, a;
                                unpack_bgra(read_bgra_px(&c, x, y), &r, &g, &b, &a);
                                if (g > r + 20 && g > b + 20) {
                                    topLeftCornerHi++;
                                }
                            }
                            for (int32_t x = x1 - radPx; x < x1; x++) {
                                uint8_t r, g, b, a;
                                unpack_bgra(read_bgra_px(&c, x, y), &r, &g, &b, &a);
                                if (g > r + 20 && g > b + 20) {
                                    topRightCornerHi++;
                                }
                            }
                        }
                        for (int32_t y = y1 - radPx; y < y1; y++) {
                            for (int32_t x = x0; x < x0 + radPx; x++) {
                                uint8_t r, g, b, a;
                                unpack_bgra(read_bgra_px(&c, x, y), &r, &g, &b, &a);
                                if (b > r + 20 && b > g + 20) {
                                    botLeftCornerSh++;
                                }
                            }
                            for (int32_t x = x1 - radPx; x < x1; x++) {
                                uint8_t r, g, b, a;
                                unpack_bgra(read_bgra_px(&c, x, y), &r, &g, &b, &a);
                                if (b > r + 20 && b > g + 20) {
                                    botRightCornerSh++;
                                }
                            }
                        }
                        assert(topLeftCornerHi > 0);
                        assert(topRightCornerHi > 0);
                        assert(botLeftCornerSh > 0);
                        assert(botRightCornerSh > 0);
                        assert(topLeftCornerHi == topRightCornerHi);
                        assert(botLeftCornerSh == botRightCornerSh);

                        /* Outer corner pixel (x0, y0) outside the arc MUST stay canvasBg. */
                        uint8_t r, g, b, a;
                        unpack_bgra(read_bgra_px(&c, x0, y0), &r, &g, &b, &a);
                        assert(r == 20 && g == 20 && b == 20);
                        unpack_bgra(read_bgra_px(&c, x1 - 1, y1 - 1), &r, &g, &b, &a);
                        assert(r == 20 && g == 20 && b == 20);
                    }
                }
                free(buf);
            }
        }
    }
}

int main(void) {
    test_init_validation();
    test_premul_no_double_premultiply();
    test_blit_edge_clipping_and_clip_rect();
    test_shapes_and_continuous_scales();
    test_text_measurement_and_truncation();
    test_symbol_lru_cache();
    test_classic_bevel_corners_and_pixel_alignment();
    printf("PASS hsui_canvas_test: all premul/edge/scale/truncation/LRU/bevel checks ok\n");
    return 0;
}
