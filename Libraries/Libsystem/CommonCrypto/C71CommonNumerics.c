// SPDX-License-Identifier: MPL-2.0
/*
 * C71CommonNumerics.c - CommonNumerics CRC family for ravynOS.
 *
 * API: Developer/Default.xctoolchain/include/Private/CommonCrypto/CommonCRC.h
 * (CNCRC, CNCRCInit, CNCRCUpdate, CNCRCFinal, CNCRCRelease, CNCRCWeakTest,
 * CNCRCDumpTable).  CRC parameter sets are the public catalogue values
 * (Rocksoft/reveng) verified against host probes (tools/tests/C71-probe.c).
 * No Apple source was read or compiled.
 *
 * Also the baseXX encoder family from CommonBaseXX.h (CNEncode, CNEncoder*):
 * base64/base32/base32Recovery/base32HEX/base16, standard streaming with the
 * host's output-length formulas (encode includes the NUL slot, decode does
 * not) and the host's decode value table (unknown characters map to 0x80).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t CNStatus;
typedef uint32_t CNcrc;
typedef struct _CNCRCRef_t *CNCRCRef;

enum {
    c71_cn_success = 0,
    c71_cn_failure = 1,
    c71_cn_param = -4300,
    c71_cn_buffer = -4301,
    c71_cn_memory = -4302,
    c71_cn_unimplemented = -4305
};

struct c71_crc_params {
    uint32_t bits;
    uint64_t poly, init, xorout;
    int refin, refout;
    int adler;
};
typedef struct c71_crc_params c71_crc_params;

struct _CNCRCRef_t {
    c71_crc_params p;
    uint64_t crc;
    uint32_t a, b;
};

static int c71_crc_params_for(uint32_t alg, c71_crc_params *o) {
    memset(o, 0, sizeof *o);
    switch (alg) {
    case 10: o->bits = 8;  o->poly = 0x07;         o->init = 0x00; o->xorout = 0x00; break;
    case 11: o->bits = 8;  o->poly = 0x1d;         o->init = 0xfd; o->xorout = 0x00; break;
    case 12: o->bits = 8;  o->poly = 0x07;         o->init = 0x00; o->xorout = 0x55; break;
    case 13: o->bits = 8;  o->poly = 0x07;         o->init = 0xff; o->xorout = 0x00;
             o->refin = o->refout = 1; break;
    case 14: o->bits = 8;  o->poly = 0x9b;         o->init = 0x00; o->xorout = 0x00;
             o->refin = o->refout = 1; break;
    case 20: o->bits = 16; o->poly = 0x8005;       o->init = 0x0000; o->xorout = 0x0000;
             o->refin = o->refout = 1; break;
    case 21: o->bits = 16; o->poly = 0x1021;       o->init = 0x0000; o->xorout = 0x0000;
             o->refin = o->refout = 1; break;
    case 22: o->bits = 16; o->poly = 0x1021;       o->init = 0xffff; o->xorout = 0x0000; break;
    case 23: o->bits = 16; o->poly = 0x8005;       o->init = 0xffff; o->xorout = 0xffff;
             o->refin = o->refout = 1; break;
    case 25: o->bits = 16; o->poly = 0x0589;       o->init = 0x0000; o->xorout = 0x0001; break;
    case 26: o->bits = 16; o->poly = 0x0589;       o->init = 0x0000; o->xorout = 0x0000; break;
    case 27: o->bits = 16; o->poly = 0x1021;       o->init = 0xffff; o->xorout = 0xffff; break;
    case 28: o->bits = 16; o->poly = 0x8005;       o->init = 0x0000; o->xorout = 0x0000; break;
    case 29: o->bits = 16; o->poly = 0x1021;       o->init = 0xc6c6; o->xorout = 0x0000;
             o->refin = o->refout = 1; break;
    case 30: o->bits = 16; o->poly = 0x1021;       o->init = 0xffff; o->xorout = 0xffff;
             o->refin = o->refout = 1; break;
    case 40: o->bits = 32; o->adler = 1; break;
    case 41: o->bits = 32; o->poly = 0x04c11db7;   o->init = 0xffffffff; o->xorout = 0xffffffff;
             o->refin = o->refout = 1; break;
    case 42: o->bits = 32; o->poly = 0x1edc6f41;   o->init = 0xffffffff; o->xorout = 0xffffffff;
             o->refin = o->refout = 1; break;
    case 43: o->bits = 32; o->poly = 0x04c11db7;   o->init = 0xffffffff; o->xorout = 0xffffffff; break;
    case 44: o->bits = 32; o->poly = 0x04c11db7;   o->init = 0xffffffff; o->xorout = 0x00000000; break;
    case 45: o->bits = 32; o->poly = 0x04c11db7;   o->init = 0x00000000; o->xorout = 0xffffffff; break;
    case 46: o->bits = 32; o->poly = 0x000000af;   o->init = 0x00000000; o->xorout = 0x00000000; break;
    case 60: o->bits = 64; o->poly = 0x42f0e1eba9ea3693ULL;
             o->init = 0xffffffffffffffffULL; o->xorout = 0xffffffffffffffffULL; break;
    default: return (int)c71_cn_unimplemented;
    }
    return (int)c71_cn_success;
}

static uint64_t c71_mask(uint32_t bits) {
    return bits == 64 ? ~(uint64_t)0 : ((uint64_t)1 << bits) - 1;
}
static uint64_t c71_reflect(uint64_t v, uint32_t bits) {
    uint64_t r = 0;
    for (uint32_t i = 0; i < bits; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}

static void c71_crc_bytes(struct _CNCRCRef_t *r, const unsigned char *p, size_t n) {
    const c71_crc_params *q = &r->p;
    if (q->adler) {
        uint32_t a = r->a, b = r->b;
        for (size_t i = 0; i < n; i++) {
            a = (a + p[i]) % 65521u;
            b = (b + a) % 65521u;
        }
        r->a = a; r->b = b;
        return;
    }
    uint64_t c = r->crc;
    uint64_t mask = c71_mask(q->bits);
    for (size_t i = 0; i < n; i++) {
        unsigned char byte = q->refin ? (unsigned char)c71_reflect(p[i], 8) : p[i];
        if (q->refin) {
            for (int k = 0; k < 8; k++) {
                int bit = (byte >> (7 - k)) & 1;
                int top = (int)((c >> (q->bits - 1)) & 1);
                c = (c << 1) & mask;
                if (top ^ bit) c ^= q->poly;
            }
        } else {
            c ^= (uint64_t)byte << (q->bits - 8);
            for (int k = 0; k < 8; k++) {
                int top = (int)((c >> (q->bits - 1)) & 1);
                c = (c << 1) & mask;
                if (top) c ^= q->poly;
            }
        }
    }
    r->crc = c;
}

static uint64_t c71_crc_result(const struct _CNCRCRef_t *r) {
    const c71_crc_params *q = &r->p;
    if (q->adler) return ((uint64_t)r->b << 16) | r->a;
    uint64_t c = r->crc;
    if (q->refout) c = c71_reflect(c, q->bits);
    return (c ^ q->xorout) & c71_mask(q->bits);
}

CNStatus CNCRCInit(CNcrc algorithm, CNCRCRef *crcRef) {
    if (crcRef == NULL) return (CNStatus)c71_cn_param;
    *crcRef = NULL;
    c71_crc_params p;
    int rc = c71_crc_params_for(algorithm, &p);
    if (rc) return (CNStatus)rc;
    struct _CNCRCRef_t *r = calloc(1, sizeof *r);
    if (r == NULL) return (CNStatus)c71_cn_memory;
    r->p = p;
    r->crc = p.init;
    r->a = 1; r->b = 0;
    *crcRef = r;
    return (CNStatus)c71_cn_success;
}

CNStatus CNCRCUpdate(CNCRCRef crcRef, const void *in, size_t len) {
    if (crcRef == NULL) return (CNStatus)c71_cn_param;
    if (in == NULL && len) return (CNStatus)c71_cn_param;
    if (len) c71_crc_bytes(crcRef, (const unsigned char *)in, len);
    return (CNStatus)c71_cn_success;
}

CNStatus CNCRCFinal(CNCRCRef crcRef, uint64_t *result) {
    if (crcRef == NULL || result == NULL) return (CNStatus)c71_cn_param;
    *result = c71_crc_result(crcRef);
    return (CNStatus)c71_cn_success;
}

CNStatus CNCRCRelease(CNCRCRef crcRef) {
    free(crcRef);
    return (CNStatus)c71_cn_success;
}

CNStatus CNCRC(CNcrc algorithm, const void *in, size_t len, uint64_t *result) {
    if (result == NULL || (in == NULL && len)) return (CNStatus)c71_cn_param;
    CNCRCRef ref = NULL;
    CNStatus rc = CNCRCInit(algorithm, &ref);
    if (rc) return rc;
    rc = CNCRCUpdate(ref, in, len);
    if (rc == 0) rc = CNCRCFinal(ref, result);
    CNCRCRelease(ref);
    return rc;
}

CNStatus CNCRCWeakTest(CNcrc algorithm) {
    c71_crc_params p;
    int rc = c71_crc_params_for(algorithm, &p);
    if (rc) return (CNStatus)rc;
    return (CNStatus)c71_cn_success;
}

CNStatus CNCRCDumpTable(CNcrc algorithm) {
    c71_crc_params p;
    int rc = c71_crc_params_for(algorithm, &p);
    if (rc) return (CNStatus)rc;
    if (p.adler) { printf("adler32\n"); return (CNStatus)c71_cn_success; }
    uint64_t mask = c71_mask(p.bits);
    for (uint32_t i = 0; i < 256; i++) {
        uint64_t c;
        if (p.refin) {
            c = c71_reflect(i, 8);
            for (int k = 0; k < 8; k++) {
                int top = (int)((c >> (p.bits - 1)) & 1);
                c = (c << 1) & mask;
                if (top) c ^= p.poly;
            }
        } else {
            c = (uint64_t)i << (p.bits - 8);
            for (int k = 0; k < 8; k++) {
                int top = (int)((c >> (p.bits - 1)) & 1);
                c = (c << 1) & mask;
                if (top) c ^= p.poly;
            }
        }
        printf("%02x %016llx\n", i, (unsigned long long)c);
    }
    return (CNStatus)c71_cn_success;
}

typedef uint32_t CNEncodings;
typedef uint32_t CNEncodingDirection;
typedef struct _CNEncoder *CNEncoderRef;

enum {
    c71_enc_base64 = 1,
    c71_enc_base32 = 2,
    c71_enc_base32_recovery = 3,
    c71_enc_base32_hex = 4,
    c71_enc_base16 = 5,
    c71_enc_custom = 0xcafe
};

struct _CNEncoder {
    CNEncodings encoding;
    CNEncodingDirection direction;
    uint32_t bits;
    uint32_t inBlock;
    uint32_t outBlock;
    char map[65];
    unsigned char rev[256];
    char pad;
    unsigned char buf[8];
    size_t buflen;
    uint64_t acc;
    unsigned nbits;
};

static const char *const c71_b64_map =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char *const c71_b32_map = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
static const char *const c71_b32_recovery_map = "ABCDEFGH8JKLMNOPQR9TUVWXYZ234567";
static const char *const c71_b32_hex_map = "0123456789ABCDEFGHIJKLMNOPQRSTUV";
static const char *const c71_b16_map = "0123456789ABCDEF";

static int c71_encoder_params(CNEncodings encoding, uint32_t *bits,
                              uint32_t *inBlock, uint32_t *outBlock,
                              const char **map, char *pad) {
    switch (encoding) {
    case c71_enc_base64: *bits = 6; *inBlock = 3; *outBlock = 4;
        *map = c71_b64_map; *pad = '='; break;
    case c71_enc_base32: *bits = 5; *inBlock = 5; *outBlock = 8;
        *map = c71_b32_map; *pad = '='; break;
    case c71_enc_base32_recovery: *bits = 5; *inBlock = 5; *outBlock = 8;
        *map = c71_b32_recovery_map; *pad = '='; break;
    case c71_enc_base32_hex: *bits = 5; *inBlock = 5; *outBlock = 8;
        *map = c71_b32_hex_map; *pad = '='; break;
    case c71_enc_base16: *bits = 4; *inBlock = 1; *outBlock = 2;
        *map = c71_b16_map; *pad = '='; break;
    default: return (int)c71_cn_param;
    }
    return (int)c71_cn_success;
}

static void c71_encoder_init_tables(struct _CNEncoder *e) {
    memset(e->rev, 0x80, sizeof e->rev);
    for (uint32_t i = 0; i < (1u << e->bits); i++) {
        unsigned char c = (unsigned char)e->map[i];
        if (e->rev[c] == 0x80) e->rev[c] = (unsigned char)i;
    }
}

static struct _CNEncoder *c71_encoder_alloc(CNEncodings encoding,
                                           CNEncodingDirection direction) {
    if (direction != 1 && direction != 2) return NULL;
    uint32_t bits, inBlock, outBlock;
    const char *map;
    char pad;
    if (c71_encoder_params(encoding, &bits, &inBlock, &outBlock, &map, &pad)) return NULL;
    struct _CNEncoder *e = calloc(1, sizeof *e);
    if (e == NULL) return NULL;
    e->encoding = encoding;
    e->direction = direction;
    e->bits = bits;
    e->inBlock = inBlock;
    e->outBlock = outBlock;
    memcpy(e->map, map, 1u << bits);
    e->map[1u << bits] = 0;
    e->pad = pad;
    c71_encoder_init_tables(e);
    return e;
}

size_t CNEncoderGetOutputLengthFromEncoding(CNEncodings encoding,
                                           CNEncodingDirection direction,
                                           const size_t inLen) {
    uint32_t bits, inBlock, outBlock;
    const char *map;
    char pad;
    if (c71_encoder_params(encoding, &bits, &inBlock, &outBlock, &map, &pad)) return 0;
    if (direction == 1) return ((inLen + inBlock - 1) / inBlock) * outBlock + 1;
    if (direction == 2) return inLen ? (inLen * bits) / 8 + 1 : 0;
    return 0;
}

size_t CNEncoderGetOutputLength(CNEncoderRef coderRef, const size_t inLen) {
    if (coderRef == NULL) return 0;
    return CNEncoderGetOutputLengthFromEncoding(coderRef->encoding,
                                               coderRef->direction, inLen);
}

CNStatus CNEncoderBlocksize(CNEncodings encoding, size_t *inputSize,
                            size_t *outputSize) {
    if (inputSize == NULL || outputSize == NULL) return (CNStatus)c71_cn_param;
    uint32_t bits, inBlock, outBlock;
    const char *map;
    char pad;
    int rc = c71_encoder_params(encoding, &bits, &inBlock, &outBlock, &map, &pad);
    if (rc) return (CNStatus)rc;
    *inputSize = inBlock;
    *outputSize = outBlock;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncoderBlocksizeFromRef(CNEncoderRef encoderRef, size_t *inputSize,
                                   size_t *outputSize) {
    if (encoderRef == NULL || inputSize == NULL || outputSize == NULL)
        return (CNStatus)c71_cn_param;
    *inputSize = encoderRef->inBlock;
    *outputSize = encoderRef->outBlock;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncoderCreate(CNEncodings encoding, CNEncodingDirection direction,
                         CNEncoderRef *encoderRef) {
    if (encoderRef == NULL) return (CNStatus)c71_cn_param;
    *encoderRef = NULL;
    struct _CNEncoder *e = c71_encoder_alloc(encoding, direction);
    if (e == NULL) return (CNStatus)c71_cn_param;
    *encoderRef = e;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncoderCreateCustom(const void *name, const uint8_t baseNum,
                               const void *charMap, const char padChar,
                               CNEncodingDirection direction,
                               CNEncoderRef *coderRef) {
    (void)name;
    if (coderRef == NULL || charMap == NULL) return (CNStatus)c71_cn_param;
    *coderRef = NULL;
    CNEncodings encoding;
    if (baseNum == 16) encoding = c71_enc_base16;
    else if (baseNum == 32) encoding = c71_enc_base32;
    else if (baseNum == 64) encoding = c71_enc_base64;
    else return (CNStatus)c71_cn_param;
    struct _CNEncoder *e = c71_encoder_alloc(encoding, direction);
    if (e == NULL) return (CNStatus)c71_cn_param;
    const char *cm = (const char *)charMap;
    uint32_t n = 1u << e->bits;
    if (strnlen(cm, n) < n) { free(e); return (CNStatus)c71_cn_param; }
    for (uint32_t i = 0; i < n; i++) e->map[i] = cm[i];
    e->map[n] = 0;
    e->pad = padChar;
    c71_encoder_init_tables(e);
    *coderRef = e;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncoderRelease(CNEncoderRef *coderRef) {
    if (coderRef == NULL) return (CNStatus)c71_cn_param;
    free(*coderRef);
    *coderRef = NULL;
    return (CNStatus)c71_cn_success;
}

static size_t c71_encode_block(struct _CNEncoder *e, const unsigned char *in,
                               size_t n, unsigned char *out, int final) {
    uint32_t mask = (1u << e->bits) - 1;
    uint64_t value = 0;
    for (size_t i = 0; i < n; i++) value = (value << 8) | in[i];
    value <<= 8 * (e->inBlock - n);
    uint32_t nchars = (uint32_t)((n * 8 + e->bits - 1) / e->bits);
    for (uint32_t j = e->outBlock; j-- > 0;) {
        uint32_t idx = (uint32_t)(value & mask);
        out[j] = (final && j >= nchars) ? (unsigned char)e->pad
                                       : (unsigned char)e->map[idx];
        value >>= e->bits;
    }
    return e->outBlock;
}

static size_t c71_decode_chars(struct _CNEncoder *e, const unsigned char *in,
                              size_t n, unsigned char *out, size_t cap) {
    size_t written = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = in[i];
        if (c == (unsigned char)e->pad) { e->acc = 0; e->nbits = 0; continue; }
        e->acc = (e->acc << e->bits) | e->rev[c];
        e->nbits += e->bits;
        while (e->nbits >= 8) {
            if (written >= cap) return (size_t)-1;
            e->nbits -= 8;
            out[written++] = (unsigned char)((e->acc >> e->nbits) & 0xff);
        }
    }
    return written;
}

CNStatus CNEncoderUpdate(CNEncoderRef coderRef, const void *in, const size_t inLen,
                         void *out, size_t *outLen) {
    if (coderRef == NULL || outLen == NULL) return (CNStatus)c71_cn_param;
    if (in == NULL && inLen) return (CNStatus)c71_cn_param;
    if (out == NULL && inLen) return (CNStatus)c71_cn_param;
    struct _CNEncoder *e = coderRef;
    const unsigned char *src = (const unsigned char *)in;
    unsigned char *dst = (unsigned char *)out;
    size_t capacity = *outLen;
    size_t written = 0;
    if (e->direction == 1) {
        for (size_t i = 0; i < inLen; i++) {
            e->buf[e->buflen++] = src[i];
            if (e->buflen == e->inBlock) {
                if (written + e->outBlock > capacity) { *outLen = 0; return (CNStatus)c71_cn_buffer; }
                written += c71_encode_block(e, e->buf, e->buflen, dst + written, 0);
                e->buflen = 0;
            }
        }
    } else {
        written = c71_decode_chars(e, src, inLen, dst, capacity);
        if (written == (size_t)-1) { *outLen = 0; return (CNStatus)c71_cn_buffer; }
    }
    *outLen = written;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncoderFinal(CNEncoderRef coderRef, void *out, size_t *outLen) {
    if (coderRef == NULL || outLen == NULL) return (CNStatus)c71_cn_param;
    struct _CNEncoder *e = coderRef;
    unsigned char *dst = (unsigned char *)out;
    size_t capacity = *outLen;
    size_t written = 0;
    if (e->direction == 1) {
        if (e->buflen) {
            if (e->outBlock > capacity) { *outLen = 0; return (CNStatus)c71_cn_buffer; }
            written = c71_encode_block(e, e->buf, e->buflen, dst, 1);
            e->buflen = 0;
        }
    }
    *outLen = written;
    return (CNStatus)c71_cn_success;
}

CNStatus CNEncode(CNEncodings encoding, CNEncodingDirection direction,
                  const void *in, const size_t inLen, void *out, size_t *outLen) {
    if (outLen == NULL || in == NULL) return (CNStatus)c71_cn_param;
    if (direction != 1 && direction != 2) return (CNStatus)c71_cn_param;
    CNEncoderRef ref = NULL;
    CNStatus rc = CNEncoderCreate(encoding, direction, &ref);
    if (rc) return rc;
    size_t capLeft = *outLen;
    size_t written = 0, chunk = capLeft;
    rc = CNEncoderUpdate(ref, in, inLen, out, &chunk);
    if (rc == 0) {
        written = chunk;
        capLeft -= written;
        if (direction == 1) {
            chunk = capLeft;
            rc = CNEncoderFinal(ref, (unsigned char *)out + written, &chunk);
            written += chunk;
        }
    }
    CNEncoderRelease(&ref);
    if (rc) { *outLen = 0; return rc; }
    *outLen = written;
    return (CNStatus)c71_cn_success;
}
