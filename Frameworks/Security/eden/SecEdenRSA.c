#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);

#define HASH_SHA1 1
#define HASH_SHA256 2
#define HASH_SHA384 3
#define HASH_SHA512 4

static const uint8_t DI_SHA1[] = {0x30,0x21,0x30,0x09,0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a,0x05,0x00,0x04,0x10};
static const uint8_t DI_SHA256[] = {0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
static const uint8_t DI_SHA384[] = {0x30,0x41,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00,0x04,0x30};
static const uint8_t DI_SHA512[] = {0x30,0x51,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03,0x05,0x00,0x04,0x40};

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

int sec_rsa_public_op(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, const uint8_t *in, CFIndex inlen, uint8_t *out, CFIndex outlen) {
    limb mod[MAXLIMBS], acc[MAXLIMBS], base[MAXLIMBS], tmp[2*MAXLIMBS];
    int nn = bytes_to_limbs(n, nlen, mod);
    if (nn <= 0) return 0;
    limb inb[MAXLIMBS];
    if (bytes_to_limbs(in, inlen, inb) <= 0) return 0;
    if (cmp_limbs(inb, mod, nn) >= 0) return 0;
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
