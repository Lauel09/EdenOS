/* SPDX-License-Identifier: MPL-2.0 */
#include "vImage_internal.h"
#include <libyuv.h>
#include <limits.h>

/* Exact Apple macOS YpCbCr <-> ARGB matrix constants */
static const vImage_YpCbCrToARGBMatrix s_ycbcr_to_argb_601 = {
    1.0f, 1.402f, -0.714136286201022f, -0.344136286201022f, 1.772f
};
static const vImage_YpCbCrToARGBMatrix s_ycbcr_to_argb_709 = {
    1.0f, 1.5748f, -0.468124272727273f, -0.187324272727273f, 1.8556f
};
static const vImage_ARGBToYpCbCrMatrix s_argb_to_ycbcr_601 = {
    0.299f, 0.587f, 0.114f,
    -0.168735891647856f, -0.331264108352144f, 0.5f,
    -0.418687589158345f, -0.0813124108416548f
};
static const vImage_ARGBToYpCbCrMatrix s_argb_to_ycbcr_709 = {
    0.2126f, 0.7152f, 0.0722f,
    -0.114572106057340f, -0.385427893942660f, 0.5f,
    -0.454152908305817f, -0.0458470916941834f
};

const vImage_YpCbCrToARGBMatrix * const kvImage_YpCbCrToARGBMatrix_ITU_R_601_4 = &s_ycbcr_to_argb_601;
const vImage_YpCbCrToARGBMatrix * const kvImage_YpCbCrToARGBMatrix_ITU_R_709_2 = &s_ycbcr_to_argb_709;
const vImage_ARGBToYpCbCrMatrix * const kvImage_ARGBToYpCbCrMatrix_ITU_R_601_4 = &s_argb_to_ycbcr_601;
const vImage_ARGBToYpCbCrMatrix * const kvImage_ARGBToYpCbCrMatrix_ITU_R_709_2 = &s_argb_to_ycbcr_709;

enum {
    VIMG_YUV_CUSTOM = 0,
    VIMG_YUV_601_VIDEO = 1,
    VIMG_YUV_709_VIDEO = 2,
    VIMG_YUV_601_FULL = 3,
    VIMG_YUV_709_FULL = 4
};

typedef struct vimg_y2rgb_info {
    uint32_t magic;
    uint32_t preset;
    vImage_YpCbCrToARGBMatrix matrix;
    vImage_YpCbCrPixelRange range;
} vimg_y2rgb_info;

typedef struct vimg_rgb2y_info {
    uint32_t magic;
    uint32_t preset;
    vImage_ARGBToYpCbCrMatrix matrix;
    vImage_YpCbCrPixelRange range;
} vimg_rgb2y_info;

#define VIMG_Y2RGB_MAGIC 0x59325247u
#define VIMG_RGB2Y_MAGIC 0x52473259u

static int near_f(float a, float b) {
    return fabsf(a - b) < 1e-3f;
}

static uint32_t detect_y2rgb_preset(const vImage_YpCbCrToARGBMatrix *m,
                                    const vImage_YpCbCrPixelRange *r) {
    int is_video = (r->Yp_bias == 16 && r->CbCr_bias == 128 &&
                    r->YpRangeMax == 235 && r->CbCrRangeMax == 240);
    int is_full  = (r->Yp_bias == 0 && r->CbCr_bias == 128 &&
                    r->YpRangeMax == 255 && r->CbCrRangeMax == 255);
    if (!is_video && !is_full) return VIMG_YUV_CUSTOM;
    if (near_f(m->Cr_R, 1.402f) && near_f(m->Cb_B, 1.772f))
        return is_video ? VIMG_YUV_601_VIDEO : VIMG_YUV_601_FULL;
    if (near_f(m->Cr_R, 1.5748f) && near_f(m->Cb_B, 1.8556f))
        return is_video ? VIMG_YUV_709_VIDEO : VIMG_YUV_709_FULL;
    return VIMG_YUV_CUSTOM;
}

static uint32_t detect_rgb2y_preset(const vImage_ARGBToYpCbCrMatrix *m,
                                    const vImage_YpCbCrPixelRange *r) {
    int is_video = (r->Yp_bias == 16 && r->CbCr_bias == 128 &&
                    r->YpRangeMax == 235 && r->CbCrRangeMax == 240);
    int is_full  = (r->Yp_bias == 0 && r->CbCr_bias == 128 &&
                    r->YpRangeMax == 255 && r->CbCrRangeMax == 255);
    if (!is_video && !is_full) return VIMG_YUV_CUSTOM;
    if (near_f(m->R_Yp, 0.299f) && near_f(m->G_Yp, 0.587f))
        return is_video ? VIMG_YUV_601_VIDEO : VIMG_YUV_601_FULL;
    if (near_f(m->R_Yp, 0.2126f) && near_f(m->G_Yp, 0.7152f))
        return is_video ? VIMG_YUV_709_VIDEO : VIMG_YUV_709_FULL;
    return VIMG_YUV_CUSTOM;
}

static const struct YuvConstants *preset_to_libyuv_y2rgb(uint32_t preset) {
    switch (preset) {
        case VIMG_YUV_601_VIDEO: return &kYuvI601Constants;
        case VIMG_YUV_709_VIDEO: return &kYuvH709Constants;
        case VIMG_YUV_601_FULL:  return &kYuvJPEGConstants;
        case VIMG_YUV_709_FULL:  return &kYuvF709Constants;
        default: return NULL;
    }
}

static const struct ArgbConstants *preset_to_libyuv_rgb2y(uint32_t preset) {
    switch (preset) {
        case VIMG_YUV_601_VIDEO: return &kArgbI601Constants;
        case VIMG_YUV_709_VIDEO: return &kArgbH709Constants;
        case VIMG_YUV_601_FULL:  return &kArgbJPEGConstants;
        case VIMG_YUV_709_FULL:  return &kArgbF709Constants;
        default: return NULL;
    }
}

vImage_Error vImageConvert_YpCbCrToARGB_GenerateConversion(
    const vImage_YpCbCrToARGBMatrix *matrix,
    const vImage_YpCbCrPixelRange *pixelRange,
    vImage_YpCbCrToARGB *outInfo,
    vImageYpCbCrType inYpCbCrType,
    vImageARGBType outARGBType,
    vImage_Flags flags) {
    (void)inYpCbCrType;
    (void)outARGBType;
    (void)flags;
    if (!matrix || !pixelRange || !outInfo) return kvImageNullPointerArgument;
    vimg_y2rgb_info info;
    memset(&info, 0, sizeof(info));
    info.magic = VIMG_Y2RGB_MAGIC;
    info.matrix = *matrix;
    info.range = *pixelRange;
    info.preset = detect_y2rgb_preset(matrix, pixelRange);
    memset(outInfo->opaque, 0, sizeof(outInfo->opaque));
    memcpy(outInfo->opaque, &info, sizeof(info));
    return kvImageNoError;
}

vImage_Error vImageConvert_ARGBToYpCbCr_GenerateConversion(
    const vImage_ARGBToYpCbCrMatrix *matrix,
    const vImage_YpCbCrPixelRange *pixelRange,
    vImage_ARGBToYpCbCr *outInfo,
    vImageARGBType inARGBType,
    vImageYpCbCrType outYpCbCrType,
    vImage_Flags flags) {
    (void)inARGBType;
    (void)outYpCbCrType;
    (void)flags;
    if (!matrix || !pixelRange || !outInfo) return kvImageNullPointerArgument;
    vimg_rgb2y_info info;
    memset(&info, 0, sizeof(info));
    info.magic = VIMG_RGB2Y_MAGIC;
    info.matrix = *matrix;
    info.range = *pixelRange;
    info.preset = detect_rgb2y_preset(matrix, pixelRange);
    memset(outInfo->opaque, 0, sizeof(outInfo->opaque));
    memcpy(outInfo->opaque, &info, sizeof(info));
    return kvImageNoError;
}

/* libyuv NV12ToARGBMatrix/I420ToARGBMatrix outputs bytes [B, G, R, 0xFF].
 * Apple vImage produces [A, R, G, B] then applies permuteMap (out[k] = argb[permuteMap[k]]).
 * Compose [B,G,R,A] -> [A,R,G,B] (shuffle {3,2,1,0}) with permuteMap into a single
 * libyuv ARGBShuffle pass, then overwrite the alpha byte if alpha != 0xFF. */
/* libyuv ARGBShuffle requires a 16-byte SIMD shuffler (4 pixels x 4 channels). */
static void fill_shuf16(uint8_t shuf16[16], const uint8_t shuf4[4]) {
    for (int p = 0; p < 4; p++) {
        for (int c = 0; c < 4; c++) {
            shuf16[p * 4 + c] = (uint8_t)(p * 4 + (shuf4[c] & 3u));
        }
    }
}

static void finish_libyuv_bgra_to_vimage(const vImage_Buffer *dest,
                                         const uint8_t permuteMap[4],
                                         uint8_t alpha) {
    /* Mapping from ARGB8888 channel index {0:A, 1:R, 2:G, 3:B} to libyuv BGRA byte index {3, 2, 1, 0} */
    static const uint8_t argb_to_libyuv[4] = { 3, 2, 1, 0 };
    uint8_t shuf[4];
    int alpha_pos = -1;
    for (int i = 0; i < 4; i++) {
        uint8_t src_ch = permuteMap ? (permuteMap[i] & 3u) : (uint8_t)i;
        shuf[i] = argb_to_libyuv[src_ch];
        if (src_ch == 0) alpha_pos = i;
    }

    if (!(shuf[0] == 0 && shuf[1] == 1 && shuf[2] == 2 && shuf[3] == 3)) {
        uint8_t shuf16[16];
        fill_shuf16(shuf16, shuf);
        ARGBShuffle((const uint8_t *)dest->data, (int)dest->rowBytes,
                    (uint8_t *)dest->data, (int)dest->rowBytes,
                    shuf16, (int)dest->width, (int)dest->height);
    }
    if (alpha != 255u && alpha_pos >= 0) {
        for (vImagePixelCount y = 0; y < dest->height; y++) {
            uint8_t *row = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
            for (vImagePixelCount x = 0; x < dest->width; x++) {
                row[(size_t)x * 4u + (size_t)alpha_pos] = alpha;
            }
        }
    }
}

static void convert_ycbcr_pixel_scalar(uint8_t yp, uint8_t cb, uint8_t cr,
                                       const vimg_y2rgb_info *info,
                                       const uint8_t permuteMap[4],
                                       uint8_t alpha,
                                       uint8_t out[4]) {
    double y_scale = 255.0 / (double)(info->range.YpRangeMax - info->range.Yp_bias);
    double c_scale = 255.0 / (double)((info->range.CbCrRangeMax - info->range.CbCr_bias) * 2);
    double Y = ((double)yp - (double)info->range.Yp_bias) * y_scale;
    double Cb = ((double)cb - (double)info->range.CbCr_bias) * c_scale;
    double Cr = ((double)cr - (double)info->range.CbCr_bias) * c_scale;

    double R = info->matrix.Yp * Y + info->matrix.Cr_R * Cr;
    double G = info->matrix.Yp * Y + info->matrix.Cr_G * Cr + info->matrix.Cb_G * Cb;
    double B = info->matrix.Yp * Y + info->matrix.Cb_B * Cb;

    uint8_t argb[4];
    argb[0] = alpha;
    argb[1] = vimg_clamp_u8_double(R);
    argb[2] = vimg_clamp_u8_double(G);
    argb[3] = vimg_clamp_u8_double(B);

    if (permuteMap) {
        out[0] = argb[permuteMap[0] & 3u];
        out[1] = argb[permuteMap[1] & 3u];
        out[2] = argb[permuteMap[2] & 3u];
        out[3] = argb[permuteMap[3] & 3u];
    } else {
        memcpy(out, argb, 4);
    }
}

vImage_Error vImageConvert_420Yp8_CbCr8ToARGB8888(
    const vImage_Buffer *srcYp,
    const vImage_Buffer *srcCbCr,
    const vImage_Buffer *dest,
    const vImage_YpCbCrToARGB *info,
    const uint8_t permuteMap[4],
    const uint8_t alpha,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcYp, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcCbCr, 2);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (!info) return kvImageNullPointerArgument;
    if (srcYp->width != dest->width || srcYp->height != dest->height)
        return kvImageBufferSizeMismatch;
    if (srcYp->width == 0 || srcYp->height == 0) return kvImageNoError;

    vimg_y2rgb_info inf;
    memcpy(&inf, info->opaque, sizeof(inf));
    if (inf.magic != VIMG_Y2RGB_MAGIC) return kvImageInvalidParameter;

    const struct YuvConstants *yc = preset_to_libyuv_y2rgb(inf.preset);
    if (yc &&
        dest->width <= (vImagePixelCount)INT_MAX && dest->height <= (vImagePixelCount)INT_MAX &&
        srcYp->rowBytes <= (size_t)INT_MAX && srcCbCr->rowBytes <= (size_t)INT_MAX &&
        dest->rowBytes <= (size_t)INT_MAX) {
        if (NV12ToARGBMatrix((const uint8_t *)srcYp->data, (int)srcYp->rowBytes,
                             (const uint8_t *)srcCbCr->data, (int)srcCbCr->rowBytes,
                             (uint8_t *)dest->data, (int)dest->rowBytes,
                             yc, (int)dest->width, (int)dest->height) == 0) {
            finish_libyuv_bgra_to_vimage(dest, permuteMap, alpha);
            return kvImageNoError;
        }
    }

    for (vImagePixelCount y = 0; y < dest->height; y++) {
        const uint8_t *yp_row = (const uint8_t *)srcYp->data + (size_t)y * srcYp->rowBytes;
        const uint8_t *uv_row = (const uint8_t *)srcCbCr->data + (size_t)(y >> 1) * srcCbCr->rowBytes;
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            size_t cx = (size_t)(x >> 1) * 2u;
            convert_ycbcr_pixel_scalar(yp_row[x], uv_row[cx], uv_row[cx + 1],
                                       &inf, permuteMap, alpha, drow + (size_t)x * 4u);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_420Yp8_Cb8_Cr8ToARGB8888(
    const vImage_Buffer *srcYp,
    const vImage_Buffer *srcCb,
    const vImage_Buffer *srcCr,
    const vImage_Buffer *dest,
    const vImage_YpCbCrToARGB *info,
    const uint8_t permuteMap[4],
    const uint8_t alpha,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcYp, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcCb, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcCr, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (!info) return kvImageNullPointerArgument;
    if (srcYp->width != dest->width || srcYp->height != dest->height)
        return kvImageBufferSizeMismatch;
    if (srcYp->width == 0 || srcYp->height == 0) return kvImageNoError;

    vimg_y2rgb_info inf;
    memcpy(&inf, info->opaque, sizeof(inf));
    if (inf.magic != VIMG_Y2RGB_MAGIC) return kvImageInvalidParameter;

    const struct YuvConstants *yc = preset_to_libyuv_y2rgb(inf.preset);
    if (yc &&
        dest->width <= (vImagePixelCount)INT_MAX && dest->height <= (vImagePixelCount)INT_MAX &&
        srcYp->rowBytes <= (size_t)INT_MAX && srcCb->rowBytes <= (size_t)INT_MAX &&
        srcCr->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX) {
        if (I420ToARGBMatrix((const uint8_t *)srcYp->data, (int)srcYp->rowBytes,
                             (const uint8_t *)srcCb->data, (int)srcCb->rowBytes,
                             (const uint8_t *)srcCr->data, (int)srcCr->rowBytes,
                             (uint8_t *)dest->data, (int)dest->rowBytes,
                             yc, (int)dest->width, (int)dest->height) == 0) {
            finish_libyuv_bgra_to_vimage(dest, permuteMap, alpha);
            return kvImageNoError;
        }
    }

    for (vImagePixelCount y = 0; y < dest->height; y++) {
        const uint8_t *yp_row = (const uint8_t *)srcYp->data + (size_t)y * srcYp->rowBytes;
        const uint8_t *cb_row = (const uint8_t *)srcCb->data + (size_t)(y >> 1) * srcCb->rowBytes;
        const uint8_t *cr_row = (const uint8_t *)srcCr->data + (size_t)(y >> 1) * srcCr->rowBytes;
        uint8_t *drow = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            size_t cx = (size_t)(x >> 1);
            convert_ycbcr_pixel_scalar(yp_row[x], cb_row[cx], cr_row[cx],
                                       &inf, permuteMap, alpha, drow + (size_t)x * 4u);
        }
    }
    return kvImageNoError;
}

/* Prepare a temporary [B, G, R, A] (libyuv ARGB) buffer from Apple vImage ARGB8888 + permuteMap */
static uint8_t *make_libyuv_argb_copy(const vImage_Buffer *src, const uint8_t permuteMap[4],
                                      int *out_stride) {
    /* Apple permuteMap maps src channels to ARGB8888: argb[k] = src[permuteMap[k]].
     * libyuv ARGB wants [B, G, R, A] = [argb[3], argb[2], argb[1], argb[0]]. */
    uint8_t shuf[4];
    for (int k = 0; k < 4; k++) {
        uint8_t argb_idx = (uint8_t)(3 - k);
        shuf[k] = permuteMap ? (permuteMap[argb_idx] & 3u) : argb_idx;
    }
    size_t stride = (size_t)src->width * 4u;
    uint8_t *tmp = (uint8_t *)malloc(stride * (size_t)src->height);
    if (!tmp) return NULL;
    uint8_t shuf16[16];
    fill_shuf16(shuf16, shuf);
    ARGBShuffle((const uint8_t *)src->data, (int)src->rowBytes,
                tmp, (int)stride, shuf16, (int)src->width, (int)src->height);
    *out_stride = (int)stride;
    return tmp;
}

static void convert_rgb_to_ycbcr_scalar(const uint8_t px[4], const uint8_t permuteMap[4],
                                        const vimg_rgb2y_info *inf,
                                        double *outY, double *outCb, double *outCr) {
    uint8_t r = px[permuteMap ? (permuteMap[1] & 3u) : 1];
    uint8_t g = px[permuteMap ? (permuteMap[2] & 3u) : 2];
    uint8_t b = px[permuteMap ? (permuteMap[3] & 3u) : 3];
    double rf = (double)r / 255.0;
    double gf = (double)g / 255.0;
    double bf = (double)b / 255.0;
    double y_range = (double)(inf->range.YpRangeMax - inf->range.Yp_bias);
    double c_range = (double)((inf->range.CbCrRangeMax - inf->range.CbCr_bias) * 2);

    double Y  = (inf->matrix.R_Yp * rf + inf->matrix.G_Yp * gf + inf->matrix.B_Yp * bf) * y_range + inf->range.Yp_bias;
    double Cb = (inf->matrix.R_Cb * rf + inf->matrix.G_Cb * gf + inf->matrix.B_Cb_R_Cr * bf) * c_range + inf->range.CbCr_bias;
    double Cr = (inf->matrix.B_Cb_R_Cr * rf + inf->matrix.G_Cr * gf + inf->matrix.B_Cr * bf) * c_range + inf->range.CbCr_bias;

    if (Y < inf->range.YpMin) Y = inf->range.YpMin;
    if (Y > inf->range.YpMax) Y = inf->range.YpMax;
    if (Cb < inf->range.CbCrMin) Cb = inf->range.CbCrMin;
    if (Cb > inf->range.CbCrMax) Cb = inf->range.CbCrMax;
    if (Cr < inf->range.CbCrMin) Cr = inf->range.CbCrMin;
    if (Cr > inf->range.CbCrMax) Cr = inf->range.CbCrMax;
    *outY = Y; *outCb = Cb; *outCr = Cr;
}

vImage_Error vImageConvert_ARGB8888To420Yp8_CbCr8(
    const vImage_Buffer *src,
    const vImage_Buffer *destYp,
    const vImage_Buffer *destCbCr,
    const vImage_ARGBToYpCbCr *info,
    const uint8_t permuteMap[4],
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destYp, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destCbCr, 2);
    if (err != kvImageNoError) return err;
    if (!info) return kvImageNullPointerArgument;
    if (src->width != destYp->width || src->height != destYp->height)
        return kvImageBufferSizeMismatch;
    if (src->width == 0 || src->height == 0) return kvImageNoError;

    vimg_rgb2y_info inf;
    memcpy(&inf, info->opaque, sizeof(inf));
    if (inf.magic != VIMG_RGB2Y_MAGIC) return kvImageInvalidParameter;

    const struct ArgbConstants *ac = preset_to_libyuv_rgb2y(inf.preset);
    if (ac &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && destYp->rowBytes <= (size_t)INT_MAX &&
        destCbCr->rowBytes <= (size_t)INT_MAX) {
        int tmp_stride = 0;
        uint8_t *tmp = make_libyuv_argb_copy(src, permuteMap, &tmp_stride);
        if (tmp) {
            int rc = ARGBToNV12Matrix(tmp, tmp_stride,
                                      (uint8_t *)destYp->data, (int)destYp->rowBytes,
                                      (uint8_t *)destCbCr->data, (int)destCbCr->rowBytes,
                                      ac, (int)src->width, (int)src->height);
            free(tmp);
            if (rc == 0) return kvImageNoError;
        }
    }

    /* Scalar fallback for custom matrix/range */
    for (vImagePixelCount y = 0; y < src->height; y += 2) {
        vImagePixelCount y1 = (y + 1 < src->height) ? y + 1 : y;
        const uint8_t *s0 = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        const uint8_t *s1 = (const uint8_t *)src->data + (size_t)y1 * src->rowBytes;
        uint8_t *dy0 = (uint8_t *)destYp->data + (size_t)y * destYp->rowBytes;
        uint8_t *dy1 = (uint8_t *)destYp->data + (size_t)y1 * destYp->rowBytes;
        uint8_t *duv = (uint8_t *)destCbCr->data + (size_t)(y >> 1) * destCbCr->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x += 2) {
            vImagePixelCount x1 = (x + 1 < src->width) ? x + 1 : x;
            double Y00, U00, V00, Y01, U01, V01, Y10, U10, V10, Y11, U11, V11;
            convert_rgb_to_ycbcr_scalar(s0 + (size_t)x * 4u, permuteMap, &inf, &Y00, &U00, &V00);
            convert_rgb_to_ycbcr_scalar(s0 + (size_t)x1 * 4u, permuteMap, &inf, &Y01, &U01, &V01);
            convert_rgb_to_ycbcr_scalar(s1 + (size_t)x * 4u, permuteMap, &inf, &Y10, &U10, &V10);
            convert_rgb_to_ycbcr_scalar(s1 + (size_t)x1 * 4u, permuteMap, &inf, &Y11, &U11, &V11);
            dy0[x] = vimg_clamp_u8_double(Y00);
            if (x1 != x) dy0[x1] = vimg_clamp_u8_double(Y01);
            if (y1 != y) {
                dy1[x] = vimg_clamp_u8_double(Y10);
                if (x1 != x) dy1[x1] = vimg_clamp_u8_double(Y11);
            }
            duv[(size_t)(x >> 1) * 2u]     = vimg_clamp_u8_double(0.25 * (U00 + U01 + U10 + U11));
            duv[(size_t)(x >> 1) * 2u + 1] = vimg_clamp_u8_double(0.25 * (V00 + V01 + V10 + V11));
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_ARGB8888To420Yp8_Cb8_Cr8(
    const vImage_Buffer *src,
    const vImage_Buffer *destYp,
    const vImage_Buffer *destCb,
    const vImage_Buffer *destCr,
    const vImage_ARGBToYpCbCr *info,
    const uint8_t permuteMap[4],
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destYp, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destCb, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destCr, 1);
    if (err != kvImageNoError) return err;
    if (!info) return kvImageNullPointerArgument;
    if (src->width != destYp->width || src->height != destYp->height)
        return kvImageBufferSizeMismatch;
    if (src->width == 0 || src->height == 0) return kvImageNoError;

    vimg_rgb2y_info inf;
    memcpy(&inf, info->opaque, sizeof(inf));
    if (inf.magic != VIMG_RGB2Y_MAGIC) return kvImageInvalidParameter;

    const struct ArgbConstants *ac = preset_to_libyuv_rgb2y(inf.preset);
    if (ac &&
        src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && destYp->rowBytes <= (size_t)INT_MAX &&
        destCb->rowBytes <= (size_t)INT_MAX && destCr->rowBytes <= (size_t)INT_MAX) {
        int tmp_stride = 0;
        uint8_t *tmp = make_libyuv_argb_copy(src, permuteMap, &tmp_stride);
        if (tmp) {
            int rc = ARGBToI420Matrix(tmp, tmp_stride,
                                      (uint8_t *)destYp->data, (int)destYp->rowBytes,
                                      (uint8_t *)destCb->data, (int)destCb->rowBytes,
                                      (uint8_t *)destCr->data, (int)destCr->rowBytes,
                                      ac, (int)src->width, (int)src->height);
            free(tmp);
            if (rc == 0) return kvImageNoError;
        }
    }

    for (vImagePixelCount y = 0; y < src->height; y += 2) {
        vImagePixelCount y1 = (y + 1 < src->height) ? y + 1 : y;
        const uint8_t *s0 = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        const uint8_t *s1 = (const uint8_t *)src->data + (size_t)y1 * src->rowBytes;
        uint8_t *dy0 = (uint8_t *)destYp->data + (size_t)y * destYp->rowBytes;
        uint8_t *dy1 = (uint8_t *)destYp->data + (size_t)y1 * destYp->rowBytes;
        uint8_t *dcb = (uint8_t *)destCb->data + (size_t)(y >> 1) * destCb->rowBytes;
        uint8_t *dcr = (uint8_t *)destCr->data + (size_t)(y >> 1) * destCr->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x += 2) {
            vImagePixelCount x1 = (x + 1 < src->width) ? x + 1 : x;
            double Y00, U00, V00, Y01, U01, V01, Y10, U10, V10, Y11, U11, V11;
            convert_rgb_to_ycbcr_scalar(s0 + (size_t)x * 4u, permuteMap, &inf, &Y00, &U00, &V00);
            convert_rgb_to_ycbcr_scalar(s0 + (size_t)x1 * 4u, permuteMap, &inf, &Y01, &U01, &V01);
            convert_rgb_to_ycbcr_scalar(s1 + (size_t)x * 4u, permuteMap, &inf, &Y10, &U10, &V10);
            convert_rgb_to_ycbcr_scalar(s1 + (size_t)x1 * 4u, permuteMap, &inf, &Y11, &U11, &V11);
            dy0[x] = vimg_clamp_u8_double(Y00);
            if (x1 != x) dy0[x1] = vimg_clamp_u8_double(Y01);
            if (y1 != y) {
                dy1[x] = vimg_clamp_u8_double(Y10);
                if (x1 != x) dy1[x1] = vimg_clamp_u8_double(Y11);
            }
            dcb[x >> 1] = vimg_clamp_u8_double(0.25 * (U00 + U01 + U10 + U11));
            dcr[x >> 1] = vimg_clamp_u8_double(0.25 * (V00 + V01 + V10 + V11));
        }
    }
    return kvImageNoError;
}

vImage_Error vImagePermuteChannels_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const uint8_t permuteMap[4],
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (!permuteMap) return kvImageNullPointerArgument;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;
    if (src->width == 0 || src->height == 0) return kvImageNoError;

    uint8_t shuf[4] = {
        (uint8_t)(permuteMap[0] & 3u),
        (uint8_t)(permuteMap[1] & 3u),
        (uint8_t)(permuteMap[2] & 3u),
        (uint8_t)(permuteMap[3] & 3u)
    };
    if (src->width <= (vImagePixelCount)INT_MAX && src->height <= (vImagePixelCount)INT_MAX &&
        src->rowBytes <= (size_t)INT_MAX && dest->rowBytes <= (size_t)INT_MAX) {
        uint8_t shuf16[16];
        fill_shuf16(shuf16, shuf);
        if (ARGBShuffle((const uint8_t *)src->data, (int)src->rowBytes,
                        (uint8_t *)dest->data, (int)dest->rowBytes,
                        shuf16, (int)src->width, (int)src->height) == 0) {
            return kvImageNoError;
        }
    }

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            uint8_t t0 = s[shuf[0]], t1 = s[shuf[1]], t2 = s[shuf[2]], t3 = s[shuf[3]];
            d[0] = t0; d[1] = t1; d[2] = t2; d[3] = t3;
            s += 4; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_RGB888toARGB8888(
    const vImage_Buffer *rgbSrc,
    const vImage_Buffer *aSrc,
    Pixel_8 alpha,
    const vImage_Buffer *argbDest,
    bool premultiply,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(rgbSrc, 3);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(argbDest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(rgbSrc, argbDest);
    if (err != kvImageNoError) return err;
    if (aSrc) {
        err = vimg_check_buf(aSrc, 1);
        if (err != kvImageNoError) return err;
        err = vimg_check_same_size(aSrc, argbDest);
        if (err != kvImageNoError) return err;
    }

    for (vImagePixelCount y = 0; y < rgbSrc->height; y++) {
        const uint8_t *s = (const uint8_t *)rgbSrc->data + (size_t)y * rgbSrc->rowBytes;
        const uint8_t *ap = aSrc ? ((const uint8_t *)aSrc->data + (size_t)y * aSrc->rowBytes) : NULL;
        uint8_t *d = (uint8_t *)argbDest->data + (size_t)y * argbDest->rowBytes;
        for (vImagePixelCount x = 0; x < rgbSrc->width; x++) {
            unsigned a = ap ? ap[x] : alpha;
            d[0] = (uint8_t)a;
            if (premultiply) {
                d[1] = (uint8_t)((s[0] * a + 127u) / 255u);
                d[2] = (uint8_t)((s[1] * a + 127u) / 255u);
                d[3] = (uint8_t)((s[2] * a + 127u) / 255u);
            } else {
                d[1] = s[0];
                d[2] = s[1];
                d[3] = s[2];
            }
            s += 3; d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_ARGB8888toRGB888(
    const vImage_Buffer *argbSrc,
    const vImage_Buffer *rgbDest,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(argbSrc, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(rgbDest, 3);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(argbSrc, rgbDest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < argbSrc->height; y++) {
        const uint8_t *s = (const uint8_t *)argbSrc->data + (size_t)y * argbSrc->rowBytes;
        uint8_t *d = (uint8_t *)rgbDest->data + (size_t)y * rgbDest->rowBytes;
        for (vImagePixelCount x = 0; x < argbSrc->width; x++) {
            d[0] = s[1];
            d[1] = s[2];
            d[2] = s[3];
            s += 4; d += 3;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_Planar8toARGB8888(
    const vImage_Buffer *srcA,
    const vImage_Buffer *srcR,
    const vImage_Buffer *srcG,
    const vImage_Buffer *srcB,
    const vImage_Buffer *dest,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcA, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcR, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcG, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcB, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    if (srcA->width != dest->width || srcA->height != dest->height ||
        srcR->width != dest->width || srcR->height != dest->height ||
        srcG->width != dest->width || srcG->height != dest->height ||
        srcB->width != dest->width || srcB->height != dest->height)
        return kvImageBufferSizeMismatch;

    for (vImagePixelCount y = 0; y < dest->height; y++) {
        const uint8_t *pa = (const uint8_t *)srcA->data + (size_t)y * srcA->rowBytes;
        const uint8_t *pr = (const uint8_t *)srcR->data + (size_t)y * srcR->rowBytes;
        const uint8_t *pg = (const uint8_t *)srcG->data + (size_t)y * srcG->rowBytes;
        const uint8_t *pb = (const uint8_t *)srcB->data + (size_t)y * srcB->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            d[0] = pa[x]; d[1] = pr[x]; d[2] = pg[x]; d[3] = pb[x];
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_ARGB8888toPlanar8(
    const vImage_Buffer *srcARGB,
    const vImage_Buffer *destA,
    const vImage_Buffer *destR,
    const vImage_Buffer *destG,
    const vImage_Buffer *destB,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcARGB, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destA, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destR, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destG, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(destB, 1);
    if (err != kvImageNoError) return err;
    if (destA->width != srcARGB->width || destA->height != srcARGB->height ||
        destR->width != srcARGB->width || destR->height != srcARGB->height ||
        destG->width != srcARGB->width || destG->height != srcARGB->height ||
        destB->width != srcARGB->width || destB->height != srcARGB->height)
        return kvImageBufferSizeMismatch;

    for (vImagePixelCount y = 0; y < srcARGB->height; y++) {
        const uint8_t *s = (const uint8_t *)srcARGB->data + (size_t)y * srcARGB->rowBytes;
        uint8_t *pa = (uint8_t *)destA->data + (size_t)y * destA->rowBytes;
        uint8_t *pr = (uint8_t *)destR->data + (size_t)y * destR->rowBytes;
        uint8_t *pg = (uint8_t *)destG->data + (size_t)y * destG->rowBytes;
        uint8_t *pb = (uint8_t *)destB->data + (size_t)y * destB->rowBytes;
        for (vImagePixelCount x = 0; x < srcARGB->width; x++) {
            pa[x] = s[0]; pr[x] = s[1]; pg[x] = s[2]; pb[x] = s[3];
            s += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_Planar8toPlanarF(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    Pixel_F maxFloat,
    Pixel_F minFloat,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    float scale = (maxFloat - minFloat) / 255.0f;
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        float *d = (float *)((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
        for (vImagePixelCount x = 0; x < src->width; x++) {
            d[x] = minFloat + (float)s[x] * scale;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_PlanarFtoPlanar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    Pixel_F maxFloat,
    Pixel_F minFloat,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    double span = (double)maxFloat - (double)minFloat;
    double inv_span = (span != 0.0) ? (255.0 / span) : 0.0;
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const float *s = (const float *)((const uint8_t *)src->data + (size_t)y * src->rowBytes);
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            double v = ((double)s[x] - (double)minFloat) * inv_span;
            d[x] = vimg_clamp_u8_double(v);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_PlanarFtoARGB8888(
    const vImage_Buffer *srcA,
    const vImage_Buffer *srcR,
    const vImage_Buffer *srcG,
    const vImage_Buffer *srcB,
    const vImage_Buffer *dest,
    const Pixel_FFFF maxFloat,
    const Pixel_FFFF minFloat,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(srcA, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcR, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcG, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(srcB, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;

    double inv[4];
    for (int c = 0; c < 4; c++) {
        double span = (double)maxFloat[c] - (double)minFloat[c];
        inv[c] = (span != 0.0) ? (255.0 / span) : 0.0;
    }
    for (vImagePixelCount y = 0; y < dest->height; y++) {
        const float *pa = (const float *)((const uint8_t *)srcA->data + (size_t)y * srcA->rowBytes);
        const float *pr = (const float *)((const uint8_t *)srcR->data + (size_t)y * srcR->rowBytes);
        const float *pg = (const float *)((const uint8_t *)srcG->data + (size_t)y * srcG->rowBytes);
        const float *pb = (const float *)((const uint8_t *)srcB->data + (size_t)y * srcB->rowBytes);
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < dest->width; x++) {
            d[0] = vimg_clamp_u8_double(((double)pa[x] - (double)minFloat[0]) * inv[0]);
            d[1] = vimg_clamp_u8_double(((double)pr[x] - (double)minFloat[1]) * inv[1]);
            d[2] = vimg_clamp_u8_double(((double)pg[x] - (double)minFloat[2]) * inv[2]);
            d[3] = vimg_clamp_u8_double(((double)pb[x] - (double)minFloat[3]) * inv[3]);
            d += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_ARGB8888toPlanarF(
    const vImage_Buffer *src,
    const vImage_Buffer *alpha,
    const vImage_Buffer *red,
    const vImage_Buffer *green,
    const vImage_Buffer *blue,
    const Pixel_FFFF maxFloat,
    const Pixel_FFFF minFloat,
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(alpha, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(red, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(green, sizeof(float));
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(blue, sizeof(float));
    if (err != kvImageNoError) return err;

    float scale[4];
    for (int c = 0; c < 4; c++) scale[c] = (maxFloat[c] - minFloat[c]) / 255.0f;
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        float *pa = (float *)((uint8_t *)alpha->data + (size_t)y * alpha->rowBytes);
        float *pr = (float *)((uint8_t *)red->data + (size_t)y * red->rowBytes);
        float *pg = (float *)((uint8_t *)green->data + (size_t)y * green->rowBytes);
        float *pb = (float *)((uint8_t *)blue->data + (size_t)y * blue->rowBytes);
        for (vImagePixelCount x = 0; x < src->width; x++) {
            pa[x] = minFloat[0] + (float)s[0] * scale[0];
            pr[x] = minFloat[1] + (float)s[1] * scale[1];
            pg[x] = minFloat[2] + (float)s[2] * scale[2];
            pb[x] = minFloat[3] + (float)s[3] * scale[3];
            s += 4;
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_16Uto8(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 2);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint16_t *s = (const uint16_t *)((const uint8_t *)src->data + (size_t)y * src->rowBytes);
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            d[x] = (uint8_t)(((uint32_t)s[x] * 255u + 32767u) / 65535u);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_8to16U(const vImage_Buffer *src,
                                  const vImage_Buffer *dest,
                                  vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 1);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 2);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint16_t *d = (uint16_t *)((uint8_t *)dest->data + (size_t)y * dest->rowBytes);
        for (vImagePixelCount x = 0; x < src->width; x++) {
            d[x] = (uint16_t)((uint32_t)s[x] * 257u);
        }
    }
    return kvImageNoError;
}

vImage_Error vImageConvert_Planar16UtoPlanar8(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags) {
    return vImageConvert_16Uto8(src, dest, flags);
}

vImage_Error vImageConvert_Planar8toPlanar16U(const vImage_Buffer *src,
                                              const vImage_Buffer *dest,
                                              vImage_Flags flags) {
    return vImageConvert_8to16U(src, dest, flags);
}

vImage_Error vImageTableLookUp_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const Pixel_8 alphaTable[256],
    const Pixel_8 redTable[256],
    const Pixel_8 greenTable[256],
    const Pixel_8 blueTable[256],
    vImage_Flags flags) {
    (void)flags;
    vImage_Error err = vimg_check_buf(src, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_buf(dest, 4);
    if (err != kvImageNoError) return err;
    err = vimg_check_same_size(src, dest);
    if (err != kvImageNoError) return err;

    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + (size_t)y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            d[0] = alphaTable ? alphaTable[s[0]] : s[0];
            d[1] = redTable   ? redTable[s[1]]   : s[1];
            d[2] = greenTable ? greenTable[s[2]] : s[2];
            d[3] = blueTable  ? blueTable[s[3]]  : s[3];
            s += 4; d += 4;
        }
    }
    return kvImageNoError;
}
