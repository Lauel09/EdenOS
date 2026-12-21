/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libcompression.c -- Apple-ABI /usr/lib/libcompression.dylib wrapper
 * backed exclusively by permissively licensed upstream codecs:
 *   - COMPRESSION_LZFSE:   in-tree contrib/lzfse (BSD-3-Clause)
 *   - COMPRESSION_LZ4:     upstream lz4 (BSD-2-Clause) with Apple bv41/bv4-/bv4$ framing
 *   - COMPRESSION_LZ4_RAW: upstream lz4 (BSD-2-Clause) raw block format
 *   - COMPRESSION_ZLIB:    sysroot /usr/lib/libz.1.dylib (RFC 1951 raw deflate)
 *   - COMPRESSION_LZMA:    sysroot /usr/lib/liblzma.5.dylib (XZ container)
 *   - COMPRESSION_BROTLI:  upstream google/brotli (MIT, RFC 7932 raw stream)
 */

#include "compression.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <lzfse.h>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wunused-parameter"
#include "lzfse_internal.h"
#pragma clang diagnostic pop

#include <lz4.h>
#include <lz4frame.h>
#include <zlib.h>
#include <lzma.h>
#include <brotli/encode.h>
#include <brotli/decode.h>

#define EXPORT __attribute__((visibility("default")))

/* Apple COMPRESSION_LZ4 block framing constants */
static const uint8_t BV41_MAGIC[4] = { 'b', 'v', '4', '1' };
static const uint8_t BV4U_MAGIC[4] = { 'b', 'v', '4', '-' };
static const uint8_t BV4E_MAGIC[4] = { 'b', 'v', '4', '$' };
static const uint8_t LZ4F_MAGIC[4] = { 0x04, 0x22, 0x4D, 0x18 };
static const uint8_t BVXE_MAGIC[4] = { 'b', 'v', 'x', '$' };

#define BROTLI_DEFAULT_QUALITY_APPLE 6
#define BROTLI_DEFAULT_LGWIN_APPLE   22

#define STREAM_CHUNK_SIZE        (64u * 1024u)
#define LZFSE_HISTORY_WINDOW     (262144u) /* >= LZFSE_ENCODE_MAX_D_VALUE (262139) */
#define LZFSE_DEC_OUT_BUF_SIZE   (LZFSE_HISTORY_WINDOW + 131072u) /* 384 KiB */

static inline void write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t read_le32(const uint8_t *p) {
    return ((uint32_t)p[0])
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* =========================================================================
 * Apple bv41/bv4-/bv4$ LZ4 framing helpers (wrapping upstream LZ4)
 * ========================================================================= */

static size_t lz4_apple_encode_buffer(uint8_t *dst, size_t dst_size,
                                      const uint8_t *src, size_t src_size) {
    const size_t chunk_max = STREAM_CHUNK_SIZE; /* 64 KiB per bv41 block (Apple streaming decoder limit) */
    size_t src_off = 0;
    size_t dst_off = 0;

    while (src_off < src_size) {
        size_t chunk = src_size - src_off;
        if (chunk > chunk_max) chunk = chunk_max;

        /* Need at least 12 bytes header + 4 bytes end-of-stream */
        if (dst_off + 12 + 4 > dst_size) return 0;

        size_t avail = dst_size - dst_off - 12 - 4;
        int max_dst = (avail > (size_t)INT_MAX) ? INT_MAX : (int)avail;
        int csz = LZ4_compress_default((const char *)(src + src_off),
                                       (char *)(dst + dst_off + 12),
                                       (int)chunk, max_dst);
        if (csz > 0 && (size_t)csz < chunk) {
            memcpy(dst + dst_off, BV41_MAGIC, 4);
            write_le32(dst + dst_off + 4, (uint32_t)chunk);
            write_le32(dst + dst_off + 8, (uint32_t)csz);
            dst_off += 12 + (size_t)csz;
        } else {
            /* Store uncompressed block (bv4-) */
            if (dst_off + 8 + chunk + 4 > dst_size) return 0;
            memcpy(dst + dst_off, BV4U_MAGIC, 4);
            write_le32(dst + dst_off + 4, (uint32_t)chunk);
            memcpy(dst + dst_off + 8, src + src_off, chunk);
            dst_off += 8 + chunk;
        }
        src_off += chunk;
    }

    if (dst_off + 4 > dst_size) return 0;
    memcpy(dst + dst_off, BV4E_MAGIC, 4);
    dst_off += 4;
    return dst_off;
}

static size_t lz4_apple_decode_buffer(uint8_t *dst, size_t dst_size,
                                      const uint8_t *src, size_t src_size) {
    if (src_size < 4) return 0;

    /* Also accept standard LZ4 frame format if passed */
    if (memcmp(src, LZ4F_MAGIC, 4) == 0) {
        LZ4F_dctx *dctx = NULL;
        if (LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION))) {
            return 0;
        }
        size_t src_off = 0, dst_off = 0;
        size_t ret = 1;
        while (ret != 0 && src_off < src_size) {
            size_t d_avail = dst_size - dst_off;
            size_t s_avail = src_size - src_off;
            if (d_avail == 0) {
                /* Destination full before end of frame -> truncation contract */
                LZ4F_freeDecompressionContext(dctx);
                return dst_size;
            }
            ret = LZ4F_decompress(dctx, dst + dst_off, &d_avail,
                                  src + src_off, &s_avail, NULL);
            if (LZ4F_isError(ret)) {
                LZ4F_freeDecompressionContext(dctx);
                return 0;
            }
            dst_off += d_avail;
            src_off += s_avail;
            if (ret != 0 && dst_off == dst_size) {
                LZ4F_freeDecompressionContext(dctx);
                return dst_size;
            }
            if (s_avail == 0 && d_avail == 0 && ret != 0) {
                LZ4F_freeDecompressionContext(dctx);
                return 0;
            }
        }
        LZ4F_freeDecompressionContext(dctx);
        return (ret == 0) ? dst_off : 0;
    }

    size_t src_off = 0;
    size_t dst_off = 0;
    int saw_end = 0;

    while (src_off + 4 <= src_size) {
        if (memcmp(src + src_off, BV4E_MAGIC, 4) == 0) {
            saw_end = 1;
            src_off += 4;
            break;
        } else if (memcmp(src + src_off, BV41_MAGIC, 4) == 0) {
            if (src_off + 12 > src_size) return 0;
            uint32_t raw_sz = read_le32(src + src_off + 4);
            uint32_t cmp_sz = read_le32(src + src_off + 8);
            src_off += 12;
            if (src_off + cmp_sz > src_size) return 0;
            if (raw_sz > (uint32_t)INT_MAX || cmp_sz > (uint32_t)INT_MAX) return 0;
            /* Apple bv41 blocks are dependent: each block may reference up to 64 KiB of prior output */
            size_t dict_sz = (dst_off > 65536u) ? 65536u : dst_off;
            const char *dict_ptr = (dict_sz > 0) ? (const char *)(dst + dst_off - dict_sz) : NULL;
            if (dst_off + raw_sz > dst_size) {
                /* Apple truncation contract: fill remaining dst_size bytes and return dst_size */
                size_t need = dst_size - dst_off;
                if (need > 0) {
                    if (dict_sz == 0) {
                        int dec = LZ4_decompress_safe_partial(
                            (const char *)(src + src_off),
                            (char *)(dst + dst_off),
                            (int)cmp_sz, (int)need, (int)need);
                        if (dec < 0 || (size_t)dec < need) return 0;
                    } else {
                        uint8_t *tmp = (uint8_t *)malloc(raw_sz);
                        if (!tmp) return 0;
                        int dec = LZ4_decompress_safe_usingDict(
                            (const char *)(src + src_off), (char *)tmp,
                            (int)cmp_sz, (int)raw_sz, dict_ptr, (int)dict_sz);
                        if (dec < 0 || (uint32_t)dec != raw_sz) { free(tmp); return 0; }
                        memcpy(dst + dst_off, tmp, need);
                        free(tmp);
                    }
                }
                return dst_size;
            }
            int dec = LZ4_decompress_safe_usingDict(
                (const char *)(src + src_off),
                (char *)(dst + dst_off),
                (int)cmp_sz, (int)raw_sz,
                dict_ptr, (int)dict_sz);
            if (dec < 0 || (uint32_t)dec != raw_sz) return 0;
            src_off += cmp_sz;
            dst_off += raw_sz;
        } else if (memcmp(src + src_off, BV4U_MAGIC, 4) == 0) {
            if (src_off + 8 > src_size) return 0;
            uint32_t raw_sz = read_le32(src + src_off + 4);
            src_off += 8;
            if (src_off + raw_sz > src_size) return 0;
            if (dst_off + raw_sz > dst_size) {
                size_t need = dst_size - dst_off;
                if (need > 0) memcpy(dst + dst_off, src + src_off, need);
                return dst_size;
            }
            memcpy(dst + dst_off, src + src_off, raw_sz);
            src_off += raw_sz;
            dst_off += raw_sz;
        } else {
            return 0;
        }
    }

    return saw_end ? dst_off : 0;
}

/* =========================================================================
 * Scratch buffer size queries
 * ========================================================================= */

EXPORT size_t
compression_encode_scratch_buffer_size(compression_algorithm algorithm) {
    switch (algorithm) {
        case COMPRESSION_LZFSE:
            return lzfse_encode_scratch_size();
        case COMPRESSION_LZ4:
        case COMPRESSION_LZ4_RAW:
            return 65536;
        case COMPRESSION_ZLIB:
            return 65536;
        case COMPRESSION_LZMA:
            return 65536;
        case COMPRESSION_BROTLI:
            return 65536;
        default:
            return 0;
    }
}

EXPORT size_t
compression_decode_scratch_buffer_size(compression_algorithm algorithm) {
    switch (algorithm) {
        case COMPRESSION_LZFSE:
            return lzfse_decode_scratch_size();
        case COMPRESSION_LZ4:
        case COMPRESSION_LZ4_RAW:
            return 65536;
        case COMPRESSION_ZLIB:
            return 65536;
        case COMPRESSION_LZMA:
            return 65536;
        case COMPRESSION_BROTLI:
            return 65536;
        default:
            return 0;
    }
}

/* =========================================================================
 * One-shot buffer encode / decode
 * ========================================================================= */

EXPORT size_t
compression_encode_buffer(uint8_t * __restrict dst_buffer, size_t dst_size,
                          const uint8_t * __restrict src_buffer, size_t src_size,
                          void * __restrict scratch_buffer,
                          compression_algorithm algorithm) {
    if (!dst_buffer || dst_size == 0 || (!src_buffer && src_size > 0)) {
        return 0;
    }

    switch (algorithm) {
        case COMPRESSION_LZFSE: {
            void *scratch = scratch_buffer;
            void *owned = NULL;
            if (!scratch) {
                size_t ssz = lzfse_encode_scratch_size();
                if (ssz > 0) {
                    owned = malloc(ssz);
                    if (!owned) return 0;
                    scratch = owned;
                }
            }
            size_t out = lzfse_encode_buffer(dst_buffer, dst_size,
                                             src_buffer, src_size, scratch);
            free(owned);
            return out;
        }

        case COMPRESSION_LZ4:
            return lz4_apple_encode_buffer(dst_buffer, dst_size, src_buffer, src_size);

        case COMPRESSION_LZ4_RAW: {
            if (src_size > (size_t)INT_MAX) return 0;
            int max_dst = (dst_size > (size_t)INT_MAX) ? INT_MAX : (int)dst_size;
            int res = LZ4_compress_default((const char *)src_buffer,
                                           (char *)dst_buffer,
                                           (int)src_size, max_dst);
            return (res > 0) ? (size_t)res : 0;
        }

        case COMPRESSION_ZLIB: {
            z_stream zs;
            memset(&zs, 0, sizeof(zs));
            /* Apple COMPRESSION_ZLIB uses raw deflate (RFC 1951, windowBits = -15) */
            if (deflateInit2(&zs, 5, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
                return 0;
            }
            zs.next_in = (Bytef *)src_buffer;
            zs.avail_in = (uInt)(src_size > UINT_MAX ? UINT_MAX : src_size);
            zs.next_out = (Bytef *)dst_buffer;
            zs.avail_out = (uInt)(dst_size > UINT_MAX ? UINT_MAX : dst_size);
            int zret = deflate(&zs, Z_FINISH);
            size_t produced = (size_t)zs.total_out;
            deflateEnd(&zs);
            return (zret == Z_STREAM_END) ? produced : 0;
        }

        case COMPRESSION_LZMA: {
            size_t out_pos = 0;
            lzma_ret lret = lzma_easy_buffer_encode(6, LZMA_CHECK_CRC64, NULL,
                                                    src_buffer, src_size,
                                                    dst_buffer, &out_pos, dst_size);
            return (lret == LZMA_OK) ? out_pos : 0;
        }

        case COMPRESSION_BROTLI: {
            size_t encoded_size = dst_size;
            BROTLI_BOOL ok = BrotliEncoderCompress(
                BROTLI_DEFAULT_QUALITY_APPLE,
                BROTLI_DEFAULT_LGWIN_APPLE,
                BROTLI_MODE_GENERIC,
                src_size, src_buffer,
                &encoded_size, dst_buffer);
            return ok ? encoded_size : 0;
        }

        default:
            return 0;
    }
}

EXPORT size_t
compression_decode_buffer(uint8_t * __restrict dst_buffer, size_t dst_size,
                          const uint8_t * __restrict src_buffer, size_t src_size,
                          void * __restrict scratch_buffer,
                          compression_algorithm algorithm) {
    if (!dst_buffer || dst_size == 0 || !src_buffer || src_size == 0) {
        return 0;
    }

    switch (algorithm) {
        case COMPRESSION_LZFSE: {
            void *scratch = scratch_buffer;
            void *owned = NULL;
            if (!scratch) {
                size_t ssz = lzfse_decode_scratch_size();
                if (ssz > 0) {
                    owned = malloc(ssz);
                    if (!owned) return 0;
                    scratch = owned;
                }
            }
            /* lzfse_decode_buffer returns dst_size on destination overflow */
            size_t out = lzfse_decode_buffer(dst_buffer, dst_size,
                                             src_buffer, src_size, scratch);
            free(owned);
            return out;
        }

        case COMPRESSION_LZ4:
            return lz4_apple_decode_buffer(dst_buffer, dst_size, src_buffer, src_size);

        case COMPRESSION_LZ4_RAW: {
            if (src_size > (size_t)INT_MAX) return 0;
            int max_dst = (dst_size > (size_t)INT_MAX) ? INT_MAX : (int)dst_size;
            int res = LZ4_decompress_safe((const char *)src_buffer,
                                          (char *)dst_buffer,
                                          (int)src_size, max_dst);
            if (res >= 0) return (size_t)res;
            /* Check destination-overflow truncation contract via partial decode */
            res = LZ4_decompress_safe_partial((const char *)src_buffer,
                                              (char *)dst_buffer,
                                              (int)src_size, max_dst, max_dst);
            return (res >= max_dst) ? dst_size : 0;
        }

        case COMPRESSION_ZLIB: {
            z_stream zs;
            memset(&zs, 0, sizeof(zs));
            if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
                return 0;
            }
            zs.next_in = (Bytef *)src_buffer;
            zs.avail_in = (uInt)(src_size > UINT_MAX ? UINT_MAX : src_size);
            zs.next_out = (Bytef *)dst_buffer;
            zs.avail_out = (uInt)(dst_size > UINT_MAX ? UINT_MAX : dst_size);
            int zret = inflate(&zs, Z_FINISH);
            size_t produced = (size_t)zs.total_out;
            uInt avail_out_after = zs.avail_out;
            inflateEnd(&zs);
            if (zret == Z_STREAM_END) return produced;
            if ((zret == Z_OK || zret == Z_BUF_ERROR) && avail_out_after == 0) {
                return dst_size;
            }
            return 0;
        }

        case COMPRESSION_LZMA: {
            lzma_stream ls = LZMA_STREAM_INIT;
            if (lzma_stream_decoder(&ls, UINT64_MAX, 0) != LZMA_OK) {
                return 0;
            }
            ls.next_in = src_buffer;
            ls.avail_in = src_size;
            ls.next_out = dst_buffer;
            ls.avail_out = dst_size;
            lzma_ret lret = lzma_code(&ls, LZMA_FINISH);
            size_t produced = (size_t)(dst_size - ls.avail_out);
            size_t avail_out_after = ls.avail_out;
            lzma_end(&ls);
            if (lret == LZMA_STREAM_END) return produced;
            if (lret == LZMA_OK && avail_out_after == 0) return dst_size;
            return 0;
        }

        case COMPRESSION_BROTLI: {
            BrotliDecoderState *dec = BrotliDecoderCreateInstance(NULL, NULL, NULL);
            if (!dec) return 0;
            size_t avail_in = src_size;
            const uint8_t *next_in = src_buffer;
            size_t avail_out = dst_size;
            uint8_t *next_out = dst_buffer;
            size_t total_out = 0;
            BrotliDecoderResult r = BrotliDecoderDecompressStream(
                dec, &avail_in, &next_in, &avail_out, &next_out, &total_out);
            BrotliDecoderDestroyInstance(dec);
            if (r == BROTLI_DECODER_RESULT_SUCCESS) return total_out;
            if (r == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) return dst_size;
            return 0;
        }

        default:
            return 0;
    }
}

/* =========================================================================
 * Streaming API
 * ========================================================================= */

#define STREAM_MAGIC 0x4544434Du /* 'EDCM' */

typedef enum {
    LZ4D_READ_MAGIC = 0,
    LZ4D_READ_BV41_HDR,
    LZ4D_READ_BV41_PAYLOAD,
    LZ4D_DRAIN_BLOCK,
    LZ4D_READ_BV4U_HDR,
    LZ4D_COPY_BV4U_RAW,
    LZ4D_LZ4F_MODE,
} lz4_dec_phase;

typedef struct {
    uint32_t magic;
    int state_owned; /* 1 = heap-allocated by init, 0 = caller state_buffer */
    compression_stream_operation op;
    compression_algorithm alg;
    int finished;

    /* Native zlib backend */
    z_stream zs;
    int zs_init;

    /* Native lzma backend */
    lzma_stream ls;
    int ls_init;

    /* Native brotli backend */
    BrotliEncoderState *br_enc;
    BrotliDecoderState *br_dec;

    /* Bounded chunked LZFSE encode backend */
    uint8_t *chunk_in;
    size_t chunk_in_len;
    size_t chunk_in_cap;
    uint8_t *chunk_out;
    size_t chunk_out_len;
    size_t chunk_out_off;
    size_t chunk_out_cap;
    void *lzfse_scratch;
    int emitted_any;
    int emitted_eos;

    /* Bounded streaming LZFSE decode backend (native lzfse_decode + sliding window) */
    lzfse_decoder_state *lzfse_dec;
    uint8_t *lzfse_in_buf;
    size_t lzfse_in_len;
    size_t lzfse_in_cap;
    uint8_t *lzfse_out_buf;
    size_t lzfse_out_drained;

    /* Bounded block-by-block LZ4 decode backend */
    lz4_dec_phase lz4d_phase;
    uint8_t lz4d_hdr[12];
    size_t lz4d_hdr_have;
    uint32_t lz4d_raw_sz;
    uint32_t lz4d_cmp_sz;
    uint32_t lz4d_raw_rem;
    uint8_t *lz4d_dict;
    size_t lz4d_dict_len;
    LZ4F_dctx *lz4f_dctx;

    /* LZ4_RAW single-block finalize backend (unframed format by Apple spec) */
    int lz4raw_processed;
} eden_stream_state;

static int buf_reserve(uint8_t **buf, size_t *cap, size_t need) {
    if (need <= *cap) return 0;
    size_t ncap = (*cap == 0) ? 4096 : *cap;
    while (ncap < need) {
        if (ncap > SIZE_MAX / 2) return -1;
        ncap *= 2;
    }
    uint8_t *nb = (uint8_t *)realloc(*buf, ncap);
    if (!nb) return -1;
    *buf = nb;
    *cap = ncap;
    return 0;
}

static int buf_append(uint8_t **buf, size_t *len, size_t *cap,
                      const uint8_t *data, size_t n) {
    if (n == 0) return 0;
    if (*len > SIZE_MAX - n) return -1;
    if (buf_reserve(buf, cap, *len + n) != 0) return -1;
    memcpy(*buf + *len, data, n);
    *len += n;
    return 0;
}

static void drain_chunk_out(compression_stream *stream, eden_stream_state *st) {
    if (st->chunk_out_off >= st->chunk_out_len || stream->dst_size == 0) return;
    size_t rem = st->chunk_out_len - st->chunk_out_off;
    size_t take = (rem < stream->dst_size) ? rem : stream->dst_size;
    memcpy(stream->dst_ptr, st->chunk_out + st->chunk_out_off, take);
    stream->dst_ptr += take;
    stream->dst_size -= take;
    st->chunk_out_off += take;
    if (st->chunk_out_off == st->chunk_out_len) {
        st->chunk_out_off = 0;
        st->chunk_out_len = 0;
    }
}

static void state_cleanup_backend(eden_stream_state *st) {
    if (st->zs_init) {
        if (st->op == COMPRESSION_STREAM_ENCODE) deflateEnd(&st->zs);
        else inflateEnd(&st->zs);
        st->zs_init = 0;
    }
    if (st->ls_init) {
        lzma_end(&st->ls);
        st->ls_init = 0;
    }
    if (st->br_enc) {
        BrotliEncoderDestroyInstance(st->br_enc);
        st->br_enc = NULL;
    }
    if (st->br_dec) {
        BrotliDecoderDestroyInstance(st->br_dec);
        st->br_dec = NULL;
    }
    free(st->chunk_in);
    st->chunk_in = NULL;
    st->chunk_in_len = 0;
    st->chunk_in_cap = 0;

    free(st->chunk_out);
    st->chunk_out = NULL;
    st->chunk_out_len = 0;
    st->chunk_out_off = 0;
    st->chunk_out_cap = 0;

    free(st->lzfse_scratch);
    st->lzfse_scratch = NULL;

    free(st->lzfse_dec);
    st->lzfse_dec = NULL;
    free(st->lzfse_in_buf);
    st->lzfse_in_buf = NULL;
    st->lzfse_in_len = 0;
    st->lzfse_in_cap = 0;
    free(st->lzfse_out_buf);
    st->lzfse_out_buf = NULL;
    st->lzfse_out_drained = 0;

    free(st->lz4d_dict);
    st->lz4d_dict = NULL;
    st->lz4d_dict_len = 0;

    if (st->lz4f_dctx) {
        LZ4F_freeDecompressionContext(st->lz4f_dctx);
        st->lz4f_dctx = NULL;
    }

    st->emitted_any = 0;
    st->emitted_eos = 0;
    st->lz4d_phase = LZ4D_READ_MAGIC;
    st->lz4d_hdr_have = 0;
    st->lz4d_raw_sz = 0;
    st->lz4d_cmp_sz = 0;
    st->lz4d_raw_rem = 0;
    st->lz4raw_processed = 0;
    st->finished = 0;
}

static compression_status state_init_backend(eden_stream_state *st,
                                             compression_stream_operation op,
                                             compression_algorithm alg) {
    if (op != COMPRESSION_STREAM_ENCODE && op != COMPRESSION_STREAM_DECODE) {
        return COMPRESSION_STATUS_ERROR;
    }
    st->op = op;
    st->alg = alg;
    st->finished = 0;

    switch (alg) {
        case COMPRESSION_ZLIB:
            memset(&st->zs, 0, sizeof(st->zs));
            if (op == COMPRESSION_STREAM_ENCODE) {
                if (deflateInit2(&st->zs, 5, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
                    return COMPRESSION_STATUS_ERROR;
            } else {
                if (inflateInit2(&st->zs, -MAX_WBITS) != Z_OK)
                    return COMPRESSION_STATUS_ERROR;
            }
            st->zs_init = 1;
            return COMPRESSION_STATUS_OK;

        case COMPRESSION_LZMA: {
            lzma_stream init = LZMA_STREAM_INIT;
            st->ls = init;
            lzma_ret lr = (op == COMPRESSION_STREAM_ENCODE)
                ? lzma_easy_encoder(&st->ls, 6, LZMA_CHECK_CRC64)
                : lzma_stream_decoder(&st->ls, UINT64_MAX, 0);
            if (lr != LZMA_OK) return COMPRESSION_STATUS_ERROR;
            st->ls_init = 1;
            return COMPRESSION_STATUS_OK;
        }

        case COMPRESSION_BROTLI:
            if (op == COMPRESSION_STREAM_ENCODE) {
                st->br_enc = BrotliEncoderCreateInstance(NULL, NULL, NULL);
                if (!st->br_enc) return COMPRESSION_STATUS_ERROR;
                BrotliEncoderSetParameter(st->br_enc, BROTLI_PARAM_QUALITY, BROTLI_DEFAULT_QUALITY_APPLE);
                BrotliEncoderSetParameter(st->br_enc, BROTLI_PARAM_LGWIN, BROTLI_DEFAULT_LGWIN_APPLE);
            } else {
                st->br_dec = BrotliDecoderCreateInstance(NULL, NULL, NULL);
                if (!st->br_dec) return COMPRESSION_STATUS_ERROR;
            }
            return COMPRESSION_STATUS_OK;

        case COMPRESSION_LZFSE:
            if (op == COMPRESSION_STREAM_ENCODE) {
                st->chunk_in = (uint8_t *)malloc(STREAM_CHUNK_SIZE);
                st->chunk_out_cap = STREAM_CHUNK_SIZE + 4096;
                st->chunk_out = (uint8_t *)malloc(st->chunk_out_cap);
                size_t ssz = lzfse_encode_scratch_size();
                st->lzfse_scratch = (ssz > 0) ? malloc(ssz) : NULL;
                if (!st->chunk_in || !st->chunk_out || (ssz > 0 && !st->lzfse_scratch)) {
                    state_cleanup_backend(st);
                    return COMPRESSION_STATUS_ERROR;
                }
                st->chunk_in_cap = STREAM_CHUNK_SIZE;
            } else {
                st->lzfse_dec = (lzfse_decoder_state *)calloc(1, sizeof(lzfse_decoder_state));
                st->lzfse_out_buf = (uint8_t *)malloc(LZFSE_DEC_OUT_BUF_SIZE);
                if (!st->lzfse_dec || !st->lzfse_out_buf) {
                    state_cleanup_backend(st);
                    return COMPRESSION_STATUS_ERROR;
                }
                st->lzfse_dec->dst_begin = st->lzfse_out_buf;
                st->lzfse_dec->dst = st->lzfse_out_buf;
                st->lzfse_dec->dst_end = st->lzfse_out_buf + LZFSE_DEC_OUT_BUF_SIZE;
                st->lzfse_out_drained = 0;
            }
            return COMPRESSION_STATUS_OK;

        case COMPRESSION_LZ4:
            if (op == COMPRESSION_STREAM_ENCODE) {
                st->chunk_in = (uint8_t *)malloc(STREAM_CHUNK_SIZE);
                size_t bound = (size_t)LZ4_compressBound((int)STREAM_CHUNK_SIZE);
                st->chunk_out_cap = bound + 32;
                st->chunk_out = (uint8_t *)malloc(st->chunk_out_cap);
                if (!st->chunk_in || !st->chunk_out) {
                    state_cleanup_backend(st);
                    return COMPRESSION_STATUS_ERROR;
                }
                st->chunk_in_cap = STREAM_CHUNK_SIZE;
            } else {
                st->lz4d_dict = (uint8_t *)malloc(65536u);
                if (!st->lz4d_dict) {
                    state_cleanup_backend(st);
                    return COMPRESSION_STATUS_ERROR;
                }
                st->lz4d_dict_len = 0;
                st->lz4d_phase = LZ4D_READ_MAGIC;
                st->lz4d_hdr_have = 0;
            }
            return COMPRESSION_STATUS_OK;

        case COMPRESSION_LZ4_RAW:
            return COMPRESSION_STATUS_OK;

        default:
            return COMPRESSION_STATUS_ERROR;
    }
}

/* --- Bounded chunked LZFSE streaming encode --- */
static compression_status process_lzfse_encode(compression_stream *stream,
                                               eden_stream_state *st,
                                               int flags) {
    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;

    for (;;) {
        drain_chunk_out(stream, st);
        if (st->chunk_out_off < st->chunk_out_len) {
            return COMPRESSION_STATUS_OK;
        }
        if (st->emitted_eos) {
            st->finished = 1;
            return COMPRESSION_STATUS_END;
        }

        /* Fill chunk_in up to STREAM_CHUNK_SIZE */
        if (stream->src_size > 0 && st->chunk_in_len < STREAM_CHUNK_SIZE) {
            if (!stream->src_ptr) return COMPRESSION_STATUS_ERROR;
            size_t room = STREAM_CHUNK_SIZE - st->chunk_in_len;
            size_t take = (stream->src_size < room) ? stream->src_size : room;
            memcpy(st->chunk_in + st->chunk_in_len, stream->src_ptr, take);
            st->chunk_in_len += take;
            stream->src_ptr += take;
            stream->src_size -= take;
        }

        /* Emit a full chunk incrementally before finalize */
        if (st->chunk_in_len == STREAM_CHUNK_SIZE) {
            size_t out_n = lzfse_encode_buffer(st->chunk_out, st->chunk_out_cap,
                                               st->chunk_in, st->chunk_in_len,
                                               st->lzfse_scratch);
            if (out_n < 4 || memcmp(st->chunk_out + out_n - 4, BVXE_MAGIC, 4) != 0) {
                return COMPRESSION_STATUS_ERROR;
            }
            /* Strip trailing bvx$ so subsequent chunks form one valid LZFSE stream */
            st->chunk_out_len = out_n - 4;
            st->chunk_out_off = 0;
            st->chunk_in_len = 0;
            st->emitted_any = 1;
            continue;
        }

        if (!finalize) {
            return COMPRESSION_STATUS_OK;
        }

        /* Finalize: flush remaining bytes (or empty stream) with trailing bvx$ */
        if (st->chunk_in_len > 0 || !st->emitted_any) {
            size_t out_n = lzfse_encode_buffer(st->chunk_out, st->chunk_out_cap,
                                               st->chunk_in, st->chunk_in_len,
                                               st->lzfse_scratch);
            if (out_n == 0) return COMPRESSION_STATUS_ERROR;
            st->chunk_out_len = out_n;
            st->chunk_out_off = 0;
            st->chunk_in_len = 0;
            st->emitted_any = 1;
            st->emitted_eos = 1;
            continue;
        }

        /* Already emitted blocks and no trailing data: emit 4-byte bvx$ marker */
        memcpy(st->chunk_out, BVXE_MAGIC, 4);
        st->chunk_out_len = 4;
        st->chunk_out_off = 0;
        st->emitted_eos = 1;
    }
}

/* --- Bounded sliding-window LZFSE streaming decode --- */
static compression_status process_lzfse_decode(compression_stream *stream,
                                               eden_stream_state *st,
                                               int flags) {
    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;
    lzfse_decoder_state *dec = st->lzfse_dec;

    for (;;) {
        /* 1. Drain any already-decoded output bytes into caller's dst buffer */
        size_t produced = (size_t)(dec->dst - st->lzfse_out_buf);
        if (st->lzfse_out_drained < produced && stream->dst_size > 0) {
            size_t avail = produced - st->lzfse_out_drained;
            size_t take = (avail < stream->dst_size) ? avail : stream->dst_size;
            memcpy(stream->dst_ptr, st->lzfse_out_buf + st->lzfse_out_drained, take);
            stream->dst_ptr += take;
            stream->dst_size -= take;
            st->lzfse_out_drained += take;
        }

        /* Slide output window once drained exceeds LZFSE_HISTORY_WINDOW */
        if (st->lzfse_out_drained > LZFSE_HISTORY_WINDOW) {
            size_t shift = st->lzfse_out_drained - LZFSE_HISTORY_WINDOW;
            size_t keep = (size_t)(dec->dst - st->lzfse_out_buf) - shift;
            memmove(st->lzfse_out_buf, st->lzfse_out_buf + shift, keep);
            dec->dst -= shift;
            st->lzfse_out_drained -= shift;
        }

        /* If EOS reached and all decoded bytes drained, we're done */
        if (dec->end_of_stream) {
            if (st->lzfse_out_drained == (size_t)(dec->dst - st->lzfse_out_buf)) {
                st->finished = 1;
                return COMPRESSION_STATUS_END;
            }
            return COMPRESSION_STATUS_OK;
        }

        /* If caller's dst is full and we still have undrained bytes, return OK */
        if (stream->dst_size == 0 &&
            st->lzfse_out_drained < (size_t)(dec->dst - st->lzfse_out_buf)) {
            return COMPRESSION_STATUS_OK;
        }

        /* 2. Feed input bytes from caller into lzfse_in_buf (bounded chunk) */
        if (stream->src_size > 0 && st->lzfse_in_len < STREAM_CHUNK_SIZE * 2) {
            if (!stream->src_ptr) return COMPRESSION_STATUS_ERROR;
            size_t want = (STREAM_CHUNK_SIZE * 2) - st->lzfse_in_len;
            size_t take = (stream->src_size < want) ? stream->src_size : want;
            if (buf_append(&st->lzfse_in_buf, &st->lzfse_in_len, &st->lzfse_in_cap,
                           stream->src_ptr, take) != 0) {
                return COMPRESSION_STATUS_ERROR;
            }
            stream->src_ptr += take;
            stream->src_size -= take;
        }

        /* Run resumable lzfse_decode on buffered input */
        dec->src_begin = st->lzfse_in_buf;
        dec->src = st->lzfse_in_buf;
        dec->src_end = st->lzfse_in_buf + st->lzfse_in_len;
        dec->dst_begin = st->lzfse_out_buf;
        dec->dst_end = st->lzfse_out_buf + LZFSE_DEC_OUT_BUF_SIZE;

        int status = lzfse_decode(dec);

        /* Compact consumed input bytes */
        size_t consumed = (size_t)(dec->src - st->lzfse_in_buf);
        if (consumed > 0) {
            size_t rem = st->lzfse_in_len - consumed;
            if (rem > 0) memmove(st->lzfse_in_buf, st->lzfse_in_buf + consumed, rem);
            st->lzfse_in_len = rem;
        }

        if (status == LZFSE_STATUS_ERROR) {
            return COMPRESSION_STATUS_ERROR;
        }
        if (status == LZFSE_STATUS_OK) {
            /* Loop to drain remaining bytes and return END */
            continue;
        }
        if (status == LZFSE_STATUS_DST_FULL) {
            /* Loop to drain into caller's dst and slide window */
            continue;
        }
        /* LZFSE_STATUS_SRC_EMPTY: need more input (e.g. a large compressed block) */
        if (stream->src_size > 0) {
            /* Append more input even if lzfse_in_len >= 2*STREAM_CHUNK_SIZE (for large single block) */
            size_t take = (stream->src_size < STREAM_CHUNK_SIZE) ? stream->src_size : STREAM_CHUNK_SIZE;
            if (buf_append(&st->lzfse_in_buf, &st->lzfse_in_len, &st->lzfse_in_cap,
                           stream->src_ptr, take) != 0) {
                return COMPRESSION_STATUS_ERROR;
            }
            stream->src_ptr += take;
            stream->src_size -= take;
            continue;
        }
        /* No more input available in this call */
        if (finalize) {
            /* Drain any pending output first? No, stream ended without bvx$ -> error */
            return COMPRESSION_STATUS_ERROR;
        }
        return COMPRESSION_STATUS_OK;
    }
}

/* --- Bounded chunked Apple LZ4 streaming encode --- */
static compression_status process_lz4_encode(compression_stream *stream,
                                             eden_stream_state *st,
                                             int flags) {
    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;

    for (;;) {
        drain_chunk_out(stream, st);
        if (st->chunk_out_off < st->chunk_out_len) {
            return COMPRESSION_STATUS_OK;
        }
        if (st->emitted_eos) {
            st->finished = 1;
            return COMPRESSION_STATUS_END;
        }

        if (stream->src_size > 0 && st->chunk_in_len < STREAM_CHUNK_SIZE) {
            if (!stream->src_ptr) return COMPRESSION_STATUS_ERROR;
            size_t room = STREAM_CHUNK_SIZE - st->chunk_in_len;
            size_t take = (stream->src_size < room) ? stream->src_size : room;
            memcpy(st->chunk_in + st->chunk_in_len, stream->src_ptr, take);
            st->chunk_in_len += take;
            stream->src_ptr += take;
            stream->src_size -= take;
        }

        if (st->chunk_in_len == STREAM_CHUNK_SIZE || (finalize && st->chunk_in_len > 0)) {
            size_t chunk = st->chunk_in_len;
            int max_dst = (int)(st->chunk_out_cap - 12);
            int csz = LZ4_compress_default((const char *)st->chunk_in,
                                           (char *)(st->chunk_out + 12),
                                           (int)chunk, max_dst);
            if (csz > 0 && (size_t)csz < chunk) {
                memcpy(st->chunk_out, BV41_MAGIC, 4);
                write_le32(st->chunk_out + 4, (uint32_t)chunk);
                write_le32(st->chunk_out + 8, (uint32_t)csz);
                st->chunk_out_len = 12 + (size_t)csz;
            } else {
                memcpy(st->chunk_out, BV4U_MAGIC, 4);
                write_le32(st->chunk_out + 4, (uint32_t)chunk);
                memcpy(st->chunk_out + 8, st->chunk_in, chunk);
                st->chunk_out_len = 8 + chunk;
            }
            st->chunk_out_off = 0;
            st->chunk_in_len = 0;
            continue;
        }

        if (!finalize) {
            return COMPRESSION_STATUS_OK;
        }

        /* Emit trailing bv4$ end-of-stream marker */
        memcpy(st->chunk_out, BV4E_MAGIC, 4);
        st->chunk_out_len = 4;
        st->chunk_out_off = 0;
        st->emitted_eos = 1;
    }
}

/* Maintain trailing 64 KiB history dictionary for Apple dependent bv41 blocks */
static void lz4d_dict_push(eden_stream_state *st, const uint8_t *data, size_t n) {
    if (!st->lz4d_dict || n == 0) return;
    if (n >= 65536u) {
        memcpy(st->lz4d_dict, data + (n - 65536u), 65536u);
        st->lz4d_dict_len = 65536u;
    } else if (st->lz4d_dict_len + n <= 65536u) {
        memcpy(st->lz4d_dict + st->lz4d_dict_len, data, n);
        st->lz4d_dict_len += n;
    } else {
        size_t keep = 65536u - n;
        memmove(st->lz4d_dict, st->lz4d_dict + (st->lz4d_dict_len - keep), keep);
        memcpy(st->lz4d_dict + keep, data, n);
        st->lz4d_dict_len = 65536u;
    }
}

/* --- Bounded block-by-block Apple LZ4 streaming decode --- */
static compression_status process_lz4_decode(compression_stream *stream,
                                             eden_stream_state *st,
                                             int flags) {
    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;

    for (;;) {
        if (st->lz4d_phase == LZ4D_LZ4F_MODE) {
            size_t s_avail = stream->src_size;
            size_t d_avail = stream->dst_size;
            size_t ret = LZ4F_decompress(st->lz4f_dctx,
                                         stream->dst_ptr, &d_avail,
                                         stream->src_ptr, &s_avail, NULL);
            if (LZ4F_isError(ret)) return COMPRESSION_STATUS_ERROR;
            stream->src_ptr += s_avail;
            stream->src_size -= s_avail;
            stream->dst_ptr += d_avail;
            stream->dst_size -= d_avail;
            if (ret == 0) {
                st->finished = 1;
                return COMPRESSION_STATUS_END;
            }
            if (s_avail == 0 && d_avail == 0) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            if (stream->dst_size == 0 || stream->src_size == 0) {
                return COMPRESSION_STATUS_OK;
            }
            continue;
        }

        if (st->lz4d_phase == LZ4D_DRAIN_BLOCK) {
            drain_chunk_out(stream, st);
            if (st->chunk_out_off < st->chunk_out_len) {
                return COMPRESSION_STATUS_OK;
            }
            st->lz4d_phase = LZ4D_READ_MAGIC;
            st->lz4d_hdr_have = 0;
            continue;
        }

        if (st->lz4d_phase == LZ4D_COPY_BV4U_RAW) {
            if (st->lz4d_raw_rem == 0) {
                st->lz4d_phase = LZ4D_READ_MAGIC;
                st->lz4d_hdr_have = 0;
                continue;
            }
            if (stream->dst_size == 0) return COMPRESSION_STATUS_OK;
            if (stream->src_size == 0) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            size_t take = st->lz4d_raw_rem;
            if (take > stream->src_size) take = stream->src_size;
            if (take > stream->dst_size) take = stream->dst_size;
            memcpy(stream->dst_ptr, stream->src_ptr, take);
            lz4d_dict_push(st, stream->src_ptr, take);
            stream->src_ptr += take;
            stream->src_size -= take;
            stream->dst_ptr += take;
            stream->dst_size -= take;
            st->lz4d_raw_rem -= (uint32_t)take;
            continue;
        }

        if (st->lz4d_phase == LZ4D_READ_MAGIC) {
            while (st->lz4d_hdr_have < 4 && stream->src_size > 0) {
                st->lz4d_hdr[st->lz4d_hdr_have++] = *stream->src_ptr++;
                stream->src_size--;
            }
            if (st->lz4d_hdr_have < 4) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            if (memcmp(st->lz4d_hdr, BV4E_MAGIC, 4) == 0) {
                st->finished = 1;
                return COMPRESSION_STATUS_END;
            } else if (memcmp(st->lz4d_hdr, BV41_MAGIC, 4) == 0) {
                st->lz4d_phase = LZ4D_READ_BV41_HDR;
            } else if (memcmp(st->lz4d_hdr, BV4U_MAGIC, 4) == 0) {
                st->lz4d_phase = LZ4D_READ_BV4U_HDR;
            } else if (memcmp(st->lz4d_hdr, LZ4F_MAGIC, 4) == 0) {
                if (LZ4F_isError(LZ4F_createDecompressionContext(&st->lz4f_dctx, LZ4F_VERSION))) {
                    return COMPRESSION_STATUS_ERROR;
                }
                size_t s_avail = 4, d_avail = 0;
                size_t ret = LZ4F_decompress(st->lz4f_dctx, NULL, &d_avail,
                                             st->lz4d_hdr, &s_avail, NULL);
                if (LZ4F_isError(ret)) return COMPRESSION_STATUS_ERROR;
                st->lz4d_phase = LZ4D_LZ4F_MODE;
            } else {
                return COMPRESSION_STATUS_ERROR;
            }
            continue;
        }

        if (st->lz4d_phase == LZ4D_READ_BV41_HDR) {
            while (st->lz4d_hdr_have < 12 && stream->src_size > 0) {
                st->lz4d_hdr[st->lz4d_hdr_have++] = *stream->src_ptr++;
                stream->src_size--;
            }
            if (st->lz4d_hdr_have < 12) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            st->lz4d_raw_sz = read_le32(st->lz4d_hdr + 4);
            st->lz4d_cmp_sz = read_le32(st->lz4d_hdr + 8);
            if (st->lz4d_raw_sz > (uint32_t)INT_MAX || st->lz4d_cmp_sz > (uint32_t)INT_MAX) {
                return COMPRESSION_STATUS_ERROR;
            }
            if (buf_reserve(&st->chunk_in, &st->chunk_in_cap, st->lz4d_cmp_sz) != 0 ||
                buf_reserve(&st->chunk_out, &st->chunk_out_cap, st->lz4d_raw_sz) != 0) {
                return COMPRESSION_STATUS_ERROR;
            }
            st->chunk_in_len = 0;
            st->lz4d_phase = LZ4D_READ_BV41_PAYLOAD;
            continue;
        }

        if (st->lz4d_phase == LZ4D_READ_BV41_PAYLOAD) {
            size_t need = st->lz4d_cmp_sz - st->chunk_in_len;
            if (need > 0 && stream->src_size > 0) {
                size_t take = (stream->src_size < need) ? stream->src_size : need;
                memcpy(st->chunk_in + st->chunk_in_len, stream->src_ptr, take);
                st->chunk_in_len += take;
                stream->src_ptr += take;
                stream->src_size -= take;
            }
            if (st->chunk_in_len < st->lz4d_cmp_sz) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            int dec = LZ4_decompress_safe_usingDict(
                (const char *)st->chunk_in,
                (char *)st->chunk_out,
                (int)st->lz4d_cmp_sz, (int)st->lz4d_raw_sz,
                (const char *)st->lz4d_dict, (int)st->lz4d_dict_len);
            if (dec < 0 || (uint32_t)dec != st->lz4d_raw_sz) {
                return COMPRESSION_STATUS_ERROR;
            }
            lz4d_dict_push(st, st->chunk_out, st->lz4d_raw_sz);
            st->chunk_out_len = st->lz4d_raw_sz;
            st->chunk_out_off = 0;
            st->chunk_in_len = 0;
            st->lz4d_phase = LZ4D_DRAIN_BLOCK;
            continue;
        }

        if (st->lz4d_phase == LZ4D_READ_BV4U_HDR) {
            while (st->lz4d_hdr_have < 8 && stream->src_size > 0) {
                st->lz4d_hdr[st->lz4d_hdr_have++] = *stream->src_ptr++;
                stream->src_size--;
            }
            if (st->lz4d_hdr_have < 8) {
                return finalize ? COMPRESSION_STATUS_ERROR : COMPRESSION_STATUS_OK;
            }
            st->lz4d_raw_rem = read_le32(st->lz4d_hdr + 4);
            st->lz4d_phase = LZ4D_COPY_BV4U_RAW;
            continue;
        }
    }
}

/* --- Unframed LZ4_RAW streaming (single block flushed on FINALIZE per Apple spec) --- */
static compression_status process_lz4_raw(compression_stream *stream,
                                          eden_stream_state *st,
                                          int flags) {
    if (!st->lz4raw_processed && stream->src_size > 0) {
        if (!stream->src_ptr) return COMPRESSION_STATUS_ERROR;
        if (buf_append(&st->chunk_in, &st->chunk_in_len, &st->chunk_in_cap,
                       stream->src_ptr, stream->src_size) != 0) {
            return COMPRESSION_STATUS_ERROR;
        }
        stream->src_ptr += stream->src_size;
        stream->src_size = 0;
    }

    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;
    if (!st->lz4raw_processed) {
        if (!finalize) return COMPRESSION_STATUS_OK;
        if (st->op == COMPRESSION_STREAM_ENCODE) {
            if (st->chunk_in_len > (size_t)INT_MAX) return COMPRESSION_STATUS_ERROR;
            size_t cap = (size_t)LZ4_compressBound((int)st->chunk_in_len) + 64;
            if (buf_reserve(&st->chunk_out, &st->chunk_out_cap, cap) != 0) {
                return COMPRESSION_STATUS_ERROR;
            }
            int res = LZ4_compress_default((const char *)(st->chunk_in ? st->chunk_in : (const uint8_t *)""),
                                           (char *)st->chunk_out,
                                           (int)st->chunk_in_len, (int)cap);
            if (res <= 0 && st->chunk_in_len > 0) return COMPRESSION_STATUS_ERROR;
            st->chunk_out_len = (res > 0) ? (size_t)res : 0;
            st->chunk_out_off = 0;
            st->lz4raw_processed = 1;
        } else {
            size_t cap = (st->chunk_in_len < 1024 ? 65536 : st->chunk_in_len * 4);
            if (cap < 65536) cap = 65536;
            int decoded = -1;
            for (int attempt = 0; attempt < 8; attempt++) {
                if (buf_reserve(&st->chunk_out, &st->chunk_out_cap, cap) != 0) {
                    return COMPRESSION_STATUS_ERROR;
                }
                decoded = LZ4_decompress_safe(
                    (const char *)(st->chunk_in ? st->chunk_in : (const uint8_t *)""),
                    (char *)st->chunk_out,
                    (int)st->chunk_in_len, (int)cap);
                if (decoded >= 0) break;
                if (cap > (size_t)128 * 1024 * 1024) return COMPRESSION_STATUS_ERROR;
                cap *= 4;
            }
            if (decoded < 0) return COMPRESSION_STATUS_ERROR;
            st->chunk_out_len = (size_t)decoded;
            st->chunk_out_off = 0;
            st->lz4raw_processed = 1;
        }
    }

    drain_chunk_out(stream, st);
    if (st->chunk_out_off == st->chunk_out_len) {
        st->finished = 1;
        return COMPRESSION_STATUS_END;
    }
    return COMPRESSION_STATUS_OK;
}

EXPORT compression_status
compression_stream_init(compression_stream * stream,
                        compression_stream_operation operation,
                        compression_algorithm algorithm) {
    if (!stream) return COMPRESSION_STATUS_ERROR;
    memset(stream, 0, sizeof(*stream));

    eden_stream_state *st = (eden_stream_state *)calloc(1, sizeof(eden_stream_state));
    if (!st) return COMPRESSION_STATUS_ERROR;
    st->magic = STREAM_MAGIC;
    st->state_owned = 1;

    if (state_init_backend(st, operation, algorithm) != COMPRESSION_STATUS_OK) {
        free(st);
        return COMPRESSION_STATUS_ERROR;
    }

    stream->state = st;
    return COMPRESSION_STATUS_OK;
}

EXPORT compression_status
compression_stream_init_with_state_buffer(compression_stream * stream,
                                          compression_stream_operation operation,
                                          compression_algorithm algorithm,
                                          void * state_buffer,
                                          size_t state_size) {
    if (!stream || !state_buffer || state_size < sizeof(eden_stream_state)) {
        return COMPRESSION_STATUS_ERROR;
    }
    memset(stream, 0, sizeof(*stream));
    memset(state_buffer, 0, sizeof(eden_stream_state));

    eden_stream_state *st = (eden_stream_state *)state_buffer;
    st->magic = STREAM_MAGIC;
    st->state_owned = 0;

    if (state_init_backend(st, operation, algorithm) != COMPRESSION_STATUS_OK) {
        st->magic = 0;
        return COMPRESSION_STATUS_ERROR;
    }

    stream->state = st;
    return COMPRESSION_STATUS_OK;
}

EXPORT compression_status
compression_stream_reinit(compression_stream * stream,
                          compression_stream_operation operation,
                          compression_algorithm algorithm) {
    if (!stream || !stream->state) return COMPRESSION_STATUS_ERROR;
    eden_stream_state *st = (eden_stream_state *)stream->state;
    if (st->magic != STREAM_MAGIC) return COMPRESSION_STATUS_ERROR;
    state_cleanup_backend(st);
    return state_init_backend(st, operation, algorithm);
}

EXPORT compression_status
compression_stream_process(compression_stream * stream, int flags) {
    if (!stream || !stream->state) return COMPRESSION_STATUS_ERROR;
    eden_stream_state *st = (eden_stream_state *)stream->state;
    if (st->magic != STREAM_MAGIC) return COMPRESSION_STATUS_ERROR;
    if (st->finished) return COMPRESSION_STATUS_END;

    if (st->alg == COMPRESSION_ZLIB) {
        st->zs.next_in = (Bytef *)stream->src_ptr;
        st->zs.avail_in = (uInt)(stream->src_size > UINT_MAX ? UINT_MAX : stream->src_size);
        st->zs.next_out = (Bytef *)stream->dst_ptr;
        st->zs.avail_out = (uInt)(stream->dst_size > UINT_MAX ? UINT_MAX : stream->dst_size);

        uInt in_before = st->zs.avail_in;
        uInt out_before = st->zs.avail_out;
        int flush = (flags & COMPRESSION_STREAM_FINALIZE) ? Z_FINISH : Z_NO_FLUSH;

        int ret = (st->op == COMPRESSION_STREAM_ENCODE)
            ? deflate(&st->zs, flush)
            : inflate(&st->zs, flush);

        size_t in_consumed = (size_t)(in_before - st->zs.avail_in);
        size_t out_produced = (size_t)(out_before - st->zs.avail_out);
        stream->src_ptr += in_consumed;
        stream->src_size -= in_consumed;
        stream->dst_ptr += out_produced;
        stream->dst_size -= out_produced;

        if (ret == Z_STREAM_END) {
            st->finished = 1;
            return COMPRESSION_STATUS_END;
        }
        if (ret == Z_OK || (ret == Z_BUF_ERROR && !(flags & COMPRESSION_STREAM_FINALIZE))) {
            return COMPRESSION_STATUS_OK;
        }
        if (ret == Z_BUF_ERROR && (flags & COMPRESSION_STREAM_FINALIZE) && stream->dst_size == 0) {
            return COMPRESSION_STATUS_OK;
        }
        return COMPRESSION_STATUS_ERROR;
    }

    if (st->alg == COMPRESSION_LZMA) {
        st->ls.next_in = stream->src_ptr;
        st->ls.avail_in = stream->src_size;
        st->ls.next_out = stream->dst_ptr;
        st->ls.avail_out = stream->dst_size;

        size_t in_before = st->ls.avail_in;
        size_t out_before = st->ls.avail_out;
        lzma_action action = (flags & COMPRESSION_STREAM_FINALIZE) ? LZMA_FINISH : LZMA_RUN;

        lzma_ret ret = lzma_code(&st->ls, action);

        size_t in_consumed = in_before - st->ls.avail_in;
        size_t out_produced = out_before - st->ls.avail_out;
        stream->src_ptr += in_consumed;
        stream->src_size -= in_consumed;
        stream->dst_ptr += out_produced;
        stream->dst_size -= out_produced;

        if (ret == LZMA_STREAM_END) {
            st->finished = 1;
            return COMPRESSION_STATUS_END;
        }
        if (ret == LZMA_OK) {
            return COMPRESSION_STATUS_OK;
        }
        return COMPRESSION_STATUS_ERROR;
    }

    if (st->alg == COMPRESSION_BROTLI) {
        size_t avail_in = stream->src_size;
        const uint8_t *next_in = stream->src_ptr;
        size_t avail_out = stream->dst_size;
        uint8_t *next_out = stream->dst_ptr;
        int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;

        if (st->op == COMPRESSION_STREAM_ENCODE) {
            BrotliEncoderOperation op = finalize
                ? BROTLI_OPERATION_FINISH
                : BROTLI_OPERATION_PROCESS;
            BROTLI_BOOL ok = BrotliEncoderCompressStream(
                st->br_enc, op, &avail_in, &next_in, &avail_out, &next_out, NULL);
            stream->src_ptr = next_in;
            stream->src_size = avail_in;
            stream->dst_ptr = next_out;
            stream->dst_size = avail_out;
            if (!ok) return COMPRESSION_STATUS_ERROR;
            if (BrotliEncoderIsFinished(st->br_enc)) {
                st->finished = 1;
                return COMPRESSION_STATUS_END;
            }
            return COMPRESSION_STATUS_OK;
        } else {
            BrotliDecoderResult r = BrotliDecoderDecompressStream(
                st->br_dec, &avail_in, &next_in, &avail_out, &next_out, NULL);
            stream->src_ptr = next_in;
            stream->src_size = avail_in;
            stream->dst_ptr = next_out;
            stream->dst_size = avail_out;
            if (r == BROTLI_DECODER_RESULT_SUCCESS) {
                st->finished = 1;
                return COMPRESSION_STATUS_END;
            }
            if (r == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) {
                return COMPRESSION_STATUS_OK;
            }
            if (r == BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT) {
                if (finalize && stream->src_size == 0) {
                    return COMPRESSION_STATUS_ERROR;
                }
                return COMPRESSION_STATUS_OK;
            }
            return COMPRESSION_STATUS_ERROR;
        }
    }

    if (st->alg == COMPRESSION_LZFSE) {
        return (st->op == COMPRESSION_STREAM_ENCODE)
            ? process_lzfse_encode(stream, st, flags)
            : process_lzfse_decode(stream, st, flags);
    }

    if (st->alg == COMPRESSION_LZ4) {
        return (st->op == COMPRESSION_STREAM_ENCODE)
            ? process_lz4_encode(stream, st, flags)
            : process_lz4_decode(stream, st, flags);
    }

    if (st->alg == COMPRESSION_LZ4_RAW) {
        return process_lz4_raw(stream, st, flags);
    }

    return COMPRESSION_STATUS_ERROR;
}

EXPORT compression_status
compression_stream_destroy(compression_stream * stream) {
    if (!stream) return COMPRESSION_STATUS_ERROR;
    if (stream->state) {
        eden_stream_state *st = (eden_stream_state *)stream->state;
        int owned = 0;
        if (st->magic == STREAM_MAGIC) {
            owned = st->state_owned;
            state_cleanup_backend(st);
            st->magic = 0;
        }
        if (owned) {
            free(st);
        }
        stream->state = NULL;
    }
    return COMPRESSION_STATUS_OK;
}

EXPORT size_t
compression_stream_get_state_size(compression_algorithm algorithm) {
    (void)algorithm;
    return sizeof(eden_stream_state);
}

EXPORT size_t
compression_stream_get_encode_state_size(compression_algorithm algorithm) {
    (void)algorithm;
    return sizeof(eden_stream_state);
}

EXPORT size_t
compression_stream_get_decode_state_size(compression_algorithm algorithm) {
    (void)algorithm;
    return sizeof(eden_stream_state);
}

EXPORT int
compression_stream_is_state_valid(const void * state) {
    if (!state) return 0;
    const eden_stream_state *st = (const eden_stream_state *)state;
    return (st->magic == STREAM_MAGIC) ? 1 : 0;
}

EXPORT compression_algorithm
compression_stream_identify_algorithm(const uint8_t * src_buffer,
                                      size_t src_size,
                                      int flags) {
    (void)flags;
    compression_algorithm alg = (compression_algorithm)0;
    if (src_buffer && src_size >= 4) {
        if (memcmp(src_buffer, "bvx2", 4) == 0 ||
            memcmp(src_buffer, "bvx1", 4) == 0 ||
            memcmp(src_buffer, "bvxn", 4) == 0 ||
            memcmp(src_buffer, "bvx-", 4) == 0 ||
            memcmp(src_buffer, "bvx$", 4) == 0) {
            alg = COMPRESSION_LZFSE;
        } else if (memcmp(src_buffer, BV41_MAGIC, 4) == 0 ||
                   memcmp(src_buffer, BV4U_MAGIC, 4) == 0 ||
                   memcmp(src_buffer, BV4E_MAGIC, 4) == 0 ||
                   memcmp(src_buffer, LZ4F_MAGIC, 4) == 0) {
            alg = COMPRESSION_LZ4;
        } else if (src_size >= 6 &&
                   src_buffer[0] == 0xFD && src_buffer[1] == '7' &&
                   src_buffer[2] == 'z'  && src_buffer[3] == 'X' &&
                   src_buffer[4] == 'Z'  && src_buffer[5] == 0x00) {
            alg = COMPRESSION_LZMA;
        }
    }
    return alg;
}
