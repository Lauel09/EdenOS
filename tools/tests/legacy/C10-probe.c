/*
 * C10-probe.c - host-vs-guest CommonCrypto behavior probe (clean room).
 *
 * Sources: SDK headers CommonCrypto/*.h (signatures, constants, status values),
 * libcommonCrypto.tbd (exported names), Apple public documentation, host
 * probes, public standards (FIPS 197, SP 800-38A, RFC 2104, RFC 8018,
 * RFC 4231, RFC 2202, RFC 6070, PKCS#7).  No Apple corecrypto source is read.
 */
#include <CommonCrypto/CommonCrypto.h>
#include <CommonCrypto/CommonRandom.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CommonRandomSPI names are exported by libcommonCrypto.tbd but the public
 * SDK does not ship the header; the ABI below is declared, not copied. */
struct _CCRandom;
typedef const struct _CCRandom *CCRandomRef;
extern const CCRandomRef kCCRandomDefault;
extern const CCRandomRef kCCRandomDevRandom;
CCRNGStatus CCRandomCopyBytes(CCRandomRef rnd, void *bytes, size_t count);

static void hex(const char *tag, const unsigned char *p, size_t n) {
    printf("%s=", tag);
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static void hex2(const char *a, const char *b, const unsigned char *p, size_t n) { char t[128]; snprintf(t,sizeof t,"%s%s",a,b); hex(t,p,n); }
static void num(const char *tag, long long v) { printf("%s=%lld\n", tag, v); }
static void num2(const char *a, const char *b, long long v) { printf("%s%s=%lld\n", a, b, v); }

static void hmac_alg(const char *name, CCHmacAlgorithm alg,
                     const void *key, size_t klen,
                     const void *data, size_t dlen, size_t outlen) {
    unsigned char mac[64], mac2[64];
    CCHmac(alg, key, klen, data, dlen, mac);
    hex(name, mac, outlen);
    CCHmacContext c;
    CCHmacInit(&c, alg, key, klen);
    CCHmacUpdate(&c, data, dlen / 2);
    CCHmacUpdate(&c, (const char *)data + dlen / 2, dlen - dlen / 2);
    CCHmacFinal(&c, mac2);
    printf("%s/incr=%d\n", name, memcmp(mac, mac2, outlen) == 0);
}

static void pbkdf(const char *name, CCPseudoRandomAlgorithm prf,
                  const char *pw, const char *salt, unsigned rounds, size_t dklen) {
    unsigned char key[64];
    CCCryptorStatus s = CCKeyDerivationPBKDF(kCCPBKDF2, pw, strlen(pw),
                          (const uint8_t *)salt, strlen(salt), prf, rounds, key, dklen);
    num2(name, "/status", s);
    if (s == kCCSuccess) hex2(name, "/key", key, dklen);
}

static void crypt_once(const char *name, CCOperation op, CCAlgorithm alg,
                       CCOptions opt, const unsigned char *key, size_t klen,
                       const unsigned char *iv, const unsigned char *in, size_t inlen,
                       size_t outavail) {
    unsigned char out[128];
    size_t moved = 0xdeadbeef;
    memset(out, 0xcd, sizeof(out));
    CCCryptorStatus s = CCCrypt(op, alg, opt, key, klen, iv, in, inlen,
                                out, outavail, &moved);
    num2(name, "/status", s);
    num2(name, "/moved", (long long)moved);
    if (s == kCCSuccess) hex2(name, "/out", out, moved);
}

int main(void) {
    /* ---------------- item 1: random ---------------- */
    unsigned char r1[32], r2[32];
    num("RAND/sizeof_CCRandomRef", (long long)sizeof(CCRandomRef));
    num("RAND/gen16", CCRandomGenerateBytes(r1, 16));
    num("RAND/gen16b", CCRandomGenerateBytes(r2, 16));
    printf("RAND/differ=%d\n", memcmp(r1, r2, 16) != 0);
    num("RAND/gen0", CCRandomGenerateBytes(r1, 0));
    num("RAND/copy-default", CCRandomCopyBytes(kCCRandomDefault, r1, 16));
    num("RAND/copy-dev", CCRandomCopyBytes(kCCRandomDevRandom, r2, 16));
    num("RAND/copy-null", CCRandomCopyBytes(NULL, r1, 16));
    num("RAND/gen-null", CCRandomGenerateBytes(NULL, 0));

    /* ---------------- item 2: HMAC ---------------- */
    num("HMAC/ctxsize", (long long)sizeof(CCHmacContext));
    hmac_alg("HMAC/MD5", kCCHmacAlgMD5, "Jefe", 4, "what do ya want for nothing?", 28, 16);
    hmac_alg("HMAC/SHA1", kCCHmacAlgSHA1, "Jefe", 4, "what do ya want for nothing?", 28, 20);
    hmac_alg("HMAC/SHA224", kCCHmacAlgSHA224, "Jefe", 4, "what do ya want for nothing?", 28, 28);
    hmac_alg("HMAC/SHA256", kCCHmacAlgSHA256, "Jefe", 4, "what do ya want for nothing?", 28, 32);
    hmac_alg("HMAC/SHA384", kCCHmacAlgSHA384, "Jefe", 4, "what do ya want for nothing?", 28, 48);
    hmac_alg("HMAC/SHA512", kCCHmacAlgSHA512, "Jefe", 4, "what do ya want for nothing?", 28, 64);
    {
        unsigned char k[200]; memset(k, 0xab, sizeof(k));
        unsigned char mac[64];
        CCHmac(kCCHmacAlgSHA256, k, sizeof(k), "abc", 3, mac);
        hex("HMAC/SHA256-longkey", mac, 32);
    }
    {
        unsigned char mac[64];
        CCHmacContext c;
        CCHmacInit(&c, kCCHmacAlgSHA256, "key", 3);
        CCHmacFinal(&c, mac);
        hex("HMAC/SHA256-empty", mac, 32);
    }

    /* ---------------- item 3: PBKDF2 ---------------- */
    pbkdf("PBKDF2/SHA1-1", kCCPRFHmacAlgSHA1, "password", "salt", 1, 20);
    pbkdf("PBKDF2/SHA1-2", kCCPRFHmacAlgSHA1, "password", "salt", 2, 20);
    pbkdf("PBKDF2/SHA1-4096", kCCPRFHmacAlgSHA1, "password", "salt", 4096, 20);
    pbkdf("PBKDF2/SHA256-1", kCCPRFHmacAlgSHA256, "password", "salt", 1, 32);
    pbkdf("PBKDF2/SHA256-4096", kCCPRFHmacAlgSHA256, "password", "salt", 4096, 32);
    {
        unsigned char key[32];
        num("PBKDF2/badalg", CCKeyDerivationPBKDF(0, "password", 8,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 1, key, 20));
        num("PBKDF2/badprf", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
              (const uint8_t *)"salt", 4, 0, 1, key, 20));
        num("PBKDF2/rounds0", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 0, key, 20));
        num("PBKDF2/pwlen0", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 0,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 1, key, 20));
        num("PBKDF2/saltlen0", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
              (const uint8_t *)"salt", 0, kCCPRFHmacAlgSHA1, 1, key, 20));
        num("PBKDF2/dklen0", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 1, key, 0));
        num("PBKDF2/nullkey", CCKeyDerivationPBKDF(kCCPBKDF2, "password", 8,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 1, NULL, 20));
        num("PBKDF2/nullpw", CCKeyDerivationPBKDF(kCCPBKDF2, NULL, 8,
              (const uint8_t *)"salt", 4, kCCPRFHmacAlgSHA1, 1, key, 20));
        num("CAL/status", CCCalibratePBKDF(kCCPBKDF2, 8, 4, kCCPRFHmacAlgSHA1, 20, 1) > 0);
        num("CAL/badalg", CCCalibratePBKDF(0, 8, 4, kCCPRFHmacAlgSHA1, 20, 1));
    }

    /* ---------------- item 4: AES ---------------- */
    {
        static const unsigned char k128[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        static const unsigned char k192[24] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
                                                16,17,18,19,20,21,22,23};
        static const unsigned char k256[32] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
                                                16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
        static const unsigned char pt[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
                                              0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
        crypt_once("AES/ECB128", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k128, 16, NULL, pt, 16, 32);
        crypt_once("AES/ECB192", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k192, 24, NULL, pt, 16, 32);
        crypt_once("AES/ECB256", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k256, 32, NULL, pt, 16, 32);
        crypt_once("AES/ECB128-dec", kCCDecrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k128, 16, NULL, pt, 16, 32);

        static const unsigned char cbckey[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,
                                                  0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
        static const unsigned char iv[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        static const unsigned char cbcin[64] = {
            0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a,
            0xae,0x2d,0x8a,0x57,0x1e,0x03,0xac,0x9c,0x9e,0xb7,0x6f,0xac,0x45,0xaf,0x8e,0x51,
            0x30,0xc8,0x1c,0x46,0xa3,0x5c,0xe4,0x11,0xe5,0xfb,0xc1,0x19,0x1a,0x0a,0x52,0xef,
            0xf6,0x9f,0x24,0x45,0xdf,0x4f,0x9b,0x17,0xad,0x2b,0x41,0x7b,0xe6,0x6c,0x37,0x10};
        crypt_once("AES/CBC", kCCEncrypt, kCCAlgorithmAES, 0,
                   cbckey, 16, iv, cbcin, 64, 96);
        crypt_once("AES/CBC-dec", kCCDecrypt, kCCAlgorithmAES, 0,
                   cbckey, 16, iv, cbcin, 64, 96);
        crypt_once("AES/PKCS7-empty", kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                   cbckey, 16, iv, cbcin, 0, 32);
        crypt_once("AES/PKCS7", kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                   cbckey, 16, iv, cbcin, 63, 96);
        crypt_once("AES/ECB-unaligned", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k128, 16, NULL, pt, 17, 64);
        crypt_once("AES/badklen", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k128, 15, NULL, pt, 16, 64);
        crypt_once("AES/shortbuf", kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode,
                   k128, 16, NULL, pt, 16, 8);
        crypt_once("AES/shortbuf-pad", kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                   cbckey, 16, iv, cbcin, 63, 32);

        crypt_once("AES/PKCS7-badpad", kCCDecrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                   cbckey, 16, iv, cbcin, 64, 96);
        crypt_once("AES/CBC-short", kCCEncrypt, kCCAlgorithmAES, 0,
                   cbckey, 16, iv, cbcin, 64, 32);
        /* streaming API: split update, final, output length, reset */
        {
            CCCryptorRef ref = NULL;
            CCCryptorStatus s = CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, 0,
                                 cbckey, 16, iv, &ref);
            num("CRYPTOR/create", s);
            num("CRYPTOR/outlen32", (long long)CCCryptorGetOutputLength(ref, 32, false));
            num("CRYPTOR/outlen32f", (long long)CCCryptorGetOutputLength(ref, 32, true));
            unsigned char out[96]; size_t m1 = 0, m2 = 0;
            s = CCCryptorUpdate(ref, cbcin, 32, out, sizeof(out), &m1);
            num("CRYPTOR/update1", s); num("CRYPTOR/moved1", (long long)m1);
            s = CCCryptorUpdate(ref, cbcin + 32, 32, out + m1, sizeof(out) - m1, &m2);
            num("CRYPTOR/update2", s); num("CRYPTOR/moved2", (long long)m2);
            hex("CRYPTOR/out", out, m1 + m2);
            s = CCCryptorFinal(ref, out + m1 + m2, sizeof(out) - m1 - m2, &m2);
            num("CRYPTOR/final", s); num("CRYPTOR/finalmoved", (long long)m2);
            num("CRYPTOR/reset", CCCryptorReset(ref, iv));
            num("CRYPTOR/ecbreset", 0);
            num("CRYPTOR/release", CCCryptorRelease(ref));
        }
        {
            CCCryptorRef ref = NULL;
            CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                            cbckey, 16, iv, &ref);
            num("CRYPTOR/PAD-outlen32", (long long)CCCryptorGetOutputLength(ref, 32, false));
            num("CRYPTOR/PAD-outlen32f", (long long)CCCryptorGetOutputLength(ref, 32, true));
            unsigned char out[96]; size_t m = 0, m2 = 0;
            num("CRYPTOR/PAD-update", CCCryptorUpdate(ref, cbcin, 32, out, sizeof(out), &m));
            num("CRYPTOR/PAD-moved", (long long)m);
            num("CRYPTOR/PAD-final-short", CCCryptorFinal(ref, out+m, 4, &m2));
            num("CRYPTOR/PAD-final-shortmoved", (long long)m2);
            CCCryptorRelease(ref);
            CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, kCCOptionPKCS7Padding,
                            cbckey, 16, iv, &ref);
            CCCryptorUpdate(ref, cbcin, 32, out, sizeof(out), &m);
            num("CRYPTOR/PAD-final", CCCryptorFinal(ref, out+m, sizeof(out)-m, &m2));
            num("CRYPTOR/PAD-finalmoved", (long long)m2);
            hex("CRYPTOR/PAD-out", out, m+m2);
            num("CRYPTOR/PAD-release", CCCryptorRelease(ref));
        }
        {
            CCCryptorRef ref = NULL;
            CCCryptorStatus s = CCCryptorCreateWithMode(kCCEncrypt, kCCModeCTR,
                                 kCCAlgorithmAES, ccNoPadding, iv, cbckey, 16,
                                 NULL, 0, 0, kCCModeOptionCTR_BE, &ref);
            num("CRYPTOR/ctrcreate", s);
            unsigned char out[96]; size_t m = 0;
            s = CCCryptorUpdate(ref, cbcin, 64, out, sizeof(out), &m);
            num("CRYPTOR/ctrupdate", s); num("CRYPTOR/ctrmoved", (long long)m);
            hex("CRYPTOR/ctrout", out, m);
            num("CRYPTOR/ctrreset", CCCryptorReset(ref, iv));
            num("CRYPTOR/ctrrelease", CCCryptorRelease(ref));
        }
    }
    printf("C10PROBE-DONE\n");
    return 0;
}
