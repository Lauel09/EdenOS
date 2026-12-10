/*
 * E7 KAT + host-differential fuzz harness.
 *
 * The same source is compiled two ways:
 *   -DE7_HOST  : uses the host's CommonCrypto (the independent reference),
 *                emits the committed expected-output file E7-kat.host.txt.
 *   (default)  : uses the kernel's libkern/crypto KPI entry points -- the
 *                ccdigest_* functions and the ccmode_ecb/cbc modes registered
 *                by Kernel/Extensions/corecrypto -- against the same vectors.
 *
 * The gate diffs the two outputs per line.  Fuzz cases use a fixed xorshift32
 * seed so host and KPI process identical byte streams with identical chunk
 * boundaries (including zero-length updates and block boundaries).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef E7_HOST
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonCrypto.h>
#else
#include <corecrypto/ccdigest.h>
#include <corecrypto/ccmd5.h>
#include <corecrypto/ccsha1.h>
#include <corecrypto/ccsha2.h>
#include <corecrypto/ccmode.h>
extern const struct ccdigest_info pdcmd5_di;
extern const struct ccdigest_info ccsha1_ltc_di;
extern const struct ccdigest_info ccsha256_ltc_di;
extern const struct ccdigest_info ccsha384_ltc_di;
extern const struct ccdigest_info ccsha512_ltc_di;
extern const struct ccmode_ecb pdcaes_ecb_encrypt, pdcaes_ecb_decrypt;
extern const struct ccmode_cbc pdcaes_cbc_encrypt, pdcaes_cbc_decrypt;
#endif

static void hexout(const char *tag, const unsigned char *p, size_t n)
{
    /* One write per record: many tiny printf calls let the guest serial
     * driver duplicate a byte on a long line. */
    char line[1200];
    size_t k = 0;
    for (const char *s = tag; *s && k < sizeof(line) - 1; s++) line[k++] = *s;
    if (k < sizeof(line) - 1) line[k++] = '=';
    static const char hx[] = "0123456789abcdef";
    for (size_t i = 0; i < n && k + 2 < sizeof(line) - 1; i++) {
        line[k++] = hx[p[i] >> 4];
        line[k++] = hx[p[i] & 15];
    }
    if (k < sizeof(line) - 1) line[k++] = '\n';
    line[k] = 0;
    fputs(line, stdout);
    fflush(stdout);
}

/* ---- deterministic input stream ---------------------------------------- */
static uint32_t rng_state;
static uint32_t nx(void)
{
    uint32_t x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng_state = x;
    return x;
}
static void fill(unsigned char *p, size_t n) { for (size_t i = 0; i < n; i++) p[i] = (unsigned char)nx(); }

/* ---- digest drivers ----------------------------------------------------- */
enum { A_MD5, A_SHA1, A_SHA256, A_SHA384, A_SHA512, A_NDIG };
static const char *dnames[A_NDIG] = { "md5", "sha1", "sha256", "sha384", "sha512" };
static const size_t dlen[A_NDIG] = { 16, 20, 32, 48, 64 };

#ifndef E7_HOST
static const struct ccdigest_info *dinfo(int a)
{
    switch (a) {
    case A_MD5: return &pdcmd5_di;
    case A_SHA1: return &ccsha1_ltc_di;
    case A_SHA256: return &ccsha256_ltc_di;
    case A_SHA384: return &ccsha384_ltc_di;
    default: return &ccsha512_ltc_di;
    }
}
#else
static int (*dinit[A_NDIG])(void);  /* unused: switch below keeps the two arms symmetric */
#endif

static void digest(int a, const unsigned char *data, size_t len,
                   const size_t *chunks, size_t nchunks, unsigned char *out)
{
#ifdef E7_HOST
    switch (a) {
    case A_MD5: {
        CC_MD5_CTX c; CC_MD5_Init(&c);
        for (size_t i = 0; i < nchunks; i++) CC_MD5_Update(&c, data, (CC_LONG)chunks[i]), data += chunks[i];
        CC_MD5_Final(out, &c); break; }
    case A_SHA1: {
        CC_SHA1_CTX c; CC_SHA1_Init(&c);
        for (size_t i = 0; i < nchunks; i++) CC_SHA1_Update(&c, data, (CC_LONG)chunks[i]), data += chunks[i];
        CC_SHA1_Final(out, &c); break; }
    case A_SHA256: {
        CC_SHA256_CTX c; CC_SHA256_Init(&c);
        for (size_t i = 0; i < nchunks; i++) CC_SHA256_Update(&c, data, (CC_LONG)chunks[i]), data += chunks[i];
        CC_SHA256_Final(out, &c); break; }
    case A_SHA384: {
        CC_SHA512_CTX c; CC_SHA384_Init(&c);
        for (size_t i = 0; i < nchunks; i++) CC_SHA384_Update(&c, data, (CC_LONG)chunks[i]), data += chunks[i];
        CC_SHA384_Final(out, &c); break; }
    default: {
        CC_SHA512_CTX c; CC_SHA512_Init(&c);
        for (size_t i = 0; i < nchunks; i++) CC_SHA512_Update(&c, data, (CC_LONG)chunks[i]), data += chunks[i];
        CC_SHA512_Final(out, &c); break; }
    }
#else
    const struct ccdigest_info *di = dinfo(a);
    ccdigest_di_decl(di, ctx);
    ccdigest_init(di, ctx);
    for (size_t i = 0; i < nchunks; i++) ccdigest_update(di, ctx, chunks[i], data), data += chunks[i];
    ccdigest_final(di, ctx, out);
#endif
}

/* ---- AES drivers (ECB + CBC, encrypt + decrypt) ------------------------- */
enum { AES_ECB_E, AES_ECB_D, AES_CBC_E, AES_CBC_D, A_AESN };
static const char *anames[A_AESN] = { "aes128-ecb-enc", "aes128-ecb-dec", "aes128-cbc-enc", "aes128-cbc-dec" };

static void aes_ecb(int op, const unsigned char *key, size_t klen,
                    const unsigned char *in, unsigned char *out, size_t nblocks)
{
#ifdef E7_HOST
    CCCryptorStatus rc = CCCrypt(op == AES_ECB_E ? kCCEncrypt : kCCDecrypt,
        kCCAlgorithmAES, kCCOptionECBMode, key, klen, NULL, in, nblocks * 16,
        out, nblocks * 16, NULL);
    if (rc != kCCSuccess) { printf("E7FUZZ aes-rc=%d\n", (int)rc); exit(2); }
#else
    const struct ccmode_ecb *mode = (op == AES_ECB_E) ? &pdcaes_ecb_encrypt : &pdcaes_ecb_decrypt;
    int rc = ccecb_one_shot(mode, klen, key, nblocks, in, out);
    if (rc != 0) { printf("E7FUZZ aes-rc=%d\n", rc); exit(2); }
#endif
}
static void aes_cbc(int op, const unsigned char *key, size_t klen, const unsigned char *iv,
                    const unsigned char *in, unsigned char *out, size_t nblocks)
{
#ifdef E7_HOST
    CCCryptorStatus rc = CCCrypt(op == AES_CBC_E ? kCCEncrypt : kCCDecrypt,
        kCCAlgorithmAES, 0, key, klen, iv, in, nblocks * 16, out, nblocks * 16, NULL);
    if (rc != kCCSuccess) { printf("E7FUZZ aes-rc=%d\n", (int)rc); exit(2); }
#else
    const struct ccmode_cbc *mode = (op == AES_CBC_E) ? &pdcaes_cbc_encrypt : &pdcaes_cbc_decrypt;
    cccbc_ctx_decl(mode->size, kctx);
    cccbc_iv_decl(mode->block_size, ivctx);
    mode->init(mode, kctx, klen, key);
    cccbc_set_iv(mode, ivctx, iv);
    mode->cbc(kctx, ivctx, nblocks, in, out);
#endif
}

/* ---- known-answer vectors ---------------------------------------------- */
static const struct { const char *label; const char *s; } kats[] = {
    { "empty", "" },
    { "a", "a" },
    { "abc", "abc" },
    { "mdigest", "message digest" },
    { "alphabet", "abcdefghijklmnopqrstuvwxyz" },
    { "nist56", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" },
};

int main(void)
{
    unsigned char out[300], buf[4200];
    char tag[80];
    /* E7_DIGESTS_ONLY lets a gate isolate the digest replacement from AES. */
    int digests_only = (getenv("E7_DIGESTS_ONLY") != NULL);

    /* KAT: digests */
    for (size_t v = 0; v < sizeof(kats) / sizeof(kats[0]); v++) {
        size_t len = strlen(kats[v].s);
        for (int a = 0; a < A_NDIG; a++) {
            snprintf(tag, sizeof(tag), "E7KAT %s/%s", dnames[a], kats[v].label);
            digest(a, (const unsigned char *)kats[v].s, len, &len, 1, out);
            hexout(tag, out, dlen[a]);
        }
    }

    /* KAT: AES FIPS-197 / SP 800-38A vectors */
    if (!digests_only) {
    static const unsigned char k128[16] = {0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f};
    static const unsigned char pt[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
        0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
    aes_ecb(AES_ECB_E, k128, 16, pt, out, 1);
    hexout("E7KAT aes128-ecb-enc/fips197", out, 16);
    memcpy(buf, out, 16); /* decrypt the ciphertext, not a second encryption */
    aes_ecb(AES_ECB_D, k128, 16, buf, out, 1);
    hexout("E7KAT aes128-ecb-dec/fips197", out, 16);
    static const unsigned char iv[16] = {0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f};
    aes_cbc(AES_CBC_E, k128, 16, iv, pt, out, 1);
    hexout("E7KAT aes128-cbc-enc/sp80038a", out, 16);
    aes_cbc(AES_CBC_D, k128, 16, iv, out, buf, 1);
    hexout("E7KAT aes128-cbc-dec/sp80038a", buf, 16);
    }

    /* Fuzz: 24 cases per digest, lengths 0..4096, random chunk boundaries */
    rng_state = 0x1a2b3c4d;
    for (int a = 0; a < A_NDIG; a++) {
        for (int c = 0; c < 24; c++) {
            size_t len = nx() % 4097;
            fill(buf, len);
            size_t chunks[128], nc = 0, off = 0;
            while (off < len && nc < 128) {
                size_t n = (nc % 3 == 0) ? 0 : (nx() % 131); /* include empty updates */
                if (n > len - off) n = len - off;
                chunks[nc++] = n; off += n;
            }
            if (off < len) { chunks[nc++] = len - off; off = len; }
            digest(a, buf, len, chunks, nc, out);
            snprintf(tag, sizeof(tag), "E7FUZZ %s/%d/%zu", dnames[a], c, len);
            hexout(tag, out, dlen[a]);
        }
    }

    /* Fuzz: AES-128/256 ECB + CBC, 8 cases each, 1..16 blocks */
    if (!digests_only)
    for (int klen = 16; klen <= 32; klen += 16) {
        for (int c = 0; c < 8; c++) {
            unsigned char key[32], ivb[16];
            size_t nb = 1 + nx() % 16;
            fill(key, klen); fill(ivb, 16); fill(buf, nb * 16);
            int op = c % 4;
            snprintf(tag, sizeof(tag), "E7FUZZ aes%d/%d/%zu", klen * 8, c, nb);
            if (op == AES_ECB_E || op == AES_ECB_D) aes_ecb(op, key, klen, buf, out, nb);
            else aes_cbc(op, key, klen, ivb, buf, out, nb);
            hexout(tag, out, nb * 16);
        }
    }

    printf("E7KAT-DONE\n");
    return 0;
}
