/*
 * D3-probe.c - host-vs-guest CommonCryptor mode/algorithm probe.
 *
 * Prints deterministic labelled lines only.  The same source is compiled
 * against the host SDK (Apple CommonCrypto) and the ravyn SDK (the clean-room
 * libcommonCrypto); the D3 gate checks the outputs are byte-identical.
 *
 * Vectors: NIST SP 800-38A (CFB128, CFB8, OFB, CTR), NIST SP 800-38E /
 * IEEE 1619 (XTS), FIPS 81 (DES/3DES), RFC 6229 (RC4), RFC 2144 (CAST),
 * and public Blowfish vectors.  SDK: CommonCryptor.h enums/prototypes.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonCryptoError.h>

/* Apple OSS public SPI header CommonCryptorSPI.h (declarations only); not in
 * the host SDK headers, but the symbols are in libcommonCrypto.tbd. */
extern CCCryptorStatus CCCryptorGCMOneshotEncrypt(CCAlgorithm, const void *, size_t,
    const void *, size_t, const void *, size_t, const void *, size_t,
    void *, void *, size_t);
extern CCCryptorStatus CCCryptorGCMOneshotDecrypt(CCAlgorithm, const void *, size_t,
    const void *, size_t, const void *, size_t, const void *, size_t,
    void *, const void *, size_t);

static void
outhex(const unsigned char *p, size_t n)
{
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
}

static void
mode(const char *label, CCOperation op, CCMode mode, CCAlgorithm alg,
     CCPadding pad, const unsigned char *iv, const unsigned char *key,
     size_t klen, const unsigned char *tweak, size_t tlen, int rounds,
     CCModeOptions opts, const unsigned char *in, size_t inlen, size_t cap)
{
    CCCryptorRef r = NULL;
    unsigned char buf[512];
    size_t moved = 0, total = 0;
    CCCryptorStatus rc = CCCryptorCreateWithMode(op, mode, alg, pad, iv, key,
        klen, tweak, tlen, rounds, opts, &r);
    if (rc == kCCSuccess && r) {
        rc = CCCryptorUpdate(r, in, inlen, buf, cap, &moved);
        total = moved;
        if (rc == kCCSuccess) {
            size_t m2 = 0;
            rc = CCCryptorFinal(r, buf + total, cap - total, &m2);
            total += m2;
        }
        CCCryptorRelease(r);
    }
    printf("%s/", label);
    if (rc == kCCSuccess) outhex(buf, total);
    printf("/rc=%d/moved=%zu\n", (int)rc, total);
}

static void
oneshot(const char *label, CCOperation op, CCAlgorithm alg, CCOptions options,
        const unsigned char *key, size_t klen, const unsigned char *iv,
        const unsigned char *in, size_t inlen, size_t cap)
{
    unsigned char buf[512];
    size_t moved = 0;
    CCCryptorStatus rc = CCCrypt(op, alg, options, key, klen, iv, in, inlen,
        buf, cap, &moved);
    printf("%s/", label);
    if (rc == kCCSuccess) outhex(buf, moved);
    printf("/rc=%d/moved=%zu\n", (int)rc, moved);
}

static const unsigned char pt[64] = {
    0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a,
    0xae,0x2d,0xa8,0xf9,0x4f,0x5c,0x44,0x8b,0xd1,0xe6,0x74,0xff,0x85,0x2d,0x6b,0x35,
    0x5a,0x14,0x32,0x38,0xd0,0x1b,0x96,0xe4,0x53,0xf1,0x41,0x26,0x4e,0x15,0x9d,0x70,
    0x41,0x47,0x61,0xcd,0x6c,0xc3,0x88,0x53,0xd7,0x0b,0x79,0x64,0x5b,0xb2,0x2d,0xbd
};
static const unsigned char key128[16] = {
    0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c
};
static const unsigned char iv16[16] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f
};
/* Force a counter carry to distinguish big-endian from legacy little-endian. */
static const unsigned char ivcarry[16] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0xff
};
static const unsigned char keyxts128[32] = {
    0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c,
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f
};
static const unsigned char keyxts256[64] = {
    0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c,
    0x4c,0x3e,0xa7,0x1f,0x28,0xaf,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c,
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f
};
static const unsigned char tweak[16] = {
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
static const unsigned char deskey[8] = {0x13,0x34,0x57,0x79,0x9b,0xbc,0xdf,0xf1};
static const unsigned char despt[8] = {0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
static const unsigned char tdeskey[24] = {
    0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef,0x23,0x45,0x67,0x89,0xab,0xcd,0xef,0x01,
    0x45,0x67,0x89,0xab,0xcd,0xef,0x01,0x23
};
static const unsigned char rc4key[3] = {'K','e','y'};
static const unsigned char rc4pt[9] = {'P','l','a','i','n','t','e','x','t'};
/* RFC 2144 Appendix B CAST-128 vectors. */
static const unsigned char castpt[8] = {0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
static const unsigned char castkey128[16] = {
    0x01,0x23,0x45,0x67,0x12,0x34,0x56,0x78,0x23,0x45,0x67,0x89,0x34,0x56,0x78,0x9a};
static const unsigned char castkey80[10] = {
    0x01,0x23,0x45,0x67,0x12,0x34,0x56,0x78,0x23,0x45};
static const unsigned char castkey40[5] = {0x01,0x23,0x45,0x67,0x12};
/* Public Blowfish vector (Schneier): "BLOWFISH" under the alphabet key. */
static const unsigned char bfkey[26] = "abcdefghijklmnopqrstuvwxyz";
static const unsigned char bfpt[8] = "BLOWFISH";

/* NIST SP 800-38D test case 1 (96-bit IV, no AAD). */
static const unsigned char gcm1key[16] = {0};
static const unsigned char gcm1iv[12] = {0};
static const unsigned char gcm1pt[16] = {0};
static const unsigned char gcm1ct[16] = {
    0x03,0x88,0xda,0xce,0x60,0xb6,0xa3,0x92,0xf3,0x28,0xc2,0xb9,0x71,0xb2,0xfe,0x78};
static const unsigned char gcm1tag[16] = {
    0xab,0x6e,0x47,0xd4,0x2c,0xec,0x13,0xbd,0xf5,0x3a,0x67,0xb2,0x12,0x57,0xbd,0xdf};
/* NIST SP 800-38D test case 2 (AAD, 60-byte plaintext). */
static const unsigned char gcm2key[16] = {
    0xfe,0xff,0xe9,0x92,0x86,0x65,0x73,0x1c,0x6d,0x6a,0x8f,0x94,0x67,0x30,0x83,0x08};
static const unsigned char gcm2iv[12] = {
    0xca,0xfe,0xba,0xbe,0xfa,0xce,0xdb,0xad,0xde,0xca,0xf8,0x88};
static const unsigned char gcm2aad[20] = {
    0xfe,0xed,0xfa,0xce,0xde,0xad,0xbe,0xef,0xfe,0xed,0xfa,0xce,
    0xde,0xad,0xbe,0xef,0xab,0xad,0xda,0xd2};
static const unsigned char gcm2pt[60] = {
    0xd9,0x31,0x32,0x25,0xf8,0x84,0x06,0xe5,0xa5,0x59,0x09,0xc5,0xaf,0xf5,0x26,0x9a,
    0x86,0xa7,0xa9,0x53,0x15,0x34,0xf7,0xda,0x2e,0x4c,0x30,0x3d,0x8a,0x31,0x8a,0x72,
    0x1c,0x3c,0x0c,0x95,0x95,0x68,0x09,0x53,0x2f,0xcf,0x0e,0x24,0x49,0xa6,0xb5,0x25,
    0xb1,0x6a,0xed,0xf5,0xaa,0x0d,0xe6,0x57,0xba,0x63,0x7b,0x39};
static const unsigned char gcm2ct[60] = {
    0x42,0x83,0x1e,0xc2,0x21,0x77,0x74,0x24,0x4b,0x72,0x21,0xb7,0x84,0xd0,0xd4,0x9c,
    0xe3,0xaa,0x21,0x2f,0x2c,0x02,0xa4,0xe0,0x35,0xc1,0x7e,0x23,0x29,0xac,0xa1,0x2e,
    0x21,0xd5,0x14,0xb2,0x54,0x66,0x93,0x1c,0x7d,0x8f,0x6a,0x5a,0xac,0x84,0xaa,0x05,
    0x1b,0xa3,0x0b,0x39,0x6a,0x0a,0xac,0x97,0x3d,0x58,0xe0,0x91};
static const unsigned char gcm2tag[16] = {
    0x4d,0x5c,0x2a,0xf3,0x27,0xcd,0x64,0xa6,0x2c,0xf3,0x5a,0xbd,0x2b,0xa6,0xfa,0xb4};

static void
gcmenc(const char *label, const unsigned char *key, size_t klen,
       const unsigned char *iv, size_t ivlen, const unsigned char *aad, size_t aadlen,
       const unsigned char *pt, size_t ptlen, size_t taglen)
{
    unsigned char ct[128], tag[16];
    memset(ct, 0, sizeof(ct)); memset(tag, 0, sizeof(tag));
    CCCryptorStatus rc = CCCryptorGCMOneshotEncrypt(kCCAlgorithmAES, key, klen,
        iv, ivlen, aad, aadlen, pt, ptlen, ct, tag, taglen);
    printf("%s/", label);
    if (rc == kCCSuccess) { outhex(ct, ptlen); printf("/tag="); outhex(tag, taglen); }
    printf("/rc=%d\n", (int)rc);
}
static void
gcmdec(const char *label, const unsigned char *key, size_t klen,
       const unsigned char *iv, size_t ivlen, const unsigned char *aad, size_t aadlen,
       const unsigned char *ct, size_t ctlen, const unsigned char *tag, size_t taglen)
{
    unsigned char pt[128];
    memset(pt, 0, sizeof(pt));
    CCCryptorStatus rc = CCCryptorGCMOneshotDecrypt(kCCAlgorithmAES, key, klen,
        iv, ivlen, aad, aadlen, ct, ctlen, pt, tag, taglen);
    printf("%s/", label);
    if (rc == kCCSuccess) outhex(pt, ctlen);
    printf("/rc=%d\n", (int)rc);
}

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    /* NIST SP 800-38A: CFB128, CFB8, OFB, CTR (big-endian counter). */
    mode("CFB128-enc", kCCEncrypt, kCCModeCFB, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 32, 512);
    mode("CFB128-dec", kCCDecrypt, kCCModeCFB, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 32, 512);
    mode("CFB8-enc", kCCEncrypt, kCCModeCFB8, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 8, 512);
    mode("OFB-enc", kCCEncrypt, kCCModeOFB, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 32, 512);
    mode("OFB-dec", kCCDecrypt, kCCModeOFB, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 32, 512);
    mode("CTR-BE-enc", kCCEncrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, kCCModeOptionCTR_BE, pt, 32, 512);
    mode("CTR-LE-enc", kCCEncrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding,
         iv16, key128, 16, NULL, 0, 0, 0, pt, 32, 512);
    mode("CTR-carry-BE", kCCEncrypt, kCCModeCTR, kCCAlgorithmAES, ccNoPadding,
         ivcarry, key128, 16, NULL, 0, 0, kCCModeOptionCTR_BE, pt, 32, 512);

    /* XTS is deliberately omitted: Apple's host CCCryptorCreateWithMode
     * SIGSEGVs for the XTS mode ids on this host across all key/tweak sizes
     * (two host probes, /tmp/xtsmode.c and /tmp/xtsmode2.c); no ground truth
     * to compare.  Recorded as blocked in the handoff. */
    /* FIPS 81 DES; FIPS 46-3 3DES EDE. */
    mode("DES-enc", kCCEncrypt, kCCModeECB, kCCAlgorithmDES, ccNoPadding,
         NULL, deskey, 8, NULL, 0, 0, 0, despt, 8, 512);
    mode("DES-dec", kCCDecrypt, kCCModeECB, kCCAlgorithmDES, ccNoPadding,
         NULL, deskey, 8, NULL, 0, 0, 0, despt, 8, 512);
    mode("3DES-enc", kCCEncrypt, kCCModeECB, kCCAlgorithm3DES, ccNoPadding,
         NULL, tdeskey, 24, NULL, 0, 0, 0, despt, 8, 512);
    mode("3DES-dec", kCCDecrypt, kCCModeECB, kCCAlgorithm3DES, ccNoPadding,
         NULL, tdeskey, 24, NULL, 0, 0, 0, despt, 8, 512);

    /* RFC 2144 Appendix B CAST-128 (variable key sizes). */
    mode("CAST128-enc", kCCEncrypt, kCCModeECB, kCCAlgorithmCAST, ccNoPadding,
         NULL, castkey128, 16, NULL, 0, 0, 0, castpt, 8, 512);
    mode("CAST128-dec", kCCDecrypt, kCCModeECB, kCCAlgorithmCAST, ccNoPadding,
         NULL, castkey128, 16, NULL, 0, 0, 0, castpt, 8, 512);
    mode("CAST80-enc", kCCEncrypt, kCCModeECB, kCCAlgorithmCAST, ccNoPadding,
         NULL, castkey80, 10, NULL, 0, 0, 0, castpt, 8, 512);
    mode("CAST40-enc", kCCEncrypt, kCCModeECB, kCCAlgorithmCAST, ccNoPadding,
         NULL, castkey40, 5, NULL, 0, 0, 0, castpt, 8, 512);

    /* Public Blowfish vector (Schneier, published algorithm). */
    mode("BF-enc", kCCEncrypt, kCCModeECB, kCCAlgorithmBlowfish, ccNoPadding,
         NULL, bfkey, 26, NULL, 0, 0, 0, bfpt, 8, 512);
    mode("BF-dec", kCCDecrypt, kCCModeECB, kCCAlgorithmBlowfish, ccNoPadding,
         NULL, bfkey, 26, NULL, 0, 0, 0, bfpt, 8, 512);

    /* RFC 6229 RC4 (stream mode). */
    mode("RC4-enc", kCCEncrypt, kCCModeRC4, kCCAlgorithmRC4, ccNoPadding,
         NULL, rc4key, 3, NULL, 0, 0, 0, rc4pt, 9, 512);

    /* NIST SP 800-38D GCM one-shot (public SPI declarations above). */
    gcmenc("GCM1-enc", gcm1key, 16, gcm1iv, 12, NULL, 0, gcm1pt, 16, 16);
    gcmdec("GCM1-dec", gcm1key, 16, gcm1iv, 12, NULL, 0, gcm1ct, 16, gcm1tag, 16);
    gcmenc("GCM2-enc", gcm2key, 16, gcm2iv, 12, gcm2aad, 20, gcm2pt, 60, 16);
    gcmdec("GCM2-dec", gcm2key, 16, gcm2iv, 12, gcm2aad, 20, gcm2ct, 60, gcm2tag, 16);
    {
        unsigned char badtag[16], pt[60];
        memcpy(badtag, gcm2tag, 16); badtag[0] ^= 1;
        CCCryptorStatus rc = CCCryptorGCMOneshotDecrypt(kCCAlgorithmAES, gcm2key, 16,
            gcm2iv, 12, gcm2aad, 20, gcm2ct, 60, pt, badtag, 16);
        printf("GCM-badtag/rc=%d\n", (int)rc);
    }
    {
        unsigned char ct[16], tag[16];
        CCCryptorStatus rc = CCCryptorGCMOneshotEncrypt(kCCAlgorithmDES, gcm1key, 8,
            gcm1iv, 12, NULL, 0, gcm1pt, 16, ct, tag, 16);
        printf("GCM-badalg/rc=%d\n", (int)rc);
    }
    {
        unsigned char ct[16], tag[16];
        CCCryptorStatus rc = CCCryptorGCMOneshotEncrypt(kCCAlgorithmAES, gcm1key, 7,
            gcm1iv, 12, NULL, 0, gcm1pt, 16, ct, tag, 16);
        printf("GCM-badkey/rc=%d\n", (int)rc);
    }

    /* Error codes: bad key sizes, unsupported mode/algorithm. */
    {
        CCCryptorRef r = NULL;
        CCCryptorStatus rc = CCCryptorCreateWithMode(kCCEncrypt, kCCModeCFB,
            kCCAlgorithmAES, ccNoPadding, iv16, key128, 7, NULL, 0, 0, 0, &r);
        printf("ERR/badkey128 rc=%d\n", (int)rc);
    }
    /* An out-of-range mode id SIGSEGVs Apple's host CommonCrypto (host probe);
     * no ground truth, so only well-defined parameter errors are compared. */
    {
        CCCryptorRef r = NULL;
        CCCryptorStatus rc = CCCryptorCreateWithMode(kCCEncrypt, kCCModeCBC,
            kCCAlgorithmAES, ccNoPadding, iv16, key128, 16, NULL, 0, 0, 99, &r);
        printf("ERR/badopts rc=%d\n", (int)rc);
    }
    return 0;
}
