/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room CELM bitmap and Deepmap2 (dmp2 / KCBC) decoder for EdenOS CoreUI.
 * References: Docs/specs/coreui-car.md §3.4, Docs/specs/coreui-deepmap2.md.
 */

#include "deepmap2.h"
#include "lzfse.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define CELM_TAG_LE 0x43454c4du /* "MLEC" on disk -> "CELM" */
#define KCBC_TAG_LE 0x4342434bu /* "KCBC" */
#define DMP2_TAG_LE 0x32706d64u /* "dmp2" */

#define CUI_MAX_DIM 16384u
#define CUI_MAX_PIXELS_BYTES (256u * 1024u * 1024u)

static inline uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

static inline void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

void cui_bitmap_free(cui_bitmap_t *bmp) {
    if (!bmp) {
        return;
    }
    free(bmp->pixels);
    memset(bmp, 0, sizeof(*bmp));
}

static bool pixfmt_info(cui_pixfmt_t fmt, uint32_t *out_comps,
                        uint32_t *out_bpc) {
    switch (fmt) {
    case CUI_PIXFMT_GRAY8:
        *out_comps = 1u;
        *out_bpc = 1u;
        return true;
    case CUI_PIXFMT_GA8:
        *out_comps = 2u;
        *out_bpc = 1u;
        return true;
    case CUI_PIXFMT_BGR8:
        *out_comps = 3u;
        *out_bpc = 1u;
        return true;
    case CUI_PIXFMT_BGRA8:
        *out_comps = 4u;
        *out_bpc = 1u;
        return true;
    case CUI_PIXFMT_GA16:
        *out_comps = 2u;
        *out_bpc = 2u;
        return true;
    case CUI_PIXFMT_BGRA16:
        *out_comps = 4u;
        *out_bpc = 2u;
        return true;
    default:
        return false;
    }
}

static cui_pixfmt_t dmp2_code_to_pixfmt(uint8_t code) {
    switch (code) {
    case 1u:  return CUI_PIXFMT_GRAY8;
    case 2u:  return CUI_PIXFMT_GA8;
    case 3u:  return CUI_PIXFMT_BGR8;
    case 4u:  return CUI_PIXFMT_BGRA8;
    case 20u: return CUI_PIXFMT_BGRA16;
    default:  return CUI_PIXFMT_UNKNOWN;
    }
}

static bool check_image_size(uint32_t w, uint32_t h, uint32_t bpp,
                             size_t *out_total) {
    if (w == 0u || h == 0u || w > CUI_MAX_DIM || h > CUI_MAX_DIM || bpp == 0u) {
        return false;
    }
    uint64_t total = (uint64_t)w * (uint64_t)h * (uint64_t)bpp;
    if (total > CUI_MAX_PIXELS_BYTES) {
        return false;
    }
    *out_total = (size_t)total;
    return true;
}

static inline uint8_t clamp_u8(int v) {
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (uint8_t)v;
}

static inline uint16_t wide_sample_to_u16(int sample) {
    if (sample <= 0) return 0u;
    int scaled = (sample * 10000 + 256) / 512;
    if (scaled > 10000) scaled = 10000;
    return (uint16_t)scaled;
}

static inline uint16_t wide_alpha_to_u16(uint8_t a) {
    int scaled = ((int)a * 10000 + 127) / 255;
    if (scaled > 10000) scaled = 10000;
    return (uint16_t)scaled;
}

/* =========================================================================
 * Deepmap2 Method 2 (Default): Predictive + YCoCg-R
 * ========================================================================= */

static cui_img_status_t dmp2_decode_default_segment(const uint8_t *seg,
                                                    size_t seg_len,
                                                    uint32_t width,
                                                    cui_pixfmt_t fmt,
                                                    uint8_t **io_pixels,
                                                    size_t *io_len,
                                                    size_t *io_cap,
                                                    uint32_t *io_rows) {
    uint32_t comps = 0u, bpc = 0u;
    if (!pixfmt_info(fmt, &comps, &bpc)) {
        return CUI_IMG_ERR_UNSUPPORTED;
    }
    bool has_alpha = (fmt == CUI_PIXFMT_GA8 || fmt == CUI_PIXFMT_BGRA8 ||
                      fmt == CUI_PIXFMT_BGRA16);
    uint32_t res_comps = comps - (has_alpha ? 1u : 0u);
    if (res_comps == 0u) {
        return CUI_IMG_ERR_CORRUPT;
    }

    /* Bytes per row in decoded segment:
     *   alpha (width if has_alpha) + predictor (1) +
     *   high residuals (width * res_comps) + low residuals (width * res_comps)
     */
    size_t row_bytes = (has_alpha ? (size_t)width : 0u) + 1u +
                       2u * (size_t)width * (size_t)res_comps;
    if (row_bytes == 0u || seg_len < row_bytes || (seg_len % row_bytes) >= 16u) {
        return CUI_IMG_ERR_CORRUPT;
    }

    uint32_t seg_rows = (uint32_t)(seg_len / row_bytes);
    size_t alpha_size = has_alpha ? (size_t)width * (size_t)seg_rows : 0u;
    size_t pred_size = (size_t)seg_rows;
    size_t plane_size = (size_t)width * (size_t)seg_rows * (size_t)res_comps;

    const uint8_t *alpha_plane = has_alpha ? seg : NULL;
    const uint8_t *preds = seg + alpha_size;
    const uint8_t *hi_plane = preds + pred_size;
    const uint8_t *lo_plane = hi_plane + plane_size;

    int32_t *recon = (int32_t *)calloc((size_t)width * (size_t)seg_rows *
                                           (size_t)res_comps,
                                       sizeof(int32_t));
    if (!recon) {
        return CUI_IMG_ERR_NO_MEM;
    }

    for (uint32_t y = 0; y < seg_rows; y++) {
        uint8_t pred = preds[y];
        for (uint32_t x = 0; x < width; x++) {
            size_t base = ((size_t)y * (size_t)width + (size_t)x) * (size_t)res_comps;
            for (uint32_t c = 0; c < res_comps; c++) {
                uint32_t enc = (uint32_t)lo_plane[base + c] |
                               ((uint32_t)hi_plane[base + c] << 8);
                int32_t mag = (int32_t)(enc >> 1);
                int32_t res = (enc & 1u) ? -mag : mag;

                int32_t left = (x > 0u)
                                   ? recon[base - (size_t)res_comps + c]
                                   : 0;
                int32_t up = (y > 0u)
                                 ? recon[base - (size_t)width * (size_t)res_comps + c]
                                 : 0;

                int32_t pval = 0;
                switch (pred) {
                case 0u:
                    pval = 0;
                    break;
                case 1u:
                    if (x == 0u) {
                        pval = up;
                    } else if (y == 0u) {
                        pval = left;
                    } else {
                        int32_t l0 = recon[base - (size_t)res_comps];
                        int32_t u0 = recon[base - (size_t)width * (size_t)res_comps];
                        int32_t ul0 =
                            recon[base - (size_t)width * (size_t)res_comps -
                                  (size_t)res_comps];
                        int32_t du = u0 > ul0 ? (u0 - ul0) : (ul0 - u0);
                        int32_t dl = l0 > ul0 ? (l0 - ul0) : (ul0 - l0);
                        pval = (du > dl) ? left : up;
                    }
                    break;
                case 2u:
                    pval = left;
                    break;
                case 3u:
                    pval = up;
                    break;
                case 4u:
                    pval = (left + up + 1) >> 1;
                    break;
                default:
                    free(recon);
                    return CUI_IMG_ERR_CORRUPT;
                }
                recon[base + c] = res + pval;
            }
        }
    }

    uint32_t bpp = comps * bpc;
    size_t add_bytes = (size_t)width * (size_t)seg_rows * (size_t)bpp;
    if (*io_len + add_bytes > *io_cap) {
        size_t new_cap = *io_len + add_bytes;
        uint8_t *nb = (uint8_t *)realloc(*io_pixels, new_cap);
        if (!nb) {
            free(recon);
            return CUI_IMG_ERR_NO_MEM;
        }
        *io_pixels = nb;
        *io_cap = new_cap;
    }

    uint8_t *out = *io_pixels + *io_len;
    for (uint32_t y = 0; y < seg_rows; y++) {
        for (uint32_t x = 0; x < width; x++) {
            size_t px_idx = (size_t)y * (size_t)width + (size_t)x;
            size_t base = px_idx * (size_t)res_comps;
            uint8_t a = has_alpha ? alpha_plane[px_idx] : 255u;

            if (fmt == CUI_PIXFMT_GRAY8) {
                *out++ = clamp_u8(recon[base]);
            } else if (fmt == CUI_PIXFMT_GA8) {
                *out++ = clamp_u8(recon[base]);
                *out++ = a;
            } else if (fmt == CUI_PIXFMT_BGR8 || fmt == CUI_PIXFMT_BGRA8) {
                int32_t Y = recon[base + 0];
                int32_t Co = recon[base + 1];
                int32_t Cg = recon[base + 2];
                int32_t t = Y - (Cg / 2);
                int32_t g = t + Cg;
                int32_t b = t - (Co / 2);
                int32_t r = b + Co;
                *out++ = clamp_u8(b);
                *out++ = clamp_u8(g);
                *out++ = clamp_u8(r);
                if (fmt == CUI_PIXFMT_BGRA8) {
                    *out++ = a;
                }
            } else if (fmt == CUI_PIXFMT_BGRA16) {
                int32_t Y = recon[base + 0];
                int32_t Co = recon[base + 1];
                int32_t Cg = recon[base + 2];
                int32_t t = Y - (Cg / 2);
                int32_t g = t + Cg;
                int32_t b = t - (Co / 2);
                int32_t r = b + Co;
                wr_le16(out + 0, wide_sample_to_u16(b));
                wr_le16(out + 2, wide_sample_to_u16(g));
                wr_le16(out + 4, wide_sample_to_u16(r));
                wr_le16(out + 6, wide_alpha_to_u16(a));
                out += 8;
            }
        }
    }

    free(recon);
    *io_len += add_bytes;
    *io_rows += seg_rows;
    return CUI_IMG_OK;
}

/* =========================================================================
 * Single `dmp2` Container Decoder
 * ========================================================================= */

static cui_img_status_t decode_single_dmp2(const uint8_t *data, size_t len,
                                           cui_bitmap_t *out_bmp) {
    if (len < 32u) {
        return CUI_IMG_ERR_TRUNCATED;
    }
    uint32_t container_ver = rd_le32(data + 0);
    /* offset 4: outer_encoding (observed 2) */
    uint64_t declared_len = rd_le64(data + 8);
    uint32_t magic = rd_le32(data + 16);

    if (container_ver != 1u || magic != DMP2_TAG_LE) {
        return CUI_IMG_ERR_BAD_MAGIC;
    }

    /* Limit effective end to available buffer (accommodating both offset-8 and offset-16 length conventions). */
    size_t max_end = len;
    if (declared_len <= len - 8u && declared_len >= 20u) {
        /* If declared_len + 16 <= len, check which boundary matches the actual buffer. */
        if (declared_len + 16u == len) {
            max_end = (size_t)(declared_len + 16u);
        } else if (declared_len + 8u == len) {
            max_end = (size_t)(declared_len + 8u);
        }
    }

    uint8_t method = data[20];
    uint8_t blob_ver = data[21];
    /* data[22] reserved/observed 0x0a */
    uint8_t pix_code = data[23];
    uint32_t width = rd_le16(data + 24);
    uint32_t height = rd_le16(data + 26);

    if (blob_ver != 1u) {
        return CUI_IMG_ERR_UNSUPPORTED;
    }
    cui_pixfmt_t fmt = dmp2_code_to_pixfmt(pix_code);
    uint32_t comps = 0u, bpc = 0u;
    if (!pixfmt_info(fmt, &comps, &bpc)) {
        return CUI_IMG_ERR_UNSUPPORTED;
    }
    uint32_t bpp = comps * bpc;
    size_t expected_bytes = 0u;
    if (!check_image_size(width, height, bpp, &expected_bytes)) {
        return CUI_IMG_ERR_CORRUPT;
    }

    if (method == 1u) {
        /* Raw */
        if (max_end - 28u < expected_bytes) {
            return CUI_IMG_ERR_TRUNCATED;
        }
        uint8_t *px = (uint8_t *)malloc(expected_bytes);
        if (!px) {
            return CUI_IMG_ERR_NO_MEM;
        }
        memcpy(px, data + 28u, expected_bytes);
        out_bmp->width = width;
        out_bmp->height = height;
        out_bmp->bytes_per_pixel = bpp;
        out_bmp->bytes_per_row = width * bpp;
        out_bmp->format = fmt;
        out_bmp->compression_id = 11u;
        out_bmp->pixels = px;
        out_bmp->pixels_len = expected_bytes;
        return CUI_IMG_OK;
    }

    if (method == 2u) {
        /* Default (predictive + YCoCg-R) across 1+ compressed segments */
        size_t pos = 28u;
        uint8_t *px = NULL;
        size_t px_len = 0u, px_cap = 0u;
        uint32_t total_rows = 0u;

        while (pos + 4u <= max_end) {
            uint32_t seg_clen = rd_le32(data + pos);
            pos += 4u;
            if (seg_clen == 0u || seg_clen > max_end - pos) {
                free(px);
                return CUI_IMG_ERR_TRUNCATED;
            }
            uint8_t *dec = NULL;
            size_t dec_len = 0u;
            cui_comp_status_t cst =
                cui_decompress_auto_alloc(data + pos, seg_clen,
                                          expected_bytes * 2u, &dec, &dec_len);
            if (cst != CUI_COMP_OK) {
                free(px);
                return CUI_IMG_ERR_CORRUPT;
            }
            cui_img_status_t ist = dmp2_decode_default_segment(
                dec, dec_len, width, fmt, &px, &px_len, &px_cap, &total_rows);
            free(dec);
            if (ist != CUI_IMG_OK) {
                free(px);
                return ist;
            }
            pos += seg_clen;
        }

        if (total_rows == 0u || !px) {
            free(px);
            return CUI_IMG_ERR_CORRUPT;
        }
        out_bmp->width = width;
        out_bmp->height = total_rows;
        out_bmp->bytes_per_pixel = bpp;
        out_bmp->bytes_per_row = width * bpp;
        out_bmp->format = fmt;
        out_bmp->compression_id = 11u;
        out_bmp->pixels = px;
        out_bmp->pixels_len = px_len;
        return CUI_IMG_OK;
    }

    if (method == 3u) {
        /* Lossless: 1+ LZFSE/LZVN compressed segments concatenated row-wise */
        size_t pos = 28u;
        uint8_t *px = (uint8_t *)malloc(expected_bytes);
        if (!px) {
            return CUI_IMG_ERR_NO_MEM;
        }
        size_t px_len = 0u;
        size_t px_cap = expected_bytes;

        while (pos + 4u <= max_end) {
            uint32_t seg_clen = rd_le32(data + pos);
            pos += 4u;
            if (seg_clen == 0u || seg_clen > max_end - pos) {
                free(px);
                return CUI_IMG_ERR_TRUNCATED;
            }
            uint8_t *dec = NULL;
            size_t dec_len = 0u;
            cui_comp_status_t cst = cui_decompress_auto_alloc(
                data + pos, seg_clen, expected_bytes, &dec, &dec_len);
            if (cst != CUI_COMP_OK) {
                free(px);
                return CUI_IMG_ERR_CORRUPT;
            }
            if (px_len + dec_len > px_cap) {
                size_t ncap = px_len + dec_len;
                uint8_t *nb = (uint8_t *)realloc(px, ncap);
                if (!nb) {
                    free(dec);
                    free(px);
                    return CUI_IMG_ERR_NO_MEM;
                }
                px = nb;
                px_cap = ncap;
            }
            memcpy(px + px_len, dec, dec_len);
            px_len += dec_len;
            free(dec);
            pos += seg_clen;
        }

        uint32_t row_stride = width * bpp;
        if (px_len == 0u || (px_len % row_stride) != 0u) {
            free(px);
            return CUI_IMG_ERR_CORRUPT;
        }
        out_bmp->width = width;
        out_bmp->height = (uint32_t)(px_len / row_stride);
        out_bmp->bytes_per_pixel = bpp;
        out_bmp->bytes_per_row = row_stride;
        out_bmp->format = fmt;
        out_bmp->compression_id = 11u;
        out_bmp->pixels = px;
        out_bmp->pixels_len = px_len;
        return CUI_IMG_OK;
    }

    if (method == 4u) {
        /* Palette */
        uint32_t desc = rd_le32(data + 28);
        uint32_t pal_count = desc & 0xffffu;
        uint32_t pal_comps = (desc >> 16) & 0xffffu;
        if (pal_count == 0u || pal_count > 256u || pal_comps > comps) {
            return CUI_IMG_ERR_CORRUPT;
        }
        size_t pal_bytes = (size_t)pal_count * (size_t)bpp;
        if (32u + pal_bytes + 4u > max_end) {
            return CUI_IMG_ERR_TRUNCATED;
        }
        const uint8_t *palette = data + 32u;
        uint32_t idx_clen = rd_le32(data + 32u + pal_bytes);
        size_t idx_off = 32u + pal_bytes + 4u;
        if (idx_clen == 0u || idx_clen > max_end - idx_off) {
            return CUI_IMG_ERR_TRUNCATED;
        }

        uint32_t non_pal_comps = comps - pal_comps;
        size_t npixels = (size_t)width * (size_t)height;
        size_t need_dec = npixels * ((size_t)non_pal_comps * (size_t)bpc + 1u);

        uint8_t *dec = NULL;
        size_t dec_len = 0u;
        cui_comp_status_t cst = cui_decompress_auto_alloc(
            data + idx_off, idx_clen, need_dec, &dec, &dec_len);
        if (cst != CUI_COMP_OK || dec_len < need_dec) {
            free(dec);
            return CUI_IMG_ERR_CORRUPT;
        }

        uint8_t *px = (uint8_t *)malloc(expected_bytes);
        if (!px) {
            free(dec);
            return CUI_IMG_ERR_NO_MEM;
        }

        const uint8_t *idx_plane = dec + npixels * (size_t)non_pal_comps * (size_t)bpc;
        for (size_t i = 0; i < npixels; i++) {
            uint8_t pidx = idx_plane[i];
            if (pidx >= pal_count) {
                free(dec);
                free(px);
                return CUI_IMG_ERR_CORRUPT;
            }
            uint8_t *dst = px + i * (size_t)bpp;
            const uint8_t *pe = palette + (size_t)pidx * (size_t)bpp;
            memcpy(dst, pe, (size_t)pal_comps * (size_t)bpc);
            for (uint32_t c = 0; c < non_pal_comps; c++) {
                const uint8_t *plane = dec + (size_t)c * npixels * (size_t)bpc;
                memcpy(dst + ((size_t)pal_comps + (size_t)c) * (size_t)bpc,
                       plane + i * (size_t)bpc, (size_t)bpc);
            }
        }

        free(dec);
        out_bmp->width = width;
        out_bmp->height = height;
        out_bmp->bytes_per_pixel = bpp;
        out_bmp->bytes_per_row = width * bpp;
        out_bmp->format = fmt;
        out_bmp->compression_id = 11u;
        out_bmp->pixels = px;
        out_bmp->pixels_len = expected_bytes;
        return CUI_IMG_OK;
    }

    return CUI_IMG_ERR_UNSUPPORTED;
}

cui_img_status_t cui_deepmap2_decode(const uint8_t *data, size_t len,
                                     cui_bitmap_t *out_bmp) {
    if (!data || !out_bmp) {
        return CUI_IMG_ERR_INVALID_ARG;
    }
    memset(out_bmp, 0, sizeof(*out_bmp));
    if (len < 20u) {
        return CUI_IMG_ERR_TRUNCATED;
    }

    if (rd_le32(data) == KCBC_TAG_LE) {
        size_t pos = 0u;
        uint8_t *accum = NULL;
        size_t accum_len = 0u;
        uint32_t total_rows = 0u;
        uint32_t width = 0u;
        uint32_t bpp = 0u;
        cui_pixfmt_t fmt = CUI_PIXFMT_UNKNOWN;

        while (pos < len) {
            if (len - pos < 20u || rd_le32(data + pos) != KCBC_TAG_LE) {
                free(accum);
                return CUI_IMG_ERR_CORRUPT;
            }
            uint32_t chunk_len = rd_le32(data + pos + 16);
            pos += 20u;
            if (chunk_len == 0u || chunk_len > len - pos) {
                free(accum);
                return CUI_IMG_ERR_TRUNCATED;
            }

            cui_bitmap_t chunk_bmp;
            cui_img_status_t st =
                decode_single_dmp2(data + pos, chunk_len, &chunk_bmp);
            if (st != CUI_IMG_OK) {
                free(accum);
                return st;
            }

            if (width == 0u) {
                width = chunk_bmp.width;
                bpp = chunk_bmp.bytes_per_pixel;
                fmt = chunk_bmp.format;
            } else if (chunk_bmp.width != width ||
                       chunk_bmp.bytes_per_pixel != bpp ||
                       chunk_bmp.format != fmt) {
                cui_bitmap_free(&chunk_bmp);
                free(accum);
                return CUI_IMG_ERR_CORRUPT;
            }

            uint8_t *nb = (uint8_t *)realloc(accum, accum_len + chunk_bmp.pixels_len);
            if (!nb) {
                cui_bitmap_free(&chunk_bmp);
                free(accum);
                return CUI_IMG_ERR_NO_MEM;
            }
            accum = nb;
            memcpy(accum + accum_len, chunk_bmp.pixels, chunk_bmp.pixels_len);
            accum_len += chunk_bmp.pixels_len;
            total_rows += chunk_bmp.height;
            cui_bitmap_free(&chunk_bmp);
            pos += chunk_len;
        }

        if (!accum || total_rows == 0u) {
            free(accum);
            return CUI_IMG_ERR_CORRUPT;
        }
        out_bmp->width = width;
        out_bmp->height = total_rows;
        out_bmp->bytes_per_pixel = bpp;
        out_bmp->bytes_per_row = width * bpp;
        out_bmp->format = fmt;
        out_bmp->compression_id = 11u;
        out_bmp->pixels = accum;
        out_bmp->pixels_len = accum_len;
        return CUI_IMG_OK;
    }

    return decode_single_dmp2(data, len, out_bmp);
}

/* =========================================================================
 * CELM Wrapper Dispatcher
 * ========================================================================= */

static cui_img_status_t decode_kcbc_lzfse(const uint8_t *data, size_t len,
                                          size_t expected_bytes,
                                          uint8_t **out_buf, size_t *out_len) {
    uint8_t *accum = NULL;
    size_t accum_len = 0u;
    size_t pos = 0u;

    while (pos < len) {
        if (len - pos < 20u || rd_le32(data + pos) != KCBC_TAG_LE) {
            free(accum);
            return CUI_IMG_ERR_CORRUPT;
        }
        uint32_t chunk_len = rd_le32(data + pos + 16);
        pos += 20u;
        if (chunk_len == 0u || chunk_len > len - pos) {
            free(accum);
            return CUI_IMG_ERR_TRUNCATED;
        }

        uint8_t *dec = NULL;
        size_t dec_len = 0u;
        cui_comp_status_t cst = cui_decompress_auto_alloc(
            data + pos, chunk_len, expected_bytes, &dec, &dec_len);
        if (cst != CUI_COMP_OK) {
            free(accum);
            return CUI_IMG_ERR_CORRUPT;
        }
        uint8_t *nb = (uint8_t *)realloc(accum, accum_len + dec_len);
        if (!nb) {
            free(dec);
            free(accum);
            return CUI_IMG_ERR_NO_MEM;
        }
        accum = nb;
        memcpy(accum + accum_len, dec, dec_len);
        accum_len += dec_len;
        free(dec);
        pos += chunk_len;
    }

    *out_buf = accum;
    *out_len = accum_len;
    return accum ? CUI_IMG_OK : CUI_IMG_ERR_CORRUPT;
}

static cui_img_status_t decode_zlib(const uint8_t *src, size_t src_len,
                                    size_t expected_bytes,
                                    uint8_t **out_buf, size_t *out_len) {
    uint8_t *buf = (uint8_t *)malloc(expected_bytes ? expected_bytes : 1u);
    if (!buf) {
        return CUI_IMG_ERR_NO_MEM;
    }
    uLongf dest_len = (uLongf)expected_bytes;
    int zrc = uncompress(buf, &dest_len, src, (uLong)src_len);
    if (zrc != Z_OK) {
        free(buf);
        return CUI_IMG_ERR_CORRUPT;
    }
    *out_buf = buf;
    *out_len = (size_t)dest_len;
    return CUI_IMG_OK;
}

cui_img_status_t cui_celm_decode(const uint8_t *payload, size_t payload_len,
                                 uint32_t csi_width, uint32_t csi_height,
                                 cui_pixfmt_t csi_pixfmt,
                                 cui_bitmap_t *out_bmp) {
    if (!payload || !out_bmp) {
        return CUI_IMG_ERR_INVALID_ARG;
    }
    memset(out_bmp, 0, sizeof(*out_bmp));
    if (payload_len < 16u) {
        return CUI_IMG_ERR_TRUNCATED;
    }
    if (rd_le32(payload) != CELM_TAG_LE) {
        return CUI_IMG_ERR_BAD_MAGIC;
    }

    /* payload + 4: version/flags */
    uint32_t comp_id = rd_le32(payload + 8);
    uint32_t field12 = rd_le32(payload + 12);
    const uint8_t *enc = payload + 16u;
    size_t avail_enc = payload_len - 16u;

    /*
     * When the encoded stream begins with "KCBC", field12 holds the KCBC chunk
     * count rather than a byte length; the chunks occupy the remaining payload.
     */
    bool is_kcbc = (avail_enc >= 20u && rd_le32(enc) == KCBC_TAG_LE);
    uint32_t data_len = is_kcbc ? (uint32_t)avail_enc : field12;
    if (!is_kcbc && data_len > avail_enc) {
        return CUI_IMG_ERR_TRUNCATED;
    }

    if (comp_id == 11u) {
        /* Deepmap2 carries its own width/height/format inside dmp2/KCBC. */
        return cui_deepmap2_decode(enc, data_len, out_bmp);
    }

    uint32_t comps = 0u, bpc = 0u;
    if (!pixfmt_info(csi_pixfmt, &comps, &bpc)) {
        return CUI_IMG_ERR_UNSUPPORTED;
    }
    uint32_t bpp = comps * bpc;
    size_t expected_bytes = 0u;
    if (!check_image_size(csi_width, csi_height, bpp, &expected_bytes)) {
        return CUI_IMG_ERR_CORRUPT;
    }

    uint8_t *px = NULL;
    size_t px_len = 0u;

    if (comp_id == 0u) {
        /* Uncompressed */
        if (data_len < expected_bytes) {
            return CUI_IMG_ERR_TRUNCATED;
        }
        px = (uint8_t *)malloc(expected_bytes);
        if (!px) {
            return CUI_IMG_ERR_NO_MEM;
        }
        memcpy(px, enc, expected_bytes);
        px_len = expected_bytes;
    } else if (comp_id == 2u) {
        /* Zlib */
        cui_img_status_t st =
            decode_zlib(enc, data_len, expected_bytes, &px, &px_len);
        if (st != CUI_IMG_OK) {
            return st;
        }
    } else if (comp_id == 3u || comp_id == 4u) {
        /* LZVN (3) or LZFSE (4), direct or KCBC-chunked */
        if (data_len >= 20u && rd_le32(enc) == KCBC_TAG_LE) {
            cui_img_status_t st = decode_kcbc_lzfse(
                enc, data_len, expected_bytes, &px, &px_len);
            if (st != CUI_IMG_OK) {
                return st;
            }
        } else {
            cui_comp_status_t cst = cui_decompress_auto_alloc(
                enc, data_len, expected_bytes, &px, &px_len);
            if (cst != CUI_COMP_OK) {
                return CUI_IMG_ERR_CORRUPT;
            }
        }
    } else {
        return CUI_IMG_ERR_UNSUPPORTED;
    }

    if (px_len < expected_bytes) {
        free(px);
        return CUI_IMG_ERR_TRUNCATED;
    }

    out_bmp->width = csi_width;
    out_bmp->height = csi_height;
    out_bmp->bytes_per_pixel = bpp;
    out_bmp->bytes_per_row = csi_width * bpp;
    out_bmp->format = csi_pixfmt;
    out_bmp->compression_id = comp_id;
    out_bmp->pixels = px;
    out_bmp->pixels_len = px_len;
    return CUI_IMG_OK;
}
