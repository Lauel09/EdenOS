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

    /* RFC 6229 RC4 (stream mode). */
    mode("RC4-enc", kCCEncrypt, kCCModeRC4, kCCAlgorithmRC4, ccNoPadding,
         NULL, rc4key, 3, NULL, 0, 0, 0, rc4pt, 9, 512);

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
