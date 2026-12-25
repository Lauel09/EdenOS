/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* SLRegionWire.h -- Serialized bounded-region wire codec shared by SkyLight
 * (client serializer) and SkyLightServer (received OOL region parser).
 *
 * Wire format (little-endian 32-bit words, signed int32 coordinates):
 *   empty region: 80000000 2 7fffffff
 *   non-empty:    80000000 2 y0 { count (x0 x1)* yNext }* 2 7fffffff
 * count = 2 + 2 * runs; an empty band is count 2 with yNext advancing y.
 */
#ifndef SL_REGION_WIRE_H
#define SL_REGION_WIRE_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct sl_region_wire_rect {
    int32_t x0, y0, x1, y1;
} sl_region_wire_rect_t;

static inline uint32_t sl_region_wire_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void sl_region_wire_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

/* Observed host one-band ceiling: 510 x-runs (band count 1022) accepted,
 * 511 x-runs (band count 1024) rejected. */
#define SL_REGION_WIRE_MAX_RUNS_PER_BAND 510u

/* Parse and validate a serialized region stream. Reads no byte outside
 * [data, data + byte_len). On success returns 1; when out_rects is non-NULL
 * the caller owns *out_rects. Returns 0 and releases partial output on any
 * malformed stream (wrong header, truncation, odd/oversized count, yNext <= y,
 * x1 <= x0, extra trailing words, or missing terminator). */
static inline int sl_region_wire_parse(const void *data, size_t byte_len,
                                       sl_region_wire_rect_t **out_rects, int *out_count,
                                       int32_t out_bounds[4]) {
    if (out_rects != NULL)
        *out_rects = NULL;
    if (out_count != NULL)
        *out_count = 0;
    if (out_bounds != NULL) {
        out_bounds[0] = out_bounds[1] = out_bounds[2] = out_bounds[3] = 0;
    }
    if (data == NULL || byte_len < 12u || (byte_len & 3u) != 0u)
        return 0;
    const uint8_t *b = (const uint8_t *)data;
    size_t n = byte_len / 4u;
    if (sl_region_wire_rd32(b) != 0x80000000u || sl_region_wire_rd32(b + 4u) != 2u)
        return 0;

    uint32_t w2 = sl_region_wire_rd32(b + 8u);
    if (w2 == 0x7fffffffu)
        return n == 3u ? 1 : 0; /* empty region, with no trailing words */

    size_t pos = 3u;
    int32_t y = (int32_t)w2;
    int32_t bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    int have_bounds = 0;
    sl_region_wire_rect_t *rects = NULL;
    int count = 0, cap = 0;

    for (;;) {
        if (pos >= n)
            break; /* missing end marker */
        uint32_t countw = sl_region_wire_rd32(b + pos * 4u);
        if (countw < 2u || (countw & 1u) != 0u)
            break;
        if ((countw - 2u) / 2u > SL_REGION_WIRE_MAX_RUNS_PER_BAND)
            break;
        if ((size_t)countw > n - pos)
            break; /* count larger than remaining words */
        uint32_t ynext_u = sl_region_wire_rd32(b + (pos + (size_t)countw - 1u) * 4u);
        if (ynext_u == 0x7fffffffu) {
            if (countw != 2u || pos + 2u != n)
                break; /* bad terminator or trailing words after it */
            if (!have_bounds)
                break; /* an explicit stream must contain at least one rect */
            if (out_bounds != NULL) {
                out_bounds[0] = bx0;
                out_bounds[1] = by0;
                out_bounds[2] = bx1;
                out_bounds[3] = by1;
            }
            if (out_rects != NULL) {
                *out_rects = rects;
                if (out_count != NULL)
                    *out_count = count;
            } else {
                free(rects);
            }
            return 1;
        }

        int32_t ynext = (int32_t)ynext_u;
        if (ynext <= y)
            break; /* yNext must strictly advance (includes yNext == y) */

        int runs = (int)((countw - 2u) / 2u);
        for (int i = 0; i < runs; i++) {
            size_t p = pos + 1u + 2u * (size_t)i;
            int32_t x0 = (int32_t)sl_region_wire_rd32(b + p * 4u);
            int32_t x1 = (int32_t)sl_region_wire_rd32(b + (p + 1u) * 4u);
            if (x1 <= x0)
                goto fail; /* x1 == x0 (and reversed runs) rejected */
            if (out_rects != NULL) {
                if (count == cap) {
                    int ncap = cap ? cap * 2 : 8;
                    sl_region_wire_rect_t *np =
                        (sl_region_wire_rect_t *)realloc(rects, (size_t)ncap * sizeof(*rects));
                    if (np == NULL)
                        goto fail;
                    rects = np;
                    cap = ncap;
                }
                rects[count].x0 = x0;
                rects[count].y0 = y;
                rects[count].x1 = x1;
                rects[count].y1 = ynext;
                count++;
            }
            if (!have_bounds) {
                bx0 = x0;
                by0 = y;
                bx1 = x1;
                by1 = ynext;
                have_bounds = 1;
            } else {
                if (x0 < bx0)
                    bx0 = x0;
                if (y < by0)
                    by0 = y;
                if (x1 > bx1)
                    bx1 = x1;
                if (ynext > by1)
                    by1 = ynext;
            }
        }
        pos += (size_t)countw;
        y = ynext;
    }

fail:
    free(rects);
    return 0;
}

static inline int sl_rw_cmp_i32(const void *a, const void *b) {
    int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return (x > y) - (x < y);
}

typedef struct sl_region_wire_iv {
    int32_t x0, x1;
} sl_region_wire_iv_t;

static inline int sl_rw_cmp_iv(const void *a, const void *b) {
    const sl_region_wire_iv_t *ia = (const sl_region_wire_iv_t *)a;
    const sl_region_wire_iv_t *ib = (const sl_region_wire_iv_t *)b;
    if (ia->x0 != ib->x0)
        return (ia->x0 > ib->x0) - (ia->x0 < ib->x0);
    return (ia->x1 > ib->x1) - (ia->x1 < ib->x1);
}

typedef struct sl_region_wire_band {
    int32_t y0, y1;
    int run_count;
    int32_t *runs; /* 2 * run_count values: x0, x1, ... */
} sl_region_wire_band_t;

/* Encode a rectangle union into canonical multi-band wire bytes, including
 * explicit empty bands for vertical gaps and merged identical y-slabs.
 * Returns 1 and a malloc'd *out_bytes on success. */
static inline int sl_region_wire_encode(const sl_region_wire_rect_t *rects, int nrects,
                                        uint8_t **out_bytes, size_t *out_len) {
    if (out_bytes != NULL)
        *out_bytes = NULL;
    if (out_len != NULL)
        *out_len = 0;
    if (out_bytes == NULL || out_len == NULL)
        return 0;

    sl_region_wire_rect_t *in = NULL;
    int nin = 0;
    if (nrects > 0 && rects != NULL) {
        in = (sl_region_wire_rect_t *)malloc((size_t)nrects * sizeof(*in));
        if (in == NULL)
            return 0;
        for (int i = 0; i < nrects; i++) {
            if (rects[i].x0 < rects[i].x1 && rects[i].y0 < rects[i].y1)
                in[nin++] = rects[i];
        }
    }

    size_t nwords = 3u;
    sl_region_wire_band_t *bands = NULL;
    int nbands = 0, bcap = 0;
    int32_t *edges = NULL;
    sl_region_wire_iv_t *iv = NULL;

    if (nin == 0) {
        free(in);
        uint8_t *buf = (uint8_t *)malloc(12u);
        if (buf == NULL)
            return 0;
        sl_region_wire_wr32(buf, 0x80000000u);
        sl_region_wire_wr32(buf + 4u, 2u);
        sl_region_wire_wr32(buf + 8u, 0x7fffffffu);
        *out_bytes = buf;
        *out_len = 12u;
        return 1;
    }

    edges = (int32_t *)malloc((size_t)nin * 2u * sizeof(*edges));
    iv = (sl_region_wire_iv_t *)malloc((size_t)nin * sizeof(*iv));
    if (edges == NULL || iv == NULL)
        goto fail;

    int nedges = 0;
    for (int i = 0; i < nin; i++) {
        edges[nedges++] = in[i].y0;
        edges[nedges++] = in[i].y1;
    }
    qsort(edges, (size_t)nedges, sizeof(*edges), sl_rw_cmp_i32);
    int nuniq = 0;
    for (int i = 0; i < nedges; i++) {
        if (i == 0 || edges[i] != edges[i - 1])
            edges[nuniq++] = edges[i];
    }

    for (int e = 0; e + 1 < nuniq; e++) {
        int32_t y0 = edges[e], y1 = edges[e + 1];
        int niv = 0;
        for (int i = 0; i < nin; i++) {
            if (in[i].y0 <= y0 && in[i].y1 >= y1) {
                iv[niv].x0 = in[i].x0;
                iv[niv].x1 = in[i].x1;
                niv++;
            }
        }
        qsort(iv, (size_t)niv, sizeof(*iv), sl_rw_cmp_iv);
        int nruns = 0;
        for (int i = 0; i < niv; i++) {
            if (nruns > 0 && iv[i].x0 <= iv[nruns - 1].x1) {
                if (iv[i].x1 > iv[nruns - 1].x1)
                    iv[nruns - 1].x1 = iv[i].x1;
            } else {
                iv[nruns++] = iv[i];
            }
        }

        if (nbands > 0 && bands[nbands - 1].y1 == y0 && bands[nbands - 1].run_count == nruns) {
            int same = 1;
            for (int r = 0; r < nruns; r++) {
                if (bands[nbands - 1].runs[2 * r] != iv[r].x0 ||
                    bands[nbands - 1].runs[2 * r + 1] != iv[r].x1) {
                    same = 0;
                    break;
                }
            }
            if (same) {
                bands[nbands - 1].y1 = y1;
                continue;
            }
        }

        if (nbands == bcap) {
            int ncap = bcap ? bcap * 2 : 8;
            sl_region_wire_band_t *nb =
                (sl_region_wire_band_t *)realloc(bands, (size_t)ncap * sizeof(*nb));
            if (nb == NULL)
                goto fail;
            bands = nb;
            bcap = ncap;
        }
        sl_region_wire_band_t *band = &bands[nbands];
        memset(band, 0, sizeof(*band));
        band->y0 = y0;
        band->y1 = y1;
        band->run_count = nruns;
        if (nruns > 0) {
            band->runs = (int32_t *)malloc((size_t)nruns * 2u * sizeof(int32_t));
            if (band->runs == NULL)
                goto fail;
            for (int r = 0; r < nruns; r++) {
                band->runs[2 * r] = iv[r].x0;
                band->runs[2 * r + 1] = iv[r].x1;
            }
            nwords += 2u + 2u * (size_t)nruns;
        } else {
            nwords += 2u;
        }
        nbands++;
    }
    nwords += 2u; /* terminator: count 2, next y 0x7fffffff */

    uint8_t *buf = (uint8_t *)malloc(nwords * 4u);
    if (buf == NULL)
        goto fail;
    size_t w = 0;
    sl_region_wire_wr32(buf + w * 4u, 0x80000000u);
    w++;
    sl_region_wire_wr32(buf + w * 4u, 2u);
    w++;
    sl_region_wire_wr32(buf + w * 4u, (uint32_t)bands[0].y0);
    w++;
    for (int b = 0; b < nbands; b++) {
        uint32_t countw = (uint32_t)(2 + 2 * bands[b].run_count);
        sl_region_wire_wr32(buf + w * 4u, countw);
        w++;
        for (int r = 0; r < bands[b].run_count; r++) {
            sl_region_wire_wr32(buf + w * 4u, (uint32_t)bands[b].runs[2 * r]);
            w++;
            sl_region_wire_wr32(buf + w * 4u, (uint32_t)bands[b].runs[2 * r + 1]);
            w++;
        }
        sl_region_wire_wr32(buf + w * 4u, (uint32_t)bands[b].y1);
        w++;
    }
    sl_region_wire_wr32(buf + w * 4u, 2u);
    w++;
    sl_region_wire_wr32(buf + w * 4u, 0x7fffffffu);
    w++;

    for (int b = 0; b < nbands; b++)
        free(bands[b].runs);
    free(bands);
    free(edges);
    free(iv);
    free(in);
    *out_bytes = buf;
    *out_len = w * 4u;
    return 1;

fail:
    if (bands != NULL) {
        for (int b = 0; b < nbands; b++)
            free(bands[b].runs);
    }
    free(bands);
    free(edges);
    free(iv);
    free(in);
    return 0;
}

#endif /* SL_REGION_WIRE_H */
