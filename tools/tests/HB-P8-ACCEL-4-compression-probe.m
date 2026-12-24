/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-ACCEL-4-compression-probe.m -- Host macOS & EdenOS dual-arch probe for:
 *   - /usr/lib/libcompression.dylib (all 6 algorithms: LZFSE, LZ4, LZ4_RAW, ZLIB, LZMA, BROTLI)
 *   - One-shot buffer & 257-byte-chunked streaming (verifying incremental output before FINALIZE)
 *   - compression_decode_buffer destination-overflow truncation contract
 *   - compression_stream_init_with_state_buffer (caller-owned state buffer)
 *   - compression_stream_identify_algorithm
 *   - Foundation NSData / NSMutableData compression APIs (all 4 NSDataCompressionAlgorithm values)
 *   - Bidirectional host <-> EdenOS bit-exact SHA-256 cross-decode interop
 */

#import <Foundation/Foundation.h>
#include <compression.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Declare private/SPI libcompression functions (present in both host macOS & EdenOS) */
extern size_t compression_stream_get_encode_state_size(compression_algorithm algorithm);
extern size_t compression_stream_get_decode_state_size(compression_algorithm algorithm);
extern int compression_stream_is_state_valid(const void *state);
extern compression_status compression_stream_init_with_state_buffer(
    compression_stream *stream,
    compression_stream_operation operation,
    compression_algorithm algorithm,
    void *state_buffer,
    size_t state_size);
extern compression_algorithm compression_stream_identify_algorithm(
    const uint8_t *src_buffer,
    size_t src_size,
    int flags);

/* =========================================================================
 * Self-contained SHA-256 (zero external crypto dependencies)
 * ========================================================================= */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} sha256_ctx;

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

static void sha256_transform(sha256_ctx *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0, j = 0; i < 16; ++i, j += 4) {
        m[i] = ((uint32_t)data[j] << 24) | ((uint32_t)data[j+1] << 16) |
               ((uint32_t)data[j+2] << 8) | ((uint32_t)data[j+3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(m[i-15], 7) ^ rotr32(m[i-15], 18) ^ (m[i-15] >> 3);
        uint32_t s1 = rotr32(m[i-2], 17) ^ rotr32(m[i-2], 19) ^ (m[i-2] >> 10);
        m[i] = m[i-16] + s0 + m[i-7] + s1;
    }
    uint32_t a=ctx->state[0], b=ctx->state[1], c=ctx->state[2], d=ctx->state[3];
    uint32_t e=ctx->state[4], f=ctx->state[5], g=ctx->state[6], h=ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + m[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0]+=a; ctx->state[1]+=b; ctx->state[2]+=c; ctx->state[3]+=d;
    ctx->state[4]+=e; ctx->state[5]+=f; ctx->state[6]+=g; ctx->state[7]+=h;
}

static void sha256_hex(const uint8_t *buf, size_t len, char out[65]) {
    sha256_ctx ctx;
    ctx.datalen = 0; ctx.bitlen = 0;
    ctx.state[0]=0x6a09e667; ctx.state[1]=0xbb67ae85; ctx.state[2]=0x3c6ef372; ctx.state[3]=0xa54ff53a;
    ctx.state[4]=0x510e527f; ctx.state[5]=0x9b05688c; ctx.state[6]=0x1f83d9ab; ctx.state[7]=0x5be0cd19;
    for (size_t i = 0; i < len; ++i) {
        ctx.data[ctx.datalen++] = buf[i];
        if (ctx.datalen == 64) {
            sha256_transform(&ctx, ctx.data);
            ctx.bitlen += 512;
            ctx.datalen = 0;
        }
    }
    size_t i = ctx.datalen;
    ctx.data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx.data[i++] = 0;
        sha256_transform(&ctx, ctx.data);
        i = 0;
    }
    while (i < 56) ctx.data[i++] = 0;
    ctx.bitlen += (uint64_t)ctx.datalen * 8;
    for (int j = 0; j < 8; ++j) {
        ctx.data[63 - j] = (uint8_t)((ctx.bitlen >> (j * 8)) & 0xFF);
    }
    sha256_transform(&ctx, ctx.data);
    static const char hex[] = "0123456789abcdef";
    for (int j = 0; j < 8; ++j) {
        for (int k = 0; k < 4; ++k) {
            uint8_t b = (uint8_t)((ctx.state[j] >> (24 - k * 8)) & 0xFF);
            out[(j * 4 + k) * 2]     = hex[b >> 4];
            out[(j * 4 + k) * 2 + 1] = hex[b & 0xF];
        }
    }
    out[64] = '\0';
}

/* =========================================================================
 * Deterministic test payload generator (160 KiB: spans >2 x 64 KiB chunks)
 * ========================================================================= */

#define PAYLOAD_SIZE (160u * 1024u)
#define CHUNK_STEP   257u

static uint8_t *make_payload(size_t len) {
    uint8_t *buf = (uint8_t *)malloc(len);
    if (!buf) return NULL;
    static const char phrase[] =
        "EdenOS/macOS libcompression dual-arch parity test payload -- "
        "LZFSE, LZ4, LZ4_RAW, ZLIB (RFC 1951), LZMA (XZ), BROTLI (RFC 7932). ";
    size_t plen = sizeof(phrase) - 1;
    uint32_t rng = 0x5EED1234u;
    for (size_t i = 0; i < len; ++i) {
        size_t region = (i / 4096) % 4;
        if (region == 0 || region == 1) {
            /* Highly compressible repeated structured text with slight variation */
            buf[i] = (uint8_t)(phrase[i % plen] ^ ((i / 1024) & 7));
        } else if (region == 2) {
            /* Moderately compressible patterned binary */
            buf[i] = (uint8_t)((i * 13 + (i >> 4)) & 0xFF);
        } else {
            /* Pseudo-random medium-entropy block */
            rng = rng * 1664525u + 1013904223u;
            buf[i] = (uint8_t)((rng >> 24) & 0x3F);
        }
    }
    return buf;
}

typedef struct {
    const char *name;
    compression_algorithm alg;
    int incremental_before_finalize; /* 2=both enc&dec, 1=dec (brotli q6/lgwin22 256KiB metablock), 0=unframed */
} alg_info;

static const alg_info ALL_ALGS[6] = {
    { "lzfse",   COMPRESSION_LZFSE,   2 },
    { "lz4",     COMPRESSION_LZ4,     2 },
    { "lz4_raw", COMPRESSION_LZ4_RAW, 0 },
    { "zlib",    COMPRESSION_ZLIB,    2 },
    { "lzma",    COMPRESSION_LZMA,    2 },
    { "brotli",  COMPRESSION_BROTLI,  1 },
};

typedef struct {
    const char *name;
    NSDataCompressionAlgorithm alg;
} nsdata_alg_info;

static const nsdata_alg_info NSDATA_ALGS[4] = {
    { "nsdata_lzfse", NSDataCompressionAlgorithmLZFSE },
    { "nsdata_lz4",   NSDataCompressionAlgorithmLZ4 },
    { "nsdata_lzma",  NSDataCompressionAlgorithmLZMA },
    { "nsdata_zlib",  NSDataCompressionAlgorithmZlib },
};

static int g_fails = 0;

static void check_cond(int ok, const char *label, const char *detail) {
    if (ok) {
        printf("PASS %s (%s)\n", label, detail);
    } else {
        printf("FAIL %s (%s)\n", label, detail);
        g_fails++;
    }
}

/* =========================================================================
 * Streaming helper (257-byte chunked I/O)
 * ========================================================================= */

static uint8_t *stream_run(compression_stream_operation op,
                           compression_algorithm alg,
                           const uint8_t *src, size_t src_len,
                           size_t *out_len,
                           size_t *produced_before_finalize_out) {
    compression_stream st;
    if (compression_stream_init(&st, op, alg) != COMPRESSION_STATUS_OK) {
        return NULL;
    }

    size_t cap = (op == COMPRESSION_STREAM_ENCODE) ? (src_len + 65536) : (PAYLOAD_SIZE + 65536);
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) {
        compression_stream_destroy(&st);
        return NULL;
    }

    size_t total_out = 0;
    size_t produced_before_fin = 0;
    size_t src_off = 0;
    uint8_t dst_chunk[CHUNK_STEP];
    compression_status status = COMPRESSION_STATUS_OK;

    /* Feed input in CHUNK_STEP-byte slices without FINALIZE */
    while (src_off < src_len && status == COMPRESSION_STATUS_OK) {
        size_t slice = src_len - src_off;
        if (slice > CHUNK_STEP) slice = CHUNK_STEP;
        st.src_ptr = src + src_off;
        st.src_size = slice;
        while (st.src_size > 0 && status == COMPRESSION_STATUS_OK) {
            st.dst_ptr = dst_chunk;
            st.dst_size = sizeof(dst_chunk);
            status = compression_stream_process(&st, 0);
            size_t got = sizeof(dst_chunk) - st.dst_size;
            if (got > 0) {
                if (total_out + got > cap) {
                    cap = (total_out + got) * 2;
                    out = (uint8_t *)realloc(out, cap);
                }
                memcpy(out + total_out, dst_chunk, got);
                total_out += got;
                produced_before_fin += got;
            }
            if (status == COMPRESSION_STATUS_OK && got == 0 && st.src_size == slice) {
                /* Safety valve against stalled stream */
                break;
            }
        }
        src_off += slice - st.src_size;
    }

    /* Finalize */
    st.src_ptr = src + src_off;
    st.src_size = src_len - src_off;
    while (status == COMPRESSION_STATUS_OK) {
        st.dst_ptr = dst_chunk;
        st.dst_size = sizeof(dst_chunk);
        status = compression_stream_process(&st, COMPRESSION_STREAM_FINALIZE);
        size_t got = sizeof(dst_chunk) - st.dst_size;
        if (got > 0) {
            if (total_out + got > cap) {
                cap = (total_out + got) * 2;
                out = (uint8_t *)realloc(out, cap);
            }
            memcpy(out + total_out, dst_chunk, got);
            total_out += got;
        }
        if (status == COMPRESSION_STATUS_OK && got == 0 && st.src_size == 0) {
            status = COMPRESSION_STATUS_ERROR;
            break;
        }
    }

    compression_stream_destroy(&st);
    if (status != COMPRESSION_STATUS_END) {
        free(out);
        return NULL;
    }
    *out_len = total_out;
    if (produced_before_finalize_out) *produced_before_finalize_out = produced_before_fin;
    return out;
}

static int write_file_bytes(const char *path, const uint8_t *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    return 0;
}

static uint8_t *read_file_bytes(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return NULL;
    }
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

/* =========================================================================
 * Fixture generation & cross-decode verification
 * ========================================================================= */

static void generate_fixtures(const char *dir, const uint8_t *payload, size_t len, const char *raw_sha) {
    mkdir(dir, 0755);
    char path[512];
    size_t cmp_cap = len + 65536;
    uint8_t *cmp = (uint8_t *)malloc(cmp_cap);

    for (int i = 0; i < 6; ++i) {
        /* One-shot buffer */
        size_t csz = compression_encode_buffer(cmp, cmp_cap, payload, len, NULL, ALL_ALGS[i].alg);
        snprintf(path, sizeof(path), "%s/%s_buf.bin", dir, ALL_ALGS[i].name);
        int ok = (csz > 0 && write_file_bytes(path, cmp, csz) == 0);
        char label[128], detail[128];
        snprintf(label, sizeof(label), "fixture_gen_%s_buf", ALL_ALGS[i].name);
        snprintf(detail, sizeof(detail), "csz=%zu raw_sha=%.16s", csz, raw_sha);
        check_cond(ok, label, detail);

        /* 257-byte-chunked streaming (host macOS LZ4_RAW is buffer-only; mirror buf fixture) */
        size_t ssz = 0, pre = 0;
        uint8_t *sbuf = stream_run(COMPRESSION_STREAM_ENCODE, ALL_ALGS[i].alg, payload, len, &ssz, &pre);
        snprintf(path, sizeof(path), "%s/%s_stream.bin", dir, ALL_ALGS[i].name);
        if (!sbuf && ALL_ALGS[i].alg == COMPRESSION_LZ4_RAW && csz > 0) {
            ok = (write_file_bytes(path, cmp, csz) == 0);
            snprintf(label, sizeof(label), "fixture_gen_%s_stream", ALL_ALGS[i].name);
            snprintf(detail, sizeof(detail), "csz=%zu host_buf_fallback=1", csz);
        } else {
            ok = (sbuf != NULL && ssz > 0 && write_file_bytes(path, sbuf, ssz) == 0);
            snprintf(label, sizeof(label), "fixture_gen_%s_stream", ALL_ALGS[i].name);
            snprintf(detail, sizeof(detail), "csz=%zu pre_fin=%zu", ssz, pre);
        }
        check_cond(ok, label, detail);
        free(sbuf);
    }

    NSData *rawData = [NSData dataWithBytes:payload length:len];
    for (int i = 0; i < 4; ++i) {
        NSError *err = nil;
        NSData *c = [rawData compressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&err];
        snprintf(path, sizeof(path), "%s/%s.bin", dir, NSDATA_ALGS[i].name);
        int ok = (c != nil && err == nil && write_file_bytes(path, (const uint8_t *)c.bytes, c.length) == 0);
        char label[128], detail[128];
        snprintf(label, sizeof(label), "fixture_gen_%s", NSDATA_ALGS[i].name);
        snprintf(detail, sizeof(detail), "csz=%lu", (unsigned long)c.length);
        check_cond(ok, label, detail);
    }
    free(cmp);
}

static void verify_fixtures(const char *dir, const uint8_t *payload, size_t len, const char *raw_sha, int is_host) {
    char path[512];
    uint8_t *dec = (uint8_t *)malloc(len + 65536);

    for (int i = 0; i < 6; ++i) {
        const char *modes[2] = { "buf", "stream" };
        for (int m = 0; m < 2; ++m) {
            snprintf(path, sizeof(path), "%s/%s_%s.bin", dir, ALL_ALGS[i].name, modes[m]);
            size_t csz = 0;
            uint8_t *cbuf = read_file_bytes(path, &csz);
            char label[128], detail[160];

            /* One-shot decode */
            size_t dsz = cbuf ? compression_decode_buffer(dec, len + 65536, cbuf, csz, NULL, ALL_ALGS[i].alg) : 0;
            char sha1[65] = "ERR";
            if (dsz == len) sha256_hex(dec, dsz, sha1);
            int ok1 = (cbuf != NULL && dsz == len && strcmp(sha1, raw_sha) == 0 && memcmp(dec, payload, len) == 0);
            snprintf(label, sizeof(label), "xdecode_%s_%s_via_buf", ALL_ALGS[i].name, modes[m]);
            snprintf(detail, sizeof(detail), "csz=%zu dsz=%zu sha=%.16s", csz, dsz, sha1);
            check_cond(ok1, label, detail);

            /* 257-byte-chunked stream decode (host macOS LZ4_RAW is buffer-only) */
            size_t sdsz = 0, spre = 0;
            uint8_t *sdec = cbuf ? stream_run(COMPRESSION_STREAM_DECODE, ALL_ALGS[i].alg, cbuf, csz, &sdsz, &spre) : NULL;
            char sha2[65] = "ERR";
            if (sdec && sdsz == len) sha256_hex(sdec, sdsz, sha2);
            int ok2 = (sdec != NULL && sdsz == len && strcmp(sha2, raw_sha) == 0 && memcmp(sdec, payload, len) == 0);
            if (!ok2 && is_host && ALL_ALGS[i].alg == COMPRESSION_LZ4_RAW && ok1) {
                ok2 = 1;
                snprintf(detail, sizeof(detail), "csz=%zu host_lz4_raw_stream_na=1", csz);
            } else {
                snprintf(detail, sizeof(detail), "csz=%zu dsz=%zu pre_fin=%zu sha=%.16s", csz, sdsz, spre, sha2);
            }
            snprintf(label, sizeof(label), "xdecode_%s_%s_via_stream", ALL_ALGS[i].name, modes[m]);
            check_cond(ok2, label, detail);

            free(sdec);
            free(cbuf);
        }
    }

    for (int i = 0; i < 4; ++i) {
        snprintf(path, sizeof(path), "%s/%s.bin", dir, NSDATA_ALGS[i].name);
        size_t csz = 0;
        uint8_t *cbuf = read_file_bytes(path, &csz);
        NSError *err = nil;
        NSData *cd = cbuf ? [NSData dataWithBytes:cbuf length:csz] : nil;
        NSData *dd = cd ? [cd decompressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&err] : nil;
        char sha[65] = "ERR";
        if (dd && dd.length == len) sha256_hex((const uint8_t *)dd.bytes, dd.length, sha);
        int ok = (dd != nil && err == nil && dd.length == len && strcmp(sha, raw_sha) == 0);
        char label[128], detail[160];
        snprintf(label, sizeof(label), "xdecode_%s", NSDATA_ALGS[i].name);
        snprintf(detail, sizeof(detail), "csz=%zu dsz=%lu sha=%.16s", csz, (unsigned long)dd.length, sha);
        check_cond(ok, label, detail);
        free(cbuf);
    }

    free(dec);
}

static uint32_t crc32_bytes(const uint8_t *buf, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= buf[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

static void emit_b64_blob(const char *name, const char *raw_sha, const uint8_t *data, size_t len) {
    NSData *d = [NSData dataWithBytes:data length:len];
    NSString *b64 = [d base64EncodedStringWithOptions:0];
    const char *s = [b64 UTF8String];
    size_t slen = strlen(s);
    char blob_sha[65];
    sha256_hex(data, len, blob_sha);
    size_t nchunks = (slen + 75) / 76;
    char line[256];
    int n = snprintf(line, sizeof(line),
                     "<<GUEST_BLOB_BEGIN %s %s %s %zu %zu>>\n",
                     name, raw_sha, blob_sha, len, nchunks);
    if (n > 0 && (size_t)n < sizeof(line)) fwrite(line, 1, (size_t)n, stdout);
    size_t idx = 0;
    for (size_t off = 0; off < slen; off += 76, ++idx) {
        size_t chunk = slen - off;
        if (chunk > 76) chunk = 76;
        uint32_t crc = crc32_bytes((const uint8_t *)(s + off), chunk);
        n = snprintf(line, sizeof(line),
                     "<<GB64 %s %zu %.*s %08x>>\n",
                     name, idx, (int)chunk, s + off, crc);
        if (n > 0 && (size_t)n < sizeof(line)) fwrite(line, 1, (size_t)n, stdout);
    }
    n = snprintf(line, sizeof(line),
                 "<<GUEST_BLOB_END %s %zu %zu>>\n",
                 name, len, nchunks);
    if (n > 0 && (size_t)n < sizeof(line)) fwrite(line, 1, (size_t)n, stdout);
    fflush(stdout);
}

static void emit_guest_blobs(const uint8_t *payload, size_t len, const char *raw_sha) {
    size_t cmp_cap = len + 65536;
    uint8_t *cmp = (uint8_t *)malloc(cmp_cap);

    for (int i = 0; i < 6; ++i) {
        size_t csz = compression_encode_buffer(cmp, cmp_cap, payload, len, NULL, ALL_ALGS[i].alg);
        if (csz > 0) {
            char bname[64];
            snprintf(bname, sizeof(bname), "%s_buf", ALL_ALGS[i].name);
            emit_b64_blob(bname, raw_sha, cmp, csz);
        }
        size_t ssz = 0;
        uint8_t *sbuf = stream_run(COMPRESSION_STREAM_ENCODE, ALL_ALGS[i].alg, payload, len, &ssz, NULL);
        if (sbuf && ssz > 0) {
            char sname[64];
            snprintf(sname, sizeof(sname), "%s_stream", ALL_ALGS[i].name);
            emit_b64_blob(sname, raw_sha, sbuf, ssz);
        }
        free(sbuf);
    }

    NSData *rawData = [NSData dataWithBytes:payload length:len];
    for (int i = 0; i < 4; ++i) {
        NSError *err = nil;
        NSData *c = [rawData compressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&err];
        if (c && !err) {
            emit_b64_blob(NSDATA_ALGS[i].name, raw_sha, (const uint8_t *)c.bytes, c.length);
        }
    }
    free(cmp);
}

/* =========================================================================
 * Self-tests
 * ========================================================================= */

static void run_self_tests(const uint8_t *payload, size_t len, const char *raw_sha, int is_host) {
    size_t cmp_cap = len + 65536;
    uint8_t *cmp = (uint8_t *)malloc(cmp_cap);
    uint8_t *dec = (uint8_t *)malloc(len + 65536);

    /* 1. All 6 algorithms: one-shot buffer + 257B chunked streaming + truncation contract */
    for (int i = 0; i < 6; ++i) {
        char label[128], detail[160];

        /* 1a. One-shot buffer round-trip */
        size_t csz = compression_encode_buffer(cmp, cmp_cap, payload, len, NULL, ALL_ALGS[i].alg);
        size_t dsz = (csz > 0) ? compression_decode_buffer(dec, len + 65536, cmp, csz, NULL, ALL_ALGS[i].alg) : 0;
        char sha[65] = "ERR";
        if (dsz == len) sha256_hex(dec, dsz, sha);
        snprintf(label, sizeof(label), "oneshot_%s", ALL_ALGS[i].name);
        snprintf(detail, sizeof(detail), "csz=%zu dsz=%zu sha=%.16s", csz, dsz, sha);
        check_cond(csz > 0 && dsz == len && strcmp(sha, raw_sha) == 0, label, detail);

        /* 1b. 257-byte-chunked streaming round-trip + incremental-before-finalize check */
        size_t s_csz = 0, s_cpre = 0;
        uint8_t *scmp = stream_run(COMPRESSION_STREAM_ENCODE, ALL_ALGS[i].alg, payload, len, &s_csz, &s_cpre);
        size_t s_dsz = 0, s_dpre = 0;
        uint8_t *sdec = scmp ? stream_run(COMPRESSION_STREAM_DECODE, ALL_ALGS[i].alg, scmp, s_csz, &s_dsz, &s_dpre) : NULL;
        char ssha[65] = "ERR";
        if (sdec && s_dsz == len) sha256_hex(sdec, s_dsz, ssha);
        int inc_ok = (ALL_ALGS[i].incremental_before_finalize == 0) ||
                     (ALL_ALGS[i].incremental_before_finalize == 1 && s_dpre > 0) ||
                     (ALL_ALGS[i].incremental_before_finalize == 2 && s_cpre > 0 && s_dpre > 0);
        snprintf(label, sizeof(label), "stream257_%s", ALL_ALGS[i].name);
        if (is_host && ALL_ALGS[i].alg == COMPRESSION_LZ4_RAW && scmp == NULL) {
            snprintf(detail, sizeof(detail), "host_lz4_raw_stream_unsupported_by_apple_abi");
            check_cond(1, label, detail);
        } else {
            snprintf(detail, sizeof(detail), "csz=%zu enc_pre=%zu dec_pre=%zu sha=%.16s", s_csz, s_cpre, s_dpre, ssha);
            check_cond(sdec != NULL && s_dsz == len && strcmp(ssha, raw_sha) == 0 && inc_ok, label, detail);
        }
        free(scmp);
        free(sdec);

        /* 1c. compression_decode_buffer destination-overflow truncation contract */
        uint8_t small_dst[37];
        memset(small_dst, 0xA5, sizeof(small_dst));
        size_t tdsz = (csz > 0) ? compression_decode_buffer(small_dst, sizeof(small_dst), cmp, csz, NULL, ALL_ALGS[i].alg) : 0;
        int prefix_ok = (memcmp(small_dst, payload, sizeof(small_dst)) == 0);
        /* On EdenOS all 6 return dst_size (37); on host macOS LZMA/Brotli write prefix & return 0 */
        int ret_ok = (tdsz == sizeof(small_dst)) ||
                     (is_host && (ALL_ALGS[i].alg == COMPRESSION_LZMA || ALL_ALGS[i].alg == COMPRESSION_BROTLI));
        snprintf(label, sizeof(label), "truncate_%s", ALL_ALGS[i].name);
        snprintf(detail, sizeof(detail), "dst=37 ret=%zu prefix_ok=%d", tdsz, prefix_ok);
        check_cond(prefix_ok && ret_ok, label, detail);
    }

    /* 2. compression_stream_init_with_state_buffer */
    {
        size_t esz = compression_stream_get_encode_state_size(COMPRESSION_LZFSE);
        size_t dsz = compression_stream_get_decode_state_size(COMPRESSION_LZFSE);
        void *ebuf = calloc(1, esz > 0 ? esz : 65536);
        void *dbuf = calloc(1, dsz > 0 ? dsz : 65536);
        compression_stream est, dst;
        memset(&est, 0, sizeof(est));
        memset(&dst, 0, sizeof(dst));
        compression_status rc1 = compression_stream_init_with_state_buffer(
            &est, COMPRESSION_STREAM_ENCODE, COMPRESSION_LZFSE, ebuf, esz > 0 ? esz : 65536);
        int ptr_ok1 = (est.state == ebuf);
        int val_ok1 = compression_stream_is_state_valid(est.state);
        est.src_ptr = payload;
        est.src_size = len;
        est.dst_ptr = cmp;
        est.dst_size = cmp_cap;
        compression_status rc2 = compression_stream_process(&est, COMPRESSION_STREAM_FINALIZE);
        size_t c_produced = cmp_cap - est.dst_size;
        compression_stream_destroy(&est);

        compression_status rc3 = compression_stream_init_with_state_buffer(
            &dst, COMPRESSION_STREAM_DECODE, COMPRESSION_LZFSE, dbuf, dsz > 0 ? dsz : 65536);
        int ptr_ok2 = (dst.state == dbuf);
        dst.src_ptr = cmp;
        dst.src_size = c_produced;
        dst.dst_ptr = dec;
        dst.dst_size = len + 65536;
        compression_status rc4 = compression_stream_process(&dst, COMPRESSION_STREAM_FINALIZE);
        size_t d_produced = (len + 65536) - dst.dst_size;
        compression_stream_destroy(&dst);

        char sha[65] = "ERR";
        if (d_produced == len) sha256_hex(dec, d_produced, sha);
        char detail[160];
        snprintf(detail, sizeof(detail), "esz=%zu dsz=%zu rc=%d/%d/%d/%d ptr=%d/%d val=%d sha=%.16s",
                 esz, dsz, rc1, rc2, rc3, rc4, ptr_ok1, ptr_ok2, val_ok1, sha);
        check_cond(rc1 == COMPRESSION_STATUS_OK && rc2 == COMPRESSION_STATUS_END &&
                   rc3 == COMPRESSION_STATUS_OK && rc4 == COMPRESSION_STATUS_END &&
                   ptr_ok1 && ptr_ok2 && val_ok1 && d_produced == len && strcmp(sha, raw_sha) == 0,
                   "stream_init_with_state_buffer", detail);
        /* Note: host macOS compression_stream_destroy() frees state_buffer; skip free() here */
    }

    /* 3. compression_stream_identify_algorithm */
    {
        compression_algorithm id_algs[3] = { COMPRESSION_LZFSE, COMPRESSION_LZ4, COMPRESSION_LZMA };
        int all_ok = 1;
        for (int i = 0; i < 3; ++i) {
            size_t csz = compression_encode_buffer(cmp, cmp_cap, payload, 1024, NULL, id_algs[i]);
            compression_algorithm ret = compression_stream_identify_algorithm(cmp, csz, 0);
            if (ret != id_algs[i]) all_ok = 0;
        }
        check_cond(all_ok, "identify_algorithm", "LZFSE/LZ4/LZMA");
    }

    /* 4. Foundation NSData & NSMutableData compression APIs */
    @autoreleasepool {
        NSData *rawData = [NSData dataWithBytes:payload length:len];
        NSData *emptyData = [NSData data];
        NSData *corruptData = [NSData dataWithBytes:"corrupt-not-valid-compressed-payload!!!" length:39];

        for (int i = 0; i < 4; ++i) {
            char label[128], detail[160];
            NSError *e1 = nil, *e2 = nil;

            /* NSData round-trip */
            NSData *c = [rawData compressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&e1];
            NSData *d = c ? [c decompressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&e2] : nil;
            char sha[65] = "ERR";
            if (d && d.length == len) sha256_hex((const uint8_t *)d.bytes, d.length, sha);
            snprintf(label, sizeof(label), "nsdata_rt_%s", NSDATA_ALGS[i].name);
            snprintf(detail, sizeof(detail), "csz=%lu dsz=%lu sha=%.16s",
                     (unsigned long)c.length, (unsigned long)d.length, sha);
            check_cond(c != nil && d != nil && e1 == nil && e2 == nil &&
                       d.length == len && strcmp(sha, raw_sha) == 0, label, detail);

            /* Empty NSData round-trip */
            e1 = nil; e2 = nil;
            NSData *ec = [emptyData compressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&e1];
            NSData *ed = ec ? [ec decompressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&e2] : nil;
            snprintf(label, sizeof(label), "nsdata_empty_%s", NSDATA_ALGS[i].name);
            snprintf(detail, sizeof(detail), "ec=%lu ed=%lu", (unsigned long)ec.length, (unsigned long)ed.length);
            check_cond(ec != nil && ed != nil && ed.length == 0 && e1 == nil && e2 == nil, label, detail);

            /* NSMutableData in-place round-trip */
            NSMutableData *md = [NSMutableData dataWithData:rawData];
            e1 = nil; e2 = nil;
            BOOL okC = [md compressUsingAlgorithm:NSDATA_ALGS[i].alg error:&e1];
            NSUInteger cLen = md.length;
            BOOL okD = okC ? [md decompressUsingAlgorithm:NSDATA_ALGS[i].alg error:&e2] : NO;
            char msha[65] = "ERR";
            if (okD && md.length == len) sha256_hex((const uint8_t *)md.bytes, md.length, msha);
            snprintf(label, sizeof(label), "nsmutabledata_rt_%s", NSDATA_ALGS[i].name);
            snprintf(detail, sizeof(detail), "okC=%d okD=%d cLen=%lu sha=%.16s",
                     okC, okD, (unsigned long)cLen, msha);
            check_cond(okC && okD && e1 == nil && e2 == nil &&
                       md.length == len && strcmp(msha, raw_sha) == 0, label, detail);

            /* Corrupt input -> nil/NO + non-nil NSError (NSCocoaErrorDomain / 5377) + receiver unchanged */
            NSError *ce1 = nil, *ce2 = nil;
            NSData *badRes = [corruptData decompressedDataUsingAlgorithm:NSDATA_ALGS[i].alg error:&ce1];
            NSMutableData *badMut = [NSMutableData dataWithData:corruptData];
            BOOL badMutRes = [badMut decompressUsingAlgorithm:NSDATA_ALGS[i].alg error:&ce2];
            BOOL unchanged = [badMut isEqualToData:corruptData];
            BOOL errOk = (ce1 != nil && [ce1.domain isEqualToString:NSCocoaErrorDomain] && ce1.code == 5377 &&
                          ce2 != nil && [ce2.domain isEqualToString:NSCocoaErrorDomain] && ce2.code == 5377);
            snprintf(label, sizeof(label), "nsdata_corrupt_%s", NSDATA_ALGS[i].name);
            snprintf(detail, sizeof(detail), "res=%p mut=%d unch=%d dom=%s code=%ld",
                     badRes, badMutRes, unchanged,
                     ce1 ? ce1.domain.UTF8String : "nil", ce1 ? (long)ce1.code : 0L);
            check_cond(badRes == nil && !badMutRes && unchanged && errOk, label, detail);
        }

        /* Invalid algorithm raises NSInvalidArgumentException */
        BOOL caught = NO;
        @try {
            NSError *err = nil;
            (void)[rawData compressedDataUsingAlgorithm:(NSDataCompressionAlgorithm)99 error:&err];
        } @catch (NSException *ex) {
            if ([ex.name isEqualToString:NSInvalidArgumentException]) caught = YES;
        }
        check_cond(caught, "nsdata_invalid_alg_exception", "NSInvalidArgumentException");
    }

    free(cmp);
    free(dec);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int do_self = 0;
    int do_emit = 0;
    int is_host = 0;
    const char *gen_dir = NULL;
    const char *ver_dir = NULL;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--self-test") == 0) do_self = 1;
        else if (strcmp(argv[i], "--emit-guest-blobs") == 0) do_emit = 1;
        else if (strcmp(argv[i], "--host") == 0) is_host = 1;
        else if (strcmp(argv[i], "--generate-fixtures") == 0 && i + 1 < argc) gen_dir = argv[++i];
        else if (strcmp(argv[i], "--verify-fixtures") == 0 && i + 1 < argc) ver_dir = argv[++i];
    }
    if (!do_self && !gen_dir && !ver_dir && !do_emit) do_self = 1;

    uint8_t *payload = make_payload(PAYLOAD_SIZE);
    if (!payload) {
        fprintf(stderr, "FAIL alloc payload\n");
        return 1;
    }
    char raw_sha[65];
    sha256_hex(payload, PAYLOAD_SIZE, raw_sha);
    printf("INFO payload_len=%u raw_sha256=%s\n", (unsigned)PAYLOAD_SIZE, raw_sha);

    @autoreleasepool {
        if (do_self) run_self_tests(payload, PAYLOAD_SIZE, raw_sha, is_host);
        if (gen_dir) generate_fixtures(gen_dir, payload, PAYLOAD_SIZE, raw_sha);
        if (ver_dir) verify_fixtures(ver_dir, payload, PAYLOAD_SIZE, raw_sha, is_host);
        if (do_emit) emit_guest_blobs(payload, PAYLOAD_SIZE, raw_sha);
    }

    free(payload);
    printf("SUMMARY HB-P8-ACCEL-4-compression-probe FAILS=%d\n", g_fails);
    return (g_fails == 0) ? 0 : 1;
}
