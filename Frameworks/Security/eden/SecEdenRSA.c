#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA224(const void *data, uint32_t len, unsigned char *md);

#define HASH_SHA1 1
#define HASH_SHA256 2
#define HASH_SHA384 3
#define HASH_SHA512 4

static const uint8_t DI_SHA1[] = {0x30,0x21,0x30,0x09,0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a,0x05,0x00,0x04,0x10};
static const uint8_t DI_SHA256[] = {0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
static const uint8_t DI_SHA384[] = {0x30,0x41,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00,0x04,0x30};
static const uint8_t DI_SHA512[] = {0x30,0x51,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03,0x05,0x00,0x04,0x40};
static const uint8_t DI_SHA224[] = {0x30,0x2d,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x04,0x05,0x00,0x04,0x1c};
#define HASH_SHA224 10

typedef uint32_t limb;
#define MAXLIMBS 512

static int bytes_to_limbs(const uint8_t *b, CFIndex len, limb *out) {
    int n = (int)((len + 3) / 4);
    if (n > MAXLIMBS) return -1;
    for (int i = 0; i < n; i++) out[i] = 0;
    for (CFIndex i = 0; i < len; i++) {
        int limbidx = (int)((len - 1 - i) / 4);
        int shift = (int)(((len - 1 - i) % 4) * 8);
        out[limbidx] |= (limb)b[i] << shift;
    }
    while (n > 1 && out[n-1] == 0) n--;
    return n;
}

static void limbs_to_bytes(const limb *in, int n, uint8_t *out, CFIndex outlen) {
    memset(out, 0, outlen);
    for (CFIndex i = 0; i < outlen; i++) {
        int bitpos_from_right = (int)((outlen - 1 - i) * 8);
        int limbidx = bitpos_from_right / 32;
        int shift = bitpos_from_right % 32;
        if (limbidx < n) out[i] = (uint8_t)(in[limbidx] >> shift);
    }
}

static int cmp_limbs(const limb *a, const limb *b, int n) {
    for (int i = n - 1; i >= 0; i--) {
        if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1;
    }
    return 0;
}

static void sub_limbs(limb *a, const limb *b, int n) {
    uint64_t borrow = 0;
    for (int i = 0; i < n; i++) {
        uint64_t av = a[i];
        uint64_t bv = (uint64_t)b[i] + borrow;
        if (av >= bv) { a[i] = (limb)(av - bv); borrow = 0; }
        else { a[i] = (limb)((av + (1ULL << 32)) - bv); borrow = 1; }
    }
}

static int highest_bit(const limb *a, int n) {
    for (int i = n - 1; i >= 0; i--) {
        if (a[i]) {
            int b = i * 32;
            limb v = a[i];
            while (v) { b++; v >>= 1; }
            return b;
        }
    }
    return 0;
}

static void mul_mod(const limb *a, const limb *b, const limb *mod, int n, limb *out, limb *tmp) {
    for (int i = 0; i < 2 * n; i++) tmp[i] = 0;
    for (int i = 0; i < n; i++) {
        __uint128_t carry = 0;
        for (int j = 0; j < n; j++) {
            __uint128_t cur = tmp[i+j] + (__uint128_t)a[i] * b[j] + carry;
            tmp[i+j] = (limb)cur;
            carry = cur >> 32;
        }
        int k = i + n;
        while (carry && k < 2 * n) {
            __uint128_t cur = tmp[k] + carry;
            tmp[k] = (limb)cur;
            carry = cur >> 32;
            k++;
        }
    }
    int rn = n + 1;
    if (rn > MAXLIMBS) rn = MAXLIMBS;
    limb rem[MAXLIMBS];
    limb modp[MAXLIMBS];
    for (int i = 0; i < rn; i++) { rem[i] = 0; modp[i] = i < n ? mod[i] : 0; }
    int bits = highest_bit(tmp, 2 * n);
    for (int i = bits - 1; i >= 0; i--) {
        for (int k = rn - 1; k >= 1; k--) rem[k] = (rem[k] << 1) | (rem[k-1] >> 31);
        rem[0] <<= 1;
        if (n > 0 && ((tmp[i/32] >> (i%32)) & 1)) rem[0] |= 1;
        if (cmp_limbs(rem, modp, rn) >= 0) sub_limbs(rem, modp, rn);
    }
    for (int i = 0; i < n; i++) out[i] = rem[i];
}

static uint32_t mont_nprime(const limb *mod);
static void mont_r2(const limb *mod, int n, limb *out);
static void mont_powmod(const limb *base, int nb, const limb *expo, int ne, const limb *mod, int n, const limb *r2, uint32_t nprime, limb *out);

int sec_rsa_public_op(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, const uint8_t *in, CFIndex inlen, uint8_t *out, CFIndex outlen) {
    limb mod[MAXLIMBS], inb[MAXLIMBS], exp[MAXLIMBS], acc[MAXLIMBS];
    int nn = bytes_to_limbs(n, nlen, mod);
    if (nn <= 0) return 0;
    int ni = bytes_to_limbs(in, inlen, inb);
    if (ni <= 0) return 0;
    for (int i = ni; i < nn; i++) inb[i] = 0;
    if (cmp_limbs(inb, mod, nn) >= 0) return 0;
    int ne = bytes_to_limbs(e, elen, exp);
    if (ne <= 0) return 0;
    if (mod[0] & 1) {
        limb r2[MAXLIMBS];
        mont_r2(mod, nn, r2);
        uint32_t np = mont_nprime(mod);
        mont_powmod(inb, nn, exp, ne, mod, nn, r2, np, acc);
        limbs_to_bytes(acc, nn, out, outlen);
        return 1;
    }
    limb base[MAXLIMBS], tmp[2*MAXLIMBS];
    for (int i = 0; i < nn; i++) { acc[i] = 0; base[i] = inb[i]; }
    acc[0] = 1;
    for (CFIndex ei = 0; ei < elen; ei++) {
        uint8_t byte = e[ei];
        for (int bit = 7; bit >= 0; bit--) {
            mul_mod(acc, acc, mod, nn, acc, tmp);
            if ((byte >> bit) & 1) mul_mod(acc, base, mod, nn, acc, tmp);
        }
    }
    limbs_to_bytes(acc, nn, out, outlen);
    return 1;
}

int sec_rsa_pkcs1_verify(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, int hashAlg, const uint8_t *hash, CFIndex hlen, const uint8_t *sig, CFIndex siglen) {
    uint8_t em[1024];
    CFIndex k = nlen;
    if (k <= 0 || k > (CFIndex)sizeof em || siglen > k) return 0;
    if (!sec_rsa_public_op(n, nlen, e, elen, sig, siglen, em, k)) return 0;
    if (em[0] != 0x00 || em[1] != 0x01) return 0;
    CFIndex sep = -1;
    for (CFIndex i = 2; i < k; i++) {
        if (em[i] == 0x00) { sep = i; break; }
        if (em[i] != 0xff) return 0;
    }
    if (sep < 10) return 0;
    const uint8_t *di = NULL; CFIndex dilen = 0;
    switch (hashAlg) {
        case SEC_HASH_SHA1: di = DI_SHA1; dilen = sizeof DI_SHA1; if (hlen != 20) return 0; break;
        case SEC_HASH_SHA256: di = DI_SHA256; dilen = sizeof DI_SHA256; if (hlen != 32) return 0; break;
        case SEC_HASH_SHA384: di = DI_SHA384; dilen = sizeof DI_SHA384; if (hlen != 48) return 0; break;
        case SEC_HASH_SHA512: di = DI_SHA512; dilen = sizeof DI_SHA512; if (hlen != 64) return 0; break;
        case HASH_SHA224: di = DI_SHA224; dilen = sizeof DI_SHA224; if (hlen != 28) return 0; break;
        default: return 0;
    }
    if (k - (sep + 1) != dilen + hlen) return 0;
    if (memcmp(em + sep + 1, di, dilen) != 0) return 0;
    if (memcmp(em + sep + 1 + dilen, hash, hlen) != 0) return 0;
    return 1;
}

static bool parse_ec_sig(const uint8_t *sig, CFIndex siglen, CFIndex coord, uint8_t *rOut, uint8_t *sOut) {
    const uint8_t *p = sig, *end = sig + siglen;
    if (p >= end || *p++ != 0x30) return false;
    if (p >= end) return false;
    if ((*p & 0x80) != 0) return false;
    p++;
    uint8_t *outs[2] = { rOut, sOut };
    for (int i = 0; i < 2; i++) {
        if (p >= end || *p++ != 0x02) return false;
        if (p >= end) return false;
        CFIndex ilen = *p++;
        if (ilen == 0 || p + ilen > end) return false;
        while (ilen > 1 && p[0] == 0x00) { p++; ilen--; }
        if (ilen > coord) return false;
        memset(outs[i], 0, coord);
        memcpy(outs[i] + (coord - ilen), p, ilen);
        p += ilen;
    }
    return true;
}

static int sec_hash_tbs(SecCertificateRef child, int hashAlg, uint8_t *hash, CFIndex *hlenOut) {
    switch (hashAlg) {
        case SEC_HASH_SHA1: case SEC_HASH_ECDSA_SHA1:
            CC_SHA1(child->tbs, (uint32_t)child->tbsLen, hash); *hlenOut = 20; return 1;
        case SEC_HASH_SHA256: case SEC_HASH_ECDSA_SHA256:
            CC_SHA256(child->tbs, (uint32_t)child->tbsLen, hash); *hlenOut = 32; return 1;
        case SEC_HASH_SHA384: case SEC_HASH_ECDSA_SHA384:
            CC_SHA384(child->tbs, (uint32_t)child->tbsLen, hash); *hlenOut = 48; return 1;
        case SEC_HASH_SHA512: case SEC_HASH_ECDSA_SHA512:
            CC_SHA512(child->tbs, (uint32_t)child->tbsLen, hash); *hlenOut = 64; return 1;
        default: return 0;
    }
}

int sec_verify_signature(SecCertificateRef child, SecCertificateRef issuer) {
    if (!child || !issuer) return 0;
    if (issuer->spkiType == 2) {
        if (child->sigHash < SEC_HASH_ECDSA_SHA1 || child->sigHash > SEC_HASH_ECDSA_SHA512) {
            sec_unimpl_once("SecTrust ECDSA sig with RSA hash");
            return 0;
        }
        if (!issuer->ecCurve || !issuer->ecX || !issuer->ecY) {
            sec_unimpl_once("SecTrust EC pubkey unsupported curve/format");
            return 0;
        }
        CFIndex coord = issuer->ecCoordLen;
        uint8_t r[66], s[66], hash[64];
        CFIndex hlen = 0;
        if (!parse_ec_sig(child->sig, child->sigLen, coord, r, s)) return 0;
        if (!sec_hash_tbs(child, child->sigHash, hash, &hlen)) return 0;
        return sec_ecdsa_verify(issuer->ecCurve, issuer->ecX, issuer->ecY, hash, hlen, r, s);
    }
    if (issuer->spkiType != 1) {
        sec_unimpl_once("SecTrust non-RSA verify");
        return 0;
    }
    if (child->sigHash == 9) {
        sec_unimpl_once("SecTrust RSA-PSS verify");
        return 0;
    }
    if (!child->sigHash) {
        sec_unimpl_once("SecTrust unsupported signature hash");
        return 0;
    }
    uint8_t hash[64];
    CFIndex hlen = 0;
    if (!sec_hash_tbs(child, child->sigHash, hash, &hlen)) return 0;
    return sec_rsa_pkcs1_verify(issuer->rsaN, issuer->rsaNLen, issuer->rsaE, issuer->rsaELen, child->sigHash, hash, hlen, child->sig, child->sigLen);
}

int sec_rsa_private_op(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, const uint8_t *in, CFIndex inlen, uint8_t *out, CFIndex outlen) {
    return sec_rsa_public_op(n, nlen, d, dlen, in, inlen, out, outlen);
}

int sec_rsa_pkcs1_sign(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, int hashAlg, const uint8_t *hash, CFIndex hlen, uint8_t *sig, CFIndex *siglenOut) {
    uint8_t em[1024];
    CFIndex k = nlen;
    if (k <= 0 || k > (CFIndex)sizeof em) return 0;
    const uint8_t *di = NULL; CFIndex dilen = 0;
    switch (hashAlg) {
        case SEC_HASH_SHA1: di = DI_SHA1; dilen = sizeof DI_SHA1; if (hlen != 20) return 0; break;
        case SEC_HASH_SHA256: di = DI_SHA256; dilen = sizeof DI_SHA256; if (hlen != 32) return 0; break;
        case SEC_HASH_SHA384: di = DI_SHA384; dilen = sizeof DI_SHA384; if (hlen != 48) return 0; break;
        case SEC_HASH_SHA512: di = DI_SHA512; dilen = sizeof DI_SHA512; if (hlen != 64) return 0; break;
        case HASH_SHA224: di = DI_SHA224; dilen = sizeof DI_SHA224; if (hlen != 28) return 0; break;
        default: return 0;
    }
    if (k < dilen + hlen + 11) return 0;
    em[0] = 0x00; em[1] = 0x01;
    CFIndex pslen = k - dilen - hlen - 3;
    memset(em + 2, 0xff, pslen);
    em[2 + pslen] = 0x00;
    memcpy(em + 3 + pslen, di, dilen);
    memcpy(em + 3 + pslen + dilen, hash, hlen);
    if (!sec_rsa_private_op(n, nlen, d, dlen, em, k, sig, k)) return 0;
    *siglenOut = k;
    return 1;
}

static int bytes_bitlen(const uint8_t *b, CFIndex len) {
    CFIndex i = 0;
    while (i < len && b[i] == 0) i++;
    if (i == len) return 0;
    int bits = (int)((len - i - 1) * 8);
    uint8_t v = b[i];
    while (v) { bits++; v >>= 1; }
    return bits;
}

static int pss_hash(int alg, const uint8_t *d, CFIndex len, uint8_t *out, CFIndex *outLen) {
    switch (alg) {
        case HASH_SHA1: CC_SHA1(d, (uint32_t)len, out); *outLen = 20; return 1;
        case HASH_SHA256: CC_SHA256(d, (uint32_t)len, out); *outLen = 32; return 1;
        case HASH_SHA384: CC_SHA384(d, (uint32_t)len, out); *outLen = 48; return 1;
        case HASH_SHA512: CC_SHA512(d, (uint32_t)len, out); *outLen = 64; return 1;
        case HASH_SHA224: CC_SHA224(d, (uint32_t)len, out); *outLen = 28; return 1;
        default: return 0;
    }
}

static int mgf1(int alg, const uint8_t *seed, CFIndex seedLen, uint8_t *out, CFIndex outLen) {
    uint8_t buf[128], tmp[64];
    CFIndex tlen = 0, done = 0;
    uint32_t counter = 0;
    if (seedLen + 4 > (CFIndex)sizeof buf) return 0;
    memcpy(buf, seed, seedLen);
    while (done < outLen) {
        buf[seedLen] = (uint8_t)(counter >> 24);
        buf[seedLen + 1] = (uint8_t)(counter >> 16);
        buf[seedLen + 2] = (uint8_t)(counter >> 8);
        buf[seedLen + 3] = (uint8_t)counter;
        if (!pss_hash(alg, buf, seedLen + 4, tmp, &tlen)) return 0;
        for (CFIndex i = 0; i < tlen && done < outLen; i++) out[done++] = tmp[i];
        counter++;
    }
    return 1;
}

int sec_rsa_pss_sign(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, int hashAlg, const uint8_t *hash, CFIndex hlen, uint8_t *sig, CFIndex *siglenOut) {
    uint8_t em[1024], mask[1024], m[136], h[64];
    CFIndex k = nlen, hout = 0;
    int modBits = bytes_bitlen(n, nlen);
    if (!modBits || k > (CFIndex)sizeof em) return 0;
    int emBits = modBits - 1;
    CFIndex emLen = (emBits + 7) / 8;
    if (emLen > k) emLen = k;
    if (emLen < 2 * hlen + 2) return 0;
    CFIndex dbLen = emLen - hlen - 1;
    memset(em, 0, (size_t)k);
    uint8_t *p = em + (k - emLen);
    uint8_t *salt = p + dbLen - hlen;
    if (SecRandomCopyBytes(NULL, (size_t)hlen, salt) != 0) return 0;
    p[dbLen - hlen - 1] = 0x01;
    memset(m, 0, 8);
    memcpy(m + 8, hash, (size_t)hlen);
    memcpy(m + 8 + hlen, salt, (size_t)hlen);
    if (!pss_hash(hashAlg, m, 8 + 2 * hlen, h, &hout) || hout != hlen) return 0;
    if (!mgf1(hashAlg, h, hlen, mask, dbLen)) return 0;
    for (CFIndex i = 0; i < dbLen; i++) p[i] ^= mask[i];
    p[0] &= (uint8_t)(0xff >> (8 * emLen - emBits));
    memcpy(p + dbLen, h, (size_t)hlen);
    p[emLen - 1] = 0xbc;
    if (!sec_rsa_private_op(n, nlen, d, dlen, em, k, sig, k)) return 0;
    *siglenOut = k;
    return 1;
}

int sec_rsa_pss_verify(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, int hashAlg, const uint8_t *hash, CFIndex hlen, const uint8_t *sig, CFIndex siglen) {
    uint8_t em[1024], mask[1024], db[1024], m[136], h2[64];
    CFIndex k = nlen, hout = 0;
    int modBits = bytes_bitlen(n, nlen);
    if (!modBits || k > (CFIndex)sizeof em || siglen > k) return 0;
    if (!sec_rsa_public_op(n, nlen, e, elen, sig, siglen, em, k)) return 0;
    int emBits = modBits - 1;
    CFIndex emLen = (emBits + 7) / 8;
    if (emLen > k || emLen < 2 * hlen + 2) return 0;
    for (CFIndex i = 0; i < k - emLen; i++) if (em[i]) return 0;
    const uint8_t *p = em + (k - emLen);
    if (p[emLen - 1] != 0xbc) return 0;
    CFIndex dbLen = emLen - hlen - 1;
    const uint8_t *h = p + dbLen;
    if (!mgf1(hashAlg, h, hlen, mask, dbLen)) return 0;
    for (CFIndex i = 0; i < dbLen; i++) db[i] = p[i] ^ mask[i];
    db[0] &= (uint8_t)(0xff >> (8 * emLen - emBits));
    CFIndex j = 0;
    while (j < dbLen - hlen - 1 && db[j] == 0) j++;
    if (j != dbLen - hlen - 1 || db[j] != 0x01) return 0;
    const uint8_t *salt = db + dbLen - hlen;
    memset(m, 0, 8);
    memcpy(m + 8, hash, (size_t)hlen);
    memcpy(m + 8 + hlen, salt, (size_t)hlen);
    if (!pss_hash(hashAlg, m, 8 + 2 * hlen, h2, &hout) || hout != hlen) return 0;
    return memcmp(h2, h, (size_t)hlen) == 0;
}

static void limbs_zero(limb *a, int n) { for (int i = 0; i < n; i++) a[i] = 0; }
static int limbs_bitlen(const limb *a, int n) { return highest_bit(a, n) + ((n > 0 && a[n-1]) || highest_bit(a, n) >= 0 ? 1 : 0); }
static int limbs_is_zero(const limb *a, int n) { for (int i = 0; i < n; i++) if (a[i]) return 0; return 1; }
static int limbs_is_one(const limb *a, int n) { if (a[0] != 1) return 0; for (int i = 1; i < n; i++) if (a[i]) return 0; return 1; }
static int limbs_is_even(const limb *a) { return (a[0] & 1) == 0; }
static void limbs_shr1(limb *a, int n) {
    for (int i = 0; i < n; i++) {
        limb hi = (i + 1 < n) ? (a[i+1] & 1) << 31 : 0;
        a[i] = (a[i] >> 1) | hi;
    }
}
static void limbs_add_raw(limb *a, const limb *b, int n) {
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) { uint64_t cur = (uint64_t)a[i] + b[i] + carry; a[i] = (limb)cur; carry = cur >> 32; }
}
static void limbs_add_u32(limb *a, int n, uint32_t v) {
    uint64_t carry = v;
    for (int i = 0; i < n && carry; i++) { uint64_t cur = (uint64_t)a[i] + carry; a[i] = (limb)cur; carry = cur >> 32; }
}
static void limbs_mul_raw(const limb *a, int na, const limb *b, int nb, limb *out) {
    int no = na + nb;
    limbs_zero(out, no);
    for (int i = 0; i < na; i++) {
        uint64_t carry = 0;
        uint64_t ai = a[i];
        for (int j = 0; j < nb; j++) {
            uint64_t cur = (uint64_t)out[i+j] + ai * b[j] + carry;
            out[i+j] = (limb)cur; carry = cur >> 32;
        }
        int k = i + nb;
        while (carry && k < no) { uint64_t cur = (uint64_t)out[k] + carry; out[k] = (limb)cur; carry = cur >> 32; k++; }
    }
}
static uint32_t limbs_mod_small(const limb *a, int n, uint32_t p) {
    uint64_t rem = 0;
    for (int i = n - 1; i >= 0; i--) rem = ((rem << 32) | a[i]) % p;
    return (uint32_t)rem;
}
static uint32_t mont_nprime(const limb *mod) {
    uint32_t n0 = mod[0];
    uint32_t inv = 1;
    for (int i = 0; i < 5; i++) inv = inv * (2u - n0 * inv);
    return (uint32_t)(0u - inv);
}
static void mont_mul(const limb *a, const limb *b, const limb *mod, int n, uint32_t nprime, limb *out) {
    limb t[MAXLIMBS + 2];
    limbs_zero(t, n + 2);
    for (int i = 0; i < n; i++) {
        uint64_t carry = 0;
        uint64_t ai = a[i];
        for (int j = 0; j < n; j++) {
            uint64_t cur = (uint64_t)t[j] + ai * b[j] + carry;
            t[j] = (limb)cur; carry = cur >> 32;
        }
        uint64_t cur = (uint64_t)t[n] + carry; t[n] = (limb)cur; t[n+1] += (limb)(cur >> 32);
        uint64_t m = (uint32_t)(t[0] * nprime);
        carry = 0;
        for (int j = 0; j < n; j++) {
            uint64_t cur2 = (uint64_t)t[j] + m * mod[j] + carry;
            t[j] = (limb)cur2; carry = cur2 >> 32;
        }
        cur = (uint64_t)t[n] + carry; t[n] = (limb)cur; t[n+1] += (limb)(cur >> 32);
        for (int j = 0; j <= n; j++) t[j] = t[j+1];
        t[n+1] = 0;
    }
    limb outp[MAXLIMBS], modp[MAXLIMBS];
    for (int i = 0; i < n + 1; i++) { outp[i] = t[i]; modp[i] = i < n ? mod[i] : 0; }
    if (cmp_limbs(outp, modp, n + 1) >= 0) sub_limbs(outp, modp, n + 1);
    for (int i = 0; i < n; i++) out[i] = outp[i];
}
static void mont_r2(const limb *mod, int n, limb *out) {
    limb rem[MAXLIMBS], modp[MAXLIMBS];
    limbs_zero(rem, n + 1);
    limbs_zero(modp, n + 1);
    for (int i = 0; i < n; i++) modp[i] = mod[i];
    rem[0] = 1;
    for (int bit = 0; bit < 2 * n * 32; bit++) {
        uint32_t carry = 0;
        for (int i = 0; i < n + 1; i++) { uint32_t nc = rem[i] >> 31; rem[i] = (rem[i] << 1) | carry; carry = nc; }
        if (cmp_limbs(rem, modp, n + 1) >= 0) sub_limbs(rem, modp, n + 1);
    }
    for (int i = 0; i < n; i++) out[i] = rem[i];
}
static void mont_powmod(const limb *base, int nb, const limb *expo, int ne, const limb *mod, int n, const limb *r2, uint32_t nprime, limb *out) {
    limb result[MAXLIMBS], bmont[MAXLIMBS], tmp[MAXLIMBS], one[MAXLIMBS];
    limbs_zero(one, n); one[0] = 1;
    limbs_zero(result, n); result[0] = 1;
    mont_mul(result, r2, mod, n, nprime, result);
    limbs_zero(bmont, n);
    for (int i = 0; i < nb && i < n; i++) bmont[i] = base[i];
    mont_mul(bmont, r2, mod, n, nprime, bmont);
    int topbit = highest_bit(expo, ne) - 1;
    if (topbit < 0) topbit = 0;
    for (int bit = topbit; bit >= 0; bit--) {
        mont_mul(result, result, mod, n, nprime, tmp);
        for (int i = 0; i < n; i++) result[i] = tmp[i];
        if ((expo[bit / 32] >> (bit % 32)) & 1) {
            mont_mul(result, bmont, mod, n, nprime, tmp);
            for (int i = 0; i < n; i++) result[i] = tmp[i];
        }
    }
    mont_mul(result, one, mod, n, nprime, out);
}
static uint16_t g_sieve_primes[320];
static unsigned g_sieve_nprimes = 0;
static void init_sieve_primes(void) {
    if (g_sieve_nprimes) return;
    uint8_t comp[2050];
    memset(comp, 0, sizeof(comp));
    unsigned cnt = 0;
    for (unsigned p = 3; p < 2048 && cnt < 320; p += 2) {
        if (comp[p]) continue;
        g_sieve_primes[cnt++] = (uint16_t)p;
        for (unsigned m = p * p; m < 2048; m += 2 * p) comp[m] = 1;
    }
    g_sieve_nprimes = cnt;
}
static int is_prime_mr(const limb *cand, int n, const limb *r2, uint32_t nprime) {
    limb nm1[MAXLIMBS], d[MAXLIMBS], x[MAXLIMBS], acc[MAXLIMBS], tmp[MAXLIMBS];
    for (int i = 0; i < n; i++) { nm1[i] = cand[i]; d[i] = cand[i]; }
    nm1[0] -= 1; d[0] -= 1;
    int s = 0;
    while (s < n * 32 && limbs_is_even(d)) { limbs_shr1(d, n); s++; }
    static const uint32_t bases[] = {2, 3, 5, 7, 11, 13, 17, 19};
    for (unsigned bi = 0; bi < sizeof(bases) / sizeof(bases[0]); bi++) {
        limbs_zero(x, n); x[0] = bases[bi];
        mont_powmod(x, n, d, n, cand, n, r2, nprime, acc);
        if (limbs_is_one(acc, n) || cmp_limbs(acc, nm1, n) == 0) continue;
        int composite = 1;
        for (int r = 1; r < s; r++) {
            mont_mul(acc, acc, cand, n, nprime, tmp);
            for (int i = 0; i < n; i++) acc[i] = tmp[i];
            if (cmp_limbs(acc, nm1, n) == 0) { composite = 0; break; }
        }
        if (composite) return 0;
    }
    (void)tmp;
    return 1;
}
static void limbs_copy(limb *dst, const limb *src, int n) { for (int i = 0; i < n; i++) dst[i] = src[i]; }
static int gen_prime(int pbits, limb *out, int nlimbs) {
    int pbytes = (pbits + 7) / 8;
    uint8_t buf[512];
    if (pbytes > (int)sizeof buf) return 0;
    init_sieve_primes();
    enum { SIEVE_WIN = 512 };
    uint8_t marked[SIEVE_WIN];
    for (int round = 0; round < 64; round++) {
        if (SecRandomCopyBytes(NULL, (size_t)pbytes, buf) != 0) return 0;
        int excess = pbytes * 8 - pbits;
        if (excess > 0) buf[0] &= (uint8_t)(0xff >> excess);
        buf[0] |= (uint8_t)(0x80 >> excess);
        if (pbits >= 2) {
            int bit1pos = pbits - 2;
            buf[(pbits - 1 - bit1pos) / 8] |= (uint8_t)(1u << (7 - ((pbits - 1 - bit1pos) % 8)));
        }
        buf[pbytes - 1] |= 1;
        limb base[MAXLIMBS];
        int nn = bytes_to_limbs(buf, pbytes, base);
        if (nn <= 0) continue;
        memset(marked, 0, sizeof(marked));
        for (unsigned pi = 0; pi < g_sieve_nprimes; pi++) {
            uint32_t p = g_sieve_primes[pi];
            uint32_t rem = limbs_mod_small(base, nn, p);
            /* Mark all k in [0, SIEVE_WIN) where (rem + 2*k) % p == 0 */
            uint32_t k0 = (rem == 0) ? 0 : (((p - rem) & 1) ? ((p - rem + p) >> 1) : ((p - rem) >> 1));
            for (uint32_t k = k0; k < SIEVE_WIN; k += p) marked[k] = 1;
        }
        uint32_t rem_e = limbs_mod_small(base, nn, 65537u);
        for (uint32_t k = 0; k < SIEVE_WIN; k++) {
            if (marked[k]) continue;
            if (((rem_e + 2u * k) % 65537u) == 1u) continue; /* ensure gcd(p-1, 65537) == 1 */
            limbs_zero(out, nlimbs);
            limbs_copy(out, base, nn);
            limbs_add_u32(out, nn, 2u * k);
            if (highest_bit(out, nn) > pbits) break;
            limb r2[MAXLIMBS];
            mont_r2(out, nn, r2);
            uint32_t np = mont_nprime(out);
            if (is_prime_mr(out, nn, r2, np)) {
                return 1;
            }
        }
    }
    return 0;
}
static void bin_inverse(const limb *a_in, const limb *m_in, int n0, limb *out) {
    int n = n0 + 1;
    limb u[MAXLIMBS], v[MAXLIMBS], x1[MAXLIMBS], x2[MAXLIMBS], tmp[MAXLIMBS];
    limb mpad[MAXLIMBS];
    limbs_zero(mpad, n);
    for (int i = 0; i < n0; i++) mpad[i] = m_in[i];
    limbs_zero(u, n); limbs_zero(v, n); limbs_zero(x1, n); limbs_zero(x2, n); limbs_zero(tmp, n);
    limbs_copy(u, a_in, n0); limbs_copy(v, m_in, n0);
    limbs_zero(x1, n); x1[0] = 1;
    limbs_zero(x2, n);
    for (int guard = 0; guard < 200000; guard++) {
        if (limbs_is_one(u, n)) { limbs_copy(out, x1, n0); out[n0-1]=x1[n0-1]; return; }
        if (limbs_is_one(v, n)) { limbs_copy(out, x2, n0); return; }
        while (limbs_is_even(u) && !limbs_is_zero(u, n)) {
            limbs_shr1(u, n);
            if (limbs_is_even(x1)) limbs_shr1(x1, n);
            else { limbs_add_raw(x1, mpad, n); limbs_shr1(x1, n); }
        }
        while (limbs_is_even(v) && !limbs_is_zero(v, n)) {
            limbs_shr1(v, n);
            if (limbs_is_even(x2)) limbs_shr1(x2, n);
            else { limbs_add_raw(x2, mpad, n); limbs_shr1(x2, n); }
        }
        if (cmp_limbs(u, v, n) >= 0) {
            sub_limbs(u, v, n);
            if (cmp_limbs(x1, x2, n) >= 0) sub_limbs(x1, x2, n);
            else { limbs_copy(tmp, x1, n); limbs_add_raw(tmp, mpad, n); sub_limbs(tmp, x2, n); limbs_copy(x1, tmp, n); }
        } else {
            sub_limbs(v, u, n);
            if (cmp_limbs(x2, x1, n) >= 0) sub_limbs(x2, x1, n);
            else { limbs_copy(tmp, x2, n); limbs_add_raw(tmp, mpad, n); sub_limbs(tmp, x1, n); limbs_copy(x2, tmp, n); }
        }
        if (limbs_is_zero(u, n) || limbs_is_zero(v, n)) break;
    }
    limbs_zero(out, n);
}
static void inv_pow2(const limb *a, int tbits, limb *out, int nlimbs) {
    int nl = (tbits + 31) / 32;
    if (nl > nlimbs) nl = nlimbs;
    limb inv[MAXLIMBS], prod[MAXLIMBS], cur[MAXLIMBS];
    limbs_zero(inv, nl); inv[0] = 1;
    for (int it = 0; it < 6; it++) {
        limbs_mul_raw(inv, nl, a, nl, prod);
        uint64_t borrow = 0;
        for (int i = 0; i < nl; i++) { uint64_t cur64 = (uint64_t)prod[i] + borrow; cur[i] = (limb)(0ULL - cur64); borrow = (cur64 != 0) ? 1 : 0; }
        cur[0] += 2;
        limb tmp2[MAXLIMBS];
        limbs_mul_raw(inv, nl, cur, nl, tmp2);
        for (int i = 0; i < nl; i++) inv[i] = tmp2[i];
        if (tbits % 32) inv[nl - 1] &= (uint32_t)((1ULL << (tbits % 32)) - 1);
    }
    if (tbits % 32) inv[nl - 1] &= (uint32_t)((1ULL << (tbits % 32)) - 1);
    limbs_zero(out, nlimbs);
    for (int i = 0; i < nl; i++) out[i] = inv[i];
}
static int mod_inverse_phi(const limb *e_limbs, const limb *phi, int nphi, limb *dout) {
    int t = 0;
    for (int i = 0; i < nphi; i++) {
        uint32_t w = phi[i];
        if (!w) { t += 32; continue; }
        while ((w & 1) == 0) { t++; w >>= 1; }
        break;
    }
    if (t == 0) { bin_inverse(e_limbs, phi, nphi, dout); return 1; }
    limb u[MAXLIMBS];
    limbs_copy(u, phi, nphi);
    for (int i = 0; i < t; i++) limbs_shr1(u, nphi);
    limb x[MAXLIMBS], emodu[MAXLIMBS];
    for (int i = 0; i < nphi; i++) emodu[i] = e_limbs[i];
    bin_inverse(emodu, u, nphi, x);
    limb y[MAXLIMBS], uinv[MAXLIMBS];
    inv_pow2(e_limbs, t, y, nphi);
    inv_pow2(u, t, uinv, nphi);
    int nl = (t + 31) / 32;
    limb diff[MAXLIMBS], prod[MAXLIMBS], coeff[MAXLIMBS];
    limbs_zero(diff, nphi);
    {
        uint64_t br = 0;
        for (int i = 0; i < nl; i++) {
            uint64_t av = (uint64_t)y[i];
            uint64_t bv = (uint64_t)x[i] + br;
            diff[i] = (limb)(av - bv);
            br = (av < bv) ? 1 : 0;
        }
        if (t % 32) diff[nl - 1] &= (uint32_t)((1ULL << (t % 32)) - 1);
    }
    limbs_mul_raw(diff, nl, uinv, nl, prod);
    limbs_zero(coeff, nphi);
    for (int i = 0; i < nl; i++) coeff[i] = prod[i];
    if (t % 32) coeff[nl - 1] &= (uint32_t)((1ULL << (t % 32)) - 1);
    limb term[MAXLIMBS];
    limbs_mul_raw(u, nphi, coeff, nl, term);
    limbs_copy(dout, x, nphi);
    limbs_add_raw(dout, term, nphi);
    if (cmp_limbs(dout, phi, nphi) >= 0) sub_limbs(dout, phi, nphi);
    return 1;
}
int sec_rsa_gen_key(int bits, uint8_t *nOut, CFIndex *nLenOut, uint8_t *eOut, CFIndex *eLenOut, uint8_t *dOut, CFIndex *dLenOut, uint8_t *pOut, CFIndex *pLenOut, uint8_t *qOut, CFIndex *qLenOut, CFIndex bufMax) {
    if (bits < 512 || bits > 4096 || bufMax < bits / 8) return 0;
    int pbits = bits / 2;
    int plen = (pbits + 31) / 32;
    int nlimbs = plen * 2 + 1;
    limb p[MAXLIMBS], q[MAXLIMBS];
    if (!gen_prime(pbits, p, plen)) return 0;
    if (!gen_prime(pbits, q, plen)) return 0;
    if (cmp_limbs(p, q, plen) == 0) return 0;
    limb pm1[MAXLIMBS], qm1[MAXLIMBS], phi[MAXLIMBS], nprod[MAXLIMBS + 1];
    limbs_copy(pm1, p, plen); pm1[0] -= 1;
    limbs_copy(qm1, q, plen); qm1[0] -= 1;
    limbs_mul_raw(pm1, plen, qm1, plen, phi);
    int nphi = plen * 2;
    if (limbs_mod_small(phi, nphi, 65537) == 0) return 0;
    limb e65537[MAXLIMBS];
    limbs_zero(e65537, nphi); e65537[0] = 65537;
    limb d[MAXLIMBS];
    if (!mod_inverse_phi(e65537, phi, nphi, d)) return 0;
    limbs_mul_raw(p, plen, q, plen, nprod);
    int nbytes = bits / 8;
    uint8_t nbuf[512];
    limbs_to_bytes(nprod, nlimbs, nbuf, nbytes);
    if (nbuf[0] == 0) memset(nOut, 0, nbytes);
    memcpy(nOut, nbuf, nbytes);
    *nLenOut = nbytes;
    eOut[0] = 1; eOut[1] = 0; eOut[2] = 1;
    *eLenOut = 3;
    limbs_to_bytes(d, nphi, dOut, nbytes);
    *dLenOut = nbytes;
    int pbytes2 = (pbits + 7) / 8;
    limbs_to_bytes(p, plen, pOut, pbytes2);
    *pLenOut = pbytes2;
    limbs_to_bytes(q, plen, qOut, pbytes2);
    *qLenOut = pbytes2;
    (void)bufMax;
    return 1;
}

static void limbs_mod_bytes(const uint8_t *a, CFIndex alen, const uint8_t *modb, CFIndex mlen, uint8_t *out, CFIndex outlen) {
    limb am[MAXLIMBS], mm[MAXLIMBS], rem[MAXLIMBS + 1], modp[MAXLIMBS + 1];
    int na = bytes_to_limbs(a, alen, am);
    int nm = bytes_to_limbs(modb, mlen, mm);
    if (na <= 0 || nm <= 0) { memset(out, 0, outlen); return; }
    limbs_zero(rem, nm + 1);
    limbs_zero(modp, nm + 1);
    for (int i = 0; i < nm; i++) modp[i] = mm[i];
    int bits = highest_bit(am, na);
    for (int bit = bits - 1; bit >= 0; bit--) {
        uint32_t carry = 0;
        for (int i = 0; i < nm + 1; i++) { uint32_t nc = rem[i] >> 31; rem[i] = (rem[i] << 1) | carry; carry = nc; }
        if ((am[bit / 32] >> (bit % 32)) & 1) rem[0] |= 1;
        if (cmp_limbs(rem, modp, nm + 1) >= 0) sub_limbs(rem, modp, nm + 1);
    }
    limbs_to_bytes(rem, nm + 1, out, outlen);
}
void sec_rsa_crt(const uint8_t *p, CFIndex plen, const uint8_t *q, CFIndex qlen, const uint8_t *d, CFIndex dlen, uint8_t *dpOut, uint8_t *dqOut, uint8_t *qinvOut) {
    uint8_t pm1[512], qm1[512];
    memcpy(pm1, p, plen); pm1[plen - 1] -= 1;
    memcpy(qm1, q, qlen); qm1[qlen - 1] -= 1;
    limbs_mod_bytes(d, dlen, pm1, plen, dpOut, plen);
    limbs_mod_bytes(d, dlen, qm1, qlen, dqOut, qlen);
    limb ql[MAXLIMBS], pl[MAXLIMBS], qinv[MAXLIMBS];
    int np = bytes_to_limbs(p, plen, pl);
    int nq = bytes_to_limbs(q, qlen, ql);
    limbs_zero(ql, np);
    {
        uint8_t qb[512];
        memset(qb, 0, sizeof qb);
        memcpy(qb + (512 - qlen), q, qlen);
        limb tmp2[MAXLIMBS];
        bytes_to_limbs(qb + (512 - qlen), qlen, tmp2);
        for (int i = 0; i < np && i < nq + 2; i++) ql[i] = tmp2[i];
        for (int i = 0; i < np; i++) if (i >= nq) ql[i] = 0;
    }
    bin_inverse(ql, pl, np, qinv);
    limbs_to_bytes(qinv, np, qinvOut, plen);
}
