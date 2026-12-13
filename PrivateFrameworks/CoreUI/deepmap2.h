/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room CELM bitmap and Deepmap2 (dmp2 / KCBC) decoder for EdenOS CoreUI.
 * References: Docs/specs/coreui-car.md §3.4, Docs/specs/coreui-deepmap2.md.
 */

#ifndef EDEN_COREUI_DEEPMAP2_H
#define EDEN_COREUI_DEEPMAP2_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CUI_IMG_OK = 0,
    CUI_IMG_ERR_INVALID_ARG = -1,
    CUI_IMG_ERR_TRUNCATED = -2,
    CUI_IMG_ERR_BAD_MAGIC = -3,
    CUI_IMG_ERR_UNSUPPORTED = -4,
    CUI_IMG_ERR_CORRUPT = -5,
    CUI_IMG_ERR_NO_MEM = -6
} cui_img_status_t;

typedef enum {
    CUI_PIXFMT_UNKNOWN = 0,
    CUI_PIXFMT_GRAY8 = 1,   /* 1 byte/px: G */
    CUI_PIXFMT_GA8 = 2,     /* 2 bytes/px: G, A */
    CUI_PIXFMT_BGR8 = 3,    /* 3 bytes/px: B, G, R */
    CUI_PIXFMT_BGRA8 = 4,   /* 4 bytes/px: B, G, R, A (CSI 'ARGB') */
    CUI_PIXFMT_GA16 = 5,    /* 4 bytes/px: G16, A16 */
    CUI_PIXFMT_BGRA16 = 20  /* 8 bytes/px: wide 16-bit 4-component (CSI 'RGBW') */
} cui_pixfmt_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t bytes_per_pixel;
    uint32_t bytes_per_row;
    cui_pixfmt_t format;
    uint32_t compression_id;
    uint8_t *pixels;
    size_t pixels_len;
} cui_bitmap_t;

void cui_bitmap_free(cui_bitmap_t *bmp);

/*
 * Decode a Deepmap2 payload (either a single `dmp2` container or a sequence
 * of `KCBC` chunks containing nested `dmp2` containers).
 */
cui_img_status_t cui_deepmap2_decode(const uint8_t *data, size_t len,
                                     cui_bitmap_t *out_bmp);

/*
 * Decode a complete `CELM` (`MLEC`) CSI bitmap payload.
 * `csi_width`, `csi_height`, and `csi_pixfmt` provide the dimensions and
 * format from the CSI header (used by uncompressed/rle/zip/lzvn/lzfse).
 */
cui_img_status_t cui_celm_decode(const uint8_t *payload, size_t payload_len,
                                 uint32_t csi_width, uint32_t csi_height,
                                 cui_pixfmt_t csi_pixfmt,
                                 cui_bitmap_t *out_bmp);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREUI_DEEPMAP2_H */
