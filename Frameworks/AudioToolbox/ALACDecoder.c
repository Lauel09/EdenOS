/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ALACDecoder.c -- Clean-room Apple Lossless (ALAC) bitstream decoder.
 *
 * Implements ALACSpecificConfig parsing (raw 24B or CAF/MP4 kuki atom-wrapped),
 * SCE/CPE/LFE/FIL/DSE/END elements, uncompressed escape mode, adaptive
 * Golomb-Rice entropy decoding, adaptive FIR linear prediction (modes 0 & 15,
 * plus 1st-order delta predictor), stereo inter-channel unmixing, and 16/20/24/32-bit
 * extra-LSB recombination.
 */

#include "ALACDecoder.h"

#include <stdlib.h>
#include <string.h>

/* ---- Bitstream reader (MSB-first) ---- */

typedef struct {
    const uint8_t *data;
    size_t         byte_len;
    size_t         bit_pos;
    size_t         bit_len;
} alac_br_t;

static void br_init(alac_br_t *br, const uint8_t *data, size_t len) {
    br->data     = data;
    br->byte_len = len;
    br->bit_pos  = 0;
    br->bit_len  = len * 8U;
}

static uint32_t br_peek(const alac_br_t *br, unsigned nbits) {
    if (nbits == 0) return 0;
    size_t byte_idx = br->bit_pos >> 3;
    unsigned bit_off = (unsigned)(br->bit_pos & 7U);
    uint64_t acc = 0;
    for (size_t i = 0; i < 5; i++) {
        acc <<= 8;
        if (byte_idx + i < br->byte_len) {
            acc |= br->data[byte_idx + i];
        }
    }
    acc <<= (24U + bit_off);
    return (uint32_t)(acc >> (64U - nbits));
}

static void br_skip(alac_br_t *br, size_t nbits) {
    br->bit_pos += nbits;
    if (br->bit_pos > br->bit_len) br->bit_pos = br->bit_len;
}

static uint32_t br_read(alac_br_t *br, unsigned nbits) {
    uint32_t v = br_peek(br, nbits);
    br_skip(br, nbits);
    return v;
}

static uint32_t br_read_long(alac_br_t *br, unsigned nbits) {
    if (nbits <= 24) return br_read(br, nbits);
    uint32_t hi = br_read(br, nbits - 16U);
    uint32_t lo = br_read(br, 16U);
    return (hi << 16) | lo;
}

static uint16_t rd_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int32_t sign_extend32(int32_t val, unsigned bits) {
    unsigned shift = 32U - bits;
    return (int32_t)((uint32_t)val << shift) >> shift;
}

static int32_t sign_of_int(int32_t v) {
    int32_t neg = -v;
    return ((v >> 31) | ((int32_t)((uint32_t)neg >> 31)));
}

static unsigned clz32(uint32_t x) {
    return x ? (unsigned)__builtin_clz(x) : 32U;
}

/* ---- Adaptive Golomb-Rice decoder ---- */

#define ALAC_QBSHIFT    9U
#define ALAC_QB         (1U << ALAC_QBSHIFT)
#define ALAC_MMULSHIFT  2U
#define ALAC_MDNSHIFT   9U
#define ALAC_MAX_PREFIX 9U
#define ALAC_MEAN_CLAMP 0xFFFFU

static uint32_t dyn_get_16(alac_br_t *br, uint32_t m, uint32_t k) {
    uint32_t bits = br_peek(br, 16U);
    uint32_t prefix = clz32(~(bits << 16));
    if (prefix >= ALAC_MAX_PREFIX) {
        br_skip(br, ALAC_MAX_PREFIX);
        return br_read(br, 16U);
    }
    br_skip(br, prefix + 1U);
    if (k <= 1U) {
        return prefix;
    }
    uint32_t extra = br_peek(br, k);
    uint32_t thresh = (1U << k) - 1U - m; /* typically 0 when m == (1<<k)-1 */
    /* Truncated binary coding with modulus m: values < (2^k - m) use k-1 bits */
    uint32_t split = (1U << k) - m;
    (void)thresh;
    if ((extra >> 1) < split) {
        br_skip(br, k - 1U);
        return prefix * m + (extra >> 1);
    }
    br_skip(br, k);
    return prefix * m + extra - split;
}

static uint32_t dyn_get_32(alac_br_t *br, uint32_t m, uint32_t k, unsigned maxbits) {
    uint32_t bits = br_peek(br, 16U);
    uint32_t prefix = clz32(~(bits << 16));
    if (prefix >= ALAC_MAX_PREFIX) {
        br_skip(br, ALAC_MAX_PREFIX);
        return br_read_long(br, maxbits);
    }
    br_skip(br, prefix + 1U);
    if (k <= 1U) {
        return prefix;
    }
    uint32_t extra = br_peek(br, k);
    uint32_t split = (1U << k) - m;
    if ((extra >> 1) < split) {
        br_skip(br, k - 1U);
        return prefix * m + (extra >> 1);
    }
    br_skip(br, k);
    return prefix * m + extra - split;
}

static bool alac_ag_decode(alac_br_t *br,
                           uint32_t mb0, uint32_t pb, uint32_t kb,
                           int32_t *out, uint32_t num_samples,
                           unsigned chan_bits) {
    uint32_t mb = mb0;
    uint32_t wb = (1U << kb) - 1U;
    uint32_t zmode = 0;
    uint32_t c = 0;

    while (c < num_samples) {
        if (br->bit_pos > br->bit_len) return false;

        uint32_t m = mb >> ALAC_QBSHIFT;
        uint32_t k = 31U - clz32(m + 3U);
        if (k > kb) k = kb;
        m = (1U << k) - 1U;

        uint32_t n = dyn_get_32(br, m, k, chan_bits);
        uint32_t ndecode = n + zmode;
        int32_t  multiplier = -(int32_t)(ndecode & 1U);
        multiplier |= 1;
        int32_t  del = (int32_t)((ndecode + 1U) >> 1) * multiplier;
        out[c++] = del;

        if (ndecode > ALAC_MEAN_CLAMP) {
            mb = ALAC_MEAN_CLAMP * pb;
        } else {
            mb = pb * ndecode + mb - ((pb * mb) >> ALAC_MDNSHIFT);
        }
        /* Exact ALAC mb update: mb += pb * ndecode - ((pb * mb) >> 9) */
        zmode = 0;

        /* Check for zero-run escape */
        if (((mb << ALAC_MMULSHIFT) < ALAC_QB) && (c < num_samples)) {
            uint32_t kz = clz32(mb) - 24U;
            if (kz > kb) kz = kb;
            uint32_t mz = ((1U << kz) - 1U) & wb;
            uint32_t run = dyn_get_16(br, mz, kz);
            if (run > num_samples - c) run = num_samples - c;
            for (uint32_t z = 0; z < run; z++) {
                out[c++] = 0;
            }
            if (run < 65535U) {
                zmode = 1;
            }
            mb = 0;
        }
    }
    return true;
}

/* ---- Adaptive FIR linear predictor ---- */

static void alac_unpc_block(const int32_t *pc1, int32_t *out, uint32_t num,
                            int16_t *coefs, uint32_t num_active,
                            unsigned chan_bits, unsigned denshift) {
    if (num == 0) return;

    if (num_active == 0) {
        memcpy(out, pc1, num * sizeof(int32_t));
        return;
    }

    if (num_active == 31U) {
        int32_t prev = pc1[0];
        out[0] = prev;
        for (uint32_t i = 1; i < num; i++) {
            prev = sign_extend32(prev + pc1[i], chan_bits);
            out[i] = prev;
        }
        return;
    }

    /* Warmup: first num_active + 1 samples via 1st-order delta */
    out[0] = pc1[0];
    uint32_t lim = (num_active + 1U < num) ? (num_active + 1U) : num;
    for (uint32_t i = 1; i < lim; i++) {
        out[i] = sign_extend32(out[i - 1] + pc1[i], chan_bits);
    }

    int32_t denhalf = (denshift > 0) ? (1 << (denshift - 1U)) : 0;

    for (uint32_t i = num_active + 1U; i < num; i++) {
        int32_t top = out[i - num_active - 1U];
        int32_t sum1 = denhalf;
        for (uint32_t j = 0; j < num_active; j++) {
            sum1 += (out[i - 1U - j] - top) * (int32_t)coefs[j];
        }
        int32_t del = pc1[i];
        int32_t del0 = del;
        int32_t pred = top + del0 + (sum1 >> denshift);
        out[i] = sign_extend32(pred, chan_bits);

        if (del0 > 0) {
            for (int32_t j = (int32_t)num_active - 1; j >= 0 && del > 0; j--) {
                int32_t dd = top - out[i - 1U - (uint32_t)j];
                int32_t sg = sign_of_int(dd);
                coefs[j] = (int16_t)(coefs[j] - sg);
                int32_t val = (dd * sg) >> denshift;
                del -= val * ((int32_t)num_active - j);
            }
        } else if (del0 < 0) {
            for (int32_t j = (int32_t)num_active - 1; j >= 0 && del < 0; j--) {
                int32_t dd = top - out[i - 1U - (uint32_t)j];
                int32_t sg = sign_of_int(dd);
                coefs[j] = (int16_t)(coefs[j] + sg);
                int32_t val = (dd * sg) >> denshift;
                del += val * ((int32_t)num_active - j);
            }
        }
    }
}

/* ---- Magic cookie parser ---- */

static const uint8_t *find_alac_config(const uint8_t *cookie, size_t len) {
    if (!cookie || len < 24) return NULL;
    if (len == 24) return cookie;

    /* Check for 36-byte 'alac' atom (4B size + 'alac' + 4B ver/flags + 24B config) */
    if (len >= 36 && memcmp(cookie + 4, "alac", 4) == 0) {
        return cookie + 12;
    }
    /* Scan top-level atoms (e.g. CAF kuki: 'frma' + 'alac' + 'terminator') */
    size_t pos = 0;
    while (pos + 8 <= len) {
        uint32_t asize = rd_be32(cookie + pos);
        if (asize < 8 || pos + asize > len) break;
        if (memcmp(cookie + pos + 4, "alac", 4) == 0 && asize >= 36) {
            return cookie + pos + 12;
        }
        pos += asize;
    }
    /* Fallback: if cookie >= 28 bytes and starts with 4 zero bytes (version/flags) */
    if (len >= 28 && rd_be32(cookie) == 0) {
        return cookie + 4;
    }
    return cookie;
}

bool alac_decoder_init(alac_decoder_t *dec, const uint8_t *cookie, size_t cookie_len) {
    if (!dec) return false;
    memset(dec, 0, sizeof(*dec));

    const uint8_t *cfg = find_alac_config(cookie, cookie_len);
    if (!cfg) return false;

    dec->cfg.frame_length       = rd_be32(cfg + 0);
    dec->cfg.compatible_version = cfg[4];
    dec->cfg.bit_depth          = cfg[5];
    dec->cfg.pb                 = cfg[6];
    dec->cfg.mb                 = cfg[7];
    dec->cfg.kb                 = cfg[8];
    dec->cfg.num_channels       = cfg[9];
    dec->cfg.max_run            = rd_be16(cfg + 10);
    dec->cfg.max_frame_bytes    = rd_be32(cfg + 12);
    dec->cfg.avg_bit_rate       = rd_be32(cfg + 16);
    dec->cfg.sample_rate        = rd_be32(cfg + 20);

    if (dec->cfg.frame_length == 0 || dec->cfg.frame_length > 65536 ||
        dec->cfg.num_channels == 0 || dec->cfg.num_channels > 8 ||
        (dec->cfg.bit_depth != 16 && dec->cfg.bit_depth != 20 &&
         dec->cfg.bit_depth != 24 && dec->cfg.bit_depth != 32)) {
        return false;
    }

    dec->buf_cap      = dec->cfg.frame_length;
    dec->mix_buf[0]   = (int32_t *)calloc(dec->buf_cap, sizeof(int32_t));
    dec->mix_buf[1]   = (int32_t *)calloc(dec->buf_cap, sizeof(int32_t));
    dec->pred_buf     = (int32_t *)calloc(dec->buf_cap, sizeof(int32_t));
    dec->extra_buf[0] = (uint16_t *)calloc(dec->buf_cap, sizeof(uint16_t));
    dec->extra_buf[1] = (uint16_t *)calloc(dec->buf_cap, sizeof(uint16_t));
    if (!dec->mix_buf[0] || !dec->mix_buf[1] || !dec->pred_buf ||
        !dec->extra_buf[0] || !dec->extra_buf[1]) {
        alac_decoder_free(dec);
        return false;
    }
    dec->initialized = true;
    return true;
}

void alac_decoder_free(alac_decoder_t *dec) {
    if (!dec) return;
    free(dec->mix_buf[0]);
    free(dec->mix_buf[1]);
    free(dec->pred_buf);
    free(dec->extra_buf[0]);
    free(dec->extra_buf[1]);
    memset(dec, 0, sizeof(*dec));
}

bool alac_decoder_decode_packet(alac_decoder_t *dec,
                                const uint8_t  *pkt,
                                size_t          pkt_len,
                                int32_t        *out_interleaved,
                                uint32_t        max_frames,
                                uint32_t       *out_frames) {
    if (!dec || !dec->initialized || !pkt || pkt_len == 0 || !out_interleaved || !out_frames) {
        return false;
    }
    *out_frames = 0;

    alac_br_t br;
    br_init(&br, pkt, pkt_len);

    uint32_t total_ch = dec->cfg.num_channels;
    uint32_t ch_idx   = 0;
    uint32_t pkt_frames = 0;

    while (br.bit_pos + 3U <= br.bit_len) {
        uint32_t tag = br_read(&br, 3U);
        if (tag == 7U) { /* ID_END */
            break;
        }
        if (tag == 6U) { /* ID_FIL */
            uint32_t cnt = br_read(&br, 4U);
            if (cnt == 15U) {
                cnt += br_read(&br, 8U) - 1U;
            }
            br_skip(&br, (size_t)cnt * 8U);
            continue;
        }
        if (tag == 4U) { /* ID_DSE */
            (void)br_read(&br, 4U);
            uint32_t align = br_read(&br, 1U);
            uint32_t cnt = br_read(&br, 8U);
            if (cnt == 255U) cnt += br_read(&br, 8U);
            if (align && (br.bit_pos & 7U)) {
                br_skip(&br, 8U - (br.bit_pos & 7U));
            }
            br_skip(&br, (size_t)cnt * 8U);
            continue;
        }
        if (tag != 0U && tag != 1U && tag != 3U) {
            return false;
        }

        uint32_t elem_ch = (tag == 1U) ? 2U : 1U;
        if (ch_idx + elem_ch > total_ch) return false;

        (void)br_read(&br, 4U);  /* elementInstanceTag */
        (void)br_read(&br, 12U); /* unusedHeader */
        uint32_t has_size    = br_read(&br, 1U);
        uint32_t extra_bytes = br_read(&br, 2U);
        uint32_t escape_flag = br_read(&br, 1U);
        unsigned extra_bits  = extra_bytes * 8U;

        uint32_t num_samples = has_size ? br_read_long(&br, 32U) : dec->cfg.frame_length;
        if (num_samples == 0 || num_samples > max_frames || num_samples > dec->buf_cap) {
            return false;
        }
        if (pkt_frames == 0) pkt_frames = num_samples;

        if (escape_flag) {
            /* Uncompressed raw PCM samples */
            for (uint32_t i = 0; i < num_samples; i++) {
                for (uint32_t c = 0; c < elem_ch; c++) {
                    uint32_t raw = br_read_long(&br, dec->cfg.bit_depth);
                    out_interleaved[i * total_ch + ch_idx + c] =
                        sign_extend32((int32_t)raw, dec->cfg.bit_depth);
                }
            }
            ch_idx += elem_ch;
            continue;
        }

        /* Compressed SCE / CPE */
        uint32_t mix_bits = 0, mix_res = 0;
        if (elem_ch == 2U) {
            mix_bits = br_read(&br, 8U);
            mix_res  = br_read(&br, 8U);
        }

        uint32_t mode[2] = { 0, 0 };
        uint32_t denshift[2] = { 0, 0 };
        uint32_t pbfactor[2] = { 0, 0 };
        uint32_t num_coefs[2] = { 0, 0 };
        int16_t  coefs[2][32];
        memset(coefs, 0, sizeof(coefs));

        for (uint32_t c = 0; c < elem_ch; c++) {
            mode[c]      = br_read(&br, 4U);
            denshift[c]  = br_read(&br, 4U);
            pbfactor[c]  = br_read(&br, 3U);
            num_coefs[c] = br_read(&br, 5U);
            for (uint32_t j = 0; j < num_coefs[c]; j++) {
                coefs[c][j] = (int16_t)br_read(&br, 16U);
            }
        }

        if (extra_bits > 0) {
            for (uint32_t i = 0; i < num_samples; i++) {
                for (uint32_t c = 0; c < elem_ch; c++) {
                    dec->extra_buf[c][i] = (uint16_t)br_read(&br, extra_bits);
                }
            }
        }

        unsigned chan_bits = (unsigned)dec->cfg.bit_depth - extra_bits + (elem_ch == 2U ? 1U : 0U);
        if (chan_bits > 32U) return false;

        for (uint32_t c = 0; c < elem_ch; c++) {
            uint32_t pb_local = ((uint32_t)dec->cfg.pb * pbfactor[c]) >> 2;
            if (!alac_ag_decode(&br, dec->cfg.mb, pb_local, dec->cfg.kb,
                                dec->pred_buf, num_samples, chan_bits)) {
                return false;
            }
            if (mode[c] == 15U) {
                /* Two-pass: general FIR then 1st-order delta */
                alac_unpc_block(dec->pred_buf, dec->pred_buf, num_samples,
                                coefs[c], num_coefs[c], chan_bits, denshift[c]);
                alac_unpc_block(dec->pred_buf, dec->mix_buf[c], num_samples,
                                coefs[c], 31U, chan_bits, 0U);
            } else {
                alac_unpc_block(dec->pred_buf, dec->mix_buf[c], num_samples,
                                coefs[c], num_coefs[c], chan_bits, denshift[c]);
            }
        }

        /* Stereo unmix + extra LSB recombination */
        if (elem_ch == 2U) {
            for (uint32_t i = 0; i < num_samples; i++) {
                int32_t l, r;
                if (mix_res != 0) {
                    int32_t u = dec->mix_buf[0][i];
                    int32_t v = dec->mix_buf[1][i];
                    r = u - ((v * (int32_t)mix_res) >> mix_bits);
                    l = r + v;
                } else {
                    l = dec->mix_buf[0][i];
                    r = dec->mix_buf[1][i];
                }
                if (extra_bits > 0) {
                    l = (l << extra_bits) | (int32_t)dec->extra_buf[0][i];
                    r = (r << extra_bits) | (int32_t)dec->extra_buf[1][i];
                }
                out_interleaved[i * total_ch + ch_idx + 0] = sign_extend32(l, dec->cfg.bit_depth);
                out_interleaved[i * total_ch + ch_idx + 1] = sign_extend32(r, dec->cfg.bit_depth);
            }
        } else {
            for (uint32_t i = 0; i < num_samples; i++) {
                int32_t s = dec->mix_buf[0][i];
                if (extra_bits > 0) {
                    s = (s << extra_bits) | (int32_t)dec->extra_buf[0][i];
                }
                out_interleaved[i * total_ch + ch_idx] = sign_extend32(s, dec->cfg.bit_depth);
            }
        }

        ch_idx += elem_ch;
    }

    *out_frames = pkt_frames;
    return (pkt_frames > 0 && ch_idx == total_ch);
}
