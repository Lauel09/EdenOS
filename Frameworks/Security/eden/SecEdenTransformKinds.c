/* SPDX-License-Identifier: MPL-2.0 */
/* SecBase64 codec and the digest / encode / decode transform factories. */
#include "SecEden.h"
#include "Security.h"
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* zlib ABI: the ravynOS SDK carries libz but not zlib.h.  Prototypes as
   documented by zlib.h (uLong is unsigned long, Bytef is unsigned char). */
extern int compress2(unsigned char *dest, unsigned long *destLen, const unsigned char *source, unsigned long sourceLen, int level);
extern int uncompress(unsigned char *dest, unsigned long *destLen, const unsigned char *source, unsigned long sourceLen);
extern unsigned long compressBound(unsigned long sourceLen);
#define EDEN_Z_DEFAULT_COMPRESSION (-1)

extern void *_Block_copy(const void *);
extern void _Block_release(const void *);

/* ------------------------------------------------------------------ */
/* Constants                                                          */
/* ------------------------------------------------------------------ */

const CFStringRef kSecDigestMD2 = CFSTR("MD2 Digest");
const CFStringRef kSecDigestMD4 = CFSTR("MD4 Digest");
const CFStringRef kSecDigestMD5 = CFSTR("MD5 Digest");
const CFStringRef kSecDigestSHA1 = CFSTR("SHA1 Digest");
const CFStringRef kSecDigestSHA2 = CFSTR("SHA2 Digest Family");
const CFStringRef kSecDigestHMACMD5 = CFSTR("HMAC-MD5");
const CFStringRef kSecDigestHMACSHA1 = CFSTR("HMAC-SHA1");
const CFStringRef kSecDigestHMACSHA2 = CFSTR("HMAC-SHA2 Digest Family");
const CFStringRef kSecDigestTypeAttribute = CFSTR("Digest Type");
const CFStringRef kSecDigestLengthAttribute = CFSTR("Digest Length");
const CFStringRef kSecDigestHMACKeyAttribute = CFSTR("HMAC Key");
const CFStringRef kSecBase64Encoding = CFSTR("base64");
const CFStringRef kSecBase32Encoding = CFSTR("base32");
const CFStringRef kSecZLibEncoding = CFSTR("zlib");
const CFStringRef kSecEncodeTypeAttribute = CFSTR("EncodeType");
const CFStringRef kSecEncodeLineLengthAttribute = CFSTR("LineLength");
const CFStringRef kSecLineLength64 = CFSTR("64");
const CFStringRef kSecLineLength76 = CFSTR("76");
const CFStringRef kSecCompressionRatio = CFSTR("CompressionRatio");
const CFStringRef kSecDecodeTypeAttribute = CFSTR("DecodeType");

/* ------------------------------------------------------------------ */
/* Base64 / Base32 codecs                                             */
/* ------------------------------------------------------------------ */

static const char b64Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char b32Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

enum { B64_R_OK = 0, B64_R_BUFFER = 1, B64_R_TRUNCATED = 2, B64_R_DATA = 3 };
enum {
    B64_F_LINE_MASK = 0x000f,
    B64_F_LINE_INFINITE = 0x0001, B64_F_LINE_64 = 0x0002, B64_F_LINE_76 = 0x0003,
    B64_F_STOP_ON_UNKNOWN_CHAR = 0x0100, B64_F_STOP_ON_UNEXPECTED_WS = 0x0200, B64_F_STOP_ON_BAD_CHAR = 0x0300
};

static int b64line(unsigned flags, int lineLen) {
    int line;
    switch (flags & B64_F_LINE_MASK) {
    case B64_F_LINE_INFINITE: line = 0; break;
    case B64_F_LINE_64: line = 64; break;
    case B64_F_LINE_76: line = 76; break;
    default: line = lineLen; break;
    }
    if (line < 0) line = 64;
    return line;
}

static size_t b64enc_raw(const unsigned char *in, size_t n, char *out) {
    size_t o = 0;
    while (n >= 3) {
        out[o++] = b64Chars[in[0] >> 2];
        out[o++] = b64Chars[((in[0] & 3) << 4) | (in[1] >> 4)];
        out[o++] = b64Chars[((in[1] & 15) << 2) | (in[2] >> 6)];
        out[o++] = b64Chars[in[2] & 63];
        in += 3; n -= 3;
    }
    if (n == 1) {
        out[o++] = b64Chars[in[0] >> 2];
        out[o++] = b64Chars[(in[0] & 3) << 4];
        out[o++] = '='; out[o++] = '=';
    } else if (n == 2) {
        out[o++] = b64Chars[in[0] >> 2];
        out[o++] = b64Chars[((in[0] & 3) << 4) | (in[1] >> 4)];
        out[o++] = b64Chars[(in[1] & 15) << 2];
        out[o++] = '=';
    }
    return o;
}

size_t SecBase64Encode2(void const *src, size_t srcSize, char *dest, size_t destLen, unsigned flags, int lineLen, uint32_t *rc) {
    const unsigned char *in = src;
    int line = b64line(flags, lineLen);
    if ((flags & B64_F_LINE_MASK) > B64_F_LINE_76) {
        if (rc) *rc = B64_R_DATA;
        return 0;
    }
    size_t total = ((srcSize + 2) / 3) * 4;
    if (line > 0 && total) total += 2 * ((total + (size_t)line - 1) / (size_t)line - 1);
    if (!dest) {
        if (rc) *rc = B64_R_OK;
        return total;
    }
    if (destLen < total) {
        if (rc) *rc = B64_R_BUFFER;
        return 0;
    }
    size_t o = 0, n = srcSize;
    int col = 0;
    while (n) {
        if (line > 0 && col + 4 > line) { dest[o++] = '\r'; dest[o++] = '\n'; col = 0; }
        size_t take = n > 3 ? 3 : n;
        o += b64enc_raw(in, take, dest + o);
        in += take; n -= take; col += 4;
    }
    if (rc) *rc = B64_R_OK;
    return o;
}

size_t SecBase64Encode(void const *src, size_t srcSize, char *dest, size_t destLen) {
    return SecBase64Encode2(src, srcSize, dest, destLen, 0, 0, NULL);
}

static int b64val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

size_t SecBase64Decode2(char const *src, size_t srcLen, void *dest, size_t destSize, unsigned flags, char const **badChar, uint32_t *rc) {
    if (badChar) *badChar = NULL;
    if (!dest) {
        if (rc) *rc = B64_R_OK;
        return ((srcLen + 3) / 4) * 3;
    }
    if (destSize < ((srcLen + 3) / 4) * 3) {
        if (rc) *rc = B64_R_BUFFER;
        return 0;
    }
    unsigned char *out = dest;
    size_t o = 0;
    int q[4], nq = 0, pad = -1, stopped = 0;
    for (size_t i = 0; i < srcLen && !stopped; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (flags & B64_F_STOP_ON_UNEXPECTED_WS) { stopped = B64_R_DATA; if (badChar) *badChar = src + i; }
            continue;
        }
        int v = b64val(c);
        if (c == '=') {
            if (pad < 0) pad = nq;
            v = 0;
        } else if (v < 0) {
            if (flags & B64_F_STOP_ON_UNKNOWN_CHAR) { stopped = B64_R_DATA; if (badChar) *badChar = src + i; }
            continue;
        }
        q[nq++] = v;
        if (nq == 4) {
            int bytes = pad == 2 ? 1 : pad == 3 ? 2 : 3;
            out[o++] = (unsigned char)((q[0] << 2) | (q[1] >> 4));
            if (bytes >= 2) out[o++] = (unsigned char)(((q[1] & 15) << 4) | (q[2] >> 2));
            if (bytes >= 3) out[o++] = (unsigned char)(((q[2] & 3) << 6) | q[3]);
            bool padded = pad >= 0;
            nq = 0; pad = -1;
            if (padded) break;
        }
    }
    if (stopped) { if (rc) *rc = (uint32_t)stopped; return 0; }
    if (rc) *rc = B64_R_OK;
    return o;
}

size_t SecBase64Decode(char const *src, size_t srcLen, void *dest, size_t destSize) {
    return SecBase64Decode2(src, srcLen, dest, destSize, 0, NULL, NULL);
}

static size_t b32enc_raw(const unsigned char *in, size_t n, char *out) {
    size_t o = 0;
    unsigned long long acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; i++) {
        acc = (acc << 8) | in[i];
        bits += 8;
        while (bits >= 5) {
            out[o++] = b32Chars[(acc >> (bits - 5)) & 31];
            bits -= 5;
        }
    }
    if (bits) out[o++] = b32Chars[(acc << (5 - bits)) & 31];
    while (o % 8) out[o++] = '=';
    return o;
}

static int b32val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '2' && c <= '7') return c - '2' + 26;
    return -1;
}

static size_t b32dec(const char *src, size_t n, unsigned char *out, size_t outSize) {
    size_t o = 0;
    unsigned long long acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '=') break;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        int v = b32val(c);
        if (v < 0) continue;
        acc = (acc << 5) | (unsigned)v;
        bits += 5;
        if (bits >= 8) {
            if (o < outSize) out[o] = (unsigned char)((acc >> (bits - 8)) & 0xff);
            o++;
            bits -= 8;
        }
    }
    return o < outSize ? o : outSize;
}

/* ------------------------------------------------------------------ */
/* Transform factories                                                */
/* ------------------------------------------------------------------ */

enum {
    K_DIGEST_MD2 = 100, K_DIGEST_MD4, K_DIGEST_MD5, K_DIGEST_SHA1, K_DIGEST_SHA224, K_DIGEST_SHA256,
    K_DIGEST_SHA384, K_DIGEST_SHA512, K_HMAC_MD5, K_HMAC_SHA1, K_HMAC_SHA224, K_HMAC_SHA256,
    K_HMAC_SHA384, K_HMAC_SHA512,
    K_ENC_BASE64 = 200, K_ENC_BASE32, K_ENC_ZLIB, K_ENC_IDENTITY,
    K_DEC_BASE64 = 300, K_DEC_BASE32, K_DEC_ZLIB, K_DEC_IDENTITY
};

static _Thread_local struct { int kind; CFIndex len; } pendingKind = { 0, 0 };
static pthread_once_t digestOnce = PTHREAD_ONCE_INIT;
static pthread_once_t encodeOnce = PTHREAD_ONCE_INIT;
static pthread_once_t decodeOnce = PTHREAD_ONCE_INIT;

static CFErrorRef kind_error(CFIndex code) {
    return CFErrorCreate(kCFAllocatorDefault, kSecTransformErrorDomain, code, NULL);
}

static size_t digest_length_for(int kind) {
    switch (kind) {
    case K_DIGEST_MD2: case K_DIGEST_MD4: case K_DIGEST_MD5: case K_HMAC_MD5: return CC_MD5_DIGEST_LENGTH;
    case K_DIGEST_SHA1: case K_HMAC_SHA1: return CC_SHA1_DIGEST_LENGTH;
    case K_DIGEST_SHA224: case K_HMAC_SHA224: return CC_SHA224_DIGEST_LENGTH;
    case K_DIGEST_SHA256: case K_HMAC_SHA256: return CC_SHA256_DIGEST_LENGTH;
    case K_DIGEST_SHA384: case K_HMAC_SHA384: return CC_SHA384_DIGEST_LENGTH;
    case K_DIGEST_SHA512: case K_HMAC_SHA512: return CC_SHA512_DIGEST_LENGTH;
    default: return 0;
    }
}

/* MD2 one-shot, implemented from the public algorithm description in
   RFC 1319 (the Eden libcommonCrypto exports no CC_MD2). */
static const uint8_t md2_sbox[256] = {
    41,46,67,201,162,216,124,1,61,54,84,161,236,240,6,19,
    98,167,5,243,192,199,115,140,152,147,43,217,188,76,130,202,
    30,155,87,60,253,212,224,22,103,66,111,24,138,23,229,18,
    190,78,196,214,218,158,222,73,160,251,245,142,187,47,238,122,
    169,104,121,145,21,178,7,63,148,194,16,137,11,34,95,33,
    128,127,93,154,90,144,50,39,53,62,204,231,191,247,151,3,
    255,25,48,179,72,165,181,209,215,94,146,42,172,86,170,198,
    79,184,56,210,150,164,125,182,118,252,107,226,156,116,4,241,
    69,157,112,89,100,113,135,32,134,91,207,101,230,45,168,2,
    27,96,37,173,174,176,185,246,28,70,97,105,52,64,126,15,
    85,71,163,35,221,81,175,58,195,92,249,206,186,197,234,38,
    44,83,13,110,133,40,132,9,211,223,205,244,65,129,77,82,
    106,220,55,200,108,193,171,250,36,225,123,8,12,189,177,74,
    120,136,149,139,227,99,232,109,233,203,213,254,59,0,29,57,
    242,239,183,14,102,88,208,228,166,119,114,248,235,117,75,10,
    49,68,80,180,143,237,31,26,219,153,141,51,159,17,131,20
};

static void md2_block(uint8_t state[16], uint8_t cksum[16], const uint8_t block[16]) {
    uint8_t x[48];
    memcpy(x, state, 16);
    memcpy(x + 16, block, 16);
    for (int i = 0; i < 16; i++) x[32 + i] = (uint8_t)(state[i] ^ block[i]);
    unsigned t = 0;
    for (int i = 0; i < 18; i++) {
        for (int j = 0; j < 48; j++) t = x[j] ^= md2_sbox[t];
        t = (t + (unsigned)i) & 0xff;
    }
    memcpy(state, x, 16);
    t = cksum[15];
    for (int i = 0; i < 16; i++) t = cksum[i] ^= md2_sbox[block[i] ^ t];
}

static void md2_oneshot(const uint8_t *data, size_t len, uint8_t out[16]) {
    uint8_t state[16] = {0};
    uint8_t cksum[16] = {0};
    if (!data) { static const uint8_t empty = 0; data = &empty; len = 0; }
    size_t full = len &~(size_t)0xf;
    for (size_t i = 0; i < full; i += 16) md2_block(state, cksum, data + i);
    size_t rem = len - full;
    size_t pad = 16 - rem;
    uint8_t block[16];
    if (rem) memcpy(block, data + full, rem);
    memset(block + rem, (int)pad, pad);
    md2_block(state, cksum, block);
    md2_block(state, cksum, cksum);
    memcpy(out, state, 16);
}

static void digest_compute(int kind, const void *data, size_t len, unsigned char *out) {
    CC_LONG l = (CC_LONG)len;
    switch (kind) {
    case K_DIGEST_MD2: md2_oneshot((const uint8_t *)data, len, out); break;
    case K_DIGEST_MD4: CC_MD4(data, l, out); break;
    case K_DIGEST_MD5: CC_MD5(data, l, out); break;
    case K_DIGEST_SHA1: CC_SHA1(data, l, out); break;
    case K_DIGEST_SHA224: CC_SHA224(data, l, out); break;
    case K_DIGEST_SHA256: CC_SHA256(data, l, out); break;
    case K_DIGEST_SHA384: CC_SHA384(data, l, out); break;
    case K_DIGEST_SHA512: CC_SHA512(data, l, out); break;
    default: memset(out, 0, digest_length_for(kind)); break;
    }
}

static void hmac_compute(int kind, const void *key, size_t keyLen, const void *data, size_t len, unsigned char *out) {
    CCHmacAlgorithm alg = kCCHmacAlgSHA256;
    switch (kind) {
    case K_HMAC_MD5: alg = kCCHmacAlgMD5; break;
    case K_HMAC_SHA1: alg = kCCHmacAlgSHA1; break;
    case K_HMAC_SHA224: alg = kCCHmacAlgSHA224; break;
    case K_HMAC_SHA256: alg = kCCHmacAlgSHA256; break;
    case K_HMAC_SHA384: alg = kCCHmacAlgSHA384; break;
    case K_HMAC_SHA512: alg = kCCHmacAlgSHA512; break;
    }
    CCHmac(alg, key, keyLen, data, len, out);
}

static SecTransformInstanceBlock digest_factory(CFStringRef name, SecTransformRef newTransform, SecTransformImplementationRef ref) {
    (void)name; (void)newTransform;
    int kind = pendingKind.kind;
    SecTransformInstanceBlock inst = ^{
        __block int dkind = kind;
        SecTransformSetDataAction(ref, kSecTransformActionProcessData, ^CFTypeRef(CFTypeRef value) {
            /* Host: a digest only takes CFData input; other types fail the
               transform instead of being read as data. */
            if (!value || CFGetTypeID(value) != CFDataGetTypeID())
                return (CFTypeRef)kind_error(kSecTransformErrorInvalidType);
            CFDataRef d = (CFDataRef)value;
            size_t n = digest_length_for(dkind);
            unsigned char out[CC_SHA512_DIGEST_LENGTH];
            const void *bytes = d ? CFDataGetBytePtr(d) : NULL;
            size_t len = d ? (size_t)CFDataGetLength(d) : 0;
            if (dkind >= K_HMAC_MD5) {
                CFTypeRef kv = SecTransformCustomGetAttribute(ref, kSecTransformMetaAttributeValue, kSecDigestHMACKeyAttribute);
                CFDataRef hmacKey = kv && CFGetTypeID(kv) == CFDataGetTypeID() ? (CFDataRef)kv : NULL;
                const void *key = hmacKey ? CFDataGetBytePtr(hmacKey) : NULL;
                size_t keyLen = hmacKey ? (size_t)CFDataGetLength(hmacKey) : 0;
                hmac_compute(dkind, key, keyLen, bytes, len, out);
            } else {
                digest_compute(dkind, bytes, len, out);
            }
            return (CFTypeRef)CFDataCreate(kCFAllocatorDefault, out, (CFIndex)n);
        });
        SecTransformSetTransformAction(ref, kSecTransformActionCanExecute, ^CFTypeRef(void) {
            if (!SecTransformCustomGetAttribute(ref, kSecTransformMetaAttributeValue, kSecTransformInputAttributeName))
                return (CFTypeRef)kind_error(kSecTransformErrorMissingParameter);
            return NULL;
        });
        return (CFErrorRef)NULL;
    };
    return (SecTransformInstanceBlock)_Block_copy((const void *)inst);
}

static void digest_register(void) {
    SecTransformRegister(CFSTR("Digest Transform"), digest_factory, NULL);
}

SecTransformRef SecDigestTransformCreate(CFTypeRef digestType, CFIndex digestLength, CFErrorRef *error) {
    if (error) *error = NULL;
    int kind = -1;
    CFStringRef type = (CFStringRef)digestType;
    if (!type) {
        kind = digestLength == 512 || digestLength == 0 ? K_DIGEST_SHA512 : -1;
        if (digestLength != 0 && digestLength != 512) kind = -1;
        if (kind < 0) { if (error) *error = kind_error(kSecTransformErrorInvalidLength); return NULL; }
    } else if (CFEqual(type, kSecDigestMD2)) {
        kind = K_DIGEST_MD2;
    } else if (CFEqual(type, kSecDigestMD4)) {
        kind = K_DIGEST_MD4;
    } else if (CFEqual(type, kSecDigestMD5)) {
        kind = K_DIGEST_MD5;
    } else if (CFEqual(type, kSecDigestSHA1)) {
        kind = K_DIGEST_SHA1;
    } else if (CFEqual(type, kSecDigestSHA2) || CFEqual(type, kSecDigestHMACSHA2)) {
        Boolean hmac = CFEqual(type, kSecDigestHMACSHA2);
        switch (digestLength) {
        case 224: kind = hmac ? K_HMAC_SHA224 : K_DIGEST_SHA224; break;
        case 256: kind = hmac ? K_HMAC_SHA256 : K_DIGEST_SHA256; break;
        case 384: kind = hmac ? K_HMAC_SHA384 : K_DIGEST_SHA384; break;
        case 0: case 512: kind = hmac ? K_HMAC_SHA512 : K_DIGEST_SHA512; break;
        default:
            if (error) *error = kind_error(kSecTransformErrorInvalidLength);
            return NULL;
        }
    } else if (CFEqual(type, kSecDigestHMACMD5)) {
        kind = K_HMAC_MD5;
    } else if (CFEqual(type, kSecDigestHMACSHA1)) {
        kind = K_HMAC_SHA1;
    } else {
        if (error) *error = kind_error(kSecTransformErrorInvalidAlgorithm);
        return NULL;
    }
    pthread_once(&digestOnce, digest_register);
    pendingKind.kind = kind;
    pendingKind.len = digestLength;
    CFErrorRef createError = NULL;
    SecTransformRef t = SecTransformCreate(CFSTR("Digest Transform"), &createError);
    pendingKind.kind = 0;
    if (!t && createError) {
        if (error) *error = createError; else CFRelease(createError);
    }
    if (t) {
        int length = (int)digest_length_for(kind);
        CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &length);
        if (num) {
            SecTransformSetAttribute(t, kSecDigestLengthAttribute, num, NULL);
            CFRelease(num);
        }
    }
    return t;
}

CFTypeID SecDigestTransformGetTypeID(void) {
    return SecTransformGetTypeID();
}

/* Encode / decode shared machinery */

static int linelen_value(CFTypeRef value, int outChunk, int *target, CFIndex *errCode) {
    *errCode = 0;
    if (CFGetTypeID(value) == CFNumberGetTypeID()) {
        int v = 0;
        CFNumberGetValue((CFNumberRef)value, kCFNumberIntType, &v);
        *target = v;
    } else if (CFGetTypeID(value) == CFStringGetTypeID()) {
        int v = CFStringGetIntValue((CFStringRef)value);
        if (v == 0 && CFStringCompare(CFSTR("0"), (CFStringRef)value, kCFCompareAnchored) != kCFCompareEqualTo) {
            *errCode = kSecTransformErrorInvalidInput;
            return -1;
        }
        *target = v;
    } else {
        *errCode = kSecTransformErrorInvalidType;
        return -1;
    }
    *target -= *target % outChunk;
    if (*target < 0) *target = 0;
    return 0;
}

static SecTransformInstanceBlock codec_factory(CFStringRef name, SecTransformRef newTransform, SecTransformImplementationRef ref) {
    (void)name; (void)newTransform;
    int kind = pendingKind.kind;
    int inChunk = (kind == K_ENC_BASE32 || kind == K_DEC_BASE32) ? 5 : 3;
    int outChunk = (kind == K_ENC_BASE32 || kind == K_DEC_BASE32) ? 8 : 4;
    Boolean isEncode = kind < K_DEC_BASE64;
    SecTransformInstanceBlock inst = ^{
        __block int ckind = kind;
        __block int line = 0;
        __block Boolean badLine = false;
        if (isEncode) {
            SecTransformSetAttributeAction(ref, kSecTransformActionAttributeNotification, kSecEncodeLineLengthAttribute,
                ^CFTypeRef(SecTransformAttributeRef attribute, CFTypeRef value) {
                    int target = 0;
                    CFIndex code = 0;
                    if (linelen_value(value, outChunk, &target, &code) < 0) {
                        badLine = true;
                        CFErrorRef err = kind_error(code);
                        SecTransformCustomSetAttribute(ref, kSecTransformMetaAttributeValue, kSecTransformAbortAttributeName, err);
                        CFRelease(err);
                    } else {
                        badLine = false;
                        line = target;
                    }
                    return value;
                });
        }
        SecTransformSetDataAction(ref, kSecTransformActionProcessData, ^CFTypeRef(CFTypeRef value) {
            /* The host codecs only take CFData input; any other type yields
               empty output instead of being reinterpreted as data. */
            CFDataRef d = value && CFGetTypeID(value) == CFDataGetTypeID() ? (CFDataRef)value : NULL;
            const unsigned char *in = d ? CFDataGetBytePtr(d) : NULL;
            size_t n = d ? (size_t)CFDataGetLength(d) : 0;
            if (ckind == K_ENC_BASE64 || ckind == K_ENC_BASE32) {
                size_t chunks = n / (size_t)inChunk + 3;
                size_t cap = chunks * (size_t)outChunk + (line > 0 ? chunks * (size_t)outChunk / (size_t)line + 2 : 0);
                char *out = malloc(cap ? cap : 1);
                if (!out) return NULL;
                size_t o = 0, left = n;
                int col = 0;
                while (left >= (size_t)inChunk) {
                    if (line > 0) {
                        if (line <= col + outChunk) { out[o++] = '\n'; col = 0; }
                    }
                    size_t maxProcess = line > 0 ? (size_t)(((line - col) / outChunk) * inChunk) : left;
                    size_t chunk = left - left % (size_t)inChunk;
                    if (chunk > maxProcess) chunk = maxProcess;
                    if (chunk < (size_t)inChunk) chunk = (size_t)inChunk;
                    size_t before = o;
                    if (ckind == K_ENC_BASE64) o += b64enc_raw(in, chunk, out + o);
                    else o += b32enc_raw(in, chunk, out + o);
                    col += (int)(o - before);
                    in += chunk; left -= chunk;
                }
                if (left) {
                    if (ckind == K_ENC_BASE64) o += b64enc_raw(in, left, out + o);
                    else o += b32enc_raw(in, left, out + o);
                }
                CFDataRef r = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)out, (CFIndex)o);
                free(out);
                return (CFTypeRef)r;
            } else if (ckind == K_ENC_ZLIB) {
                unsigned long cap = compressBound((unsigned long)n);
                unsigned char *out = malloc(cap ? cap : 1);
                if (!out) return NULL;
                unsigned long outLen = cap;
                static const unsigned char dummy = 0;
                int zr = compress2(out, &outLen, in ? in : &dummy, (unsigned long)n, EDEN_Z_DEFAULT_COMPRESSION);
                if (zr != 0) { free(out); return (CFTypeRef)kind_error(kSecTransformErrorInvalidInput); }
                CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)outLen);
                free(out);
                return (CFTypeRef)r;
            } else if (ckind == K_DEC_BASE64) {
                size_t cap = SecBase64Decode((const char *)in, n, NULL, 0);
                unsigned char *out = malloc(cap ? cap : 1);
                if (!out) return NULL;
                size_t used = SecBase64Decode((const char *)in, n, out, cap);
                CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)used);
                free(out);
                return (CFTypeRef)r;
            } else if (ckind == K_DEC_BASE32) {
                size_t cap = n * 5 / 8 + 8;
                unsigned char *out = malloc(cap);
                if (!out) return NULL;
                size_t used = b32dec((const char *)in, n, out, cap);
                CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)used);
                free(out);
                return (CFTypeRef)r;
            } else if (ckind == K_DEC_ZLIB) {
                size_t cap = n ? n * 4 + 1024 : 4096;
                unsigned char *out = NULL;
                for (int tries = 0; tries < 12; tries++) {
                    out = malloc(cap);
                    if (!out) return NULL;
                    unsigned long outLen = (unsigned long)cap;
                    static const unsigned char dummy = 0;
                    int zr = uncompress(out, &outLen, in ? in : &dummy, (unsigned long)n);
                    if (zr == 0) {
                        CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)outLen);
                        free(out);
                        return (CFTypeRef)r;
                    }
                    free(out);
                    out = NULL;
                    if (zr != -5) break;
                    cap *= 2;
                }
                return (CFTypeRef)kind_error(kSecTransformErrorInvalidInput);
            }
            return value ? (CFTypeRef)CFRetain(value) : NULL;
        });
        SecTransformSetTransformAction(ref, kSecTransformActionCanExecute, ^CFTypeRef(void) {
            if (badLine) return (CFTypeRef)kind_error(kSecTransformErrorMissingParameter);
            if (!SecTransformCustomGetAttribute(ref, kSecTransformMetaAttributeValue, kSecTransformInputAttributeName))
                return (CFTypeRef)kind_error(kSecTransformErrorMissingParameter);
            return NULL;
        });
        return (CFErrorRef)NULL;
    };
    return (SecTransformInstanceBlock)_Block_copy((const void *)inst);
}

static void encode_register(void) { SecTransformRegister(CFSTR("Encode Transform"), codec_factory, NULL); }
static void decode_register(void) { SecTransformRegister(CFSTR("Decode Transform"), codec_factory, NULL); }

static SecTransformRef codec_create(CFTypeRef type, CFErrorRef *error, Boolean encode) {
    if (error) *error = NULL;
    int kind;
    if (!type) {
        kind = encode ? K_ENC_IDENTITY : K_DEC_IDENTITY;
    } else if (CFGetTypeID(type) == CFStringGetTypeID() && CFEqual(type, kSecBase64Encoding)) {
        kind = encode ? K_ENC_BASE64 : K_DEC_BASE64;
    } else if (CFGetTypeID(type) == CFStringGetTypeID() && CFEqual(type, kSecBase32Encoding)) {
        kind = encode ? K_ENC_BASE32 : K_DEC_BASE32;
    } else if (CFGetTypeID(type) == CFStringGetTypeID() && CFEqual(type, kSecZLibEncoding)) {
        kind = encode ? K_ENC_ZLIB : K_DEC_ZLIB;
    } else {
        if (error) *error = kind_error(kSecTransformErrorInvalidInput);
        return NULL;
    }
    pthread_once(encode ? &encodeOnce : &decodeOnce, encode ? encode_register : decode_register);
    pendingKind.kind = kind;
    SecTransformRef t = SecTransformCreate(encode ? CFSTR("Encode Transform") : CFSTR("Decode Transform"), NULL);
    pendingKind.kind = 0;
    if (!t) return NULL;
    CFStringRef attr = encode ? kSecEncodeTypeAttribute : kSecDecodeTypeAttribute;
    if (type) {
        SecTransformSetAttribute(t, attr, type, NULL);
    } else {
        CFErrorRef err = kind_error(kSecTransformErrorInvalidInput);
        SecTransformSetAttribute(t, attr, err, NULL);
        CFRelease(err);
    }
    return t;
}

SecTransformRef SecEncodeTransformCreate(CFTypeRef encodeType, CFErrorRef *error) {
    return codec_create(encodeType, error, true);
}

SecTransformRef SecDecodeTransformCreate(CFTypeRef decodeType, CFErrorRef *error) {
    return codec_create(decodeType, error, false);
}
