/*
 * D3 sprint-10 item 2 probe: non-asymmetric CommonCrypto exports still
 * missing from libcommonCrypto.tbd.  Sources: SDK
 * Private/CommonCrypto/{CommonRandomSPI,CommonCryptorSPI,CommonKeyDerivationSPI}.h,
 * tbd export names, host probe (this program on the host Mac), NIST SP 800-108,
 * RFC 5869 / 8018, SEC 1 v2 3.6.1.  Random outputs are compared by range and
 * status (not value); all deterministic outputs are compared byte-for-byte.
 */
#include <CommonCrypto/CommonCrypto.h>
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t CCDigestAlgorithm;
typedef struct CCKDFParameters *CCKDFParametersRef;
extern int CCRandomUniform(uint64_t, uint64_t *);
extern CCCryptorStatus CCDesIsWeakKey(void *, size_t);
extern void CCDesSetOddParity(void *, size_t);
extern CCCryptorStatus CCCryptorReset_binary_compatibility(CCCryptorRef, const void *);
extern CCStatus CCKDFParametersCreatePbkdf2(CCKDFParametersRef *, unsigned, const void *, size_t);
extern CCStatus CCKDFParametersCreateCtrHmac(CCKDFParametersRef *, const void *, size_t, const void *, size_t);
extern CCStatus CCKDFParametersCreateCtrHmacFixed(CCKDFParametersRef *, const void *, size_t);
extern CCStatus CCKDFParametersCreateHkdf(CCKDFParametersRef *, const void *, size_t, const void *, size_t);
extern CCStatus CCKDFParametersCreateAnsiX963(CCKDFParametersRef *, const void *, size_t);
extern void CCKDFParametersDestroy(CCKDFParametersRef);
extern CCStatus CCDeriveKey(const CCKDFParametersRef, CCDigestAlgorithm,
                            const void *, size_t, void *, size_t);

static void hex(const char *tag, const unsigned char *p, size_t n) {
    printf("%s ", tag);
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static uint32_t st = 0x9e3779b9u;
static uint32_t rnd(void) { st ^= st<<13; st ^= st>>17; st ^= st<<5; return st; }
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

int main(void) {
    setbuf(stdout, NULL);

    /* CCRandomUniform: status and range (random values never printed). */
    uint64_t r = 0xdeadbeefu;
    printf("UNIF0 %d\n", CCRandomUniform(0, &r));
    printf("UNIF1 %d %llu\n", CCRandomUniform(1, &r), (unsigned long long)r);
    int inrange = 1, ok = 1;
    for (int i = 0; i < 40; i++) {
        r = 99; int s = CCRandomUniform(2, &r);
        if (s) ok = 0;
        if (r > 1) inrange = 0;
    }
    printf("UNIFRANGE %d %d\n", ok, inrange);

    /* DES weak keys: the 14 Apple flags, plus the 2 it does not. */
    static const char *wk[16] = {
        "0101010101010101","fefefefefefefefe","e0e0e0e0f1f1f1f1","1f1f1f1f0e0e0e0e",
        "011f011f010e010e","1f011f010e010e01","e0fee0fef1fef1fe","fee0fee0fef1fef1",
        "01e001e001f101f1","e001e001f101f101","01f101f101e001e0","f101f101e001e001",
        "1fe01fe00ef10ef1","e01fe01ff10ef10e","1ffe1ffe0efe0efe","fe1ffe1ffe0efe0e"
    };
    unsigned char k[8];
    for (int i = 0; i < 16; i++) {
        for (int j = 0; j < 8; j++) {
            char b[3] = { wk[i][j*2], wk[i][j*2+1], 0 };
            k[j] = (unsigned char)strtol(b, NULL, 16);
        }
        printf("WEAK %d %d\n", i, CCDesIsWeakKey(k, 8));
    }
    memset(k, 0, 8);
    printf("WEAKLEN %d %d %d\n", CCDesIsWeakKey(k, 7), CCDesIsWeakKey(k, 0),
           CCDesIsWeakKey(k, 8));
    unsigned char par[3][8] = {
        {0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08},
        {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff},
        {0x00,0x80,0x40,0x20,0x10,0x08,0x04,0x02}
    };
    for (int i = 0; i < 3; i++) {
        CCDesSetOddParity(par[i], 8);
        char tag[32]; snprintf(tag, sizeof tag, "PARITY%d", i);
        hex(tag, par[i], 8);
    }

    /* CCCryptorReset_binary_compatibility: reset restores the IV state. */
    unsigned char aeskey[16], iv[16] = {0}, block[16], c1[16], c2[16];
    for (int i = 0; i < 16; i++) aeskey[i] = (unsigned char)i;
    memset(block, 0x5a, sizeof block);
    CCCryptorRef cr = NULL;
    int cs = CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES128, 0,
                             aeskey, 16, iv, &cr);
    size_t moved = 0;
    int u1 = CCCryptorUpdate(cr, block, 16, c1, 16, &moved);
    int rs = CCCryptorReset_binary_compatibility(cr, iv);
    int u2 = CCCryptorUpdate(cr, block, 16, c2, 16, &moved);
    printf("RESETBC %d %d %d %d %d\n", cs, u1, rs, u2, memcmp(c1, c2, 16) == 0);
    hex("RESETBCCT", c1, 16);
    printf("RESETBCNULL %d\n", CCCryptorReset_binary_compatibility(cr, NULL));
    CCCryptorRelease(cr);

    /* KDF vectors and error codes. */
    const unsigned char key[] = "password", salt[] = "salt", ctrctx[] = "ctx";
    const unsigned char label[] = "label", fixed[] = "fixed";
    unsigned char out[128];
    CCKDFParametersRef p;
    static const uint32_t digs[] = {3, 8, 9, 10, 11, 12};

    p = NULL;
    printf("PBKDF2CREATE %d\n", CCKDFParametersCreatePbkdf2(&p, 0, salt, 4));
    printf("PBKDF2CREATEOK %d\n", CCKDFParametersCreatePbkdf2(&p, 4096, salt, 4));
    printf("PBKDF2DERIVE %d\n", CCDeriveKey(p, 10, key, 8, out, 32));
    hex("PBKDF2", out, 32);
    printf("DERIVERR1 %d\n", CCDeriveKey(p, 999, key, 8, out, 16));
    printf("DERIVERR2 %d\n", CCDeriveKey(p, 10, NULL, 0, out, 16));
    printf("DERIVERR3 %d\n", CCDeriveKey(p, 10, key, 8, NULL, 16));
    printf("DERIVERR4 %d\n", CCDeriveKey(p, 10, key, 8, out, 0));
    /* host aborts on CCDeriveKey(NULL, ...); omitted from the differential */
    CCKDFParametersDestroy(p);

    p = NULL;
    CCKDFParametersCreateCtrHmac(&p, label, 5, ctrctx, 3);
    printf("CTRDERIVE %d\n", CCDeriveKey(p, 10, key, 8, out, 32));
    hex("CTR", out, 32);
    CCKDFParametersDestroy(p);

    p = NULL;
    CCKDFParametersCreateCtrHmacFixed(&p, fixed, 5);
    printf("CTRFIXDERIVE %d\n", CCDeriveKey(p, 10, key, 8, out, 32));
    hex("CTRFIX", out, 32);
    CCKDFParametersDestroy(p);

    p = NULL;
    CCKDFParametersCreateHkdf(&p, salt, 4, ctrctx, 3);
    printf("HKDFDERIVE %d\n", CCDeriveKey(p, 10, key, 8, out, 42));
    hex("HKDF", out, 42);
    CCKDFParametersDestroy(p);

    p = NULL;
    CCKDFParametersCreateAnsiX963(&p, ctrctx, 3);
    printf("X963DERIVE %d\n", CCDeriveKey(p, 10, key, 8, out, 32));
    hex("X963", out, 32);
    CCKDFParametersDestroy(p);

    /* Chunked/edge-case fuzz: varying key, salt/info and output lengths
     * around digest block/tail boundaries.  Hashes keep the log small. */
    static unsigned char kb[300], sb[300], ib[300], ob[160];
    for (unsigned d = 0; d < 6; d++) {
        CCDigestAlgorithm dig = digs[d];
        unsigned bad = 0, cnt[5] = {0};
        uint32_t acc[5] = {2166136261u, 2166136261u, 2166136261u,
                           2166136261u, 2166136261u};
        for (int t = 0; t < 60; t++) {
            size_t kl = 1 + rnd() % 300, sl = rnd() % 301, il = rnd() % 301;
            size_t ol = 1 + rnd() % 160;
            for (size_t j = 0; j < kl; j++) kb[j] = (unsigned char)rnd();
            for (size_t j = 0; j < sl; j++) sb[j] = (unsigned char)rnd();
            for (size_t j = 0; j < il; j++) ib[j] = (unsigned char)rnd();
            unsigned which = t % 5;
            p = NULL;
            if (which == 0) CCKDFParametersCreatePbkdf2(&p, 2 + rnd() % 50, sb, sl);
            else if (which == 1) CCKDFParametersCreateCtrHmac(&p, sb, sl, ib, il);
            else if (which == 2) CCKDFParametersCreateCtrHmacFixed(&p, sb, sl);
            else if (which == 3) CCKDFParametersCreateHkdf(&p, sb, sl, ib, il);
            else CCKDFParametersCreateAnsiX963(&p, sb, sl);
            memset(ob, 0, sizeof ob);
            int rc = CCDeriveKey(p, dig, kb, kl, ob, ol);
            if (rc || !p) {
                bad++;
                printf("KDFFAIL %u %u %zu %zu %zu %zu %d\n",
                       dig, which, kl, sl, il, ol, rc);
            } else {
                for (size_t j = 0; j < ol; j++) { acc[which] ^= ob[j]; acc[which] *= 16777619u; }
                cnt[which]++;
            }
            CCKDFParametersDestroy(p);
        }
        for (unsigned w = 0; w < 5; w++)
            printf("KDFH %u %u %u %08x\n", dig, w, cnt[w], acc[w]);
        printf("KDFFUZZ %u %u\n", dig, bad);
    }
    return 0;
}
