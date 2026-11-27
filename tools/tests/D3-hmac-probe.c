/*
 * D3 sprint-10 probe: CCHmac SPI + legacy RC4.
 *
 * Sources: SDK Private/CommonCrypto/CommonHMacSPI.h (signatures, CCHmacContext
 * type, CCDigestAlg values from CommonDigestSPI.h), SDK tbd (export names),
 * RFC 2104 (HMAC), published RC4 KSA/PRGA.  Host ground truth for the HMAC
 * SPIs is this host's Apple libcommonCrypto; this host no longer exports
 * CC_RC4/CC_RC4_set_key, so RC4 is checked against an independent reference
 * RC4 in this same probe on both sides (REF lines host-vs-guest identical,
 * RC4 lines guest-only and required to equal REF).
 */
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef CCHmacContext *CCHmacContextRef;
typedef uint32_t CCDigestAlg;
extern CCHmacContextRef CCHmacCreate(CCDigestAlg, const void *, size_t);
extern CCHmacContextRef CCHmacClone(CCHmacContextRef);
extern void CCHmacDestroy(CCHmacContextRef);
extern size_t CCHmacOutputSizeFromRef(CCHmacContextRef);
extern size_t CCHmacOutputSize(CCDigestAlg);
extern void CCHmacOneShot(CCDigestAlg, const void *, size_t,
                          const void *, size_t, void *);

typedef void (*rc4set_fn)(void *, int, const unsigned char *);
typedef void (*rc4_fn)(void *, unsigned long, const unsigned char *,
                       unsigned char *);
static rc4set_fn p_set;
static rc4_fn p_rc4;

static void hex(const char *tag, const unsigned char *p, size_t n) {
    printf("%s ", tag);
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static uint32_t st = 0x12345678u;
static uint32_t rnd(void) {
    st ^= st << 13; st ^= st >> 17; st ^= st << 5; return st;
}
static size_t osize(uint32_t a) {
    size_t n = CCHmacOutputSize(a);
    return n == (size_t)-4305 ? 0 : (n > 64 ? 0 : n);
}

/* Independent reference RC4 (KSA + PRGA) for the REF lines. */
typedef struct { unsigned x, y; unsigned char s[256]; } ref_rc4;
static void ref_set(ref_rc4 *r, const unsigned char *k, int len) {
    r->x = r->y = 0;
    for (unsigned i = 0; i < 256; i++) r->s[i] = (unsigned char)i;
    if (len <= 0) return;
    unsigned j = 0;
    for (unsigned i = 0; i < 256; i++) {
        j = (j + r->s[i] + k[i % (unsigned)len]) & 255;
        unsigned char t = r->s[i]; r->s[i] = r->s[j]; r->s[j] = t;
    }
}
static void ref_crypt(ref_rc4 *r, const unsigned char *in,
                      unsigned char *out, unsigned long n) {
    for (unsigned long i = 0; i < n; i++) {
        r->x = (r->x + 1) & 255;
        r->y = (r->y + r->s[r->x]) & 255;
        unsigned char t = r->s[r->x]; r->s[r->x] = r->s[r->y]; r->s[r->y] = t;
        out[i] = (unsigned char)(in[i] ^
                 r->s[(r->s[r->x] + r->s[r->y]) & 255]);
    }
}

static void rc4_case(const char *tag, const unsigned char *key, int klen,
                     const unsigned char *pt, size_t n) {
    unsigned char ref[600], got[600];
    ref_rc4 r;
    ref_set(&r, key, klen);
    ref_crypt(&r, pt, ref, n);
    char t1[64], t2[64];
    snprintf(t1, sizeof t1, "REF %s", tag);
    hex(t1, ref, n);
    if (p_set && p_rc4) {
        unsigned char ctx[264];
        memset(ctx, 0x5a, sizeof ctx);
        p_set(ctx, klen, key);
        p_rc4(ctx, n, pt, got);
        snprintf(t2, sizeof t2, "RC4 %s", tag);
        hex(t2, got, n);
    }
}

int main(void) {
    setbuf(stdout, NULL);
    void *h = dlopen("/usr/lib/system/libcommonCrypto.dylib", RTLD_NOW);
    if (!h) h = dlopen("/usr/lib/system/libSystem.B.dylib", RTLD_NOW);
    if (h) {
        p_set = (rc4set_fn)dlsym(h, "CC_RC4_set_key");
        p_rc4 = (rc4_fn)dlsym(h, "CC_RC4");
    }

    /* Output size lookup (including the -4305 sentinel for invalid algs). */
    for (uint32_t a = 0; a <= 16; a++)
        printf("OUT %u %zu\n", a, CCHmacOutputSize(a));

    /* Known-answer one-shot HMACs (RFC 2104 construction, host ground truth). */
    const unsigned char key[] = "key";
    const unsigned char data[] = "The quick brown fox";
    static const uint32_t algs[] = {3, 8, 9, 10, 11, 12};
    for (unsigned i = 0; i < sizeof algs / sizeof algs[0]; i++) {
        uint32_t a = algs[i];
        unsigned char o[64];
        memset(o, 0, sizeof o);
        CCHmacOneShot(a, key, 3, data, 19, o);
        char t[32]; snprintf(t, sizeof t, "ONE %u", a);
        hex(t, o, osize(a));

        /* empty key / empty data / long key edge cases */
        static unsigned char bigkey[300];
        for (unsigned j = 0; j < sizeof bigkey; j++) bigkey[j] = (unsigned char)(j * 7 + 1);
        CCHmacOneShot(a, NULL, 0, NULL, 0, o);
        snprintf(t, sizeof t, "EMPTY %u", a); hex(t, o, osize(a));
        CCHmacOneShot(a, bigkey, sizeof bigkey, data, 19, o);
        snprintf(t, sizeof t, "LONGKEY %u", a); hex(t, o, osize(a));
    }

    /* Create / clone / independent update / final / destroy. */
    for (unsigned i = 0; i < sizeof algs / sizeof algs[0]; i++) {
        uint32_t a = algs[i];
        size_t n = osize(a);
        unsigned char o1[64], o2[64], e1[64], e2[64];
        CCHmacContextRef c = CCHmacCreate(a, key, 3);
        if (!c) { printf("CLONE %u NULLCREATE\n", a); continue; }
        printf("OUTREF %u %zu\n", a, CCHmacOutputSizeFromRef(c));
        CCHmacUpdate(c, "first", 5);
        CCHmacContextRef c2 = CCHmacClone(c);
        if (!c2) { printf("CLONE %u NULLCLONE\n", a); CCHmacDestroy(c); continue; }
        CCHmacUpdate(c, "second", 6);
        CCHmacFinal(c, o1);
        CCHmacUpdate(c2, "SECOND", 6);
        CCHmacFinal(c2, o2);
        CCHmacDestroy(c); CCHmacDestroy(c2);
        CCHmacOneShot(a, key, 3, (const unsigned char *)"firstsecond", 11, e1);
        CCHmacOneShot(a, key, 3, (const unsigned char *)"firstSECOND", 11, e2);
        char t[32];
        snprintf(t, sizeof t, "CLONE %u", a);
        hex(t, o1, n); hex(t, o2, n);
        printf("CLONEMATCH %u %d %d\n", a, memcmp(o1, e1, n) == 0,
               memcmp(o2, e2, n) == 0);
    }

    /* Chunked/edge-case differential fuzz: one-shot vs create+update calls.
     * Includes empty updates and block boundaries; 400 cases per digest. */
    static unsigned char kbuf[256], dbuf[700], o1[64], o2[64];
    for (unsigned i = 0; i < sizeof algs / sizeof algs[0]; i++) {
        uint32_t a = algs[i]; size_t n = osize(a);
        unsigned bad = 0;
        for (int t = 0; t < 400; t++) {
            size_t kl = rnd() % 257, dl = rnd() % 701;
            for (size_t j = 0; j < kl; j++) kbuf[j] = (unsigned char)rnd();
            for (size_t j = 0; j < dl; j++) dbuf[j] = (unsigned char)rnd();
            CCHmacOneShot(a, kbuf, kl, dbuf, dl, o1);
            CCHmacContextRef c = CCHmacCreate(a, kbuf, kl);
            size_t off = 0;
            while (off < dl) {
                size_t take = 1 + rnd() % 130;
                if (take > dl - off) take = dl - off;
                CCHmacUpdate(c, dbuf + off, take);
                off += take;
            }
            CCHmacFinal(c, o2); CCHmacDestroy(c);
            if (memcmp(o1, o2, n)) { bad++; if (bad == 1) { printf("FUZZBAD %u %zu %zu\n", a, kl, dl); hex("F1", o1, n); hex("F2", o2, n); } }
        }
        printf("FUZZ %u %u\n", a, bad);
    }

    /* RC4 published known-answer vectors + chunked reference fuzz. */
    rc4_case("KAT1", (const unsigned char *)"Key", 3,
             (const unsigned char *)"Plaintext", 9);
    rc4_case("KAT2", (const unsigned char *)"Wiki", 4,
             (const unsigned char *)"pedia", 5);
    rc4_case("KAT3", (const unsigned char *)"Secret", 6,
             (const unsigned char *)"Attack at dawn", 14);
    if (!p_set || !p_rc4) puts("RC4HOST none");
    for (int t = 0; t < 40; t++) {
        int kl = (int)(rnd() % 257); size_t dl = rnd() % 701;
        if (kl == 0) kl = 1;
        for (int j = 0; j < kl; j++) kbuf[j] = (unsigned char)rnd();
        for (size_t j = 0; j < dl; j++) dbuf[j] = (unsigned char)rnd();
        /* Draw all chunk sizes here, on BOTH sides, so the PRNG state stays
         * in lockstep whether or not the host exports the RC4 symbols. */
        size_t takes[700], nt = 0, off = 0;
        while (off < dl) {
            size_t take = 1 + rnd() % 130;
            if (take > dl - off) take = dl - off;
            takes[nt++] = take; off += take;
        }
        ref_rc4 r; unsigned char ref[700], got[700];
        ref_set(&r, kbuf, kl);
        off = 0;
        for (size_t i = 0; i < nt; i++) {
            ref_crypt(&r, dbuf + off, ref + off, takes[i]); off += takes[i];
        }
        uint32_t h1 = 2166136261u;
        for (size_t j = 0; j < dl; j++) { h1 ^= ref[j]; h1 *= 16777619u; }
        printf("RCREF %d %zu %08x\n", t, dl, h1);
        if (p_set && p_rc4) {
            unsigned char ctx[264]; p_set(ctx, kl, kbuf);
            off = 0;
            for (size_t i = 0; i < nt; i++) {
                p_rc4(ctx, takes[i], dbuf + off, got + off); off += takes[i];
            }
            uint32_t h2 = 2166136261u;
            for (size_t j = 0; j < dl; j++) { h2 ^= got[j]; h2 *= 16777619u; }
            printf("RC4F %d %zu %08x\n", t, dl, h2);
        }
    }
    return 0;
}
