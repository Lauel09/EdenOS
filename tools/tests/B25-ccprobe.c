/* SPDX-License-Identifier: MPL-2.0
 * B25-ccprobe.c - host-vs-eden CommonCrypto differential probe.
 *
 * One source, two builds: on the host it links Apple's libcommonCrypto; the
 * "eden" build compiles the Eden CommonCrypto sources into the same binary
 * so their symbols shadow the system ones.  Every line is deterministic and
 * the two outputs must match byte for byte.  Covers digests (one-shot and
 * chunked streaming), HMAC, PBKDF2, symmetric ciphers (AES/DES/3DES/CAST/
 * Blowfish/RC4, ECB/CBC/CFB/CFB8/CTR/OFB, padding on and off), output-length
 * queries, reset, and invalid-argument status codes.
 *
 * SDK: MacOSX.sdk/usr/include/CommonCrypto/{CommonDigest,CommonHMAC,
 *      CommonCryptor,CommonKeyDerivation,CommonRandom}.h
 */
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonRandom.h>
#include <stdio.h>
#include <string.h>

#define MAXN 4096
static unsigned char g_data[MAXN];
static char g_tag[128];

static void init_data(void) {
    int i;
    for (i = 0; i < MAXN; i++) g_data[i] = (unsigned char)(i * 131 + 17);
}

static void hexline(const char *tag, const unsigned char *p, size_t n) {
    size_t i;
    printf("%s=", tag);
    for (i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}

static void hexout(const char *tag, int st, const unsigned char *p, size_t n) {
    printf("%s.st=%d\n", tag, st);
    hexline(tag, p, n);
}

/* ---------------- digests ---------------- */

#define DIGEST_ONE(name, fn, dlen, n) do { \
    unsigned char d[CC_SHA512_DIGEST_LENGTH]; \
    fn(g_data, (CC_LONG)(n), d); \
    snprintf(g_tag, sizeof g_tag, name ".oneshot.%u", (unsigned)(n)); \
    hexline(g_tag, d, dlen); \
} while (0)

#define DIGEST_STREAM(name, init, update, final, ctx, dlen, n) do { \
    ctx c; unsigned char d[CC_SHA512_DIGEST_LENGTH]; \
    static const size_t chunks[] = {1, 3, 64, 65, 7, 129, 0, 100}; \
    size_t off = 0; int ci = 0; \
    init(&c); \
    while (off < (n)) { \
        size_t ch = chunks[ci++ % 8]; \
        if (ch > (n) - off) ch = (n) - off; \
        update(&c, g_data + off, (CC_LONG)ch); off += ch; \
    } \
    update(&c, g_data, 0); \
    final(d, &c); \
    snprintf(g_tag, sizeof g_tag, name ".stream.%u", (unsigned)(n)); \
    hexline(g_tag, d, dlen); \
} while (0)

static void digests(size_t n) {
    DIGEST_ONE("md5", CC_MD5, CC_MD5_DIGEST_LENGTH, n);
    DIGEST_ONE("sha1", CC_SHA1, CC_SHA1_DIGEST_LENGTH, n);
    DIGEST_ONE("sha224", CC_SHA224, CC_SHA224_DIGEST_LENGTH, n);
    DIGEST_ONE("sha256", CC_SHA256, CC_SHA256_DIGEST_LENGTH, n);
    DIGEST_ONE("sha384", CC_SHA384, CC_SHA384_DIGEST_LENGTH, n);
    DIGEST_ONE("sha512", CC_SHA512, CC_SHA512_DIGEST_LENGTH, n);
    DIGEST_STREAM("md5", CC_MD5_Init, CC_MD5_Update, CC_MD5_Final, CC_MD5_CTX, CC_MD5_DIGEST_LENGTH, n);
    DIGEST_STREAM("sha1", CC_SHA1_Init, CC_SHA1_Update, CC_SHA1_Final, CC_SHA1_CTX, CC_SHA1_DIGEST_LENGTH, n);
    DIGEST_STREAM("sha224", CC_SHA224_Init, CC_SHA224_Update, CC_SHA224_Final, CC_SHA256_CTX, CC_SHA224_DIGEST_LENGTH, n);
    DIGEST_STREAM("sha256", CC_SHA256_Init, CC_SHA256_Update, CC_SHA256_Final, CC_SHA256_CTX, CC_SHA256_DIGEST_LENGTH, n);
    DIGEST_STREAM("sha384", CC_SHA384_Init, CC_SHA384_Update, CC_SHA384_Final, CC_SHA512_CTX, CC_SHA384_DIGEST_LENGTH, n);
    DIGEST_STREAM("sha512", CC_SHA512_Init, CC_SHA512_Update, CC_SHA512_Final, CC_SHA512_CTX, CC_SHA512_DIGEST_LENGTH, n);
}

/* ---------------- HMAC ---------------- */

static int hmac_dlen(CCHmacAlgorithm a) {
    switch (a) {
    case kCCHmacAlgSHA1: return CC_SHA1_DIGEST_LENGTH;
    case kCCHmacAlgMD5: return CC_MD5_DIGEST_LENGTH;
    case kCCHmacAlgSHA256: return CC_SHA256_DIGEST_LENGTH;
    case kCCHmacAlgSHA384: return CC_SHA384_DIGEST_LENGTH;
    case kCCHmacAlgSHA512: return CC_SHA512_DIGEST_LENGTH;
    case kCCHmacAlgSHA224: return CC_SHA224_DIGEST_LENGTH;
    default: return 0;
    }
}

static const char *hmac_name(CCHmacAlgorithm a) {
    switch (a) {
    case kCCHmacAlgSHA1: return "sha1";
    case kCCHmacAlgMD5: return "md5";
    case kCCHmacAlgSHA256: return "sha256";
    case kCCHmacAlgSHA384: return "sha384";
    case kCCHmacAlgSHA512: return "sha512";
    case kCCHmacAlgSHA224: return "sha224";
    default: return "bad";
    }
}

static void hmacs(size_t klen, size_t dlen) {
    static const CCHmacAlgorithm algs[] = { kCCHmacAlgSHA1, kCCHmacAlgMD5,
        kCCHmacAlgSHA256, kCCHmacAlgSHA384, kCCHmacAlgSHA512, kCCHmacAlgSHA224 };
    size_t i;
    for (i = 0; i < sizeof algs / sizeof algs[0]; i++) {
        unsigned char out[CC_SHA512_DIGEST_LENGTH];
        CCHmacContext ctx;
        static const size_t chunks[] = {5, 64, 1, 100};
        size_t off = 0; int ci = 0;
        CCHmac(algs[i], g_data, klen, g_data + 200, dlen, out);
        snprintf(g_tag, sizeof g_tag, "hmac.%s.k%u.d%u", hmac_name(algs[i]),
                 (unsigned)klen, (unsigned)dlen);
        hexline(g_tag, out, hmac_dlen(algs[i]));
        CCHmacInit(&ctx, algs[i], g_data, klen);
        while (off < dlen) {
            size_t ch = chunks[ci++ % 4];
            if (ch > dlen - off) ch = dlen - off;
            CCHmacUpdate(&ctx, g_data + 200 + off, ch);
            off += ch;
        }
        CCHmacFinal(&ctx, out);
        snprintf(g_tag, sizeof g_tag, "hmac.%s.stream.k%u.d%u", hmac_name(algs[i]),
                 (unsigned)klen, (unsigned)dlen);
        hexline(g_tag, out, hmac_dlen(algs[i]));
    }
}

/* ---------------- PBKDF2 ---------------- */

static void pbkdf2s(void) {
    static const CCPseudoRandomAlgorithm prfs[] = { kCCPRFHmacAlgSHA1,
        kCCPRFHmacAlgSHA224, kCCPRFHmacAlgSHA256, kCCPRFHmacAlgSHA384,
        kCCPRFHmacAlgSHA512 };
    static const size_t dklens[] = { 1, 16, 20, 32, 64 };
    static const unsigned rounds[] = { 1, 2, 1000 };
    size_t pi, di, ri;
    for (pi = 0; pi < 5; pi++)
        for (di = 0; di < 5; di++)
            for (ri = 0; ri < 3; ri++) {
                unsigned char dk[64];
                int st = CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
                        g_data, 16, prfs[pi], rounds[ri], dk, dklens[di]);
                snprintf(g_tag, sizeof g_tag, "pbkdf2.prf%u.dk%u.r%u",
                         (unsigned)prfs[pi], (unsigned)dklens[di], rounds[ri]);
                hexout(g_tag, st, dk, dklens[di]);
            }
    {
        unsigned char dk[32];
        int st;
        st = CCKeyDerivationPBKDF(99, "p", 1, g_data, 16, kCCPRFHmacAlgSHA1, 1, dk, 32);
        printf("pbkdf2.badalg=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, g_data, 16, 99, 1, dk, 32);
        printf("pbkdf2.badprf=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, g_data, 16, kCCPRFHmacAlgSHA1, 0, dk, 32);
        printf("pbkdf2.r0=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, g_data, 16, kCCPRFHmacAlgSHA1, 1, dk, 0);
        printf("pbkdf2.dk0=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, NULL, 1, g_data, 16, kCCPRFHmacAlgSHA1, 1, dk, 32);
        printf("pbkdf2.pwNULL=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, NULL, 16, kCCPRFHmacAlgSHA1, 1, dk, 32);
        printf("pbkdf2.saltNULL=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, g_data, 16, kCCPRFHmacAlgSHA1, 1, NULL, 32);
        printf("pbkdf2.dkNULL=%d\n", st);
        st = CCKeyDerivationPBKDF(kCCPBKDF2, "p", 1, NULL, 0, kCCPRFHmacAlgSHA1, 1, dk, 16);
        printf("pbkdf2.salt0=%d\n", st);
        hexline("pbkdf2.salt0.out", dk, 16);
    }
}

/* ---------------- symmetric ciphers ---------------- */

static size_t out_cap(void) { return 8192; }

static void cryptor_case(const char *tag, CCOperation op, CCAlgorithm alg,
                         CCMode mode, CCOptions opts, const void *key, size_t klen,
                         const void *iv, size_t n, CCPadding pad) {
    CCCryptorRef ref = NULL;
    unsigned char out[8192];
    unsigned char in[MAXN];
    size_t total = 0, moved = 0, off = 0, gl;
    int ci = 0, st;
    static const size_t chunks[] = {3, 16, 1, 33, 7, 64};
    memcpy(in, g_data, n);
    st = CCCryptorCreateWithMode(op, mode, alg, pad, iv, key, klen, NULL, 0, 0, opts, &ref);
    printf("%s.create=%d\n", tag, st);
    if (st != kCCSuccess) return;
    gl = CCCryptorGetOutputLength(ref, n, true);
    printf("%s.getout=%u\n", tag, (unsigned)gl);
    printf("%s.getout_false=%u\n", tag, (unsigned)CCCryptorGetOutputLength(ref, n, false));
    while (off < n) {
        size_t ch = chunks[ci++ % 6];
        if (ch > n - off) ch = n - off;
        st = CCCryptorUpdate(ref, in + off, ch, out + total, out_cap() - total, &moved);
        printf("%s.up%u=%d,%u\n", tag, (unsigned)ch, st, (unsigned)moved);
        total += moved; off += ch;
        if (st != kCCSuccess) break;
    }
    if (st == kCCSuccess) {
        st = CCCryptorFinal(ref, out + total, out_cap() - total, &moved);
        printf("%s.final=%d,%u\n", tag, st, (unsigned)moved);
        total += moved;
    }
    printf("%s.total=%u\n", tag, (unsigned)total);
    hexline(tag, out, total);
    CCCryptorRelease(ref);
}

static void cipher_pair(const char *tag, CCAlgorithm alg, CCMode mode,
                        CCOptions opts, const void *key, size_t klen,
                        const void *iv, size_t n, int pad) {
    CCCryptorRef ref = NULL;
    unsigned char enc[8192], dec[8192];
    size_t en = 0, dn = 0, moved = 0;
    int st;
    char t2[160];
    st = CCCryptorCreateWithMode(kCCEncrypt, mode, alg,
            pad ? ccPKCS7Padding : ccNoPadding, iv, key, klen, NULL, 0, 0, opts, &ref);
    printf("%s.enc.create=%d\n", tag, st);
    if (st != kCCSuccess) return;
    st = CCCryptorUpdate(ref, g_data, n, enc, sizeof enc, &moved);
    en = moved;
    printf("%s.enc.up=%d,%u\n", tag, st, (unsigned)moved);
    if (st == kCCSuccess) {
        st = CCCryptorFinal(ref, enc + en, sizeof enc - en, &moved);
        printf("%s.enc.final=%d,%u\n", tag, st, (unsigned)moved);
        en += moved;
    }
    CCCryptorRelease(ref);
    hexline(tag, enc, en);
    ref = NULL;
    snprintf(t2, sizeof t2, "%s.dec", tag);
    st = CCCryptorCreateWithMode(kCCDecrypt, mode, alg,
            pad ? ccPKCS7Padding : ccNoPadding, iv, key, klen, NULL, 0, 0, opts, &ref);
    printf("%s.create=%d\n", t2, st);
    if (st != kCCSuccess) return;
    st = CCCryptorUpdate(ref, enc, en, dec, sizeof dec, &moved);
    dn = moved;
    printf("%s.up=%d,%u\n", t2, st, (unsigned)moved);
    if (st == kCCSuccess) {
        st = CCCryptorFinal(ref, dec + dn, sizeof dec - dn, &moved);
        printf("%s.final=%d,%u\n", t2, st, (unsigned)moved);
        dn += moved;
    } else {
        printf("%s.final=skip\n", t2);
    }
    CCCryptorRelease(ref);
    hexline(t2, dec, dn);
    if (dn == n && memcmp(dec, g_data, n) == 0) printf("%s.roundtrip=1\n", tag);
    else printf("%s.roundtrip=0\n", tag);
}

static void oneshot(const char *tag, CCOperation op, CCAlgorithm alg,
                    CCOptions options, const void *key, size_t klen,
                    const void *iv, size_t n) {
    unsigned char out[8192];
    size_t moved = 0;
    int st = CCCrypt(op, alg, options, key, klen, iv, g_data, n, out, sizeof out, &moved);
    printf("%s.st=%d moved=%u\n", tag, st, (unsigned)moved);
    if (st == kCCSuccess) hexline(tag, out, moved);
}

static void ciphers(void) {
    unsigned char key[32], iv[16];
    int i;
    for (i = 0; i < 32; i++) key[i] = (unsigned char)(0xA0 + i);
    for (i = 0; i < 16; i++) iv[i] = (unsigned char)(0x10 + i);

    cryptor_case("aes128.cbc.nopad.n0", kCCEncrypt, kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 0, ccNoPadding);
    cryptor_case("aes128.cbc.nopad.n16", kCCEncrypt, kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 16, ccNoPadding);
    cryptor_case("aes128.cbc.nopad.n17", kCCEncrypt, kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 17, ccNoPadding);
    cryptor_case("aes128.cbc.pad.n17", kCCEncrypt, kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 17, ccPKCS7Padding);
    cryptor_case("aes256.cbc.pad.n33", kCCEncrypt, kCCAlgorithmAES, kCCModeCBC, 0, key, 32, iv, 33, ccPKCS7Padding);
    cryptor_case("aes128.ecb.pad.n16", kCCEncrypt, kCCAlgorithmAES, kCCModeECB, 0, key, 16, NULL, 16, ccPKCS7Padding);
    cryptor_case("aes128.cfb.n35", kCCEncrypt, kCCAlgorithmAES, kCCModeCFB, 0, key, 16, iv, 35, ccNoPadding);
    cryptor_case("aes128.cfb8.n35", kCCEncrypt, kCCAlgorithmAES, kCCModeCFB8, 0, key, 16, iv, 35, ccNoPadding);
    cryptor_case("aes128.ctr.n35", kCCEncrypt, kCCAlgorithmAES, kCCModeCTR, 0, key, 16, iv, 35, ccNoPadding);
    cryptor_case("aes128.ctrbe.n35", kCCEncrypt, kCCAlgorithmAES, kCCModeCTR, kCCModeOptionCTR_BE, key, 16, iv, 35, ccNoPadding);
    cryptor_case("aes128.ofb.n35", kCCEncrypt, kCCAlgorithmAES, kCCModeOFB, 0, key, 16, iv, 35, ccNoPadding);

    cipher_pair("pair.aes128.cbc.pad32", kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 32, 1);
    cipher_pair("pair.aes128.cbc.nopad32", kCCAlgorithmAES, kCCModeCBC, 0, key, 16, iv, 32, 0);
    cipher_pair("pair.aes256.ecb.pad17", kCCAlgorithmAES, kCCModeECB, 0, key, 32, NULL, 17, 1);
    cipher_pair("pair.aes128.ctr35", kCCAlgorithmAES, kCCModeCTR, 0, key, 16, iv, 35, 0);
    cipher_pair("pair.des.cbc.pad17", kCCAlgorithmDES, kCCModeCBC, 0, key, 8, iv, 17, 1);
    cipher_pair("pair.3des.cbc.pad17", kCCAlgorithm3DES, kCCModeCBC, 0, key, 24, iv, 17, 1);
    cipher_pair("pair.cast.cbc.pad17", kCCAlgorithmCAST, kCCModeCBC, 0, key, 16, iv, 17, 1);
    cipher_pair("pair.bf.cbc.pad17", kCCAlgorithmBlowfish, kCCModeCBC, 0, key, 16, iv, 17, 1);
    cipher_pair("pair.rc4.n35", kCCAlgorithmRC4, kCCModeRC4, 0, key, 16, NULL, 35, 0);

    oneshot("one.aes.cbc.pad.n20", kCCEncrypt, kCCAlgorithmAES, 0, key, 16, iv, 20);
    oneshot("one.aes.ecb.pad.n20", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode | kCCOptionPKCS7Padding, key, 16, NULL, 20);
    oneshot("one.aes.ecb.nopad.n16", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode, key, 16, NULL, 16);
    oneshot("one.des.cbc.n16", kCCEncrypt, kCCAlgorithmDES, 0, key, 8, iv, 16);

    /* invalid arguments: status codes only */
    {
        unsigned char out[64];
        size_t moved = 0;
        int st;
        st = CCCrypt(kCCEncrypt, kCCAlgorithmAES, 0, key, 15, iv, g_data, 16, out, sizeof out, &moved);
        printf("bad.keysize=%d\n", st);
        st = CCCrypt(kCCEncrypt, kCCAlgorithmAES, 0, key, 16, NULL, g_data, 16, out, sizeof out, &moved);
        printf("bad.ivnull=%d moved=%u\n", st, (unsigned)moved);
        /* CCCrypt with an unknown algorithm segfaults the macOS host, so it
         * is excluded; Eden returns kCCParamError.  Docs/compat/B25.md. */
        st = CCCrypt(kCCEncrypt, kCCAlgorithmAES, 0, key, 16, iv, g_data, 16, out, 8, &moved);
        printf("bad.bufsmall=%d\n", st);
        st = CCCrypt(kCCEncrypt, kCCAlgorithmAES, 0, NULL, 16, iv, g_data, 16, out, sizeof out, &moved);
        printf("bad.keynull=%d\n", st);
        /* CCCrypt with an unknown operation (9) segfaults the macOS host,
         * so it is excluded; Eden returns kCCParamError.  Docs/compat/B25.md. */
    }
    {
        CCCryptorRef r = NULL;
        int st = CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, 0, key, 16, iv, &r);
        unsigned char out[64];
        size_t moved = 0;
        printf("seq.create=%d\n", st);
        if (st == kCCSuccess) {
            st = CCCryptorUpdate(r, g_data, 16, out, sizeof out, &moved);
            printf("seq.up=%d,%u\n", st, (unsigned)moved);
            st = CCCryptorFinal(r, out, sizeof out, &moved);
            printf("seq.final=%d,%u\n", st, (unsigned)moved);
            st = CCCryptorFinal(r, out, sizeof out, &moved);
            printf("seq.final2=%d,%u\n", st, (unsigned)moved);
            st = CCCryptorUpdate(r, g_data, 16, out, sizeof out, &moved);
            printf("seq.up_after_final=%d,%u\n", st, (unsigned)moved);
            st = CCCryptorReset(r, iv);
            printf("seq.reset_after_final=%d\n", st);
            st = CCCryptorUpdate(r, g_data, 16, out, sizeof out, &moved);
            printf("seq.up_after_reset=%d,%u\n", st, (unsigned)moved);
            printf("seq.getout0=%u\n", (unsigned)CCCryptorGetOutputLength(r, 0, true));
            printf("seq.release=%d\n", CCCryptorRelease(r));
        }
        printf("seq.create_badkey=%d\n", CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, 0, key, 7, iv, &r));
        printf("seq.create_badopt=%d\n", CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, 8, key, 16, iv, &r));
        /* CCCryptorCreate with an unknown operation and CCCryptorCreateWithMode
         * with an unknown algorithm or mode segfault the macOS host, so they
         * are excluded; Eden returns kCCParamError/kCCUnimplemented.
         * Docs/compat/B25.md. */
    }
}

/* ---------------- random ---------------- */

static void randoms(void) {
    unsigned char b1[32], b2[32];
    int st1 = CCRandomGenerateBytes(b1, sizeof b1);
    int st2 = CCRandomGenerateBytes(b2, sizeof b2);
    int nz1 = 0, diff = 0, i;
    for (i = 0; i < 32; i++) { nz1 |= b1[i] != 0; diff |= b1[i] != b2[i]; }
    printf("rand.gen=%d nonzero=%d\n", st1, nz1 != 0);
    printf("rand.differs=%d\n", diff != 0);
    printf("rand.gen0=%d\n", CCRandomGenerateBytes(NULL, 0));
}

int main(void) {
    static const size_t lens[] = { 0, 1, 3, 55, 56, 63, 64, 65, 127, 128, 129, 1000, 4096 };
    size_t i;
    init_data();
    for (i = 0; i < sizeof lens / sizeof lens[0]; i++) digests(lens[i]);
    hmacs(0, 0);
    hmacs(1, 1);
    hmacs(16, 64);
    hmacs(20, 65);
    hmacs(32, 1000);
    hmacs(64, 100);
    hmacs(100, 3);
    pbkdf2s();
    ciphers();
    randoms();
    return 0;
}
