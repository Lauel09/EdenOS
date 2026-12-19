/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libcompression.c -- Apple-ABI /usr/lib/libcompression.dylib wrapper
 * backed exclusively by upstream codecs:
 *   - COMPRESSION_LZFSE:   upstream Apple lzfse (BSD-3-Clause)
 *   - COMPRESSION_LZ4:     upstream lz4 (BSD-2-Clause) with Apple bv41/bv4-/bv4$ framing
 *   - COMPRESSION_LZ4_RAW: upstream lz4 (BSD-2-Clause) raw block format
 *   - COMPRESSION_ZLIB:    sysroot /usr/lib/libz.1.dylib (RFC 1951 raw deflate)
 *   - COMPRESSION_LZMA:    sysroot /usr/lib/liblzma.5.dylib (XZ container)
 */

#include "compression.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <lzfse.h>
#include <lz4.h>
#include <lz4frame.h>
#include <zlib.h>
#include <lzma.h>

#define EXPORT __attribute__((visibility("default")))

/* Apple COMPRESSION_LZ4 block framing constants */
static const uint8_t BV41_MAGIC[4] = { 'b', 'v', '4', '1' };
static const uint8_t BV4U_MAGIC[4] = { 'b', 'v', '4', '-' };
static const uint8_t BV4E_MAGIC[4] = { 'b', 'v', '4', '$' };
static const uint8_t LZ4F_MAGIC[4] = { 0x04, 0x22, 0x4D, 0x18 };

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
    const size_t chunk_max = 64u * 1024u * 1024u; /* 64 MiB per block */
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
            ret = LZ4F_decompress(dctx, dst + dst_off, &d_avail,
                                  src + src_off, &s_avail, NULL);
            if (LZ4F_isError(ret)) {
                LZ4F_freeDecompressionContext(dctx);
                return 0;
            }
            dst_off += d_avail;
            src_off += s_avail;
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
            if (dst_off + raw_sz > dst_size) {
                /* Destination too small: return dst_size per Apple contract or 0 */
                return 0;
            }
            int dec = LZ4_decompress_safe((const char *)(src + src_off),
                                          (char *)(dst + dst_off),
                                          (int)cmp_sz, (int)raw_sz);
            if (dec < 0 || (uint32_t)dec != raw_sz) return 0;
            src_off += cmp_sz;
            dst_off += raw_sz;
        } else if (memcmp(src + src_off, BV4U_MAGIC, 4) == 0) {
            if (src_off + 8 > src_size) return 0;
            uint32_t raw_sz = read_le32(src + src_off + 4);
            src_off += 8;
            if (src_off + raw_sz > src_size) return 0;
            if (dst_off + raw_sz > dst_size) return 0;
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
            return (res >= 0) ? (size_t)res : 0;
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
            inflateEnd(&zs);
            return (zret == Z_STREAM_END) ? produced : 0;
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
            lzma_end(&ls);
            return (lret == LZMA_STREAM_END) ? produced : 0;
        }

        default:
            return 0;
    }
}

/* =========================================================================
 * Streaming API
 * ========================================================================= */

#define STREAM_MAGIC 0x4544434Du /* 'EDCM' */

typedef struct {
    uint32_t magic;
    compression_stream_operation op;
    compression_algorithm alg;
    int finished;

    /* Native streaming backends */
    z_stream zs;
    int zs_init;
    lzma_stream ls;
    int ls_init;

    /* Buffered streaming backend (LZFSE / LZ4 / LZ4_RAW) */
    uint8_t *in_buf;
    size_t in_len;
    size_t in_cap;
    uint8_t *out_buf;
    size_t out_len;
    size_t out_off;
    int processed;
} eden_stream_state;

static int buf_append(uint8_t **buf, size_t *len, size_t *cap,
                      const uint8_t *data, size_t n) {
    if (n == 0) return 0;
    if (*len + n > *cap) {
        size_t ncap = (*cap == 0) ? 4096 : *cap;
        while (ncap < *len + n) {
            if (ncap > SIZE_MAX / 2) return -1;
            ncap *= 2;
        }
        uint8_t *nb = (uint8_t *)realloc(*buf, ncap);
        if (!nb) return -1;
        *buf = nb;
        *cap = ncap;
    }
    memcpy(*buf + *len, data, n);
    *len += n;
    return 0;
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
    free(st->in_buf);
    st->in_buf = NULL;
    st->in_len = 0;
    st->in_cap = 0;
    free(st->out_buf);
    st->out_buf = NULL;
    st->out_len = 0;
    st->out_off = 0;
    st->processed = 0;
    st->finished = 0;
}

static compression_status state_init_backend(eden_stream_state *st,
                                             compression_stream_operation op,
                                             compression_algorithm alg) {
    st->op = op;
    st->alg = alg;
    st->finished = 0;
    st->processed = 0;

    switch (alg) {
        case COMPRESSION_ZLIB:
            memset(&st->zs, 0, sizeof(st->zs));
            if (op == COMPRESSION_STREAM_ENCODE) {
                if (deflateInit2(&st->zs, 5, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
                    return COMPRESSION_STATUS_ERROR;
            } else if (op == COMPRESSION_STREAM_DECODE) {
                if (inflateInit2(&st->zs, -MAX_WBITS) != Z_OK)
                    return COMPRESSION_STATUS_ERROR;
            } else {
                return COMPRESSION_STATUS_ERROR;
            }
            st->zs_init = 1;
            return COMPRESSION_STATUS_OK;

        case COMPRESSION_LZMA: {
            lzma_stream init = LZMA_STREAM_INIT;
            st->ls = init;
            lzma_ret lr;
            if (op == COMPRESSION_STREAM_ENCODE) {
                lr = lzma_easy_encoder(&st->ls, 6, LZMA_CHECK_CRC64);
            } else if (op == COMPRESSION_STREAM_DECODE) {
                lr = lzma_stream_decoder(&st->ls, UINT64_MAX, 0);
            } else {
                return COMPRESSION_STATUS_ERROR;
            }
            if (lr != LZMA_OK) return COMPRESSION_STATUS_ERROR;
            st->ls_init = 1;
            return COMPRESSION_STATUS_OK;
        }

        case COMPRESSION_LZFSE:
        case COMPRESSION_LZ4:
        case COMPRESSION_LZ4_RAW:
            if (op != COMPRESSION_STREAM_ENCODE && op != COMPRESSION_STREAM_DECODE)
                return COMPRESSION_STATUS_ERROR;
            return COMPRESSION_STATUS_OK;

        default:
            return COMPRESSION_STATUS_ERROR;
    }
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

    if (state_init_backend(st, operation, algorithm) != COMPRESSION_STATUS_OK) {
        free(st);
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

static compression_status process_buffered(compression_stream *stream,
                                           eden_stream_state *st,
                                           int flags) {
    /* Consume any available input */
    if (!st->processed && stream->src_size > 0) {
        if (!stream->src_ptr) return COMPRESSION_STATUS_ERROR;
        if (buf_append(&st->in_buf, &st->in_len, &st->in_cap,
                       stream->src_ptr, stream->src_size) != 0) {
            return COMPRESSION_STATUS_ERROR;
        }
        stream->src_ptr += stream->src_size;
        stream->src_size = 0;
    }

    int finalize = (flags & COMPRESSION_STREAM_FINALIZE) != 0;
    if (!st->processed) {
        if (!finalize) {
            return COMPRESSION_STATUS_OK;
        }
        /* Run codec on accumulated buffer */
        size_t cap;
        if (st->op == COMPRESSION_STREAM_ENCODE) {
            cap = st->in_len + (st->in_len / 8) + 4096;
        } else {
            cap = (st->in_len < 1024 ? 65536 : st->in_len * 4);
            if (cap < 65536) cap = 65536;
        }

        uint8_t *out = NULL;
        size_t out_n = 0;
        for (int attempt = 0; attempt < 8; attempt++) {
            out = (uint8_t *)malloc(cap);
            if (!out) return COMPRESSION_STATUS_ERROR;

            if (st->op == COMPRESSION_STREAM_ENCODE) {
                out_n = compression_encode_buffer(out, cap,
                                                  st->in_buf ? st->in_buf : (const uint8_t *)"",
                                                  st->in_len, NULL, st->alg);
                if (out_n > 0 && out_n < cap) break;
            } else {
                out_n = compression_decode_buffer(out, cap,
                                                  st->in_buf ? st->in_buf : (const uint8_t *)"",
                                                  st->in_len, NULL, st->alg);
                /* For LZFSE, out_n == cap signals destination buffer may be too small */
                if (out_n > 0 && out_n < cap) break;
                if (out_n == 0 && st->alg == COMPRESSION_LZFSE) {
                    /* Corrupt/truncated LZFSE returns 0 immediately */
                    free(out);
                    return COMPRESSION_STATUS_ERROR;
                }
            }
            free(out);
            out = NULL;
            if (cap > (size_t)256 * 1024 * 1024) return COMPRESSION_STATUS_ERROR;
            cap *= 4;
        }

        if (!out || out_n == 0) {
            free(out);
            return COMPRESSION_STATUS_ERROR;
        }
        st->out_buf = out;
        st->out_len = out_n;
        st->out_off = 0;
        st->processed = 1;
    }

    /* Drain output buffer into caller's dst_ptr */
    size_t rem = st->out_len - st->out_off;
    size_t take = (rem < stream->dst_size) ? rem : stream->dst_size;
    if (take > 0) {
        memcpy(stream->dst_ptr, st->out_buf + st->out_off, take);
        stream->dst_ptr += take;
        stream->dst_size -= take;
        st->out_off += take;
    }

    if (st->out_off == st->out_len) {
        st->finished = 1;
        return COMPRESSION_STATUS_END;
    }
    return COMPRESSION_STATUS_OK;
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

        int ret;
        if (st->op == COMPRESSION_STREAM_ENCODE) {
            ret = deflate(&st->zs, flush);
        } else {
            ret = inflate(&st->zs, flush);
        }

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

    return process_buffered(stream, st, flags);
}

EXPORT compression_status
compression_stream_destroy(compression_stream * stream) {
    if (!stream) return COMPRESSION_STATUS_ERROR;
    if (stream->state) {
        eden_stream_state *st = (eden_stream_state *)stream->state;
        if (st->magic == STREAM_MAGIC) {
            state_cleanup_backend(st);
            st->magic = 0;
        }
        free(st);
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
compression_stream_is_state_valid(const compression_stream * stream) {
    if (!stream || !stream->state) return 0;
    const eden_stream_state *st = (const eden_stream_state *)stream->state;
    return (st->magic == STREAM_MAGIC) ? 1 : 0;
}

EXPORT compression_algorithm
compression_stream_identify_algorithm(const uint8_t * src_buffer,
                                      size_t src_size,
                                      compression_algorithm * algorithm) {
    compression_algorithm alg = (compression_algorithm)0;
    if (src_buffer && src_size >= 4) {
        if (memcmp(src_buffer, "bvx2", 4) == 0 ||
            memcmp(src_buffer, "bvx1", 4) == 0 ||
            memcmp(src_buffer, "bvxn", 4) == 0 ||
            memcmp(src_buffer, "bvx-", 4) == 0) {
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
    if (algorithm) *algorithm = alg;
    return alg;
}
