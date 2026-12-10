/* D3-spi-probe.c - host-vs-guest CommonCrypto SPI probe (AES key wrap,
 * AES-CMAC, CCDigest*, CCKeyDerivationHMac).  Declarations are from Apple
 * OSS public headers (include/Private/*.h) and SDK CommonSymmetricKeywrap.h;
 * no Apple implementation source was used. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonSymmetricKeywrap.h>

typedef uint32_t CCDigestAlgorithm;
typedef struct { uint8_t context[1032]; } CCDigestCtx, *CCDigestRef;
enum { kCCDigestMD5 = 3, kCCDigestSHA1 = 8, kCCDigestSHA256 = 10, kCCDigestSHA512 = 12 };
extern int CCDigest(CCDigestAlgorithm, const uint8_t *, size_t, uint8_t *);
extern CCDigestRef CCDigestCreate(CCDigestAlgorithm);
extern int CCDigestUpdate(CCDigestRef, const void *, size_t);
extern int CCDigestFinal(CCDigestRef, uint8_t *);
extern void CCDigestDestroy(CCDigestRef);
extern int CCDigestGetBlockSize(CCDigestAlgorithm);
extern int CCDigestGetOutputSize(CCDigestAlgorithm);
extern size_t CCDigestGetBlockSizeFromRef(CCDigestRef);
extern size_t CCDigestGetOutputSizeFromRef(CCDigestRef);
extern const uint8_t *CCDigestOID(CCDigestRef);
extern size_t CCDigestOIDLen(CCDigestRef);
extern CCDigestRef CCDigestCreateByOID(const uint8_t *, size_t);

typedef uint32_t CCKDFAlgorithm;
typedef int CCStatus;
enum { kCCKDFAlgorithmPBKDF2_HMAC = 0, kCCKDFAlgorithmCTR_HMAC = 1,
       kCCKDFAlgorithmHKDF = 6, kCCKDFAlgorithmAnsiX963 = 7 };
extern CCStatus CCKeyDerivationHMac(CCKDFAlgorithm, CCDigestAlgorithm, unsigned,
    const void *, size_t, const void *, size_t, const void *, size_t,
    const void *, size_t, const void *, size_t, void *, size_t);

typedef struct CCCmacContext *CCCmacContextPtr;
extern void CCAESCmac(const void *, const uint8_t *, size_t, void *);
extern CCCmacContextPtr CCAESCmacCreate(const void *, size_t);
extern void CCAESCmacUpdate(CCCmacContextPtr, const void *, size_t);
extern void CCAESCmacFinal(CCCmacContextPtr, void *);
extern void CCAESCmacDestroy(CCCmacContextPtr);
extern size_t CCAESCmacOutputSizeFromContext(CCCmacContextPtr);

static void hx(const uint8_t *p, size_t n) { for (size_t i=0;i<n;i++) printf("%02x",p[i]); }
static const uint8_t wrapkek128[16] = {
 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f};
static const uint8_t wrapkek256[32] = {
 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
 0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f};
static const uint8_t wrapkey[16] = {
 0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
static const uint8_t cmackey[16] = {
 0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
static const uint8_t cmacmsg[64] = {
 0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a,
 0xae,0x2d,0xa8,0xf9,0x4f,0x5c,0x44,0x8b,0xd1,0xe6,0x74,0xff,0x85,0x2d,0x6b,0x35,
 0x5a,0x14,0x32,0x38,0xd0,0x1b,0x96,0xe4,0x53,0xf1,0x41,0x26,0x4e,0x15,0x9d,0x70,
 0x41,0x47,0x61,0xcd,0x6c,0xc3,0x88,0x53,0xd7,0x0b,0x79,0x64,0x5b,0xb2,0x2d,0xbd};
static const uint8_t hkdfikm[22] = {0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,
 0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b};
static const uint8_t hkdfsalt[13] = {0,1,2,3,4,5,6,7,8,9,10,11,12};
static const uint8_t hkdfinfo[10] = {0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9};

static void wrapone(const char *label, const uint8_t *kek, size_t kl) {
    uint8_t out[64]; size_t n = sizeof(out);
    int rc = CCSymmetricKeyWrap(kCCWRAPAES, CCrfc3394_iv, CCrfc3394_ivLen,
                                kek, kl, wrapkey, 16, out, &n);
    printf("%s/", label); if (rc == 0) hx(out, n);
    printf("/rc=%d/sz=%zu\n", rc, n);
}
static void unwrapone(const char *label, const uint8_t *kek, size_t kl,
                      const uint8_t *in, size_t inlen) {
    uint8_t out[64]; size_t n = sizeof(out);
    int rc = CCSymmetricKeyUnwrap(kCCWRAPAES, CCrfc3394_iv, CCrfc3394_ivLen,
                                  kek, kl, in, inlen, out, &n);
    printf("%s/", label); if (rc == 0) hx(out, n);
    printf("/rc=%d/sz=%zu\n", rc, n);
}
static void cmacone(const char *label, const uint8_t *msg, size_t n, int streaming) {
    uint8_t mac[16];
    if (!streaming) {
        CCAESCmac(cmackey, msg, n, mac);
    } else {
        CCCmacContextPtr ctx = CCAESCmacCreate(cmackey, 16);
        size_t os = CCAESCmacOutputSizeFromContext(ctx);
        CCAESCmacUpdate(ctx, msg, n / 2);
        CCAESCmacUpdate(ctx, msg + n/2, n - n/2);
        CCAESCmacFinal(ctx, mac);
        CCAESCmacDestroy(ctx);
        printf("%s-size/%zu\n", label, os);
    }
    printf("%s/", label); hx(mac, 16); printf("\n");
}
static void digone(const char *label, CCDigestAlgorithm a, const uint8_t *msg, size_t n, int streaming) {
    uint8_t out[64];
    if (!streaming) {
        int rc = CCDigest(a, msg, n, out);
        printf("%s/", label); if (rc==0) hx(out, CCDigestGetOutputSize(a)); printf("/rc=%d\n", rc);
    } else {
        CCDigestRef ctx = CCDigestCreate(a);
        int rc = CCDigestUpdate(ctx, msg, n);
        size_t bs = CCDigestGetBlockSizeFromRef(ctx), os = CCDigestGetOutputSizeFromRef(ctx);
        rc |= CCDigestFinal(ctx, out);
        CCDigestDestroy(ctx);
        printf("%s/", label); if (rc==0) hx(out, os); printf("/rc=%d/bs=%zu\n", rc, bs);
    }
}
static void oidone(const char *label, CCDigestAlgorithm a) {
    CCDigestRef c = CCDigestCreate(a);
    if (!c) { printf("%s/create=FAIL\n", label); return; }
    const uint8_t *o = CCDigestOID(c); size_t n = CCDigestOIDLen(c);
    printf("%s/", label);
    if (o) hx(o, n);
    CCDigestRef b = CCDigestCreateByOID(o, n);
    printf("/len=%zu/byoid=%d\n", n, b ? 1 : 0);
    CCDigestDestroy(c); CCDigestDestroy(b);
}
static void kdfone(const char *label, CCKDFAlgorithm alg, CCDigestAlgorithm dig,
                   unsigned rounds, const void *pw, size_t pwlen,
                   const void *salt, size_t slen, const void *labelp, size_t llen,
                   const void *info, size_t ilen, size_t dklen) {
    uint8_t out[128];
    int rc = CCKeyDerivationHMac(alg, dig, rounds, pw, pwlen, labelp, llen,
                                 info, ilen, NULL, 0, salt, slen, out, dklen);
    printf("%s/", label); if (rc==0) hx(out, dklen); printf("/rc=%d\n", rc);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    uint8_t wrapped[64]; size_t wn = sizeof(wrapped);
    CCSymmetricKeyWrap(kCCWRAPAES, CCrfc3394_iv, CCrfc3394_ivLen,
        wrapkek128, 16, wrapkey, 16, wrapped, &wn);
    wrapone("WRAP128", wrapkek128, 16);
    wrapone("WRAP256", wrapkek256, 32);
    unwrapone("UNWRAP128", wrapkek128, 16, wrapped, wn);
    printf("WRAPSIZE/%zu/%zu\n", CCSymmetricWrappedSize(kCCWRAPAES, 16),
           CCSymmetricUnwrappedSize(kCCWRAPAES, 24));
    cmacone("CMAC1", cmacmsg, 16, 0);
    cmacone("CMAC2", cmacmsg, 32, 0);
    cmacone("CMAC3", cmacmsg, 40, 0);
    cmacone("CMAC4", cmacmsg, 64, 0);
    cmacone("CMAC-STREAM", cmacmsg, 64, 1);
    digone("MD5", kCCDigestMD5, (const uint8_t*)"abc", 3, 0);
    digone("SHA1", kCCDigestSHA1, (const uint8_t*)"abc", 3, 0);
    digone("SHA256", kCCDigestSHA256, (const uint8_t*)"abc", 3, 0);
    digone("SHA256-STREAM", kCCDigestSHA256, (const uint8_t*)"abc", 3, 1);
    oidone("OID-MD5", kCCDigestMD5);
    oidone("OID-SHA1", kCCDigestSHA1);
    oidone("OID-SHA256", kCCDigestSHA256);
    oidone("OID-SHA512", kCCDigestSHA512);
    kdfone("KDF-PBKDF2", 0, kCCDigestSHA1, 1, "password", 8,
           (const uint8_t*)"salt", 4, NULL, 0, NULL, 0, 20);
    kdfone("KDF-HKDF", 6, kCCDigestSHA256, 0, hkdfikm, 22,
           hkdfsalt, 13, NULL, 0, hkdfinfo, 10, 42);
    return 0;
}
