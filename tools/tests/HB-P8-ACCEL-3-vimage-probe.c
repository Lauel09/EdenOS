/* SPDX-License-Identifier: MPL-2.0 */
/* HB-P8-ACCEL-3-vimage-probe.c -- Host-vs-Guest differential parity probe for
 * P8-ACCEL-3 (vImage.framework backed by upstream libyuv BSD-3-Clause).
 *
 * Compiles cleanly both on macOS host (-framework Accelerate) and on EdenOS
 * (Mode 1 native + Mode 2 unmodified host-compiled Mach-O).
 *
 * Output protocol:
 *   REF <tol_class> <check_name> <n_vals> <v0> <v1> ...
 *   PASS <check_name> <detail>
 *   FAIL <check_name> <detail>
 *   SUMMARY pass=<P> fail=<F>
 */
#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

static void ok(const char *name, const char *msg) {
    g_pass++;
    printf("PASS %s %s\n", name, msg ? msg : "ok");
}

static void fail(const char *name, const char *msg) {
    g_fail++;
    printf("FAIL %s %s\n", name, msg ? msg : "fail");
}

static void dump_u8_ref(const char *tol, const char *name, const uint8_t *buf, size_t n) {
    printf("REF %s %s %zu", tol, name, n);
    for (size_t i = 0; i < n; i++) printf(" %u", (unsigned)buf[i]);
    printf("\n");
}

static void dump_f32_ref(const char *tol, const char *name, const float *buf, size_t n) {
    printf("REF %s %s %zu", tol, name, n);
    for (size_t i = 0; i < n; i++) printf(" %.5f", buf[i]);
    printf("\n");
}

/* Fill an ARGB8888 buffer (supporting padded rowBytes) with deterministic pattern */
static void fill_pattern_argb(const vImage_Buffer *b) {
    for (vImagePixelCount y = 0; y < b->height; y++) {
        uint8_t *row = (uint8_t *)b->data + (size_t)y * b->rowBytes;
        for (vImagePixelCount x = 0; x < b->width; x++) {
            row[x * 4 + 0] = (uint8_t)(40 + ((x * 29 + y * 17) % 216));
            row[x * 4 + 1] = (uint8_t)((x * 37 + y * 13 + 11) & 0xFF);
            row[x * 4 + 2] = (uint8_t)((x * 19 + y * 41 + 53) & 0xFF);
            row[x * 4 + 3] = (uint8_t)((x * 7  + y * 23 + 97) & 0xFF);
        }
    }
}

static void pack_rows_u8(const vImage_Buffer *b, size_t bpp, uint8_t *out, size_t max_bytes, size_t *out_n) {
    size_t k = 0;
    size_t row_len = (size_t)b->width * bpp;
    for (vImagePixelCount y = 0; y < b->height && k < max_bytes; y++) {
        const uint8_t *r = (const uint8_t *)b->data + (size_t)y * b->rowBytes;
        for (size_t x = 0; x < row_len && k < max_bytes; x++) {
            out[k++] = r[x];
        }
    }
    *out_n = k;
}

/* ---- 1. Buffer Init, Copy, Fill ---- */
static void test_buffer_ops(void) {
    vImage_Buffer b = {0};
    vImage_Error align = vImageBuffer_Init(&b, 11, 13, 32, kvImageNoAllocate);
    if (align > 0 && b.data == NULL && b.rowBytes >= 13 * 4 && b.width == 13 && b.height == 11) {
        ok("buf.init_noalloc", "positive_align");
    } else {
        fail("buf.init_noalloc", "unexpected_return");
    }

    vImage_Error err = vImageBuffer_Init(&b, 11, 13, 32, kvImageNoFlags);
    if (err != kvImageNoError || !b.data || b.rowBytes < 13 * 4) {
        fail("buf.init_alloc", "alloc_failed");
        return;
    }
    ok("buf.init_alloc", "allocated");

    Pixel_8888 fill_col = { 0xFF, 0x12, 0x34, 0x56 };
    err = vImageBufferFill_ARGB8888(&b, fill_col, kvImageNoFlags);
    int fill_ok = (err == kvImageNoError);
    for (vImagePixelCount y = 0; y < b.height && fill_ok; y++) {
        const uint8_t *r = (const uint8_t *)b.data + (size_t)y * b.rowBytes;
        for (vImagePixelCount x = 0; x < b.width && fill_ok; x++) {
            if (memcmp(r + x * 4, fill_col, 4) != 0) fill_ok = 0;
        }
    }
    if (fill_ok) ok("buf.fill_argb8888", "exact");
    else fail("buf.fill_argb8888", "mismatch");

    vImage_Buffer dst = {0};
    err = vImageBuffer_Init(&dst, 11, 13, 32, kvImageNoFlags);
    fill_pattern_argb(&b);
    err |= vImageCopyBuffer(&b, &dst, 4, kvImageNoFlags);
    int copy_ok = (err == kvImageNoError);
    for (vImagePixelCount y = 0; y < b.height && copy_ok; y++) {
        if (memcmp((uint8_t *)b.data + y * b.rowBytes,
                   (uint8_t *)dst.data + y * dst.rowBytes, 13 * 4) != 0)
            copy_ok = 0;
    }
    if (copy_ok) ok("buf.copy", "exact");
    else fail("buf.copy", "mismatch");

    free(b.data);
    free(dst.data);
}

/* ---- 2. Alpha Operations ---- */
static void test_alpha_ops(void) {
    enum { W = 7, H = 5, RB = W * 4 + 16 }; /* odd width + non-square rowBytes padding */
    uint8_t src_a[H * RB], src_b[H * RB], prem_a[H * RB], prem_b[H * RB], out[H * RB];
    memset(src_a, 0xAA, sizeof(src_a));
    memset(src_b, 0x55, sizeof(src_b));
    vImage_Buffer sa = { src_a, H, W, RB };
    vImage_Buffer sb = { src_b, H, W, RB };
    vImage_Buffer pa = { prem_a, H, W, RB };
    vImage_Buffer pb = { prem_b, H, W, RB };
    vImage_Buffer db = { out, H, W, RB };

    fill_pattern_argb(&sa);
    for (int y = 0; y < H; y++) {
        uint8_t *r = src_b + y * RB;
        for (int x = 0; x < W; x++) {
            r[x * 4 + 0] = (uint8_t)(80 + ((x * 13 + y * 31) % 176));
            r[x * 4 + 1] = (uint8_t)((x * 43 + y * 7 + 20) & 0xFF);
            r[x * 4 + 2] = (uint8_t)((x * 11 + y * 59 + 40) & 0xFF);
            r[x * 4 + 3] = (uint8_t)((x * 29 + y * 17 + 60) & 0xFF);
        }
    }

    uint8_t packed[W * H * 4];
    size_t n = 0;

    if (vImagePremultiplyData_ARGB8888(&sa, &pa, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&pa, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.premul_argb", packed, n);
        ok("alpha.premul_argb", "ran");
    } else fail("alpha.premul_argb", "error");

    if (vImageUnpremultiplyData_ARGB8888(&pa, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.unpremul_argb", packed, n);
        ok("alpha.unpremul_argb", "ran");
    } else fail("alpha.unpremul_argb", "error");

    if (vImagePremultiplyData_RGBA8888(&sa, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.premul_rgba", packed, n);
        ok("alpha.premul_rgba", "ran");
    } else fail("alpha.premul_rgba", "error");

    if (vImageUnpremultiplyData_RGBA8888(&db, &pb, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&pb, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.unpremul_rgba", packed, n);
        ok("alpha.unpremul_rgba", "ran");
    } else fail("alpha.unpremul_rgba", "error");

    if (vImageAlphaBlend_ARGB8888(&sa, &sb, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.blend_argb", packed, n);
        ok("alpha.blend_argb", "ran");
    } else fail("alpha.blend_argb", "error");

    vImagePremultiplyData_ARGB8888(&sb, &pb, kvImageNoFlags);
    if (vImagePremultipliedAlphaBlend_ARGB8888(&pa, &pb, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.premul_blend_argb", packed, n);
        ok("alpha.premul_blend_argb", "ran");
    } else fail("alpha.premul_blend_argb", "error");

    if (vImageAlphaBlend_NonpremultipliedToPremultiplied_ARGB8888(&sa, &pb, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.nonpre_to_pre_argb", packed, n);
        ok("alpha.nonpre_to_pre_argb", "ran");
    } else fail("alpha.nonpre_to_pre_argb", "error");

    if (vImagePremultipliedConstAlphaBlend_ARGB8888(&pa, 160, &pb, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "alpha.const_blend_argb", packed, n);
        ok("alpha.const_blend_argb", "ran");
    } else fail("alpha.const_blend_argb", "error");
}

/* ---- 3. Geometry Operations ---- */
static void test_geometry_ops(void) {
    enum { SW = 9, SH = 7, DW = 5, DH = 4, SRB = SW * 4 + 12, DRB = DW * 4 + 8 };
    uint8_t src[SH * SRB], dst_lin[DH * DRB], dst_hq[DH * DRB], dst_hq_null[DH * DRB];
    vImage_Buffer sb = { src, SH, SW, SRB };
    vImage_Buffer db_lin = { dst_lin, DH, DW, DRB };
    vImage_Buffer db_hq = { dst_hq, DH, DW, DRB };
    vImage_Buffer db_hq_null = { dst_hq_null, DH, DW, DRB };
    fill_pattern_argb(&sb);

    /* Two-pass kvImageGetTempBufferSize contract */
    vImage_Error tsz = vImageScale_ARGB8888(&sb, &db_hq, NULL,
                                            kvImageHighQualityResampling | kvImageGetTempBufferSize);
    if (tsz >= 0) ok("geom.scale_temp_size", "non_negative");
    else fail("geom.scale_temp_size", "negative_error");

    void *tbuf = malloc(tsz > 0 ? (size_t)tsz : 64);
    vImage_Error e1 = vImageScale_ARGB8888(&sb, &db_hq, tbuf, kvImageHighQualityResampling);
    vImage_Error e2 = vImageScale_ARGB8888(&sb, &db_hq_null, NULL, kvImageHighQualityResampling);
    free(tbuf);

    int hq_match = (e1 == kvImageNoError && e2 == kvImageNoError);
    for (int y = 0; y < DH && hq_match; y++) {
        if (memcmp(dst_hq + y * DRB, dst_hq_null + y * DRB, DW * 4) != 0) hq_match = 0;
    }
    if (hq_match) ok("geom.scale_hq_twopass", "temp_and_null_match");
    else fail("geom.scale_hq_twopass", "mismatch");

    uint8_t packed[DW * DH * 4];
    size_t n = 0;
    pack_rows_u8(&db_hq, 4, packed, sizeof(packed), &n);
    dump_u8_ref("LSB8", "geom.scale_hq_argb", packed, n);

    if (vImageScale_ARGB8888(&sb, &db_lin, NULL, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db_lin, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB8", "geom.scale_fast_argb", packed, n);
        ok("geom.scale_fast_argb", "ran");
    } else fail("geom.scale_fast_argb", "error");

    /* Rotate90 (90 CW = 3) */
    uint8_t rot_buf[SW * SH * 4];
    vImage_Buffer rb = { rot_buf, SW, SH, SH * 4 };
    Pixel_8888 bg = { 255, 0, 0, 0 };
    if (vImageRotate90_ARGB8888(&sb, &rb, kRotate90DegreesClockwise, bg, kvImageNoFlags) == kvImageNoError) {
        uint8_t rpack[SW * SH * 4];
        pack_rows_u8(&rb, 4, rpack, sizeof(rpack), &n);
        dump_u8_ref("EXACT", "geom.rotate90_cw", rpack, n);
        ok("geom.rotate90_cw", "ran");
    } else fail("geom.rotate90_cw", "error");

    /* Horizontal & Vertical reflect */
    uint8_t href[SH * SRB], vref[SH * SRB];
    vImage_Buffer hb = { href, SH, SW, SRB };
    vImage_Buffer vb = { vref, SH, SW, SRB };
    if (vImageHorizontalReflect_ARGB8888(&sb, &hb, kvImageNoFlags) == kvImageNoError) {
        uint8_t hpack[SW * SH * 4];
        pack_rows_u8(&hb, 4, hpack, sizeof(hpack), &n);
        dump_u8_ref("EXACT", "geom.hreflect", hpack, n);
        ok("geom.hreflect", "ran");
    } else fail("geom.hreflect", "error");

    if (vImageVerticalReflect_ARGB8888(&sb, &vb, kvImageNoFlags) == kvImageNoError) {
        uint8_t vpack[SW * SH * 4];
        pack_rows_u8(&vb, 4, vpack, sizeof(vpack), &n);
        dump_u8_ref("EXACT", "geom.vreflect", vpack, n);
        ok("geom.vreflect", "ran");
    } else fail("geom.vreflect", "error");
}

/* ---- 4. YUV <-> ARGB & Channel Conversions ---- */
static void test_yuv_and_conversions(void) {
    enum { W = 8, H = 6 };
    uint8_t yp[H * W], cbcr[(H / 2) * W], cb[(H / 2) * (W / 2)], cr[(H / 2) * (W / 2)];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            yp[y * W + x] = (uint8_t)(24 + (x * 23 + y * 19) % 200);
        }
    }
    for (int y = 0; y < H / 2; y++) {
        for (int x = 0; x < W / 2; x++) {
            uint8_t u = (uint8_t)(48 + (x * 37 + y * 29) % 160);
            uint8_t v = (uint8_t)(48 + (x * 19 + y * 43) % 160);
            cb[y * (W / 2) + x] = u;
            cr[y * (W / 2) + x] = v;
            cbcr[y * W + x * 2 + 0] = u;
            cbcr[y * W + x * 2 + 1] = v;
        }
    }

    vImage_Buffer bY = { yp, H, W, W };
    vImage_Buffer bUV = { cbcr, H / 2, W / 2, W };
    vImage_Buffer bU = { cb, H / 2, W / 2, W / 2 };
    vImage_Buffer bV = { cr, H / 2, W / 2, W / 2 };

    vImage_YpCbCrPixelRange video_range = { 16, 128, 235, 240, 235, 16, 240, 16 };
    vImage_YpCbCrToARGB info601, info709;
    vImage_Error e601 = vImageConvert_YpCbCrToARGB_GenerateConversion(
        kvImage_YpCbCrToARGBMatrix_ITU_R_601_4, &video_range, &info601,
        kvImage420Yp8_CbCr8, kvImageARGB8888, kvImageNoFlags);
    vImage_Error e709 = vImageConvert_YpCbCrToARGB_GenerateConversion(
        kvImage_YpCbCrToARGBMatrix_ITU_R_709_2, &video_range, &info709,
        kvImage420Yp8_Cb8_Cr8, kvImageARGB8888, kvImageNoFlags);

    uint8_t argb601[H * W * 4], argb709[H * W * 4];
    vImage_Buffer d601 = { argb601, H, W, W * 4 };
    vImage_Buffer d709 = { argb709, H, W, W * 4 };
    uint8_t perm_id[4] = { 0, 1, 2, 3 };

    if (e601 == kvImageNoError &&
        vImageConvert_420Yp8_CbCr8ToARGB8888(&bY, &bUV, &d601, &info601, perm_id, 255, kvImageNoFlags) == kvImageNoError) {
        dump_u8_ref("LSB2", "yuv.nv12_to_argb_601", argb601, sizeof(argb601));
        ok("yuv.nv12_to_argb_601", "ran");
    } else fail("yuv.nv12_to_argb_601", "error");

    if (e709 == kvImageNoError &&
        vImageConvert_420Yp8_Cb8_Cr8ToARGB8888(&bY, &bU, &bV, &d709, &info709, perm_id, 255, kvImageNoFlags) == kvImageNoError) {
        dump_u8_ref("LSB2", "yuv.i420_to_argb_709", argb709, sizeof(argb709));
        ok("yuv.i420_to_argb_709", "ran");
    } else fail("yuv.i420_to_argb_709", "error");

    /* Reverse: ARGB8888 -> NV12 (BT.601) */
    vImage_ARGBToYpCbCr rev601;
    uint8_t ry[H * W], ruv[(H / 2) * W];
    vImage_Buffer rbY = { ry, H, W, W };
    vImage_Buffer rbUV = { ruv, H / 2, W / 2, W };
    if (vImageConvert_ARGBToYpCbCr_GenerateConversion(
            kvImage_ARGBToYpCbCrMatrix_ITU_R_601_4, &video_range, &rev601,
            kvImageARGB8888, kvImage420Yp8_CbCr8, kvImageNoFlags) == kvImageNoError &&
        vImageConvert_ARGB8888To420Yp8_CbCr8(&d601, &rbY, &rbUV, &rev601, perm_id, kvImageNoFlags) == kvImageNoError) {
        dump_u8_ref("LSB2", "yuv.argb_to_nv12_601_y", ry, sizeof(ry));
        dump_u8_ref("LSB2", "yuv.argb_to_nv12_601_uv", ruv, sizeof(ruv));
        ok("yuv.argb_to_nv12_601", "ran");
    } else fail("yuv.argb_to_nv12_601", "error");

    /* PermuteChannels ARGB -> BGRA */
    uint8_t perm_bgra[4] = { 3, 2, 1, 0 };
    uint8_t bgra[H * W * 4];
    vImage_Buffer dBGRA = { bgra, H, W, W * 4 };
    if (vImagePermuteChannels_ARGB8888(&d601, &dBGRA, perm_bgra, kvImageNoFlags) == kvImageNoError) {
        dump_u8_ref("LSB2", "conv.permute_bgra", bgra, sizeof(bgra));
        ok("conv.permute_bgra", "ran");
    } else fail("conv.permute_bgra", "error");

    /* RGB888 <-> ARGB8888 */
    uint8_t rgb[H * W * 3], argb_rt[H * W * 4];
    vImage_Buffer bRGB = { rgb, H, W, W * 3 };
    vImage_Buffer bRT = { argb_rt, H, W, W * 4 };
    if (vImageConvert_ARGB8888toRGB888(&d601, &bRGB, kvImageNoFlags) == kvImageNoError &&
        vImageConvert_RGB888toARGB8888(&bRGB, NULL, 200, &bRT, false, kvImageNoFlags) == kvImageNoError) {
        int match = 1;
        for (int i = 0; i < W * H && match; i++) {
            if (argb_rt[i * 4 + 0] != 200 ||
                argb_rt[i * 4 + 1] != argb601[i * 4 + 1] ||
                argb_rt[i * 4 + 2] != argb601[i * 4 + 2] ||
                argb_rt[i * 4 + 3] != argb601[i * 4 + 3]) match = 0;
        }
        if (match) ok("conv.rgb888_roundtrip", "exact");
        else fail("conv.rgb888_roundtrip", "mismatch");
    } else fail("conv.rgb888_roundtrip", "error");

    /* Planar8 <-> PlanarF */
    float pf[H * W];
    uint8_t p8_rt[H * W];
    vImage_Buffer bPF = { pf, H, W, W * sizeof(float) };
    vImage_Buffer bP8 = { p8_rt, H, W, W };
    if (vImageConvert_Planar8toPlanarF(&bY, &bPF, 1.0f, 0.0f, kvImageNoFlags) == kvImageNoError &&
        vImageConvert_PlanarFtoPlanar8(&bPF, &bP8, 1.0f, 0.0f, kvImageNoFlags) == kvImageNoError) {
        int exact = (memcmp(yp, p8_rt, sizeof(yp)) == 0);
        if (exact) ok("conv.planar8_planarf_roundtrip", "exact");
        else fail("conv.planar8_planarf_roundtrip", "mismatch");
        dump_f32_ref("FLT3", "conv.planar8_to_f", pf, 16);
    } else fail("conv.planar8_planarf_roundtrip", "error");
}

/* ---- 5. Convolutions & Two-Pass TempBuffer ---- */
static void test_convolve_ops(void) {
    enum { W = 9, H = 7, RB = W * 4 + 16 };
    uint8_t src[H * RB], dst[H * RB], dst_null[H * RB];
    vImage_Buffer sb = { src, H, W, RB };
    vImage_Buffer db = { dst, H, W, RB };
    vImage_Buffer db_null = { dst_null, H, W, RB };
    fill_pattern_argb(&sb);
    Pixel_8888 bg = { 255, 10, 20, 30 };

    uint8_t packed[W * H * 4];
    size_t n = 0;

    /* BoxConvolve 3x3 with kvImageEdgeExtend + two-pass tempBuffer */
    vImage_Error tsz = vImageBoxConvolve_ARGB8888(&sb, &db, NULL, 0, 0, 3, 3, bg,
                                                  kvImageEdgeExtend | kvImageGetTempBufferSize);
    if (tsz >= 0) ok("conv.box_temp_size", "non_negative");
    else fail("conv.box_temp_size", "negative");

    void *tbuf = malloc(tsz > 0 ? (size_t)tsz : 64);
    vImage_Error e1 = vImageBoxConvolve_ARGB8888(&sb, &db, tbuf, 0, 0, 3, 3, bg, kvImageEdgeExtend);
    vImage_Error e2 = vImageBoxConvolve_ARGB8888(&sb, &db_null, NULL, 0, 0, 3, 3, bg, kvImageEdgeExtend);
    free(tbuf);

    int same = (e1 == kvImageNoError && e2 == kvImageNoError);
    for (int y = 0; y < H && same; y++)
        if (memcmp(dst + y * RB, dst_null + y * RB, W * 4) != 0) same = 0;
    if (same) ok("conv.box_edge_twopass", "match");
    else fail("conv.box_edge_twopass", "mismatch");

    pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
    dump_u8_ref("LSB1", "conv.box3x3_edge", packed, n);

    /* TentConvolve 5x5 with kvImageBackgroundColorFill */
    if (vImageTentConvolve_ARGB8888(&sb, &db, NULL, 0, 0, 5, 5, bg, kvImageBackgroundColorFill) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "conv.tent5x5_bg", packed, n);
        ok("conv.tent5x5_bg", "ran");
    } else fail("conv.tent5x5_bg", "error");

    /* General 3x3 Convolve (sharpen / blur kernel) with kvImageEdgeExtend */
    int16_t k3[9] = { 1, 2, 1, 2, 4, 2, 1, 2, 1 };
    if (vImageConvolve_ARGB8888(&sb, &db, NULL, 0, 0, k3, 3, 3, 16, bg, kvImageEdgeExtend) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "conv.gen3x3_edge", packed, n);
        ok("conv.gen3x3_edge", "ran");
    } else fail("conv.gen3x3_edge", "error");
}

/* ---- 6. Histogram, Equalization, MatrixMultiply, TableLookUp ---- */
static void test_histogram_and_transform(void) {
    enum { W = 8, H = 6, RB = W * 4 + 8 };
    uint8_t src[H * RB], dst[H * RB];
    vImage_Buffer sb = { src, H, W, RB };
    vImage_Buffer db = { dst, H, W, RB };
    fill_pattern_argb(&sb);

    vImagePixelCount h0[256], h1[256], h2[256], h3[256];
    vImagePixelCount *hist[4] = { h0, h1, h2, h3 };
    if (vImageHistogramCalculation_ARGB8888(&sb, hist, kvImageNoFlags) == kvImageNoError) {
        vImagePixelCount sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;
        for (int i = 0; i < 256; i++) {
            sum0 += h0[i]; sum1 += h1[i]; sum2 += h2[i]; sum3 += h3[i];
        }
        if (sum0 == W * H && sum1 == W * H && sum2 == W * H && sum3 == W * H)
            ok("hist.calc_argb_sum", "exact");
        else
            fail("hist.calc_argb_sum", "sum_mismatch");

        /* Emit non-zero bin checksums for exact host parity */
        uint8_t hsum[16];
        for (int c = 0; c < 4; c++) {
            uint32_t acc = 0;
            for (int i = 0; i < 256; i++) acc = acc * 131u + (uint32_t)hist[c][i] * (uint32_t)(i + 1);
            hsum[c * 4 + 0] = (uint8_t)(acc & 0xFF);
            hsum[c * 4 + 1] = (uint8_t)((acc >> 8) & 0xFF);
            hsum[c * 4 + 2] = (uint8_t)((acc >> 16) & 0xFF);
            hsum[c * 4 + 3] = (uint8_t)((acc >> 24) & 0xFF);
        }
        dump_u8_ref("EXACT", "hist.calc_argb_hash", hsum, 16);
    } else fail("hist.calc_argb", "error");

    uint8_t packed[W * H * 4];
    size_t n = 0;

    if (vImageEqualization_ARGB8888(&sb, &db, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB2", "hist.equalize_argb", packed, n);
        ok("hist.equalize_argb", "ran");
    } else fail("hist.equalize_argb", "error");

    int16_t mat[16] = {
        256,   0,   0,   0,
          0, 128,  64,   0,
          0,  64, 128,   0,
          0,   0,   0, 256
    };
    if (vImageMatrixMultiply_ARGB8888(&sb, &db, mat, 256, NULL, NULL, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("LSB1", "xform.matmul_argb", packed, n);
        ok("xform.matmul_argb", "ran");
    } else fail("xform.matmul_argb", "error");

    Pixel_8 lut_inv[256];
    for (int i = 0; i < 256; i++) lut_inv[i] = (Pixel_8)(255 - i);
    if (vImageTableLookUp_ARGB8888(&sb, &db, NULL, lut_inv, lut_inv, lut_inv, kvImageNoFlags) == kvImageNoError) {
        pack_rows_u8(&db, 4, packed, sizeof(packed), &n);
        dump_u8_ref("EXACT", "xform.lut_argb", packed, n);
        ok("xform.lut_argb", "ran");
    } else fail("xform.lut_argb", "error");
}

/* ---- 7. Error Handling & Edge Cases ---- */
static void test_error_handling(void) {
    uint8_t buf1[64] = {0}, buf2[256] = {0}, buf3[256] = {0};
    vImage_Buffer b4x4 = { buf1, 4, 4, 16 };
    vImage_Buffer b8x8 = { buf2, 8, 8, 32 };
    vImage_Buffer b8x8_dst = { buf3, 8, 8, 32 };
    Pixel_8888 bg = { 255, 0, 0, 0 };

    const void *volatile np = NULL;
    if (vImageBuffer_InitWithCGImage(&b4x4, (vImage_CGImageFormat *)np, NULL,
                                     (void *)np, kvImageNoFlags) == kvImageNullPointerArgument)
        ok("err.null_arg", "kvImageNullPointerArgument");
    else
        fail("err.null_arg", "wrong_code");

    int16_t k[12] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0 };
    vImage_Error roi_err = vImageConvolve_ARGB8888(&b4x4, &b8x8, NULL, 0, 0, k, 3, 3, 9, bg, kvImageEdgeExtend);
    if (roi_err == kvImageRoiLargerThanInputBuffer)
        ok("err.roi_larger", "kvImageRoiLargerThanInputBuffer");
    else
        fail("err.roi_larger", "wrong_code");

    vImage_Error k_err = vImageConvolve_ARGB8888(&b8x8, &b8x8_dst, NULL, 0, 0, k, 4, 3, 9, bg, kvImageEdgeExtend);
    if (k_err == kvImageInvalidKernelSize)
        ok("err.even_kernel", "kvImageInvalidKernelSize");
    else {
        char msg[64];
        snprintf(msg, sizeof(msg), "got=%ld want=%ld", (long)k_err, (long)kvImageInvalidKernelSize);
        fail("err.even_kernel", msg);
    }

    if (vImageCopyBuffer(&b4x4, &b8x8, 4, kvImageNoFlags) == kvImageBufferSizeMismatch)
        ok("err.size_mismatch", "kvImageBufferSizeMismatch");
    else
        fail("err.size_mismatch", "wrong_code");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_buffer_ops();
    test_alpha_ops();
    test_geometry_ops();
    test_yuv_and_conversions();
    test_convolve_ops();
    test_histogram_and_transform();
    test_error_handling();
    printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
