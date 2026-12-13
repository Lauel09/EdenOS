/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room Apple LZFSE (bvx-/bvxn/bvx1/bvx2/bvx$) and LZVN decompressor
 * for EdenOS CoreUI.
 *
 * Written independently from the published LZFSE/LZVN bitstream format
 * specification (tANS/FSE state machines, bvx1/bvx2 headers, LZVN opcodes).
 */

#include "lzfse.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define LZFSE_MAGIC_EOS 0x24787662u /* "bvx$" */
#define LZFSE_MAGIC_RAW 0x2d787662u /* "bvx-" */
#define LZFSE_MAGIC_V1  0x31787662u /* "bvx1" */
#define LZFSE_MAGIC_V2  0x32787662u /* "bvx2" */
#define LZFSE_MAGIC_VN  0x6e787662u /* "bvxn" */

#define LZFSE_ENCODE_L_SYMBOLS       20u
#define LZFSE_ENCODE_M_SYMBOLS       20u
#define LZFSE_ENCODE_D_SYMBOLS       64u
#define LZFSE_ENCODE_LITERAL_SYMBOLS 256u
#define LZFSE_ENCODE_TOTAL_SYMBOLS \
    (LZFSE_ENCODE_L_SYMBOLS + LZFSE_ENCODE_M_SYMBOLS + \
     LZFSE_ENCODE_D_SYMBOLS + LZFSE_ENCODE_LITERAL_SYMBOLS)

#define LZFSE_ENCODE_L_STATES        64u
#define LZFSE_ENCODE_M_STATES        64u
#define LZFSE_ENCODE_D_STATES        256u
#define LZFSE_ENCODE_LITERAL_STATES  1024u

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

static inline uint64_t extract_bits(uint64_t v, unsigned offset, unsigned width) {
    return (v >> offset) & ((width == 64u) ? ~0ULL : ((1ULL << width) - 1ULL));
}

static inline unsigned clz32(uint32_t x) {
    return (unsigned)__builtin_clz(x);
}

/* =========================================================================
 * LZVN Decompressor
 * ========================================================================= */

static cui_comp_status_t lzvn_copy_match(uint8_t *dst_base, uint8_t **dst_p,
                                         uint8_t *dst_end, size_t M, size_t D) {
    uint8_t *d = *dst_p;
    if (D == 0u || (size_t)(d - dst_base) < D) {
        return CUI_COMP_ERR_CORRUPT;
    }
    if ((size_t)(dst_end - d) < M) {
        return CUI_COMP_ERR_DST_TOO_SMALL;
    }
    const uint8_t *m = d - D;
    for (size_t i = 0; i < M; i++) {
        d[i] = m[i];
    }
    *dst_p = d + M;
    return CUI_COMP_OK;
}

cui_comp_status_t cui_lzvn_decode(const uint8_t *src, size_t src_len,
                                  uint8_t *dst, size_t dst_cap,
                                  size_t *out_written) {
    if (!src || !dst || !out_written) {
        return CUI_COMP_ERR_INVALID_ARG;
    }

    const uint8_t *s = src;
    const uint8_t *s_end = src + src_len;
    uint8_t *d = dst;
    uint8_t *d_end = dst + dst_cap;
    size_t prev_D = 0u;

    while (s < s_end) {
        uint8_t op = *s;

        /* 0x06: EOS */
        if (op == 0x06u) {
            s += 1;
            break;
        }
        /* 0x0e, 0x16: NOP */
        if (op == 0x0eu || op == 0x16u) {
            s += 1;
            continue;
        }
        /* Undefined opcodes: 0x1e, 0x26, 0x2e, 0x36, 0x3e, 0x70..0x7f, 0xd0..0xdf */
        if (op == 0x1eu || op == 0x26u || op == 0x2eu || op == 0x36u ||
            op == 0x3eu || (op >= 0x70u && op <= 0x7fu) ||
            (op >= 0xd0u && op <= 0xdfu)) {
            return CUI_COMP_ERR_CORRUPT;
        }

        /* 0xe0: lrg_l (large literal) */
        if (op == 0xe0u) {
            if ((size_t)(s_end - s) < 2u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            size_t L = (size_t)s[1] + 16u;
            s += 2;
            if ((size_t)(s_end - s) < L) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            if ((size_t)(d_end - d) < L) {
                return CUI_COMP_ERR_DST_TOO_SMALL;
            }
            memcpy(d, s, L);
            s += L;
            d += L;
            continue;
        }
        /* 0xe1..0xef: sml_l (small literal) */
        if (op >= 0xe1u && op <= 0xefu) {
            size_t L = (size_t)(op & 0x0fu);
            s += 1;
            if ((size_t)(s_end - s) < L) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            if ((size_t)(d_end - d) < L) {
                return CUI_COMP_ERR_DST_TOO_SMALL;
            }
            memcpy(d, s, L);
            s += L;
            d += L;
            continue;
        }
        /* 0xf0: lrg_m (large match with prev_D) */
        if (op == 0xf0u) {
            if ((size_t)(s_end - s) < 2u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            size_t M = (size_t)s[1] + 16u;
            s += 2;
            cui_comp_status_t st = lzvn_copy_match(dst, &d, d_end, M, prev_D);
            if (st != CUI_COMP_OK) {
                return st;
            }
            continue;
        }
        /* 0xf1..0xff: sml_m (small match with prev_D) */
        if (op >= 0xf1u) {
            size_t M = (size_t)(op & 0x0fu);
            s += 1;
            cui_comp_status_t st = lzvn_copy_match(dst, &d, d_end, M, prev_D);
            if (st != CUI_COMP_OK) {
                return st;
            }
            continue;
        }

        /* 0xa0..0xbf: med_d (medium distance: 3-byte op) */
        if (op >= 0xa0u && op <= 0xbfu) {
            if ((size_t)(s_end - s) < 3u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            uint16_t w = rd_le16(s + 1);
            size_t L = (size_t)((op >> 3) & 0x03u);
            size_t M = (size_t)(((op & 0x07u) << 2) | (w & 0x03u)) + 3u;
            size_t D = (size_t)(w >> 2);
            s += 3;
            if ((size_t)(s_end - s) < L) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            if ((size_t)(d_end - d) < L) {
                return CUI_COMP_ERR_DST_TOO_SMALL;
            }
            if (L > 0u) {
                memcpy(d, s, L);
                s += L;
                d += L;
            }
            prev_D = D;
            cui_comp_status_t st = lzvn_copy_match(dst, &d, d_end, M, D);
            if (st != CUI_COMP_OK) {
                return st;
            }
            continue;
        }

        /* Remaining opcodes: check low 3 bits */
        uint8_t low3 = op & 0x07u;
        size_t L = (size_t)((op >> 6) & 0x03u);
        size_t M = (size_t)((op >> 3) & 0x07u) + 3u;
        size_t D = 0u;

        if (low3 == 0x06u) {
            /* pre_d: 1-byte op, reuse prev_D */
            s += 1;
            D = prev_D;
        } else if (low3 == 0x07u) {
            /* lrg_d: 3-byte op, 16-bit distance */
            if ((size_t)(s_end - s) < 3u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            D = (size_t)rd_le16(s + 1);
            s += 3;
            prev_D = D;
        } else {
            /* sml_d: 2-byte op, 11-bit distance */
            if ((size_t)(s_end - s) < 2u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            D = ((size_t)low3 << 8) | (size_t)s[1];
            s += 2;
            prev_D = D;
        }

        if ((size_t)(s_end - s) < L) {
            return CUI_COMP_ERR_TRUNCATED;
        }
        if ((size_t)(d_end - d) < L) {
            return CUI_COMP_ERR_DST_TOO_SMALL;
        }
        if (L > 0u) {
            memcpy(d, s, L);
            s += L;
            d += L;
        }
        cui_comp_status_t st = lzvn_copy_match(dst, &d, d_end, M, D);
        if (st != CUI_COMP_OK) {
            return st;
        }
    }

    *out_written = (size_t)(d - dst);
    return CUI_COMP_OK;
}

/* =========================================================================
 * LZFSE (FSE / tANS) Decompressor
 * ========================================================================= */

typedef struct {
    uint8_t k;
    uint8_t symbol;
    int16_t delta;
} fse_decoder_entry_t;

typedef struct {
    uint8_t total_bits;
    uint8_t value_bits;
    int16_t delta;
    int32_t vbase;
} fse_value_entry_t;

typedef struct {
    uint64_t accum;
    int32_t accum_nbits;
} fse_in_stream_t;

static const uint8_t k_l_extra_bits[LZFSE_ENCODE_L_SYMBOLS] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 5, 8
};
static const int32_t k_l_base_value[LZFSE_ENCODE_L_SYMBOLS] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 20, 28, 60
};

static const uint8_t k_m_extra_bits[LZFSE_ENCODE_M_SYMBOLS] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 5, 8, 11
};
static const int32_t k_m_base_value[LZFSE_ENCODE_M_SYMBOLS] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 24, 56, 312
};

static const uint8_t k_d_extra_bits[LZFSE_ENCODE_D_SYMBOLS] = {
    0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
    4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7,
    8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11,
    12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 15
};
static const int32_t k_d_base_value[LZFSE_ENCODE_D_SYMBOLS] = {
    0, 1, 2, 3, 4, 6, 8, 10, 12, 16, 20, 24, 28, 36, 44, 52,
    60, 76, 92, 108, 124, 156, 188, 220, 252, 316, 380, 444,
    508, 636, 764, 892, 1020, 1276, 1532, 1788, 2044, 2556, 3068, 3580,
    4092, 5116, 6140, 7164, 8188, 10236, 12284, 14332,
    16380, 20476, 24572, 28668, 32764, 40956, 49148, 57340,
    65532, 81916, 98300, 114684, 131068, 163836, 196604, 229372
};

static int fse_in_init(fse_in_stream_t *s, int32_t nbits,
                       const uint8_t **pbuf, const uint8_t *buf_start) {
    if (nbits > 0 || nbits < -64) {
        return -1;
    }
    if (nbits != 0) {
        if (*pbuf < buf_start + 8) {
            /* Short buffer fallback: load remaining bytes into high bits. */
            size_t avail = (size_t)(*pbuf - buf_start);
            uint64_t v = 0;
            for (size_t i = 0; i < avail; i++) {
                v |= (uint64_t)buf_start[i] << (8u * (8u - avail + i));
            }
            *pbuf = buf_start;
            s->accum = v;
            s->accum_nbits = nbits + 64;
            return 0;
        }
        *pbuf -= 8;
        s->accum = rd_le64(*pbuf);
        s->accum_nbits = nbits + 64;
    } else {
        if (*pbuf < buf_start + 7) {
            size_t avail = (size_t)(*pbuf - buf_start);
            uint64_t v = 0;
            for (size_t i = 0; i < avail; i++) {
                v |= (uint64_t)buf_start[i] << (8u * (7u - avail + i));
            }
            *pbuf = buf_start;
            s->accum = v;
            s->accum_nbits = 56;
            return 0;
        }
        *pbuf -= 7;
        uint64_t v = 0;
        for (int i = 0; i < 7; i++) {
            v |= (uint64_t)(*pbuf)[i] << (8 * i);
        }
        s->accum = v;
        s->accum_nbits = 56;
    }
    if (s->accum_nbits < 56 || s->accum_nbits >= 64) {
        return -1;
    }
    return 0;
}

static inline int fse_in_flush(fse_in_stream_t *s, const uint8_t **pbuf,
                               const uint8_t *buf_start) {
    int32_t nbytes = (63 - s->accum_nbits) >> 3;
    if (nbytes <= 0) {
        return 0;
    }
    if ((size_t)(*pbuf - buf_start) < (size_t)nbytes) {
        size_t avail = (size_t)(*pbuf - buf_start);
        if (avail > 0) {
            *pbuf -= avail;
            uint64_t incoming = 0;
            for (size_t i = 0; i < avail; i++) {
                incoming |= (uint64_t)(*pbuf)[i] << (8u * i);
            }
            int32_t shift = (int32_t)(avail * 8u);
            s->accum = (s->accum << shift) | incoming;
            s->accum_nbits += shift;
        }
        return 0;
    }
    *pbuf -= nbytes;
    uint64_t incoming = 0;
    for (int32_t i = 0; i < nbytes; i++) {
        incoming |= (uint64_t)(*pbuf)[i] << (8 * i);
    }
    int32_t shift = nbytes * 8;
    s->accum = (s->accum << shift) | incoming;
    s->accum_nbits += shift;
    return 0;
}

static inline uint64_t fse_in_pull(fse_in_stream_t *s, uint32_t n) {
    if (n == 0u) {
        return 0u;
    }
    s->accum_nbits -= (int32_t)n;
    uint64_t v = s->accum >> s->accum_nbits;
    s->accum &= ((1ULL << s->accum_nbits) - 1ULL);
    return v;
}

static int fse_init_decoder_table(uint32_t nstates, uint32_t nsymbols,
                                  const uint16_t *freq,
                                  fse_decoder_entry_t *table) {
    uint32_t sum = 0u;
    uint32_t n_clz = clz32(nstates);
    uint32_t idx = 0u;

    for (uint32_t sym = 0u; sym < nsymbols; sym++) {
        uint32_t f = freq[sym];
        if (f == 0u) {
            continue;
        }
        sum += f;
        if (sum > nstates) {
            return -1;
        }
        uint32_t k = clz32(f) - n_clz;
        uint32_t j0 = ((2u * nstates) >> k) - f;
        for (uint32_t j = 0u; j < f; j++) {
            fse_decoder_entry_t e;
            e.symbol = (uint8_t)sym;
            if (j < j0) {
                e.k = (uint8_t)k;
                e.delta = (int16_t)(((f + j) << k) - nstates);
            } else {
                e.k = (uint8_t)(k - 1u);
                e.delta = (int16_t)((j - j0) << (k - 1u));
            }
            table[idx++] = e;
        }
    }
    return (sum == nstates) ? 0 : -1;
}

static int fse_init_value_decoder_table(uint32_t nstates, uint32_t nsymbols,
                                        const uint16_t *freq,
                                        const uint8_t *vbits,
                                        const int32_t *vbase,
                                        fse_value_entry_t *table) {
    uint32_t sum = 0u;
    uint32_t n_clz = clz32(nstates);
    uint32_t idx = 0u;

    for (uint32_t sym = 0u; sym < nsymbols; sym++) {
        uint32_t f = freq[sym];
        if (f == 0u) {
            continue;
        }
        sum += f;
        if (sum > nstates) {
            return -1;
        }
        uint32_t k = clz32(f) - n_clz;
        uint32_t j0 = ((2u * nstates) >> k) - f;
        for (uint32_t j = 0u; j < f; j++) {
            fse_value_entry_t e;
            e.value_bits = vbits[sym];
            e.vbase = vbase[sym];
            if (j < j0) {
                e.total_bits = (uint8_t)(k + vbits[sym]);
                e.delta = (int16_t)(((f + j) << k) - nstates);
            } else {
                e.total_bits = (uint8_t)((k - 1u) + vbits[sym]);
                e.delta = (int16_t)((j - j0) << (k - 1u));
            }
            table[idx++] = e;
        }
    }
    return (sum == nstates) ? 0 : -1;
}

static inline uint8_t fse_decode_sym(uint16_t *state,
                                     const fse_decoder_entry_t *table,
                                     fse_in_stream_t *in) {
    fse_decoder_entry_t e = table[*state];
    *state = (uint16_t)(e.delta + (int32_t)fse_in_pull(in, e.k));
    return e.symbol;
}

static inline int32_t fse_decode_val(uint16_t *state,
                                     const fse_value_entry_t *table,
                                     fse_in_stream_t *in) {
    fse_value_entry_t e = table[*state];
    uint64_t bits = fse_in_pull(in, e.total_bits);
    uint64_t state_bits = bits >> e.value_bits;
    uint64_t val_bits =
        (e.value_bits == 0u) ? 0u : (bits & ((1ULL << e.value_bits) - 1ULL));
    *state = (uint16_t)(e.delta + (int32_t)state_bits);
    return e.vbase + (int32_t)val_bits;
}

/* Decode one LZFSE v2 compressed frequency value (0..1023). */
static int16_t lzfse_decode_v2_freq_val(uint32_t bits, int *nbits) {
    static const int8_t freq_nbits_table[32] = {
        2, 3, 2, 5, 2, 3, 2, 8, 2, 3, 2, 5, 2, 3, 2, 14,
        2, 3, 2, 5, 2, 3, 2, 8, 2, 3, 2, 5, 2, 3, 2, 14
    };
    static const int8_t freq_value_table[32] = {
        0, 2, 1, 4, 0, 3, 1, -1, 0, 2, 1, 5, 0, 3, 1, -1,
        0, 2, 1, 6, 0, 3, 1, -1, 0, 2, 1, 7, 0, 3, 1, -1
    };

    uint32_t b = bits & 31u;
    int n = freq_nbits_table[b];
    *nbits = n;
    if (n == 8) {
        return (int16_t)(8 + (int)((bits >> 4) & 0x0fu));
    }
    if (n == 14) {
        return (int16_t)(24 + (int)((bits >> 4) & 0x3ffu));
    }
    return (int16_t)freq_value_table[b];
}

typedef struct {
    uint32_t n_raw_bytes;
    uint32_t n_literals;
    uint32_t n_matches;
    uint32_t n_literal_payload_bytes;
    uint32_t n_lmd_payload_bytes;
    int32_t literal_bits;
    uint16_t literal_state[4];
    int32_t lmd_bits;
    uint16_t l_state;
    uint16_t m_state;
    uint16_t d_state;
    uint16_t l_freq[LZFSE_ENCODE_L_SYMBOLS];
    uint16_t m_freq[LZFSE_ENCODE_M_SYMBOLS];
    uint16_t d_freq[LZFSE_ENCODE_D_SYMBOLS];
    uint16_t literal_freq[LZFSE_ENCODE_LITERAL_SYMBOLS];
} lzfse_block_header_t;

static cui_comp_status_t parse_v1_header(const uint8_t *p, size_t avail,
                                         lzfse_block_header_t *h,
                                         size_t *out_hdr_size) {
    const size_t v1_size = 50u + 2u * LZFSE_ENCODE_TOTAL_SYMBOLS;
    if (avail < v1_size) {
        return CUI_COMP_ERR_TRUNCATED;
    }
    h->n_raw_bytes = rd_le32(p + 4);
    /* p + 8 is n_payload_bytes */
    h->n_literals = rd_le32(p + 12);
    h->n_matches = rd_le32(p + 16);
    h->n_literal_payload_bytes = rd_le32(p + 20);
    h->n_lmd_payload_bytes = rd_le32(p + 24);
    h->literal_bits = (int32_t)rd_le32(p + 28);
    h->literal_state[0] = rd_le16(p + 32);
    h->literal_state[1] = rd_le16(p + 34);
    h->literal_state[2] = rd_le16(p + 36);
    h->literal_state[3] = rd_le16(p + 38);
    h->lmd_bits = (int32_t)rd_le32(p + 40);
    h->l_state = rd_le16(p + 44);
    h->m_state = rd_le16(p + 46);
    h->d_state = rd_le16(p + 48);

    const uint8_t *fp = p + 50;
    for (uint32_t i = 0; i < LZFSE_ENCODE_L_SYMBOLS; i++, fp += 2) {
        h->l_freq[i] = rd_le16(fp);
    }
    for (uint32_t i = 0; i < LZFSE_ENCODE_M_SYMBOLS; i++, fp += 2) {
        h->m_freq[i] = rd_le16(fp);
    }
    for (uint32_t i = 0; i < LZFSE_ENCODE_D_SYMBOLS; i++, fp += 2) {
        h->d_freq[i] = rd_le16(fp);
    }
    for (uint32_t i = 0; i < LZFSE_ENCODE_LITERAL_SYMBOLS; i++, fp += 2) {
        h->literal_freq[i] = rd_le16(fp);
    }

    *out_hdr_size = v1_size;
    return CUI_COMP_OK;
}

static cui_comp_status_t parse_v2_header(const uint8_t *p, size_t avail,
                                         lzfse_block_header_t *h,
                                         size_t *out_hdr_size) {
    if (avail < 32u) {
        return CUI_COMP_ERR_TRUNCATED;
    }
    h->n_raw_bytes = rd_le32(p + 4);
    uint64_t v0 = rd_le64(p + 8);
    uint64_t v1 = rd_le64(p + 16);
    uint64_t v2 = rd_le64(p + 24);

    h->n_literals = (uint32_t)extract_bits(v0, 0, 20);
    h->n_literal_payload_bytes = (uint32_t)extract_bits(v0, 20, 20);
    h->n_matches = (uint32_t)extract_bits(v0, 40, 20);
    h->literal_bits = (int32_t)extract_bits(v0, 60, 3) - 7;

    h->literal_state[0] = (uint16_t)extract_bits(v1, 0, 10);
    h->literal_state[1] = (uint16_t)extract_bits(v1, 10, 10);
    h->literal_state[2] = (uint16_t)extract_bits(v1, 20, 10);
    h->literal_state[3] = (uint16_t)extract_bits(v1, 30, 10);
    h->n_lmd_payload_bytes = (uint32_t)extract_bits(v1, 40, 20);
    h->lmd_bits = (int32_t)extract_bits(v1, 60, 3) - 7;

    uint32_t header_size = (uint32_t)extract_bits(v2, 0, 32);
    h->l_state = (uint16_t)extract_bits(v2, 32, 10);
    h->m_state = (uint16_t)extract_bits(v2, 42, 10);
    h->d_state = (uint16_t)extract_bits(v2, 52, 10);

    if (header_size < 32u || header_size > avail) {
        return CUI_COMP_ERR_TRUNCATED;
    }

    uint16_t all_freq[LZFSE_ENCODE_TOTAL_SYMBOLS];
    memset(all_freq, 0, sizeof(all_freq));

    const uint8_t *fp = p + 32;
    const uint8_t *fp_end = p + header_size;
    uint32_t accum = 0u;
    int accum_nbits = 0;

    for (uint32_t i = 0; i < LZFSE_ENCODE_TOTAL_SYMBOLS; i++) {
        while (accum_nbits < 16 && fp < fp_end) {
            accum |= (uint32_t)(*fp++) << accum_nbits;
            accum_nbits += 8;
        }
        int nbits = 0;
        int16_t val = lzfse_decode_v2_freq_val(accum, &nbits);
        if (val < 0 || nbits > accum_nbits) {
            return CUI_COMP_ERR_CORRUPT;
        }
        all_freq[i] = (uint16_t)val;
        accum >>= nbits;
        accum_nbits -= nbits;
    }

    memcpy(h->l_freq, all_freq, sizeof(h->l_freq));
    memcpy(h->m_freq, all_freq + LZFSE_ENCODE_L_SYMBOLS, sizeof(h->m_freq));
    memcpy(h->d_freq,
           all_freq + LZFSE_ENCODE_L_SYMBOLS + LZFSE_ENCODE_M_SYMBOLS,
           sizeof(h->d_freq));
    memcpy(h->literal_freq,
           all_freq + LZFSE_ENCODE_L_SYMBOLS + LZFSE_ENCODE_M_SYMBOLS +
               LZFSE_ENCODE_D_SYMBOLS,
           sizeof(h->literal_freq));

    *out_hdr_size = header_size;
    return CUI_COMP_OK;
}

static cui_comp_status_t decode_fse_block(const lzfse_block_header_t *h,
                                          const uint8_t *payload,
                                          size_t payload_avail,
                                          uint8_t *dst_base,
                                          uint8_t **dst_p,
                                          uint8_t *dst_end) {
    if ((h->n_literals & 3u) != 0u ||
        h->n_literals > (1u << 20)) {
        return CUI_COMP_ERR_CORRUPT;
    }
    if ((size_t)h->n_literal_payload_bytes + (size_t)h->n_lmd_payload_bytes >
        payload_avail) {
        return CUI_COMP_ERR_TRUNCATED;
    }
    if ((size_t)(dst_end - *dst_p) < (size_t)h->n_raw_bytes) {
        return CUI_COMP_ERR_DST_TOO_SMALL;
    }
    if (h->l_state >= LZFSE_ENCODE_L_STATES ||
        h->m_state >= LZFSE_ENCODE_M_STATES ||
        h->d_state >= LZFSE_ENCODE_D_STATES) {
        return CUI_COMP_ERR_CORRUPT;
    }
    for (int i = 0; i < 4; i++) {
        if (h->literal_state[i] >= LZFSE_ENCODE_LITERAL_STATES) {
            return CUI_COMP_ERR_CORRUPT;
        }
    }

    fse_decoder_entry_t lit_table[LZFSE_ENCODE_LITERAL_STATES];
    fse_value_entry_t l_table[LZFSE_ENCODE_L_STATES];
    fse_value_entry_t m_table[LZFSE_ENCODE_M_STATES];
    fse_value_entry_t d_table[LZFSE_ENCODE_D_STATES];

    if (fse_init_decoder_table(LZFSE_ENCODE_LITERAL_STATES,
                               LZFSE_ENCODE_LITERAL_SYMBOLS,
                               h->literal_freq, lit_table) != 0 ||
        fse_init_value_decoder_table(LZFSE_ENCODE_L_STATES,
                                     LZFSE_ENCODE_L_SYMBOLS, h->l_freq,
                                     k_l_extra_bits, k_l_base_value,
                                     l_table) != 0 ||
        fse_init_value_decoder_table(LZFSE_ENCODE_M_STATES,
                                     LZFSE_ENCODE_M_SYMBOLS, h->m_freq,
                                     k_m_extra_bits, k_m_base_value,
                                     m_table) != 0 ||
        fse_init_value_decoder_table(LZFSE_ENCODE_D_STATES,
                                     LZFSE_ENCODE_D_SYMBOLS, h->d_freq,
                                     k_d_extra_bits, k_d_base_value,
                                     d_table) != 0) {
        return CUI_COMP_ERR_CORRUPT;
    }

    /* Decode literals into temporary buffer. */
    uint8_t *literals = (uint8_t *)malloc(h->n_literals ? h->n_literals : 1u);
    if (!literals) {
        return CUI_COMP_ERR_NO_MEM;
    }

    const uint8_t *lit_start = payload;
    const uint8_t *lit_ptr = payload + h->n_literal_payload_bytes;
    fse_in_stream_t lit_in;
    if (h->n_literals > 0u) {
        if (fse_in_init(&lit_in, h->literal_bits, &lit_ptr, lit_start) != 0) {
            free(literals);
            return CUI_COMP_ERR_CORRUPT;
        }
        uint16_t s0 = h->literal_state[0];
        uint16_t s1 = h->literal_state[1];
        uint16_t s2 = h->literal_state[2];
        uint16_t s3 = h->literal_state[3];

        for (uint32_t i = 0; i < h->n_literals; i += 4u) {
            fse_in_flush(&lit_in, &lit_ptr, lit_start);
            literals[i + 0u] = fse_decode_sym(&s0, lit_table, &lit_in);
            literals[i + 1u] = fse_decode_sym(&s1, lit_table, &lit_in);
            literals[i + 2u] = fse_decode_sym(&s2, lit_table, &lit_in);
            literals[i + 3u] = fse_decode_sym(&s3, lit_table, &lit_in);
        }
    }

    /* Decode L, M, D sequence and reconstruct raw output. */
    const uint8_t *lmd_start = payload + h->n_literal_payload_bytes;
    const uint8_t *lmd_ptr = lmd_start + h->n_lmd_payload_bytes;
    fse_in_stream_t lmd_in;
    if (h->n_matches > 0u) {
        if (fse_in_init(&lmd_in, h->lmd_bits, &lmd_ptr, lmd_start) != 0) {
            free(literals);
            return CUI_COMP_ERR_CORRUPT;
        }
    }

    uint16_t ls = h->l_state;
    uint16_t ms = h->m_state;
    uint16_t ds = h->d_state;
    uint8_t *d = *dst_p;
    uint8_t *block_end = d + h->n_raw_bytes;
    const uint8_t *lit_cur = literals;
    const uint8_t *lit_end = literals + h->n_literals;
    size_t prev_D = 0u;

    for (uint32_t i = 0; i < h->n_matches; i++) {
        fse_in_flush(&lmd_in, &lmd_ptr, lmd_start);
        int32_t L = fse_decode_val(&ls, l_table, &lmd_in);
        int32_t M = fse_decode_val(&ms, m_table, &lmd_in);
        int32_t D = fse_decode_val(&ds, d_table, &lmd_in);
        if (L < 0 || M < 0 || D < 0) {
            free(literals);
            return CUI_COMP_ERR_CORRUPT;
        }
        size_t uL = (size_t)L;
        size_t uM = (size_t)M;
        size_t uD = (D == 0) ? prev_D : (size_t)D;
        if (D != 0) {
            prev_D = uD;
        }

        if ((size_t)(lit_end - lit_cur) < uL ||
            (size_t)(block_end - d) < uL) {
            free(literals);
            return CUI_COMP_ERR_CORRUPT;
        }
        if (uL > 0u) {
            memcpy(d, lit_cur, uL);
            lit_cur += uL;
            d += uL;
        }
        if (uM > 0u) {
            cui_comp_status_t st = lzvn_copy_match(dst_base, &d, block_end, uM, uD);
            if (st != CUI_COMP_OK) {
                free(literals);
                return st;
            }
        }
    }

    /* Any trailing literals? */
    if (lit_cur < lit_end && d < block_end) {
        size_t rem_lit = (size_t)(lit_end - lit_cur);
        size_t rem_dst = (size_t)(block_end - d);
        size_t n = rem_lit < rem_dst ? rem_lit : rem_dst;
        memcpy(d, lit_cur, n);
        d += n;
    }

    free(literals);
    *dst_p = d;
    return CUI_COMP_OK;
}

cui_comp_status_t cui_lzfse_decode(const uint8_t *src, size_t src_len,
                                   uint8_t *dst, size_t dst_cap,
                                   size_t *out_written) {
    if (!src || !dst || !out_written) {
        return CUI_COMP_ERR_INVALID_ARG;
    }

    const uint8_t *s = src;
    const uint8_t *s_end = src + src_len;
    uint8_t *d = dst;
    uint8_t *d_end = dst + dst_cap;

    while ((size_t)(s_end - s) >= 4u) {
        uint32_t magic = rd_le32(s);

        if (magic == LZFSE_MAGIC_EOS) {
            s += 4;
            *out_written = (size_t)(d - dst);
            return CUI_COMP_OK;
        }

        if (magic == LZFSE_MAGIC_RAW) {
            if ((size_t)(s_end - s) < 8u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            uint32_t n_raw = rd_le32(s + 4);
            s += 8;
            if ((size_t)(s_end - s) < (size_t)n_raw) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            if ((size_t)(d_end - d) < (size_t)n_raw) {
                return CUI_COMP_ERR_DST_TOO_SMALL;
            }
            memcpy(d, s, n_raw);
            s += n_raw;
            d += n_raw;
            continue;
        }

        if (magic == LZFSE_MAGIC_VN) {
            if ((size_t)(s_end - s) < 12u) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            uint32_t n_raw = rd_le32(s + 4);
            uint32_t n_pay = rd_le32(s + 8);
            s += 12;
            if ((size_t)(s_end - s) < (size_t)n_pay) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            if ((size_t)(d_end - d) < (size_t)n_raw) {
                return CUI_COMP_ERR_DST_TOO_SMALL;
            }
            size_t written = 0u;
            cui_comp_status_t st = cui_lzvn_decode(s, n_pay, d, n_raw, &written);
            if (st != CUI_COMP_OK) {
                return st;
            }
            s += n_pay;
            d += written;
            continue;
        }

        if (magic == LZFSE_MAGIC_V1 || magic == LZFSE_MAGIC_V2) {
            lzfse_block_header_t h;
            size_t hdr_size = 0u;
            cui_comp_status_t st =
                (magic == LZFSE_MAGIC_V1)
                    ? parse_v1_header(s, (size_t)(s_end - s), &h, &hdr_size)
                    : parse_v2_header(s, (size_t)(s_end - s), &h, &hdr_size);
            if (st != CUI_COMP_OK) {
                return st;
            }
            s += hdr_size;
            size_t pay_need =
                (size_t)h.n_literal_payload_bytes + (size_t)h.n_lmd_payload_bytes;
            if ((size_t)(s_end - s) < pay_need) {
                return CUI_COMP_ERR_TRUNCATED;
            }
            st = decode_fse_block(&h, s, pay_need, dst, &d, d_end);
            if (st != CUI_COMP_OK) {
                return st;
            }
            s += pay_need;
            continue;
        }

        return CUI_COMP_ERR_CORRUPT;
    }

    return CUI_COMP_ERR_TRUNCATED;
}

static bool has_lzfse_magic(const uint8_t *src, size_t src_len) {
    if (src_len < 4u) {
        return false;
    }
    uint32_t m = rd_le32(src);
    return m == LZFSE_MAGIC_RAW || m == LZFSE_MAGIC_VN ||
           m == LZFSE_MAGIC_V1 || m == LZFSE_MAGIC_V2 ||
           m == LZFSE_MAGIC_EOS;
}

cui_comp_status_t cui_decompress_auto_alloc(const uint8_t *src, size_t src_len,
                                            size_t expected_hint,
                                            uint8_t **out_buf,
                                            size_t *out_len) {
    if (!src || !out_buf || !out_len) {
        return CUI_COMP_ERR_INVALID_ARG;
    }
    *out_buf = NULL;
    *out_len = 0u;

    bool is_lzfse = has_lzfse_magic(src, src_len);
    size_t cap = expected_hint > 0u ? expected_hint : (src_len * 4u + 1024u);
    if (cap < 256u) {
        cap = 256u;
    }
    const size_t max_cap = 256u * 1024u * 1024u;

    for (;;) {
        uint8_t *buf = (uint8_t *)malloc(cap);
        if (!buf) {
            return CUI_COMP_ERR_NO_MEM;
        }
        size_t written = 0u;
        cui_comp_status_t st =
            is_lzfse ? cui_lzfse_decode(src, src_len, buf, cap, &written)
                     : cui_lzvn_decode(src, src_len, buf, cap, &written);
        if (st == CUI_COMP_OK) {
            *out_buf = buf;
            *out_len = written;
            return CUI_COMP_OK;
        }
        free(buf);
        if (st != CUI_COMP_ERR_DST_TOO_SMALL || cap >= max_cap) {
            return st;
        }
        cap = cap > max_cap / 2u ? max_cap : cap * 2u;
    }
}
