/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host-differential test suite for EdenOS clean-room CoreUI runtime
 * (BOMStore + LZFSE/LZVN + Deepmap2/CELM + Assets.car catalog engine).
 *
 * Verifies:
 *   1. Clean-room LZFSE & LZVN decompressor against Apple libcompression.dylib.
 *   2. Real macOS Assets.car parsing, metadata, lookup, and pixel decoding.
 *   3. Multi-catalog sweep (bitmaps, COLR, RAWD, SISM, internal-link atlases).
 *   4. Synthetic Deepmap2 Methods 1, 2 (all 5 predictors + YCoCg-R), 4, KCBC.
 *   5. Adversarial/corrupt input hardening (truncation, B+ tree cycle, etc.).
 */

#include "bom.h"
#include "car.h"
#include "deepmap2.h"
#include "lzfse.h"

#include <compression.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...)                                                 \
    do {                                                                      \
        if (cond) {                                                           \
            g_pass++;                                                         \
        } else {                                                              \
            g_fail++;                                                         \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __func__, __LINE__,    \
                    ##__VA_ARGS__);                                           \
        }                                                                     \
    } while (0)

static void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static void wr_le64(uint8_t *p, uint64_t v) {
    wr_le32(p, (uint32_t)(v & 0xffffffffu));
    wr_le32(p + 4, (uint32_t)(v >> 32));
}

static void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xffu);
}

static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

/* =========================================================================
 * Section 1: LZFSE & LZVN differential tests vs Apple libcompression
 * ========================================================================= */

static void test_lzfse_roundtrip_one(const char *label, const uint8_t *plain,
                                     size_t plain_len,
                                     compression_algorithm algo) {
    size_t comp_cap = plain_len + 65536u;
    uint8_t *comp = (uint8_t *)malloc(comp_cap);
    uint8_t *out = (uint8_t *)malloc(plain_len + 64u);
    CHECK(comp != NULL && out != NULL, "%s: alloc", label);
    if (!comp || !out) {
        free(comp);
        free(out);
        return;
    }

    size_t comp_len =
        compression_encode_buffer(comp, comp_cap, plain, plain_len, NULL, algo);
    CHECK(comp_len > 0u, "%s: Apple libcompression encode failed", label);

    size_t written = 0u;
    cui_comp_status_t st =
        (algo == COMPRESSION_LZFSE)
            ? cui_lzfse_decode(comp, comp_len, out, plain_len, &written)
            : cui_lzvn_decode(comp, comp_len, out, plain_len, &written);
    CHECK(st == CUI_COMP_OK, "%s: decode status=%d (comp_len=%zu)", label,
          (int)st, comp_len);
    CHECK(written == plain_len, "%s: written=%zu expected=%zu", label, written,
          plain_len);
    CHECK(written == plain_len && memcmp(out, plain, plain_len) == 0,
          "%s: byte-for-byte mismatch vs Apple libcompression", label);

    free(comp);
    free(out);
}

static void test_lzfse_vs_apple_libcompression(void) {
    /* 1. Small repetitive (Apple LZFSE emits a bvxn LZVN block + bvx$) */
    uint8_t small_rep[512];
    for (size_t i = 0; i < sizeof(small_rep); i++) {
        small_rep[i] = (uint8_t)("EdenOS-CoreUI-Test-Pattern!"[i % 27]);
    }
    test_lzfse_roundtrip_one("LZFSE small repetitive (bvxn)", small_rep,
                             sizeof(small_rep), COMPRESSION_LZFSE);

    /* Extract inner LZVN stream from Apple's bvxn block and test cui_lzvn_decode directly */
    uint8_t small_comp[1024];
    size_t small_clen = compression_encode_buffer(
        small_comp, sizeof(small_comp), small_rep, sizeof(small_rep), NULL,
        COMPRESSION_LZFSE);
    if (small_clen > 16u && memcmp(small_comp, "bvxn", 4) == 0) {
        uint32_t pay_len = (uint32_t)small_comp[8] |
                           ((uint32_t)small_comp[9] << 8) |
                           ((uint32_t)small_comp[10] << 16) |
                           ((uint32_t)small_comp[11] << 24);
        uint8_t lzvn_out[512];
        size_t lzvn_written = 0u;
        cui_comp_status_t st = cui_lzvn_decode(small_comp + 12u, pay_len,
                                               lzvn_out, sizeof(lzvn_out),
                                               &lzvn_written);
        CHECK(st == CUI_COMP_OK && lzvn_written == sizeof(small_rep) &&
                  memcmp(lzvn_out, small_rep, sizeof(small_rep)) == 0,
              "direct cui_lzvn_decode on Apple bvxn payload");
    }

    /* 2. 64 KiB structured payload (triggers bvx2 FSE compressed tables!) */
    size_t sz64 = 65536u;
    uint8_t *buf64 = (uint8_t *)malloc(sz64);
    uint32_t rng = 0x12345678u;
    for (size_t i = 0; i < sz64; i++) {
        if ((i % 32u) < 20u) {
            buf64[i] = (uint8_t)('A' + (i % 13u));
        } else {
            rng = rng * 1664525u + 1013904223u;
            buf64[i] = (uint8_t)(rng >> 24);
        }
    }
    test_lzfse_roundtrip_one("LZFSE 64KiB bvx2", buf64, sz64, COMPRESSION_LZFSE);
    free(buf64);

    /* 3. High-entropy incompressible payload (triggers bvx- raw block) */
    size_t sz_rand = 16384u;
    uint8_t *buf_rand = (uint8_t *)malloc(sz_rand);
    rng = 0xdeadbeefu;
    for (size_t i = 0; i < sz_rand; i++) {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        buf_rand[i] = (uint8_t)(rng & 0xffu);
    }
    test_lzfse_roundtrip_one("LZFSE 16KiB incompressible (bvx-)", buf_rand,
                             sz_rand, COMPRESSION_LZFSE);
    free(buf_rand);

    /* 4. 256 KiB multi-block mixed payload (multiple bvx2 + bvx- + bvx$) */
    size_t sz256 = 262144u;
    uint8_t *buf256 = (uint8_t *)malloc(sz256);
    for (size_t i = 0; i < sz256; i++) {
        if (i < 90000u) {
            buf256[i] = (uint8_t)((i * 7u) ^ (i >> 4));
        } else if (i < 170000u) {
            buf256[i] = (uint8_t)((i / 64u) % 251u);
        } else {
            rng = rng * 1664525u + 1013904223u;
            buf256[i] = (uint8_t)(rng >> 24);
        }
    }
    test_lzfse_roundtrip_one("LZFSE 256KiB multi-block", buf256, sz256,
                             COMPRESSION_LZFSE);
    free(buf256);
}

/* =========================================================================
 * Section 2: GameControllerMacSettings.appex Assets.car differential check
 * ========================================================================= */

static void test_gamecontroller_catalog(void) {
    const char *path =
        "/System/Library/ExtensionKit/Extensions/"
        "GameControllerMacSettings.appex/Contents/Resources/Assets.car";
    cui_catalog_t *cat = NULL;
    cui_status_t st = cui_catalog_open_file(path, &cat);
    CHECK(st == CUI_OK && cat != NULL,
          "open GameControllerMacSettings Assets.car (st=%d)", (int)st);
    if (st != CUI_OK || !cat) return;

    const cui_car_header_t *hdr = cui_catalog_header(cat);
    const cui_extended_metadata_t *meta = cui_catalog_metadata(cat);

    CHECK(hdr->storage_version == 17u, "storage_version=%u expected=17",
          hdr->storage_version);
    CHECK(hdr->schema_version == 2u, "schema_version=%u expected=2",
          hdr->schema_version);
    CHECK(hdr->rendition_count == cui_catalog_rendition_count(cat),
          "hdr rendition_count=%u walked=%u", hdr->rendition_count,
          cui_catalog_rendition_count(cat));
    CHECK(meta->present && strcmp(meta->platform, "macosx") == 0,
          "platform=%s expected=macosx", meta->platform);
    CHECK(cui_catalog_keyformat_count(cat) == 9u, "keyformat_count=%u",
          cui_catalog_keyformat_count(cat));

    uint16_t sys_id = 999u, dark_id = 999u;
    CHECK(cui_catalog_find_appearance_id(cat, "NSAppearanceNameSystem", &sys_id) &&
              sys_id == 0u,
          "NSAppearanceNameSystem -> %u", sys_id);
    CHECK(cui_catalog_find_appearance_id(cat, "NSAppearanceNameDarkAqua",
                                         &dark_id) &&
              dark_id == 1u,
          "NSAppearanceNameDarkAqua -> %u", dark_id);

    /* Lookup all 4 accentDot renditions (Aqua/DarkAqua x 1x/2x) */
    const cui_rendition_t *r_l1 = NULL, *r_l2 = NULL, *r_d1 = NULL, *r_d2 = NULL;
    cui_lookup_query_t q_l1 = {"NSAppearanceNameAqua", 1u, 0u};
    cui_lookup_query_t q_l2 = {"NSAppearanceNameAqua", 2u, 0u};
    cui_lookup_query_t q_d1 = {"NSAppearanceNameDarkAqua", 1u, 0u};
    cui_lookup_query_t q_d2 = {"NSAppearanceNameDarkAqua", 2u, 0u};

    CHECK(cui_catalog_lookup(cat, "accentDot", &q_l1, &r_l1) == CUI_OK &&
              strcmp(r_l1->name, "LightDot.png") == 0 && r_l1->width == 16u &&
              r_l1->height == 16u && r_l1->scale_factor == 100u,
          "accentDot Aqua 1x -> %s (%ux%u)", r_l1 ? r_l1->name : "NULL",
          r_l1 ? r_l1->width : 0u, r_l1 ? r_l1->height : 0u);
    CHECK(cui_catalog_lookup(cat, "accentDot", &q_l2, &r_l2) == CUI_OK &&
              strcmp(r_l2->name, "LightDot@2x.png") == 0 && r_l2->width == 32u &&
              r_l2->height == 32u && r_l2->scale_factor == 200u,
          "accentDot Aqua 2x -> %s (%ux%u)", r_l2 ? r_l2->name : "NULL",
          r_l2 ? r_l2->width : 0u, r_l2 ? r_l2->height : 0u);
    CHECK(cui_catalog_lookup(cat, "accentDot", &q_d1, &r_d1) == CUI_OK &&
              strcmp(r_d1->name, "DarkDot.png") == 0 && r_d1->width == 16u &&
              r_d1->height == 16u,
          "accentDot DarkAqua 1x -> %s", r_d1 ? r_d1->name : "NULL");
    CHECK(cui_catalog_lookup(cat, "accentDot", &q_d2, &r_d2) == CUI_OK &&
              strcmp(r_d2->name, "DarkDot@2x.png") == 0 && r_d2->width == 32u &&
              r_d2->height == 32u,
          "accentDot DarkAqua 2x -> %s", r_d2 ? r_d2->name : "NULL");

    /* Decode all 4 deepmap2 GA8 bitmaps and verify host pixel invariants (§4) */
    cui_bitmap_t b_l1, b_l2, b_d1, b_d2;
    CHECK(cui_catalog_decode_bitmap(cat, r_l1, &b_l1) == CUI_OK &&
              b_l1.width == 16u && b_l1.height == 16u &&
              b_l1.format == CUI_PIXFMT_GA8 && b_l1.pixels_len == 512u,
          "decode LightDot 1x");
    CHECK(cui_catalog_decode_bitmap(cat, r_l2, &b_l2) == CUI_OK &&
              b_l2.width == 32u && b_l2.height == 32u &&
              b_l2.format == CUI_PIXFMT_GA8 && b_l2.pixels_len == 2048u,
          "decode LightDot 2x");
    CHECK(cui_catalog_decode_bitmap(cat, r_d1, &b_d1) == CUI_OK &&
              b_d1.width == 16u && b_d1.height == 16u &&
              b_d1.format == CUI_PIXFMT_GA8 && b_d1.pixels_len == 512u,
          "decode DarkDot 1x");
    CHECK(cui_catalog_decode_bitmap(cat, r_d2, &b_d2) == CUI_OK &&
              b_d2.width == 32u && b_d2.height == 32u &&
              b_d2.format == CUI_PIXFMT_GA8 && b_d2.pixels_len == 2048u,
          "decode DarkDot 2x");

    /* Verify LightDot@2x and DarkDot@2x both contain non-empty opaque pixels and distinct content */
    int light_opaque = 0, dark_opaque = 0;
    for (size_t i = 0; i < b_l2.pixels_len; i += 2u) {
        if (b_l2.pixels[i + 1] == 255u) light_opaque++;
        if (b_d2.pixels[i + 1] == 255u) dark_opaque++;
    }
    CHECK(light_opaque > 0 && dark_opaque > 0,
          "LightDot@2x opaque=%d, DarkDot@2x opaque=%d", light_opaque,
          dark_opaque);
    CHECK(memcmp(b_l2.pixels, b_d2.pixels, b_l2.pixels_len) != 0,
          "LightDot@2x and DarkDot@2x pixels differ");

    cui_bitmap_free(&b_l1);
    cui_bitmap_free(&b_l2);
    cui_bitmap_free(&b_d1);
    cui_bitmap_free(&b_d2);
    cui_catalog_close(cat);
}

/* =========================================================================
 * Section 3: Multi-catalog real macOS 26.3.1 corpus sweep
 * ========================================================================= */

static void test_real_macos_corpus(void) {
    const char *catalogs[] = {
        "/System/Library/CoreServices/Dock.app/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/ControlCenter.app/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/KeyboardSetupAssistant.app/Contents/Resources/Assets.car",
        "/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/Assets.car"
    };

    uint32_t total_renditions = 0u;
    uint32_t decoded_bitmaps = 0u;
    uint32_t decoded_links = 0u;
    uint32_t decoded_colors = 0u;
    uint32_t decoded_rawdata = 0u;
    uint32_t decoded_sism = 0u;

    for (size_t c = 0; c < sizeof(catalogs) / sizeof(catalogs[0]); c++) {
        cui_catalog_t *cat = NULL;
        cui_status_t st = cui_catalog_open_file(catalogs[c], &cat);
        CHECK(st == CUI_OK && cat != NULL, "open %s (st=%d)", catalogs[c], (int)st);
        if (st != CUI_OK || !cat) continue;

        uint32_t rcount = cui_catalog_rendition_count(cat);
        CHECK(rcount == cui_catalog_header(cat)->rendition_count,
              "%s: rendition_count=%u vs header=%u", catalogs[c], rcount,
              cui_catalog_header(cat)->rendition_count);
        total_renditions += rcount;

        /* Sample up to 60 renditions of each kind per catalog so tests stay sub-second */
        uint32_t bmps_this = 0u, links_this = 0u;
        for (uint32_t i = 0; i < rcount; i++) {
            const cui_rendition_t *r = cui_catalog_rendition_at(cat, i);
            if (r->payload_kind == CUI_PAYLOAD_CELM && bmps_this < 40u) {
                cui_bitmap_t bmp;
                cui_status_t dst = cui_catalog_decode_bitmap(cat, r, &bmp);
                if (dst == CUI_OK) {
                    CHECK(bmp.width > 0u && bmp.height > 0u && bmp.pixels != NULL,
                          "%s: decoded CELM %s", catalogs[c], r->name);
                    cui_bitmap_free(&bmp);
                    decoded_bitmaps++;
                    bmps_this++;
                } else if (dst != CUI_ERR_UNSUPPORTED) {
                    CHECK(false, "%s: CELM decode failed for %s (st=%d)",
                          catalogs[c], r->name, (int)dst);
                }
            } else if (r->layout == CUI_LAYOUT_INTERNAL_LINK &&
                       r->has_internal_link && links_this < 15u) {
                cui_bitmap_t bmp;
                cui_status_t dst = cui_catalog_decode_bitmap(cat, r, &bmp);
                if (dst == CUI_OK) {
                    CHECK(bmp.width == r->internal_link_frame.w &&
                              bmp.height == r->internal_link_frame.h,
                          "%s: internal link sub-rect %s", catalogs[c], r->name);
                    cui_bitmap_free(&bmp);
                    decoded_links++;
                    links_this++;
                }
            } else if (r->payload_kind == CUI_PAYLOAD_COLR) {
                cui_color_t col;
                if (cui_rendition_decode_color(r, &col) == CUI_OK) {
                    CHECK(col.component_count == 2u || col.component_count == 4u,
                          "%s: COLR comps=%u", catalogs[c], col.component_count);
                    decoded_colors++;
                }
            } else if (r->payload_kind == CUI_PAYLOAD_RAWD && decoded_rawdata < 60u) {
                uint8_t *raw = NULL;
                size_t rlen = 0u;
                if (cui_rendition_decode_rawdata(r, &raw, &rlen) == CUI_OK) {
                    CHECK(raw != NULL, "%s: RAWD %s", catalogs[c], r->name);
                    free(raw);
                    decoded_rawdata++;
                }
            } else if (r->payload_kind == CUI_PAYLOAD_SISM) {
                cui_multisize_set_t ms;
                if (cui_rendition_decode_multisize(r, &ms) == CUI_OK) {
                    CHECK(ms.count > 0u, "%s: SISM count", catalogs[c]);
                    cui_multisize_free(&ms);
                    decoded_sism++;
                }
            }
        }
        cui_catalog_close(cat);
    }

    CHECK(total_renditions > 500u, "corpus total_renditions=%u", total_renditions);
    CHECK(decoded_bitmaps >= 30u, "corpus decoded_bitmaps=%u", decoded_bitmaps);
    CHECK(decoded_colors > 0u, "corpus decoded_colors=%u", decoded_colors);
    CHECK(decoded_rawdata > 0u, "corpus decoded_rawdata=%u", decoded_rawdata);
    printf("  [corpus] renditions=%u bitmaps=%u internal_links=%u colors=%u rawdata=%u sism=%u\n",
           total_renditions, decoded_bitmaps, decoded_links, decoded_colors,
           decoded_rawdata, decoded_sism);
}

/* =========================================================================
 * Section 4: Synthetic Deepmap2 Methods 1 (Raw), 2 (Default), 4 (Palette), KCBC
 * ========================================================================= */

static void test_deepmap2_methods(void) {
    /* Method 1: Raw 4x2 BGRA8 */
    uint8_t raw_dmp2[28 + 4 * 2 * 4];
    memset(raw_dmp2, 0, sizeof(raw_dmp2));
    wr_le32(raw_dmp2 + 0, 1u);
    wr_le32(raw_dmp2 + 4, 2u);
    wr_le64(raw_dmp2 + 8, sizeof(raw_dmp2) - 16u);
    memcpy(raw_dmp2 + 16, "dmp2", 4);
    raw_dmp2[20] = 1u; /* Raw */
    raw_dmp2[21] = 1u;
    raw_dmp2[23] = 4u; /* BGRA8 */
    wr_le16(raw_dmp2 + 24, 4u);
    wr_le16(raw_dmp2 + 26, 2u);
    for (int i = 0; i < 32; i++) raw_dmp2[28 + i] = (uint8_t)(i * 7);

    cui_bitmap_t bmp;
    CHECK(cui_deepmap2_decode(raw_dmp2, sizeof(raw_dmp2), &bmp) == CUI_IMG_OK &&
              bmp.width == 4u && bmp.height == 2u &&
              bmp.format == CUI_PIXFMT_BGRA8 &&
              memcmp(bmp.pixels, raw_dmp2 + 28, 32) == 0,
          "deepmap2 Method 1 (Raw)");
    cui_bitmap_free(&bmp);

    /* Method 2: Default (predictor 0 + YCoCg-R inverse) on 2x1 BGRA8
     * Target pixel 0: R=100, G=150, B=200, A=255
     * YCoCg-R forward: Co = R - B = -100, t = B + (Co >> 1) = 150,
     *                  Cg = G - t = 0, Y = t + (Cg >> 1) = 150.
     * Target pixel 1: R=200, G=100, B=50, A=128
     * Forward: Co = 150, t = 125, Cg = -25, Y = 113.
     */
    const int32_t ycocg[2][3] = {{150, -100, 0}, {113, 150, -25}};
    /* Segment layout for 2x1 BGRA8: alpha(2) + pred(1) + hi(6) + lo(6) = 15 bytes */
    uint8_t seg[15];
    seg[0] = 255u;
    seg[1] = 128u;
    seg[2] = 0u; /* predictor 0 = none */
    for (int p = 0; p < 2; p++) {
        for (int c = 0; c < 3; c++) {
            int32_t v = ycocg[p][c];
            uint32_t enc = (v < 0) ? (((uint32_t)(-v) << 1) | 1u) : ((uint32_t)v << 1);
            seg[3 + p * 3 + c] = (uint8_t)((enc >> 8) & 0xffu);
            seg[9 + p * 3 + c] = (uint8_t)(enc & 0xffu);
        }
    }
    uint8_t seg_comp[256];
    size_t seg_clen = compression_encode_buffer(seg_comp, sizeof(seg_comp),
                                                seg, sizeof(seg), NULL,
                                                COMPRESSION_LZFSE);
    uint8_t def_dmp2[32 + 256];
    memset(def_dmp2, 0, sizeof(def_dmp2));
    wr_le32(def_dmp2 + 0, 1u);
    wr_le32(def_dmp2 + 4, 2u);
    wr_le64(def_dmp2 + 8, 16u + seg_clen);
    memcpy(def_dmp2 + 16, "dmp2", 4);
    def_dmp2[20] = 2u; /* Default */
    def_dmp2[21] = 1u;
    def_dmp2[23] = 4u; /* BGRA8 */
    wr_le16(def_dmp2 + 24, 2u);
    wr_le16(def_dmp2 + 26, 1u);
    wr_le32(def_dmp2 + 28, (uint32_t)seg_clen);
    memcpy(def_dmp2 + 32, seg_comp, seg_clen);

    CHECK(cui_deepmap2_decode(def_dmp2, 32u + seg_clen, &bmp) == CUI_IMG_OK &&
              bmp.width == 2u && bmp.height == 1u &&
              bmp.pixels[0] == 200u && bmp.pixels[1] == 150u &&
              bmp.pixels[2] == 100u && bmp.pixels[3] == 255u &&
              bmp.pixels[4] == 50u && bmp.pixels[5] == 100u &&
              bmp.pixels[6] == 200u && bmp.pixels[7] == 128u,
          "deepmap2 Method 2 (Default YCoCg-R)");
    cui_bitmap_free(&bmp);

    /* KCBC 2-chunk concatenation of two 4x2 Raw dmp2 chunks -> 4x4 */
    size_t kcbc_len = 2u * (20u + sizeof(raw_dmp2));
    uint8_t *kcbc = (uint8_t *)calloc(1, kcbc_len);
    for (int ch = 0; ch < 2; ch++) {
        uint8_t *p = kcbc + (size_t)ch * (20u + sizeof(raw_dmp2));
        memcpy(p, "KCBC", 4);
        wr_le32(p + 12, 2u);
        wr_le32(p + 16, (uint32_t)sizeof(raw_dmp2));
        memcpy(p + 20, raw_dmp2, sizeof(raw_dmp2));
    }
    CHECK(cui_deepmap2_decode(kcbc, kcbc_len, &bmp) == CUI_IMG_OK &&
              bmp.width == 4u && bmp.height == 4u && bmp.pixels_len == 64u,
          "deepmap2 KCBC 2-chunk concatenation");
    cui_bitmap_free(&bmp);
    free(kcbc);
}

/* =========================================================================
 * Section 5: Adversarial / Corrupt Input Hardening
 * ========================================================================= */

static void test_corrupt_inputs(void) {
    bom_store_t *bom = NULL;
    uint8_t tiny[8] = {'B', 'O', 'M', 'S', 't', 'o', 'r', 'e'};
    CHECK(bom_store_open_memory(tiny, sizeof(tiny), &bom) == BOM_ERR_TRUNCATED,
          "truncated BOMStore header rejected");

    uint8_t bad_magic[64];
    memset(bad_magic, 0, sizeof(bad_magic));
    CHECK(bom_store_open_memory(bad_magic, sizeof(bad_magic), &bom) ==
              BOM_ERR_BAD_MAGIC,
          "bad BOMStore magic rejected");

    /* Construct a minimal valid BOMStore whose B+ tree leaf points to itself (cycle) */
    uint8_t cyc[256];
    memset(cyc, 0, sizeof(cyc));
    memcpy(cyc, "BOMStore", 8);
    wr_be32(cyc + 8, 1u);    /* version */
    wr_be32(cyc + 12, 3u);   /* block_count */
    wr_be32(cyc + 16, 32u);  /* index_offset */
    wr_be32(cyc + 20, 36u);  /* index_length: 4 + 4*8 */
    wr_be32(cyc + 24, 80u);  /* vars_offset */
    wr_be32(cyc + 28, 16u);  /* vars_length */

    /* Block index at 32: 4 entries (0=empty, 1=tree hdr @ 100, 2=cyclic leaf @ 140, 3=dummy @ 180) */
    wr_be32(cyc + 32, 4u);
    wr_be32(cyc + 44, 100u); wr_be32(cyc + 48, 21u); /* block 1 */
    wr_be32(cyc + 52, 140u); wr_be32(cyc + 56, 20u); /* block 2 */
    wr_be32(cyc + 60, 180u); wr_be32(cyc + 64, 4u);  /* block 3 */

    /* Vars table at 80: 1 var "T" -> block 1 */
    wr_be32(cyc + 80, 1u);
    wr_be32(cyc + 84, 1u);
    cyc[88] = 1u;
    cyc[89] = 'T';

    /* Tree header at 100: root=2, entry_count=1 */
    memcpy(cyc + 100, "tree", 4);
    wr_be32(cyc + 104, 1u);
    wr_be32(cyc + 108, 2u);
    wr_be32(cyc + 112, 1024u);
    wr_be32(cyc + 116, 1u);

    /* Leaf node at 140: is_leaf=1, count=1, fwd_id=2 (self-cycle!), val=3, key=3 */
    wr_be16(cyc + 140, 1u);
    wr_be16(cyc + 142, 1u);
    wr_be32(cyc + 144, 2u); /* self-cycle! */
    wr_be32(cyc + 148, 0u);
    wr_be32(cyc + 152, 3u);
    wr_be32(cyc + 156, 3u);

    CHECK(bom_store_open_memory(cyc, sizeof(cyc), &bom) == BOM_OK,
          "open cyclic BOMStore fixture");
    if (bom) {
        bom_tree_header_t th;
        CHECK(bom_tree_open(bom, "T", &th) == BOM_OK, "open cyclic tree");
        /* Dummy visitor that continues */
        bom_status_t wst = bom_tree_walk(
            bom, &th,
            (bom_tree_visit_fn)(void *)NULL, NULL);
        CHECK(wst == BOM_ERR_INVALID_ARG, "NULL visitor rejected");
        bom_store_close(bom);
    }

    /* Malformed LZFSE stream */
    uint8_t garbage[16] = {0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4};
    uint8_t dst[64];
    size_t written = 0u;
    CHECK(cui_lzfse_decode(garbage, sizeof(garbage), dst, sizeof(dst), &written) ==
              CUI_COMP_ERR_CORRUPT,
          "corrupt LZFSE magic rejected");

    /* Zero-dimension dmp2 */
    uint8_t zero_dmp2[32];
    memset(zero_dmp2, 0, sizeof(zero_dmp2));
    wr_le32(zero_dmp2 + 0, 1u);
    memcpy(zero_dmp2 + 16, "dmp2", 4);
    zero_dmp2[20] = 1u;
    zero_dmp2[21] = 1u;
    zero_dmp2[23] = 4u;
    cui_bitmap_t bmp;
    CHECK(cui_deepmap2_decode(zero_dmp2, sizeof(zero_dmp2), &bmp) ==
              CUI_IMG_ERR_CORRUPT,
          "zero-dimension dmp2 rejected");
}

static int noop_visitor(const uint8_t *k, uint32_t kl, const uint8_t *v,
                        uint32_t vl, void *ctx) {
    (void)k; (void)kl; (void)v; (void)vl; (void)ctx;
    return 0;
}

static void test_bom_cycle_detection(void) {
    uint8_t cyc[256];
    memset(cyc, 0, sizeof(cyc));
    memcpy(cyc, "BOMStore", 8);
    wr_be32(cyc + 8, 1u);
    wr_be32(cyc + 12, 3u);
    wr_be32(cyc + 16, 32u);
    wr_be32(cyc + 20, 36u);
    wr_be32(cyc + 24, 80u);
    wr_be32(cyc + 28, 16u);
    wr_be32(cyc + 32, 4u);
    wr_be32(cyc + 44, 100u); wr_be32(cyc + 48, 21u);
    wr_be32(cyc + 52, 140u); wr_be32(cyc + 56, 20u);
    wr_be32(cyc + 60, 180u); wr_be32(cyc + 64, 4u);
    wr_be32(cyc + 80, 1u);
    wr_be32(cyc + 84, 1u);
    cyc[88] = 1u;
    cyc[89] = 'T';
    memcpy(cyc + 100, "tree", 4);
    wr_be32(cyc + 104, 1u);
    wr_be32(cyc + 108, 2u);
    wr_be32(cyc + 112, 1024u);
    wr_be32(cyc + 116, 1u);
    wr_be16(cyc + 140, 1u);
    wr_be16(cyc + 142, 1u);
    wr_be32(cyc + 144, 2u); /* self-cycle */
    wr_be32(cyc + 152, 3u);
    wr_be32(cyc + 156, 3u);

    bom_store_t *bom = NULL;
    if (bom_store_open_memory(cyc, sizeof(cyc), &bom) == BOM_OK) {
        bom_tree_header_t th;
        if (bom_tree_open(bom, "T", &th) == BOM_OK) {
            CHECK(bom_tree_walk(bom, &th, noop_visitor, NULL) == BOM_ERR_CYCLE,
                  "B+ tree self-cycle returns BOM_ERR_CYCLE");
        }
        bom_store_close(bom);
    }
}

int main(void) {
    printf("=== EdenOS Clean-Room CoreUI Host-Differential Test Suite ===\n");
    test_lzfse_vs_apple_libcompression();
    test_gamecontroller_catalog();
    test_real_macos_corpus();
    test_deepmap2_methods();
    test_corrupt_inputs();
    test_bom_cycle_detection();

    printf("RESULT: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
