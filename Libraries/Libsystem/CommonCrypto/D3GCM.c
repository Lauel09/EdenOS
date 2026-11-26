/*
 * D3GCM.c - clean-room AES-GCM one-shot SPIs for ravynOS.
 *
 * ravyn-original implementation of NIST SP 800-38D (GHASH, GCTR, J0 and tag
 * derivation) on top of the in-tree clean-room AES cryptor.  No Apple source
 * was read or compiled; only the public CommonCryptorSPI.h function
 * declarations (Apple OSS public header) and libcommonCrypto.tbd names were
 * used for the ABI, plus a host behaviour probe (tools/tests/D3-probe.c).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonCryptoError.h>

#define D3_UNSPECIFIED -4308 /* kCCUnspecifiedError (SDK CommonCryptoError.h) */

static uint64_t d3_be64(const unsigned char *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}
static void d3_stbe64(unsigned char *p, uint64_t v) {
    for (int i = 7; i >= 0; i--) { p[i] = (unsigned char)v; v >>= 8; }
}
static void d3_aes_block(const void *key, size_t klen,
                         const unsigned char in[16], unsigned char out[16]) {
    size_t moved = 0;
    CCCrypt(kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode, key, klen, NULL,
            in, 16, out, 16, &moved);
}

/* GF(2^128) multiply in the GCM bit-reflected representation. */
static void d3_ghash_mul(const unsigned char x[16], const unsigned char y[16],
                         unsigned char out[16]) {
    uint64_t v0 = d3_be64(y), v1 = d3_be64(y + 8);
    uint64_t z0 = 0, z1 = 0;
    for (int i = 0; i < 128; i++) {
        if ((x[i >> 3] >> (7 - (i & 7))) & 1) { z0 ^= v0; z1 ^= v1; }
        uint64_t lsb = v1 & 1;
        v1 = (v1 >> 1) | (v0 << 63);
        v0 >>= 1;
        if (lsb) v0 ^= 0xe100000000000000ULL;
    }
    d3_stbe64(out, z0);
    d3_stbe64(out + 8, z1);
}

/* X = (X XOR block) * H for each padded block of data. */
static void d3_ghash_blocks(const unsigned char h[16], unsigned char x[16],
                            const unsigned char *data, size_t len) {
    unsigned char block[16], prod[16];
    while (len) {
        size_t n = len < 16 ? len : 16;
        memset(block, 0, 16);
        memcpy(block, data, n);
        for (int i = 0; i < 16; i++) block[i] ^= x[i];
        d3_ghash_mul(block, h, prod);
        memcpy(x, prod, 16);
        data += n; len -= n;
    }
}

static void d3_gctr(const void *key, size_t klen, const unsigned char icb[16],
                    const unsigned char *in, size_t len, unsigned char *out) {
    unsigned char ctr[16], ks[16];
    memcpy(ctr, icb, 16);
    for (size_t off = 0; off < len; ) {
        d3_aes_block(key, klen, ctr, ks);
        size_t n = len - off < 16 ? len - off : 16;
        for (size_t i = 0; i < n; i++) out[off + i] = (unsigned char)(in[off + i] ^ ks[i]);
        for (int i = 15; i >= 12; i--) if (++ctr[i]) break; /* inc32, big-endian */
        off += n;
    }
}

static CCCryptorStatus d3_validate(CCAlgorithm alg, const void *key, size_t klen,
                                   const void *iv, size_t ivlen,
                                   const void *aData, size_t aDataLen,
                                   const void *dataIn, size_t dataLen,
                                   const void *tag, size_t taglen, void *out) {
    if (alg != kCCAlgorithmAES || ivlen < 12 || taglen == 0 || taglen > 16 ||
        (aDataLen && aData == NULL) || (dataLen && dataIn == NULL) ||
        tag == NULL || out == NULL || iv == NULL || key == NULL)
        return kCCParamError;
    if (klen != 16 && klen != 24 && klen != 32) return kCCKeySizeError;
    return kCCSuccess;
}

/* Shared core: derive J0, GHASH, tag; encrypt/decrypt the data with GCTR. */
static CCCryptorStatus d3_gcm_core(int enc, CCAlgorithm alg,
                                   const void *key, size_t klen,
                                   const void *iv, size_t ivlen,
                                   const void *aData, size_t aDataLen,
                                   const void *dataIn, size_t dataLen,
                                   void *dataOut, void *tagIO, size_t taglen) {
    CCCryptorStatus rc = d3_validate(alg, key, klen, iv, ivlen, aData, aDataLen,
                                     dataIn, dataLen, tagIO, taglen, dataOut);
    if (rc != kCCSuccess) return rc;

    unsigned char h[16], j0[16], x[16], s[16], final[16];
    memset(h, 0, 16); memset(x, 0, 16);
    d3_aes_block(key, klen, h, h);                       /* H = AES_K(0^128) */
    if (ivlen == 12) {
        memcpy(j0, iv, 12); j0[12] = j0[13] = j0[14] = 0; j0[15] = 1;
    } else {
        unsigned char buf[16];
        memset(buf, 0, 16); memset(j0, 0, 16);
        size_t left = ivlen;
        const unsigned char *p = iv;
        while (left) {
            size_t n = left < 16 ? left : 16;
            unsigned char blk[16];
            memset(blk, 0, 16); memcpy(blk, p, n);
            for (int i = 0; i < 16; i++) blk[i] ^= x[i];
            d3_ghash_mul(blk, h, buf);
            memcpy(x, buf, 16);
            p += n; left -= n;
        }
        size_t pad = (16 - (ivlen % 16)) % 16;
        if (pad) {
            unsigned char blk[16];
            memset(blk, 0, 16);
            d3_ghash_mul(blk, h, buf);
            memcpy(x, buf, 16);
        }
        d3_stbe64(final, 0);
        d3_stbe64(final + 8, (uint64_t)ivlen * 8);
        for (int i = 0; i < 16; i++) final[i] ^= x[i];
        d3_ghash_mul(final, h, j0);
    }

    /* GCTR over the data with inc32(J0). */
    unsigned char icb[16];
    memcpy(icb, j0, 16);
    for (int i = 15; i >= 12; i--) if (++icb[i]) break;
    d3_gctr(key, klen, icb, dataIn, dataLen, dataOut);

    /* GHASH(AAD || pad || C || pad || [len(A)]64 || [len(C)]64).
     * On decrypt the ciphertext is the input, not the recovered plaintext. */
    const unsigned char *ctext = enc ? (const unsigned char *)dataOut
                                     : (const unsigned char *)dataIn;
    memset(x, 0, 16);
    d3_ghash_blocks(h, x, aData, aDataLen);
    d3_ghash_blocks(h, x, ctext, dataLen);
    d3_stbe64(final, (uint64_t)aDataLen * 8);
    d3_stbe64(final + 8, (uint64_t)dataLen * 8);
    for (int i = 0; i < 16; i++) final[i] ^= x[i];
    d3_ghash_mul(final, h, s);
    unsigned char want[16];
    d3_gctr(key, klen, j0, s, 16, want);

    if (enc) {
        memcpy(tagIO, want, taglen);
        return kCCSuccess;
    }
    unsigned diff = 0;
    const unsigned char *got = tagIO;
    for (size_t i = 0; i < taglen; i++) diff |= (unsigned)(got[i] ^ want[i]);
    if (diff) {
        memset(dataOut, 0, dataLen);
        return D3_UNSPECIFIED; /* host: kCCUnspecifiedError (-4308) */
    }
    return kCCSuccess;
}

CCCryptorStatus
CCCryptorGCMOneshotEncrypt(CCAlgorithm alg, const void *key, size_t keyLength,
                           const void *iv, size_t ivLength,
                           const void *aData, size_t aDataLength,
                           const void *dataIn, size_t dataInLength,
                           void *cipherOut, void *tagOut, size_t tagLength) {
    return d3_gcm_core(1, alg, key, keyLength, iv, ivLength, aData, aDataLength,
                       dataIn, dataInLength, cipherOut, tagOut, tagLength);
}

CCCryptorStatus
CCCryptorGCMOneshotDecrypt(CCAlgorithm alg, const void *key, size_t keyLength,
                           const void *iv, size_t ivLength,
                           const void *aData, size_t aDataLength,
                           const void *dataIn, size_t dataInLength,
                           void *dataOut, const void *tagIn, size_t tagLength) {
    return d3_gcm_core(0, alg, key, keyLength, iv, ivLength, aData, aDataLength,
                       dataIn, dataInLength, dataOut, (void *)tagIn, tagLength);
}
