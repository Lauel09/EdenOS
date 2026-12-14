// SPDX-License-Identifier: MPL-2.0
/*
 * C71 differential probe: libcommonCrypto breadth (CCBigNum*I,
 * CCCryptorChaCha20 and ChaCha20-Poly1305 oneshots, CC_MD4/MD5Final,
 * CCCKG/CCCKG2).  One line per check, "c71.<name>=<value>"; outputs are
 * deterministic (ephemeral CKG secrets compared by agreement only).
 * Usage: C71-probe            print all lines
 *        C71-probe --check F  compare generated output with golden F,
 *                               print C71-CHECK PASS/FAIL
 * Library path: $C71_LIB or /usr/lib/system/libcommonCrypto.dylib.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char outbuf[262144];
static size_t outlen;
static void emit(const char *s) {
    size_t n = strlen(s);
    if (outlen + n + 1 < sizeof outbuf) { memcpy(outbuf + outlen, s, n); outlen += n; outbuf[outlen++] = '\n'; outbuf[outlen] = 0; }
}
static void linef(const char *name, const char *val) {
    char buf[1024];
    snprintf(buf, sizeof buf, "c71.%s=%s", name, val);
    emit(buf);
}
static void hex(const unsigned char *p, size_t n, char *dst) {
    static const char *h = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) { dst[2*i] = h[p[i] >> 4]; dst[2*i+1] = h[p[i] & 15]; }
    dst[2*n] = 0;
}
#define HEXBUF(p,n) (hex((p),(n),hexbuf), hexbuf)
static char hexbuf[4096];

static void *lib;
static void *sym(const char *n) { return dlsym(lib, n); }

typedef int (*bignum_i_fn)(void *, void *, uint32_t);
typedef void *(*bn_create_fn)(int *);
typedef void (*bn_free_fn)(void *);
typedef int (*bn_seti_fn)(void *, uint64_t);
typedef char *(*bn_hex_fn)(int *, void *);

static void test_bignum(void) {
    bn_create_fn create = (bn_create_fn)sym("CCCreateBigNum");
    bn_free_fn freeb = (bn_free_fn)sym("CCBigNumFree");
    bn_seti_fn seti = (bn_seti_fn)sym("CCBigNumSetI");
    bn_hex_fn tohex = (bn_hex_fn)sym("CCBigNumToHexString");
    bignum_i_fn addi = (bignum_i_fn)sym("CCBigNumAddI");
    bignum_i_fn subi = (bignum_i_fn)sym("CCBigNumSubI");
    bignum_i_fn muli = (bignum_i_fn)sym("CCBigNumMulI");
    static const struct { uint64_t a; uint32_t i; int op; const char *name; } cases[] = {
        {0, 0, 0, "zero_add0"}, {0, 5, 0, "zero_add5"}, {5, 0, 0, "five_add0"},
        {4294967295ULL, 1, 0, "max32_add1"}, {10, 3, 1, "ten_sub3"},
        {3, 10, 1, "three_sub10"}, {0, 1, 1, "zero_sub1"},
        {7, 6, 2, "seven_mul6"}, {0, 9, 2, "zero_mul9"},
        {4294967295ULL, 4294967295U, 2, "max32_mulmax32"}, {123, 0, 1, "n123_sub0"},
    };
    int st = 0;
    void *b = create(&st), *r = create(&st);
    for (unsigned k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        seti(b, cases[k].a);
        int rc = cases[k].op == 0 ? addi(r, b, cases[k].i)
                 : cases[k].op == 1 ? subi(r, b, cases[k].i) : muli(r, b, cases[k].i);
        char *hx = tohex(&st, r);
        char val[512];
        snprintf(val, sizeof val, "rc=%d,hex=%s", rc, hx ? hx : "(null)");
        linef(cases[k].name, val);
        if (hx) free(hx);
    }
    freeb(b); freeb(r);
}

typedef int (*cha_fn)(const void *, size_t, const void *, size_t, uint32_t,
                      const void *, size_t, void *);
typedef int (*poly_fn)(const void *, size_t, const void *, size_t, const void *,
                       size_t, const void *, size_t, void *, void *, size_t);
typedef int (*polydec_fn)(const void *, size_t, const void *, size_t, const void *,
                          size_t, const void *, size_t, void *, const void *, size_t);

static void test_chacha(void) {
    cha_fn cha = (cha_fn)sym("CCCryptorChaCha20");
    poly_fn enc = (poly_fn)sym("CCCryptorChaCha20Poly1305OneshotEncrypt");
    polydec_fn dec = (polydec_fn)sym("CCCryptorChaCha20Poly1305OneshotDecrypt");
    unsigned char key[32], nonce[12], out[256];
    for (int i = 0; i < 32; i++) key[i] = 0x80 + i;
    unsigned char rn[12] = {0x07,0,0,0,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47};
    memcpy(nonce, rn, 12);
    unsigned char aad[12] = {0x50,0x51,0x52,0x53,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7};
    const char *pt = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    size_t ptlen = strlen(pt);
    char val[1024];
    /* RFC 8439 sec. 2.4.2 vector: key 00..1f, nonce as below, counter 1 */
    int rc;
    unsigned char k2[32]; for (int i = 0; i < 32; i++) k2[i] = i;
    unsigned char n2[12] = {0,0,0,0,0,0,0,0x4a,0,0,0,0};
    memset(out, 0xAA, sizeof out);
    rc = cha(k2, 32, n2, 12, 1, pt, ptlen, out);
    hex(out, ptlen, hexbuf);
    snprintf(val, sizeof val, "rc=%d,ct=%s", rc, hexbuf);
    linef("chacha20_rfc8439", val);
    unsigned char zeros[64]; memset(zeros, 0, sizeof zeros);
    unsigned char zkey[32]; memset(zkey, 0, sizeof zkey);
    unsigned char znonce[12]; memset(znonce, 0, sizeof znonce);
    rc = cha(zkey, 32, znonce, 12, 0, zeros, 64, out);
    hex(out, 64, hexbuf);
    snprintf(val, sizeof val, "rc=%d,ks=%s", rc, hexbuf);
    linef("chacha20_zero_keystream64", val);
    unsigned char longin[1000];
    for (int i = 0; i < 1000; i++) longin[i] = (unsigned char)(i * 7);
    unsigned char buf1000[1000];
    rc = cha(k2, 32, n2, 12, 3, longin, 1000, buf1000);
    hex(buf1000, 1000, hexbuf);
    snprintf(val, sizeof val, "rc=%d,ct=%s", rc, hexbuf);
    linef("chacha20_long1000_counter3", val);
    snprintf(val, sizeof val, "rc=%d", cha(k2, 32, n2, 12, 0, pt, 0, out));
    linef("chacha20_empty", val);
    snprintf(val, sizeof val, "rc=%d", cha(k2, 16, n2, 12, 0, pt, ptlen, out));
    linef("chacha20_klen16", val);
    snprintf(val, sizeof val, "rc=%d", cha(k2, 32, n2, 8, 0, pt, ptlen, out));
    linef("chacha20_nlen8", val);
    snprintf(val, sizeof val, "rc=%d", cha(k2, 32, n2, 16, 0, pt, ptlen, out));
    linef("chacha20_nlen16", val);
    /* Poly1305 AEAD, RFC 8439 sec. A.5 style vector used above */
    unsigned char ct[256], tag[16], back[256];
    rc = enc(key, 32, nonce, 12, aad, 12, pt, ptlen, ct, tag, 16);
    char ctbuf[4096], tagbuf[64];
    hex(ct, ptlen, ctbuf); hex(tag, 16, tagbuf);
    snprintf(val, sizeof val, "rc=%d,ct=%s,tag=%s", rc, ctbuf, tagbuf);
    linef("chacha_poly_rfc8439", val);
    memset(back, 0, sizeof back);
    rc = dec(key, 32, nonce, 12, aad, 12, ct, ptlen, back, tag, 16);
    snprintf(val, sizeof val, "rc=%d,eq=%d", rc, memcmp(back, pt, ptlen) == 0);
    linef("chacha_poly_roundtrip", val);
    unsigned char badtag[16]; memcpy(badtag, tag, 16); badtag[0] ^= 1;
    memset(back, 0xAA, sizeof back);
    rc = dec(key, 32, nonce, 12, aad, 12, ct, ptlen, back, badtag, 16);
    hex(back, ptlen, hexbuf);
    snprintf(val, sizeof val, "rc=%d,out=%s", rc, hexbuf);
    linef("chacha_poly_badtag", val);
    unsigned char etag[16];
    rc = enc(key, 32, nonce, 12, NULL, 0, pt, 0, ct, etag, 16);
    hex(etag, 16, hexbuf);
    snprintf(val, sizeof val, "rc=%d,tag=%s", rc, hexbuf);
    linef("chacha_poly_empty", val);
    snprintf(val, sizeof val, "rc=%d", enc(key, 31, nonce, 12, aad, 12, pt, ptlen, ct, tag, 16));
    linef("chacha_poly_klen31", val);
    snprintf(val, sizeof val, "rc=%d", enc(key, 32, nonce, 11, aad, 12, pt, ptlen, ct, tag, 16));
    linef("chacha_poly_nlen11", val);
    snprintf(val, sizeof val, "rc=%d", enc(key, 32, nonce, 12, aad, 12, pt, ptlen, ct, tag, 8));
    linef("chacha_poly_taglen8", val);
    snprintf(val, sizeof val, "rc=%d", enc(key, 32, nonce, 12, aad, 12, pt, ptlen, ct, tag, 17));
    linef("chacha_poly_taglen17", val);
}

typedef struct { uint32_t A,B,C,D,Nl,Nh,data[16]; uint32_t num; } md4ctx_t;
typedef struct { uint32_t A,B,C,D,Nl,Nh,data[16]; int num; } md5ctx_t;
typedef unsigned char *(*md4_fn)(const void *, uint32_t, unsigned char *);
typedef int (*md4i_fn)(md4ctx_t *); typedef int (*md4u_fn)(md4ctx_t *, const void *, uint32_t);
typedef int (*md4f_fn)(unsigned char *, md4ctx_t *);
typedef int (*md5i_fn)(md5ctx_t *); typedef int (*md5u_fn)(md5ctx_t *, const void *, uint32_t);
typedef int (*md5f_fn)(unsigned char *, md5ctx_t *);

static void test_md4(void) {
    md4_fn md4 = (md4_fn)sym("CC_MD4");
    md4i_fn idi = (md4i_fn)sym("CC_MD4_Init");
    md4u_fn idu = (md4u_fn)sym("CC_MD4_Update");
    md4f_fn idf = (md4f_fn)sym("CC_MD4_Final");
    static const char *msgs[] = {"", "a", "abc", "message digest",
        "abcdefghijklmnopqrstuvwxyz",
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789",
        "12345678901234567890123456789012345678901234567890123456789012345678901234567890"};
    char val[256];
    unsigned char out[16];
    for (int i = 0; i < 7; i++) {
        md4(msgs[i], (uint32_t)strlen(msgs[i]), out);
        char name[32]; snprintf(name, sizeof name, "md4_%d", i);
        linef(name, HEXBUF(out, 16));
        (void)val;
    }
    md4ctx_t c; idi(&c);
    const char *m = msgs[6]; size_t n = strlen(m), off = 0;
    unsigned seed = 12345;
    while (off < n) {
        seed = seed * 1103515245u + 12345u;
        size_t chunk = 1 + ((seed >> 16) % 9);
        if (chunk > n - off) chunk = n - off;
        idu(&c, m + off, (uint32_t)chunk);
        off += chunk;
    }
    idf(out, &c);
    linef("md4_chunked", HEXBUF(out, 16));
    idi(&c); idu(&c, "", 0); idf(out, &c);
    linef("md4_empty_update", HEXBUF(out, 16));
    snprintf(val, sizeof val, "null=%d", md4("abc", 3, NULL) == NULL);
    linef("md4_null_out", val);
    md5i_fn m5i = (md5i_fn)sym("CC_MD5_Init");
    md5u_fn m5u = (md5u_fn)sym("CC_MD5_Update");
    md5f_fn m5f = (md5f_fn)sym("CC_MD5_Final");
    md5f_fn legacy = (md5f_fn)sym("MD5Final");
    md5ctx_t c5; unsigned char o1[16], o2[16];
    m5i(&c5); m5u(&c5, "abc", 3); int r1 = legacy(o1, &c5);
    m5i(&c5); m5u(&c5, "abc", 3); int r2 = m5f(o2, &c5);
    char h1[64]; hex(o1, 16, h1);
    snprintf(val, sizeof val, "rc=%d,cc_rc=%d,eq=%d,md=%s", r1, r2, memcmp(o1,o2,16)==0, h1);
    linef("md5final_legacy", val);
}

/* CKG */
typedef int (*sz2_fn)(size_t, uint32_t);
typedef int (*create_fn)(size_t, uint32_t, void **);
typedef int (*commit_fn)(void *, void *, size_t);
typedef int (*genshare_fn)(void *, const void *, size_t, void *, size_t);
typedef int (*cfin_fn)(void *, const void *, size_t, void *, size_t, void *, size_t, void **);
typedef int (*ofin_fn)(void *, const void *, size_t, void *, size_t, void **);
typedef int (*ecsz_fn)(void *);
typedef int (*eccomp_fn)(void *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *);
static sz2_fn p_com, p_shr, p_opn;
static create_fn p_cc, p_oc;
static commit_fn p_commit;
static genshare_fn p_genshare;
static cfin_fn p_cfin;
static ofin_fn p_ofin;
static eccomp_fn p_comp;
static ecsz_fn p_ecsize, p_ectype;

static int key_point_eq(void *a, void *b) {
    size_t ks1=0, ks2=0, x1=80, y1=80, d1=80, x2=80, y2=80, d2=80;
    unsigned char qx1[80], qy1[80], dd1[80], qx2[80], qy2[80], dd2[80];
    int r1 = p_comp(a, &ks1, qx1, &x1, qy1, &y1, dd1, &d1);
    int r2 = p_comp(b, &ks2, qx2, &x2, qy2, &y2, dd2, &d2);
    return r1 == 0 && r2 == 0 && x1 == x2 && y1 == y2 &&
           memcmp(qx1, qx2, x1) == 0 && memcmp(qy1, qy2, y1) == 0;
}

static void test_ckg1(void) {
    p_com = (sz2_fn)sym("CCCKGGetCommitmentSize");
    p_shr = (sz2_fn)sym("CCCKGGetShareSize");
    p_opn = (sz2_fn)sym("CCCKGGetOpeningSize");
    p_cc = (create_fn)sym("CCCKGContributorCreate");
    p_oc = (create_fn)sym("CCCKGOwnerCreate");
    p_commit = (commit_fn)sym("CCCKGContributorCommit");
    p_genshare = (genshare_fn)sym("CCCKGOwnerGenerateShare");
    p_cfin = (cfin_fn)sym("CCCKGContributorFinish");
    p_ofin = (ofin_fn)sym("CCCKGOwnerFinish");
    p_comp = (eccomp_fn)sym("CCECCryptorGetKeyComponents");
    p_ecsize = (ecsz_fn)sym("CCECGetKeySize");
    p_ectype = (ecsz_fn)sym("CCECGetKeyType");
    char val[512];
    size_t bits_list[] = {192, 224, 256, 384, 521};
    for (unsigned i = 0; i < 5; i++) {
        char name[64];
        snprintf(name, sizeof name, "ckg1_sizes_%zu_10", bits_list[i]);
        snprintf(val, sizeof val, "%d,%d,%d", p_com(bits_list[i], 10),
                 p_shr(bits_list[i], 10), p_opn(bits_list[i], 10));
        linef(name, val);
    }
    snprintf(val, sizeof val, "%d,%d,%d", p_com(224, 12), p_shr(224, 12), p_opn(224, 12));
    linef("ckg1_sizes_224_12", val);
    snprintf(val, sizeof val, "%d,%d,%d", p_com(256, 3), p_shr(256, 3), p_opn(256, 3));
    linef("ckg1_sizes_256_3", val);
    snprintf(val, sizeof val, "%d,%d,%d", p_com(512, 10), p_shr(512, 10), p_opn(512, 10));
    linef("ckg1_sizes_bits512", val);
    snprintf(val, sizeof val, "%d,%d,%d", p_com(256, 99), p_shr(256, 99), p_opn(256, 99));
    linef("ckg1_sizes_alg99", val);
    snprintf(val, sizeof val, "%d,%d,%d", p_com(256, 4), p_shr(256, 4), p_opn(256, 4));
    linef("ckg1_sizes_alg4", val);
    void *ref = (void*)0x1;
    int rc = p_cc(0, 10, &ref);
    snprintf(val, sizeof val, "rc=%d,null=%d", rc, ref == NULL);
    linef("ckg1_create_bits0", val);
    ref = (void*)0x1;
    rc = p_cc(256, 0, &ref);
    snprintf(val, sizeof val, "rc=%d,null=%d", rc, ref == NULL);
    linef("ckg1_create_alg0", val);
    snprintf(val, sizeof val, "rc=%d", p_cc(256, 10, NULL));
    linef("ckg1_create_nullout", val);

    size_t flows[] = {192, 224, 256};
    for (unsigned fi = 0; fi < 3; fi++) {
        size_t bits = flows[fi];
        int cs = p_com(bits, 10), ss = p_shr(bits, 10), os = p_opn(bits, 10);
        void *contrib = NULL, *owner = NULL;
        int r1 = p_cc(bits, 10, &contrib);
        int r2 = p_oc(bits, 10, &owner);
        unsigned char commitment[64], share[256], opening[256], sk1[64], sk2[64];
        memset(sk1, 0xDD, sizeof sk1); memset(sk2, 0xDD, sizeof sk2);
        int r3 = p_commit(contrib, commitment, (size_t)cs);
        int r4 = p_genshare(owner, commitment, (size_t)cs, share, (size_t)ss);
        void *pub = NULL, *priv = NULL;
        int r5 = p_cfin(contrib, share, (size_t)ss, opening, (size_t)os, sk1, 64, &pub);
        int r6 = p_ofin(owner, opening, (size_t)os, sk2, 32, &priv);
        char name[64];
        snprintf(name, sizeof name, "ckg1_flow_%zu", bits);
        snprintf(val, sizeof val,
                 "create=%d,%d,commit=%d,genshare=%d,cfin=%d,ofin=%d,sk_eq32=%d,sk_prefix64_32=%d,pubbits=%d,pubtype=%d,privtype=%d,point_eq=%d",
                 r1, r2, r3, r4, r5, r6, memcmp(sk1, sk2, 32) == 0,
                 memcmp(sk1, sk2, 32) == 0, pub ? p_ecsize(pub) : -1,
                 pub ? p_ectype(pub) : -1, priv ? p_ectype(priv) : -1,
                 (pub && priv) ? key_point_eq(pub, priv) : 0);
        linef(name, val);
        void (*rel)(void *) = (void (*)(void *))sym("CCECCryptorRelease");
        if (pub) rel(pub);
        if (priv) rel(priv);
        ((void (*)(void *))sym("CCCKGContributorDestroy"))(contrib);
        ((void (*)(void *))sym("CCCKGOwnerDestroy"))(owner);
    }

    /* Tamper and error cases at 256/SHA256 */
    {
        int cs = 32, ss = 97, os = 64;
        void *contrib = NULL, *owner = NULL;
        unsigned char commitment[32], share[97], opening[64], sk[32];
        void *pub = NULL, *priv = NULL;
        (void)priv;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner);
        p_commit(contrib, commitment, cs);
        p_genshare(owner, commitment, cs, share, ss);
        unsigned char bad[97]; memcpy(bad, share, ss); bad[10] ^= 1;
        memset(sk, 0xDD, sizeof sk);
        int r = p_cfin(contrib, bad, ss, opening, os, sk, 32, &pub);
        snprintf(val, sizeof val, "rc=%d,pubnull=%d", r, pub == NULL);
        linef("ckg1_cfin_tamper_share_point", val);
    }
    {
        int cs = 32, ss = 97, os = 64;
        void *contrib = NULL, *owner = NULL;
        unsigned char commitment[32], share[97], opening[64], sk1[32], sk2[32];
        void *pub = NULL, *priv = NULL;
        (void)priv;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner);
        p_commit(contrib, commitment, cs);
        p_genshare(owner, commitment, cs, share, ss);
        unsigned char bad[97]; memcpy(bad, share, ss); bad[ss-1] ^= 1;
        int r1 = p_cfin(contrib, bad, ss, opening, os, sk1, 32, &pub);
        int r2 = p_ofin(owner, opening, os, sk2, 32, &priv);
        snprintf(val, sizeof val, "cfin=%d,ofin=%d,sk_eq=%d", r1, r2, memcmp(sk1, sk2, 32) == 0);
        linef("ckg1_tamper_share_tail", val);
    }
    {
        int cs = 32, ss = 97, os = 64;
        void *contrib = NULL, *owner = NULL;
        unsigned char commitment[32], share[97], opening[64], sk1[32], sk2[32];
        void *pub = NULL, *priv = NULL;
        (void)priv;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner);
        p_commit(contrib, commitment, cs);
        p_genshare(owner, commitment, cs, share, ss);
        p_cfin(contrib, share, ss, opening, os, sk1, 32, &pub);
        opening[os-1] ^= 1;
        memset(sk2, 0xDD, sizeof sk2);
        int r = p_ofin(owner, opening, os, sk2, 32, &priv);
        snprintf(val, sizeof val, "rc=%d,privnull=%d,sk_untouched=%d", r, priv == NULL, sk2[0] == 0xDD);
        linef("ckg1_ofin_tamper_opening", val);
    }
    {
        void *contrib = NULL, *owner = NULL;
        unsigned char commitment[32], share[97], opening[64], sk[32];
        void *pub = NULL, *priv = NULL;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner);
        int r_commit_short = p_commit(contrib, commitment, 31);
        int r_commit = p_commit(contrib, commitment, 32);
        int r_commit2 = p_commit(contrib, commitment, 32);
        int r_ofin_early = p_ofin(owner, opening, 64, sk, 32, &priv);
        int r_gen = p_genshare(owner, commitment, 32, share, 97);
        int r_gen2 = p_genshare(owner, commitment, 32, share, 97);
        int r_cfin_shortshare = p_cfin(contrib, share, 96, opening, 64, sk, 32, &pub);
        int r_cfin = p_cfin(contrib, share, 97, opening, 64, sk, 0, &pub);
        int r_cfin2 = p_cfin(contrib, share, 97, opening, 64, sk, 32, &pub);
        snprintf(val, sizeof val,
                 "commit_short=%d,commit=%d,commit2=%d,ofin_early=%d,genshare=%d,genshare2=%d,cfin_shortshare=%d,cfin_sklen0=%d,cfin2=%d",
                 r_commit_short, r_commit, r_commit2, r_ofin_early, r_gen, r_gen2,
                 r_cfin_shortshare, r_cfin, r_cfin2);
        linef("ckg1_sequence", val);
    }
    {
        void *contrib = NULL, *owner = NULL, *c3 = NULL;
        unsigned char commitment[32], share[97], opening[64], sk[32];
        void *pub = NULL;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner); p_cc(256, 10, &c3);
        p_commit(contrib, commitment, 32);
        p_genshare(owner, commitment, 32, share, 97);
        int r_never = p_cfin(c3, share, 97, opening, 64, sk, 32, &pub);
        int r_nullctx = p_commit(NULL, commitment, 32);
        int r_nullbuf = p_commit(c3, NULL, 32);
        snprintf(val, sizeof val, "cfin_never_committed=%d,commit_nullctx=%d,commit_nullbuf_fresh=%d",
                 r_never, r_nullctx, r_nullbuf);
        linef("ckg1_sequence2", val);
    }
    {
        void *contrib = NULL, *owner = NULL;
        unsigned char commitment[32], share[97], opening[64], sk[32];
        void *pub = NULL, *priv = NULL;
        p_cc(256, 10, &contrib); p_oc(256, 10, &owner);
        p_commit(contrib, commitment, 32);
        p_genshare(owner, commitment, 32, share, 97);
        p_cfin(contrib, share, 97, opening, 64, sk, 32, &pub);
        int r_short = p_ofin(owner, opening, 63, sk, 32, &priv);
        snprintf(val, sizeof val, "rc=%d,privnull=%d", r_short, priv == NULL);
        linef("ckg1_ofin_short_opening", val);
    }
}

/* CCKG2 */
typedef int (*sz1_fn)(const void *);
typedef int (*create2_fn)(const void *, void **);
typedef void *(*params_fn)(void);

static void test_ckg2(void) {
    params_fn getparams = (params_fn)sym("CCCKG2ParamsP224Sha256Version2");
    sz1_fn com = (sz1_fn)sym("CCCKG2GetCommitmentSize");
    sz1_fn shr = (sz1_fn)sym("CCCKG2GetShareSize");
    sz1_fn opn = (sz1_fn)sym("CCCKG2GetOpeningSize");
    create2_fn cc = (create2_fn)sym("CCCKG2ContributorCreate");
    create2_fn oc = (create2_fn)sym("CCCKG2OwnerCreate");
    commit_fn commit = (commit_fn)sym("CCCKG2ContributorCommit");
    genshare_fn genshare = (genshare_fn)sym("CCCKG2OwnerGenerateShare");
    cfin_fn cfin = (cfin_fn)sym("CCCKG2ContributorFinish");
    ofin_fn ofin = (ofin_fn)sym("CCCKG2OwnerFinish");
    char val[512];
    void *params = getparams();
    void *params2 = getparams();
    snprintf(val, sizeof val, "nonnull=%d,same=%d", params != NULL, params == params2);
    linef("ckg2_params", val);
    snprintf(val, sizeof val, "%d,%d,%d", com(params), shr(params), opn(params));
    linef("ckg2_sizes", val);
    snprintf(val, sizeof val, "rc=%d", cc(params, NULL));
    linef("ckg2_create_nullout", val);
    int cs = 32, ss = 114, os = 85;
    void *contrib = NULL, *owner = NULL;
    unsigned char commitment[32], share[114], opening[85], sk1[32], sk2[32];
    void *pub = NULL, *priv = NULL;
    int r1 = cc(params, &contrib);
    int r2 = oc(params, &owner);
    int r3 = commit(contrib, commitment, cs);
    int r4 = genshare(owner, commitment, cs, share, ss);
    int r5 = cfin(contrib, share, ss, opening, os, sk1, 32, &pub);
    int r6 = ofin(owner, opening, os, sk2, 32, &priv);
    snprintf(val, sizeof val, "create=%d,%d,commit=%d,genshare=%d,cfin=%d,ofin=%d,sk_eq=%d,pubbits=%d,point_eq=%d",
             r1, r2, r3, r4, r5, r6, memcmp(sk1, sk2, 32) == 0,
             pub ? p_ecsize(pub) : -1, (pub && priv) ? key_point_eq(pub, priv) : 0);
    linef("ckg2_flow", val);
    /* sequence: second commit / genshare */
    {
        void *c = NULL, *o = NULL;
        unsigned char com2[32], sh2[114];
        cc(params, &c); oc(params, &o);
        commit(c, com2, cs);
        int rc2 = commit(c, com2, cs);
        genshare(o, com2, cs, sh2, ss);
        int rg2 = genshare(o, com2, cs, sh2, ss);
        snprintf(val, sizeof val, "commit2=%d,genshare2=%d", rc2, rg2);
        linef("ckg2_sequence", val);
    }
    /* tamper share point */
    {
        void *c = NULL, *o = NULL;
        unsigned char com2[32], sh2[114], op2[85], sk[32];
        void *p2 = NULL;
        cc(params, &c); oc(params, &o);
        commit(c, com2, cs);
        genshare(o, com2, cs, sh2, ss);
        sh2[10] ^= 1;
        int r = cfin(c, sh2, ss, op2, os, sk, 32, &p2);
        snprintf(val, sizeof val, "rc=%d,pubnull=%d", r, p2 == NULL);
        linef("ckg2_cfin_tamper_share_point", val);
    }
    /* tamper share last byte (second point) */
    {
        void *c = NULL, *o = NULL;
        unsigned char com2[32], sh2[114], op2[85], sk[32];
        void *p2 = NULL;
        cc(params, &c); oc(params, &o);
        commit(c, com2, cs);
        genshare(o, com2, cs, sh2, ss);
        sh2[ss-1] ^= 1;
        int r = cfin(c, sh2, ss, op2, os, sk, 32, &p2);
        snprintf(val, sizeof val, "rc=%d,pubnull=%d", r, p2 == NULL);
        linef("ckg2_cfin_tamper_share_last", val);
    }
    /* tamper opening */
    {
        void *c = NULL, *o = NULL;
        unsigned char com2[32], sh2[114], op2[85], sk1_[32], sk2_[32];
        void *p2 = NULL, *pr2 = NULL;
        cc(params, &c); oc(params, &o);
        commit(c, com2, cs);
        genshare(o, com2, cs, sh2, ss);
        cfin(c, sh2, ss, op2, os, sk1_, 32, &p2);
        op2[os-1] ^= 1;
        int r = ofin(o, op2, os, sk2_, 32, &pr2);
        snprintf(val, sizeof val, "rc=%d,privnull=%d", r, pr2 == NULL);
        linef("ckg2_ofin_tamper_opening", val);
    }
}

/* Twin diversification: entropy is split in half; u,v = (t mod (n-1)) + 1. */
static const char *C71_P256_N_HEX =
    "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551";

typedef size_t (*tsz_fn)(void *);
typedef int (*twin_fn)(uint32_t, void *, void *, size_t, void **);

static void *bn_new(void) { return ((void *(*)(int *))sym("CCCreateBigNum"))(NULL); }
static void *bn_from(const void *b, size_t len) {
    return ((void *(*)(int *, const void *, size_t))sym("CCBigNumFromData"))(NULL, b, len);
}
static void bn_free(void *b) { ((void (*)(void *))sym("CCBigNumFree"))(b); }
static int bn_cmp_eq(void *a, void *b) {
    return ((int (*)(const void *, const void *))sym("CCBigNumCompare"))(a, b) == 0;
}
/* got == n mod m, all values as big-endian bytes; m is a bignum. */
static int bn_mod_eq_bytes(const void *got, size_t gotlen, const void *n,
                           size_t nlen, void *m) {
    void *g = bn_from(got, gotlen), *nb = bn_from(n, nlen);
    void *res = bn_new();
    ((int (*)(void *, void *, void *))sym("CCBigNumMod"))(res, nb, m);
    int eq = bn_cmp_eq(g, res);
    bn_free(g); bn_free(nb); bn_free(res);
    return eq;
}
static int bn_mulmod_is1(const void *a, size_t alen, const void *b, size_t blen,
                         const void *m, size_t mlen) {
    void *ab = bn_from(a, alen), *bb = bn_from(b, blen), *mb = bn_from(m, mlen);
    void *res = bn_new();
    ((int (*)(void *, void *, void *, void *))sym("CCBigNumMulMod"))(res, ab, bb, mb);
    int one = ((int (*)(const void *, uint32_t))sym("CCBigNumCompareI"))(res, 1) == 0;
    bn_free(ab); bn_free(bb); bn_free(mb); bn_free(res);
    return one;
}

static void test_twin(void) {
    void *(*ecgen)(size_t, void **, void **) = (void *(*)(size_t, void **, void **))sym("CCECCryptorGeneratePair");
    int (*fromd)(size_t, uint8_t *, size_t, uint8_t *, size_t, void **) =
        (int (*)(size_t, uint8_t *, size_t, uint8_t *, size_t, void **))sym("CCECCryptorCreateFromData");
    int (*comp)(void *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *) =
        (int (*)(void *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *))sym("CCECCryptorGetKeyComponents");
    int (*getsz)(void *) = (int (*)(void *))sym("CCECGetKeySize");
    int (*gettype)(void *) = (int (*)(void *))sym("CCECGetKeyType");
    tsz_fn tsz = (tsz_fn)sym("CCECCryptorTwinDiversifyEntropySize");
    twin_fn twin = (twin_fn)sym("CCECCryptorTwinDiversifyKey");
    char val[512];
    unsigned char ent[256];
    for (int i = 0; i < 256; i++) ent[i] = (unsigned char)i;
    unsigned char gx[32], gy[32];
    const char *gxs = "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296";
    const char *gys = "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5";
    for (int i = 0; i < 32; i++) { unsigned v; sscanf(gxs + 2*i, "%2x", &v); gx[i] = (unsigned char)v; sscanf(gys + 2*i, "%2x", &v); gy[i] = (unsigned char)v; }
    void *pub = NULL;
    fromd(256, gx, 32, gy, 32, &pub);
    void *out = NULL;
    int rc = twin(0, pub, ent, 80, &out);
    size_t ks = 0, xl = 66, yl = 66, dl = 0;
    unsigned char x[66], y[66];
    if (out) comp(out, &ks, x, &xl, y, &yl, NULL, &dl);
    hex(x, xl, hexbuf);
    snprintf(val, sizeof val, "rc=%d,type=%d,bits=%d,x=%s", rc, out ? gettype(out) : -1,
             out ? getsz(out) : -1, hexbuf);
    linef("twin_public_p256_e80", val);
    ((void (*)(void *))sym("CCECCryptorRelease"))(out);
    out = NULL;
    rc = twin(0, pub, ent, 82, &out);
    xl = 66; yl = 66;
    if (out) comp(out, &ks, x, &xl, y, &yl, NULL, &dl);
    hex(x, xl, hexbuf);
    snprintf(val, sizeof val, "rc=%d,x=%s", rc, hexbuf);
    linef("twin_public_p256_e82", val);
    ((void (*)(void *))sym("CCECCryptorRelease"))(out);
    out = NULL;
    rc = twin(0, pub, ent, 160, &out);
    xl = 66; yl = 66;
    if (out) comp(out, &ks, x, &xl, y, &yl, NULL, &dl);
    hex(x, xl, hexbuf);
    snprintf(val, sizeof val, "rc=%d,x=%s", rc, hexbuf);
    linef("twin_public_p256_e160", val);
    ((void (*)(void *))sym("CCECCryptorRelease"))(out);
    snprintf(val, sizeof val, "rc79=%d,rc81=%d,rc0=%d",
             twin(0, pub, ent, 79, &out), twin(0, pub, ent, 81, &out),
             twin(0, pub, ent, 0, &out));
    linef("twin_public_bad_entropy", val);
    snprintf(val, sizeof val, "rc=%d", twin(99, pub, ent, 80, &out));
    linef("twin_bad_keytype", val);
    void *p384 = NULL, *q384 = NULL, *p521 = NULL, *q521 = NULL, *p256 = NULL, *q256 = NULL;
    ecgen(384, &p384, &q384);
    ecgen(521, &p521, &q521);
    ecgen(256, &p256, &q256);
    snprintf(val, sizeof val, "p256pub=%zu,p256priv=%zu,p384pub=%zu,p384priv=%zu,p521pub=%zu,p521priv=%zu",
             tsz(p256), tsz(q256), tsz(p384), tsz(q384), tsz(p521), tsz(q521));
    linef("twin_entropy_sizes", val);
    /* Private: expected d' = (d*u + v) mod n checked with CCBigNum. */
    {
        size_t ks2 = 0, xl2 = 66, yl2 = 66, dl2 = 80;
        unsigned char dbuf[80], x2[66], y2[66];
        comp(q256, &ks2, x2, &xl2, y2, &yl2, dbuf, &dl2);
        unsigned char nbuf[32];
        for (int i = 0; i < 32; i++) { unsigned v; sscanf(C71_P256_N_HEX + 2*i, "%2x", &v); nbuf[i] = (unsigned char)v; }
        void *n_bn = ((void *(*)(int *, const void *, size_t))sym("CCBigNumFromData"))(NULL, nbuf, 32);
        void *nm1 = ((void *(*)(int *))sym("CCCreateBigNum"))(NULL);
        ((int (*)(void *, const void *, uint32_t))sym("CCBigNumSubI"))(nm1, n_bn, 1);
        void *u0 = bn_from(ent, 40), *v0 = bn_from(ent + 40, 40);
        void *u = bn_new(), *v = bn_new(), *t = bn_new();
        ((int (*)(void *, void *, void *))sym("CCBigNumMod"))(t, u0, nm1);
        ((int (*)(void *, const void *, uint32_t))sym("CCBigNumAddI"))(u, t, 1);
        ((int (*)(void *, void *, void *))sym("CCBigNumMod"))(t, v0, nm1);
        ((int (*)(void *, const void *, uint32_t))sym("CCBigNumAddI"))(v, t, 1);
        void *d_bn = bn_from(dbuf, dl2);
        void *want = bn_new(), *want2 = bn_new();
        ((int (*)(void *, void *, void *))sym("CCBigNumMul"))(want, d_bn, u);
        ((int (*)(void *, void *, void *))sym("CCBigNumAdd"))(want2, want, v);
        ((int (*)(void *, void *, void *))sym("CCBigNumMod"))(want, want2, n_bn);
        ((void (*)(void *))sym("CCBigNumFree"))(want2);
        want2 = want;
        out = NULL;
        int trc = twin(1, q256, ent, 80, &out);
        size_t ks3 = 0, xl3 = 66, yl3 = 66, dl3 = 80;
        unsigned char x3[66], y3[66], d3[80];
        int crc = out ? comp(out, &ks3, x3, &xl3, y3, &yl3, d3, &dl3) : -1;
        int eq = out ? (((int (*)(const void *, const void *))sym("CCBigNumCompare"))(
                           ((void *(*)(int *, const void *, size_t))sym("CCBigNumFromData"))(NULL, d3, dl3), want2) == 0) : -1;
        snprintf(val, sizeof val, "rc=%d,comp=%d,type=%d,bits=%d,d_eq=%d", trc, crc,
                 out ? gettype(out) : -1, out ? getsz(out) : -1, eq);
        linef("twin_private_p256_e80", val);
        ((void (*)(void *))sym("CCECCryptorRelease"))(out);
    }
}

/* RSA CRT components (SDK Private/CommonCrypto/CommonRSACryptorSPI.h). */
static void test_rsa_crt(void) {
    int (*gen)(size_t, uint32_t, void **, void **) = (int (*)(size_t, uint32_t, void **, void **))sym("CCRSACryptorGeneratePair");
    int (*comp)(void *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *) =
        (int (*)(void *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *))sym("CCRSAGetKeyComponents");
    int (*crtsz)(void *, size_t *, size_t *, size_t *) = (int (*)(void *, size_t *, size_t *, size_t *))sym("CCRSAGetCRTComponentsSizes");
    int (*crt)(void *, void *, size_t, void *, size_t, void *, size_t) =
        (int (*)(void *, void *, size_t, void *, size_t, void *, size_t))sym("CCRSAGetCRTComponents");
    char val[512];
    void *pub = NULL, *priv = NULL;
    int rc = gen(1024, 65537, &pub, &priv);
    if (rc) { linef("rsa_crt", "gen_failed"); return; }
    size_t ds = 0, dqs = 0, qis = 0;
    rc = crtsz(priv, &ds, &dqs, &qis);
    unsigned char dp[128], dq[128], qi[128];
    memset(dp, 0, sizeof dp); memset(dq, 0, sizeof dq); memset(qi, 0, sizeof qi);
    int rc2 = crt(priv, dp, ds, dq, dqs, qi, qis);
    unsigned char n[256], e[256], p_[256], q_[256];
    size_t nl = 256, el = 256, pl = 256, ql = 256;
    comp(priv, n, &nl, e, &el, p_, &pl, q_, &ql);
    void *pbn0 = bn_from(p_, pl), *qbn0 = bn_from(q_, ql);
    void *pm1bn = bn_new(), *qm1bn = bn_new();
    ((int (*)(void *, const void *, uint32_t))sym("CCBigNumSubI"))(pm1bn, pbn0, 1);
    ((int (*)(void *, const void *, uint32_t))sym("CCBigNumSubI"))(qm1bn, qbn0, 1);
    int dp_ok = bn_mod_eq_bytes(dp, ds, e, el, pm1bn);
    int dq_ok = bn_mod_eq_bytes(dq, dqs, e, el, qm1bn);
    int qi_ok = bn_mulmod_is1(q_, ql, qi, qis, p_, pl);
    snprintf(val, sizeof val, "sizes=%zu,%zu,%zu,sz_rc=%d,crt_rc=%d,dp_ok=%d,dq_ok=%d,qinv_ok=%d",
             ds, dqs, qis, rc, rc2, dp_ok, dq_ok, qi_ok);
    linef("rsa_crt", val);
    snprintf(val, sizeof val, "smallbuf=%d", crt(priv, dp, 4, dq, dqs, qi, qis));
    linef("rsa_crt_smallbuf", val);
    snprintf(val, sizeof val, "pubkey=%d", crt(pub, dp, ds, dq, dqs, qi, qis));
    linef("rsa_crt_pubkey", val);
    size_t a = 111, b = 222, c = 333;
    int prc = crtsz(pub, &a, &b, &c);
    snprintf(val, sizeof val, "rc=%d,sizes=%zu,%zu,%zu", prc, a, b, c);
    linef("rsa_crt_sizes_pubkey", val);
    unsigned char dp2[160];
    memset(dp2, 0, sizeof dp2);
    int brc = crt(priv, dp2, ds + 10, dq, dqs + 10, qi, qis + 10);
    snprintf(val, sizeof val, "rc=%d,prefix_eq=%d", brc, memcmp(dp2, dp, ds) == 0);
    linef("rsa_crt_bigbuf", val);
}

/* Cryptor SPI: IV, raw data blocks, caller memory, stateful GCM
 * (SDK Private/CommonCrypto/CommonCryptorSPI.h; NIST SP 800-38D). */
static void test_cryptor_spi(void) {
    typedef void *ref_t;
    int (*wm)(unsigned, unsigned, unsigned, unsigned, const void *, const void *,
              unsigned long, const void *, unsigned long, int, unsigned, ref_t *) =
        (int (*)(unsigned, unsigned, unsigned, unsigned, const void *, const void *,
                 unsigned long, const void *, unsigned long, int, unsigned, ref_t *))
            sym("CCCryptorCreateWithMode");
    int (*getiv)(ref_t, void *) = (int (*)(ref_t, void *))sym("CCCryptorGetIV");
    int (*edb)(ref_t, const void *, const void *, size_t, void *) =
        (int (*)(ref_t, const void *, const void *, size_t, void *))sym("CCCryptorEncryptDataBlock");
    int (*ddb)(ref_t, const void *, const void *, size_t, void *) =
        (int (*)(ref_t, const void *, const void *, size_t, void *))sym("CCCryptorDecryptDataBlock");
    int (*cfd)(unsigned, unsigned, unsigned, const void *, unsigned long, const void *,
               const void *, size_t, ref_t *, size_t *) =
        (int (*)(unsigned, unsigned, unsigned, const void *, unsigned long, const void *,
                 const void *, size_t, ref_t *, size_t *))sym("CCCryptorCreateFromData");
    int (*cfdwm)(unsigned, unsigned, unsigned, unsigned, const void *, const void *,
                 unsigned long, const void *, unsigned long, int, unsigned,
                 const void *, size_t, ref_t *, size_t *) =
        (int (*)(unsigned, unsigned, unsigned, unsigned, const void *, const void *,
                 unsigned long, const void *, unsigned long, int, unsigned,
                 const void *, size_t, ref_t *, size_t *))sym("CCCryptorCreateFromDataWithMode");
    int (*upd)(ref_t, const void *, size_t, void *, size_t, size_t *) =
        (int (*)(ref_t, const void *, size_t, void *, size_t, size_t *))sym("CCCryptorUpdate");
    int (*fin)(ref_t, void *, size_t, size_t *) =
        (int (*)(ref_t, void *, size_t, size_t *))sym("CCCryptorFinal");
    int (*rel)(ref_t) = (int (*)(ref_t))sym("CCCryptorRelease");
    int (*addp)(ref_t, uint32_t, const void *, size_t) =
        (int (*)(ref_t, uint32_t, const void *, size_t))sym("CCCryptorAddParameter");
    int (*getp)(ref_t, uint32_t, void *, size_t *) =
        (int (*)(ref_t, uint32_t, void *, size_t *))sym("CCCryptorGetParameter");
    int (*addiv)(ref_t, const void *, size_t) =
        (int (*)(ref_t, const void *, size_t))sym("CCCryptorGCMAddIV");
    int (*setiv)(ref_t, const void *, size_t) =
        (int (*)(ref_t, const void *, size_t))sym("CCCryptorGCMSetIV");
    int (*aad)(ref_t, const void *, size_t) =
        (int (*)(ref_t, const void *, size_t))sym("CCCryptorGCMAddAAD");
    int (*genc)(ref_t, const void *, size_t, void *) =
        (int (*)(ref_t, const void *, size_t, void *))sym("CCCryptorGCMEncrypt");
    int (*gdec)(ref_t, const void *, size_t, void *) =
        (int (*)(ref_t, const void *, size_t, void *))sym("CCCryptorGCMDecrypt");
    int (*gfin)(ref_t, void *, size_t *) =
        (int (*)(ref_t, void *, size_t *))sym("CCCryptorGCMFinal");
    int (*gfin2)(ref_t, void *, size_t) =
        (int (*)(ref_t, void *, size_t))sym("CCCryptorGCMFinalize");
    int (*greset)(ref_t) = (int (*)(ref_t))sym("CCCryptorGCMReset");
    int (*gcm)(unsigned, unsigned, const void *, unsigned long, const void *,
               unsigned long, const void *, unsigned long, const void *,
               unsigned long, void *, void *, unsigned long *) =
        (int (*)(unsigned, unsigned, const void *, unsigned long, const void *,
                 unsigned long, const void *, unsigned long, const void *,
                 unsigned long, void *, void *, unsigned long *))sym("CCCryptorGCM");

    unsigned char key[32], iv[16], pt[64], out[64], out2[64], tag[32], tag2[32];
    for (int i = 0; i < 32; i++) key[i] = (unsigned char)(0x10 + i);
    for (int i = 0; i < 16; i++) iv[i] = (unsigned char)i;
    for (int i = 0; i < 64; i++) pt[i] = (unsigned char)(0x80 + i);
    char val[1024];
    ref_t r = NULL;
    size_t moved = 0, tl;
    int rc;

    rc = wm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    upd(r, pt, 16, out, 64, &moved);
    memset(tag, 0xAA, 16);
    int grc = getiv(r, tag);
    snprintf(val, sizeof val, "rc=%d,iv=%s", grc, HEXBUF(tag, 16));
    linef("getiv_cbc_after_update", val);
    rel(r);

    rc = wm(0, 4, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    upd(r, pt, 16, out, 64, &moved);
    memset(tag, 0xAA, 16);
    grc = getiv(r, tag);
    snprintf(val, sizeof val, "rc=%d,iv=%s", grc, HEXBUF(tag, 16));
    linef("getiv_ctr", val);
    rel(r);

    rc = wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    memset(tag, 0xAA, 16);
    grc = getiv(r, tag);
    snprintf(val, sizeof val, "rc=%d", grc);
    linef("getiv_gcm", val);
    rel(r);

    rc = wm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    memset(out, 0xAA, 32);
    rc = edb(r, NULL, pt, 16, out);
    memset(tag, 0xAA, 16);
    grc = getiv(r, tag);
    upd(r, pt, 16, out2, 64, &moved);
    {
        char h1[256], h2[256], h3[256];
        hex(out, 16, h1); hex(tag, 16, h2); hex(out2, 16, h3);
        snprintf(val, sizeof val, "rc=%d,out=%s,iv=%s,next=%s", rc, h1, h2, h3);
    }
    linef("encryptdatablock_cbc", val);
    rel(r);

    rc = wm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    snprintf(val, sizeof val, "len15=%d,len32_rc=%d", edb(r, NULL, pt, 15, out),
             edb(r, NULL, pt, 32, out));
    linef("encryptdatablock_lengths", val);
    snprintf(val, sizeof val, "withiv=%d", edb(r, iv, pt, 16, out));
    linef("encryptdatablock_with_iv", val);
    snprintf(val, sizeof val, "blocks=%s", HEXBUF(out, 32));
    linef("encryptdatablock_two_blocks", val);
    rel(r);
    r = NULL;
    wm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    rc = ddb(r, NULL, out, 32, out2);
    snprintf(val, sizeof val, "rc=%d,eq=%d", rc, memcmp(out2, pt, 32) == 0);
    linef("decryptdatablock_roundtrip", val);
    rel(r);

    {
        unsigned char mem[128];
        memset(mem, 0, sizeof mem);
        size_t used = 0xAA;
        r = NULL;
        rc = cfd(0, 0, 1, key, 32, iv, mem, 0, &r, &used);
        snprintf(val, sizeof val, "len0=%d,used=%zu,refnull=%d", rc, used, r == NULL);
        linef("createfromdata_small", val);
        r = NULL; used = 0xAA;
        rc = cfd(0, 0, 1, key, 32, iv, mem, 128, &r, &used);
        int urc = r ? upd(r, pt, 16, out, 64, &moved) : -1;
        snprintf(val, sizeof val, "len128=%d,used=%zu,upd=%d,out=%s", rc, used, urc,
                 HEXBUF(out, 16));
        linef("createfromdata_ok", val);
        if (r) rel(r);
        used = 0xAA; r = NULL;
        rc = cfd(0, 0, 1, key, 32, iv, NULL, 16, &r, &used);
        snprintf(val, sizeof val, "nulldata=%d,used=%zu", rc, used);
        linef("createfromdata_nulldata", val);
        r = NULL; used = 0xAA;
        rc = cfdwm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, mem, 0, &r, &used);
        snprintf(val, sizeof val, "len0=%d,used=%zu,refnull=%d", rc, used, r == NULL);
        linef("createfromdatawithmode_small", val);
        r = NULL; used = 0xAA;
        rc = cfdwm(0, 2, 0, 0, iv, key, 32, NULL, 0, 0, 0, mem, 128, &r, &used);
        snprintf(val, sizeof val, "len128=%d,used=%zu", rc, used);
        linef("createfromdatawithmode_ok", val);
        if (r) rel(r);
    }

    /* Stateful GCM: setIV/AAD/update/final through the CCCryptorRef. */
    rc = wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    snprintf(val, sizeof val, "create=%d", rc);
    linef("gcm_create", val);
    snprintf(val, sizeof val, "upd_before_iv=%d", upd(r, pt, 16, out, 64, &moved));
    linef("gcm_update_before_iv", val);
    snprintf(val, sizeof val, "aad_before_iv=%d", aad(r, pt, 4));
    linef("gcm_aad_before_iv", val);
    snprintf(val, sizeof val, "setiv=%d", setiv(r, iv, 12));
    linef("gcm_setiv", val);
    snprintf(val, sizeof val, "setiv_twice=%d", setiv(r, iv, 12));
    linef("gcm_setiv_twice", val);
    snprintf(val, sizeof val, "aad=%d", aad(r, pt, 4));
    linef("gcm_aad", val);
    snprintf(val, sizeof val, "setiv_after_aad=%d", setiv(r, iv, 12));
    linef("gcm_setiv_after_aad", val);
    rc = upd(r, pt + 4, 32, out, 64, &moved);
    snprintf(val, sizeof val, "rc=%d,moved=%zu,ct=%s", rc, moved, HEXBUF(out, 32));
    linef("gcm_update", val);
    rc = fin(r, out + moved, 64, &moved);
    snprintf(val, sizeof val, "rc=%d,moved=%zu", rc, moved);
    linef("gcm_final", val);
    tl = 16;
    memset(tag, 0xAA, 16);
    rc = gfin(r, tag, &tl);
    snprintf(val, sizeof val, "rc=%d,tl=%zu,tag=%s", rc, tl, HEXBUF(tag, 16));
    linef("gcm_tag", val);
    snprintf(val, sizeof val, "enc_after_final=%d", genc(r, pt, 16, out));
    linef("gcm_enc_after_final", val);
    tl = 16;
    snprintf(val, sizeof val, "final_twice=%d", gfin(r, tag2, &tl));
    linef("gcm_final_twice", val);
    tl = 16;
    snprintf(val, sizeof val, "getp_tag=%d", getp(r, 4, tag2, &tl));
    linef("gcm_getparameter_tag", val);
    snprintf(val, sizeof val, "addp_iv_twice=%d", addp(r, 0, iv, 12));
    linef("gcm_addparameter_iv_twice", val);
    rel(r);

    /* AddParameter AAD chunks equal one concatenated AAD. */
    {
        unsigned char t1[16], t2[16];
        size_t l1 = 16, l2 = 16;
        r = NULL;
        wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
        addp(r, 0, iv, 12);
        addp(r, 1, pt, 4); addp(r, 1, pt + 4, 6);
        upd(r, pt + 16, 32, out, 64, &moved);
        gfin(r, t1, &l1);
        rel(r);
        r = NULL;
        wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
        addp(r, 0, iv, 12);
        addp(r, 1, pt, 10);
        upd(r, pt + 16, 32, out, 64, &moved);
        gfin(r, t2, &l2);
        rel(r);
        snprintf(val, sizeof val, "eq=%d,tag=%s", memcmp(t1, t2, 16) == 0, HEXBUF(t2, 16));
        linef("gcm_addparameter_aad_chunks", val);
    }

    /* AddParameter IV with an 8-byte IV is accepted (legacy path). */
    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    snprintf(val, sizeof val, "iv8=%d", addp(r, 0, iv, 8));
    linef("gcm_addparameter_iv8", val);
    rel(r);

    /* Chunked update must equal one-shot update. */
    {
        unsigned char c1[32], c2[32];
        r = NULL;
        wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
        setiv(r, iv, 12);
        upd(r, pt, 7, c1, 64, &moved);
        upd(r, pt + 7, 25, c1 + 7, 64, &moved);
        rel(r);
        r = NULL;
        wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
        setiv(r, iv, 12);
        upd(r, pt, 32, c2, 64, &moved);
        rel(r);
        snprintf(val, sizeof val, "eq=%d,ct=%s", memcmp(c1, c2, 32) == 0, HEXBUF(c1, 32));
        linef("gcm_chunked_update", val);
    }

    /* Legacy AddIV path (each call reprocesses the whole IV). */
    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    rc = addiv(r, iv, 12);
    aad(r, pt, 4);
    genc(r, pt + 4, 32, out);
    tl = 16;
    gfin(r, tag, &tl);
    snprintf(val, sizeof val, "rc=%d,tag=%s", rc, HEXBUF(tag, 16));
    linef("gcm_addiv_path", val);
    rel(r);
    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    addiv(r, iv, 6); addiv(r, iv + 6, 6);
    upd(r, pt, 32, out, 64, &moved);
    tl = 16;
    gfin(r, tag, &tl);
    snprintf(val, sizeof val, "tag66=%s", HEXBUF(tag, 16));
    linef("gcm_addiv_twice", val);
    rel(r);

    /* SetIV length rules; reset then decrypt and verify. */
    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    snprintf(val, sizeof val, "iv8=%d,iv16=%d", setiv(r, iv, 8), setiv(r, iv, 16));
    linef("gcm_setiv_lengths", val);
    rel(r);

    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    setiv(r, iv, 12);
    aad(r, pt, 4);
    genc(r, pt + 4, 32, out);
    tl = 16;
    gfin(r, tag, &tl);
    snprintf(val, sizeof val, "reset=%d", greset(r));
    linef("gcm_reset", val);
    setiv(r, iv, 12);
    aad(r, pt, 4);
    gdec(r, out, 32, out2);
    snprintf(val, sizeof val, "dec_eq=%d,fin_good=%d", memcmp(out2, pt + 4, 32) == 0,
             gfin2(r, tag, 16));
    linef("gcm_decrypt_finalize", val);
    rel(r);

    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    setiv(r, iv, 12);
    aad(r, pt, 4);
    gdec(r, out, 32, out2);
    tag[0] ^= 1;
    snprintf(val, sizeof val, "fin_bad=%d", gfin2(r, tag, 16));
    linef("gcm_decrypt_finalize_bad", val);
    rel(r);

    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    setiv(r, iv, 12);
    upd(r, pt, 32, out, 64, &moved);
    tl = 16;
    gfin2(r, tag, 16);
    snprintf(val, sizeof val, "fin2_twice=%d", gfin2(r, tag, 16));
    linef("gcm_finalize_twice", val);
    rel(r);

    r = NULL;
    wm(0, 11, 0, 0, iv, key, 32, NULL, 0, 0, 0, &r);
    setiv(r, iv, 12);
    upd(r, pt, 32, out, 64, &moved);
    snprintf(val, sizeof val, "small_out=%d,moved=%zu", upd(r, pt, 32, out, 8, &moved), moved);
    linef("gcm_update_small_out", val);
    rel(r);

    /* Deprecated one-shot CCCryptorGCM. */
    {
        unsigned char t[32];
        unsigned long ul;
        ul = 16; memset(t, 0xAA, 32);
        rc = gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, t, &ul);
        {
            char h1[256], h2[256];
            hex(out, 32, h1); hex(t, 16, h2);
            snprintf(val, sizeof val, "rc=%d,tl=%lu,ct=%s,tag=%s", rc, ul, h1, h2);
        }
        linef("gcm_oneshot_full", val);
        ul = 0; memset(t, 0xAA, 32); memset(out2, 0xAA, 32);
        rc = gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out2, t, &ul);
        {
            char h1[256], h2[256];
            hex(out2, 8, h1); hex(t, 8, h2);
            snprintf(val, sizeof val, "rc=%d,tl=%lu,ct=%s,tag0=%s", rc, ul, h1, h2);
        }
        linef("gcm_oneshot_tag0", val);
        ul = 8; memset(t, 0xAA, 32);
        rc = gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, t, &ul);
        snprintf(val, sizeof val, "rc=%d,tl=%lu,tag8=%s", rc, ul, HEXBUF(t, 8));
        linef("gcm_oneshot_tag8", val);
        ul = 20; memset(t, 0xAA, 32);
        rc = gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, t, &ul);
        snprintf(val, sizeof val, "rc=%d,tl=%lu,tag16=%s", rc, ul, HEXBUF(t, 16));
        linef("gcm_oneshot_tag20", val);
        memset(t, 0xAA, 32); ul = 16;
        rc = gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, t, &ul);
        memset(t, 0xAA, 32); ul = 16;
        rc = gcm(1, 0, key, 32, iv, 12, pt, 4, out, 32, out2, t, &ul);
        snprintf(val, sizeof val, "rc=%d,pt_eq=%d,tagbuf=%s", rc, memcmp(out2, pt + 4, 32) == 0,
                 HEXBUF(t, 16));
        linef("gcm_oneshot_decrypt", val);
        t[0] ^= 1; ul = 16;
        rc = gcm(1, 0, key, 32, iv, 12, pt, 4, out, 32, out2, t, &ul);
        snprintf(val, sizeof val, "rc=%d", rc);
        linef("gcm_oneshot_decrypt_badtag", val);
        ul = 16;
        rc = gcm(0, 0, key, 32, iv, 8, pt, 4, pt + 4, 32, out, t, &ul);
        snprintf(val, sizeof val, "rc=%d", rc);
        linef("gcm_oneshot_iv8", val);
        snprintf(val, sizeof val, "nulls=%d,%d,%d,%d",
                 gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, t, NULL),
                 gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, out, NULL, &ul),
                 gcm(0, 0, NULL, 32, iv, 12, pt, 4, pt + 4, 32, out, t, &ul),
                 gcm(0, 0, key, 32, iv, 12, pt, 4, pt + 4, 32, NULL, t, &ul));
        linef("gcm_oneshot_nulls", val);
    }
}

/* CommonNumerics CRC family (Private/CommonCrypto/CommonCRC.h). */
static void test_cn_crc(void) {
    typedef uint32_t (*crc_fn)(uint32_t, const void *, size_t, uint64_t *);
    typedef uint32_t (*init_fn)(uint32_t, void **);
    typedef uint32_t (*upd_fn)(void *, const void *, size_t);
    typedef uint32_t (*fin_fn)(void *, uint64_t *);
    typedef uint32_t (*rel_fn)(void *);
    crc_fn crc = (crc_fn)sym("CNCRC");
    init_fn init = (init_fn)sym("CNCRCInit");
    upd_fn upd = (upd_fn)sym("CNCRCUpdate");
    fin_fn fin = (fin_fn)sym("CNCRCFinal");
    rel_fn rel = (rel_fn)sym("CNCRCRelease");
    const char *check = "123456789";
    unsigned char bin[32];
    for (int i = 0; i < 32; i++) bin[i] = (unsigned char)(i * 7 + 1);
    static const uint32_t algs[] = {10, 12, 13, 14, 20, 21, 22, 23, 25, 26, 27, 28,
                                    29, 30, 40, 41, 42, 43, 44, 45, 46, 60};
    char val[128];
    for (unsigned i = 0; i < sizeof algs / sizeof algs[0]; i++) {
        uint64_t res = 0;
        uint32_t rc = crc(algs[i], check, 9, &res);
        snprintf(val, sizeof val, "rc=%d,res=%016llx", (int32_t)rc, (unsigned long long)res);
        char name[64];
        snprintf(name, sizeof name, "cncrc.%u", algs[i]);
        linef(name, val);
    }
    {
        uint64_t res = 0;
        uint32_t rc = crc(31, check, 9, &res);
        snprintf(val, sizeof val, "rc=%d", (int32_t)rc);
        linef("cncrc.unimplemented", val);
    }
    {
        void *r = NULL;
        uint32_t irc = init(41, &r);
        upd(r, bin, 4); upd(r, bin + 4, 5); upd(r, bin + 9, 23);
        uint64_t cres = 0;
        uint32_t frc = fin(r, &cres);
        uint64_t ores = 0;
        crc(41, bin, 32, &ores);
        uint32_t rrc = rel(r);
        snprintf(val, sizeof val, "init=%d,fin=%d,rel=%d,eq=%d,res=%016llx",
                 (int32_t)irc, (int32_t)frc, (int32_t)rrc, cres == ores,
                 (unsigned long long)cres);
        linef("cncrc.chunked_41", val);
    }
}

/* CommonNumerics baseXX encoder family (Private/CommonCrypto/CommonBaseXX.h). */
static void test_cn_encode(void) {
    typedef uint32_t (*en_fn)(uint32_t, uint32_t, const void *, size_t, void *, size_t *);
    typedef uint32_t (*create_fn)(uint32_t, uint32_t, void **);
    typedef uint32_t (*custom_fn)(const void *, uint8_t, const void *, char, uint32_t, void **);
    typedef size_t (*olen_enc_fn)(uint32_t, uint32_t, size_t);
    typedef size_t (*olen_ref_fn)(void *, size_t);
    typedef uint32_t (*bs_fn)(uint32_t, size_t *, size_t *);
    typedef uint32_t (*bsref_fn)(void *, size_t *, size_t *);
    typedef uint32_t (*upd_fn)(void *, const void *, size_t, void *, size_t *);
    typedef uint32_t (*fin_fn)(void *, void *, size_t *);
    typedef uint32_t (*rel_fn)(void **);
    en_fn en = (en_fn)sym("CNEncode");
    create_fn create = (create_fn)sym("CNEncoderCreate");
    custom_fn custom = (custom_fn)sym("CNEncoderCreateCustom");
    olen_enc_fn olen_enc = (olen_enc_fn)sym("CNEncoderGetOutputLengthFromEncoding");
    olen_ref_fn olen_ref = (olen_ref_fn)sym("CNEncoderGetOutputLength");
    bs_fn bs = (bs_fn)sym("CNEncoderBlocksize");
    bsref_fn bs_ref = (bsref_fn)sym("CNEncoderBlocksizeFromRef");
    upd_fn upd = (upd_fn)sym("CNEncoderUpdate");
    fin_fn fin = (fin_fn)sym("CNEncoderFinal");
    rel_fn rel = (rel_fn)sym("CNEncoderRelease");
    if (!en || !create || !custom || !olen_enc || !olen_ref || !bs || !bs_ref || !upd || !fin || !rel) {
        linef("cnencode.missing", "1");
        return;
    }
    unsigned char bin[10];
    for (int i = 0; i < 10; i++) bin[i] = (unsigned char)(i * 3 + 1);
    char val[512];
    for (uint32_t e = 1; e <= 5; e++) {
        for (uint32_t d = 1; d <= 2; d++) {
            size_t vs[8];
            static const size_t ns[8] = {0, 1, 2, 3, 4, 5, 10, 19};
            for (int k = 0; k < 8; k++) vs[k] = olen_enc(e, d, ns[k]);
            snprintf(val, sizeof val, "%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu",
                     vs[0], vs[1], vs[2], vs[3], vs[4], vs[5], vs[6], vs[7]);
            char name[64];
            snprintf(name, sizeof name, "cnencode.olen.%u.%u", e, d);
            linef(name, val);
        }
        size_t is = 0, os = 0;
        uint32_t rc = bs(e, &is, &os);
        snprintf(val, sizeof val, "rc=%d,in=%zu,out=%zu", (int32_t)rc, is, os);
        char name[64];
        snprintf(name, sizeof name, "cnencode.block.%u", e);
        linef(name, val);
    }
    {
        size_t is = 1, os = 1;
        uint32_t rc = bs(9, &is, &os);
        snprintf(val, sizeof val, "rc=%d,in=%zu,out=%zu", (int32_t)rc, is, os);
        linef("cnencode.block.bad", val);
    }
    {
        unsigned char out[64];
        for (uint32_t e = 1; e <= 5; e++) {
            size_t olen = sizeof out;
            memset(out, 0xaa, sizeof out);
            uint32_t rc = en(e, 1, bin, sizeof bin, out, &olen);
            snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)rc, olen, HEXBUF(out, olen < 40 ? olen : 40));
            char name[64];
            snprintf(name, sizeof name, "cnencode.enc.%u", e);
            linef(name, val);
        }
        static const struct { uint32_t enc; const char *in; const char *name; } decs[] = {
            {1, "aGVsbG8=", "b64pad"}, {1, "aGVsbG8", "b64nopad"},
            {2, "AAAQ", "b32"}, {5, "0001", "hex"},
        };
        for (unsigned k = 0; k < sizeof decs / sizeof decs[0]; k++) {
            size_t olen = sizeof out;
            memset(out, 0xaa, sizeof out);
            uint32_t rc = en(decs[k].enc, 2, decs[k].in, strlen(decs[k].in), out, &olen);
            snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)rc, olen, HEXBUF(out, olen));
            char name[64];
            snprintf(name, sizeof name, "cnencode.dec.%s", decs[k].name);
            linef(name, val);
        }
        size_t olen = 2;
        uint32_t rc = en(1, 1, bin, 3, out, &olen);
        snprintf(val, sizeof val, "rc=%d,len=%zu", (int32_t)rc, olen);
        linef("cnencode.smallbuf", val);
        olen = sizeof out;
        rc = en(1, 1, NULL, 0, out, &olen);
        snprintf(val, sizeof val, "rc=%d", (int32_t)rc);
        linef("cnencode.nullin", val);
        rc = en(1, 1, bin, 3, out, NULL);
        snprintf(val, sizeof val, "rc=%d", (int32_t)rc);
        linef("cnencode.nulloutlen", val);
        olen = sizeof out;
        rc = en(9, 1, bin, 3, out, &olen);
        snprintf(val, sizeof val, "rc=%d,len=%zu", (int32_t)rc, olen);
        linef("cnencode.badenc", val);
    }
    {
        void *r = NULL;
        uint32_t crc = create(1, 1, &r);
        snprintf(val, sizeof val, "rc=%d,ref=%d", (int32_t)crc, r != NULL);
        linef("cnencode.create", val);
        snprintf(val, sizeof val, "olen5=%zu", olen_ref(r, 5));
        linef("cnencode.olen_ref", val);
        size_t is = 0, os = 0;
        uint32_t brc = bs_ref(r, &is, &os);
        snprintf(val, sizeof val, "rc=%d,in=%zu,out=%zu", (int32_t)brc, is, os);
        linef("cnencode.bs_ref", val);
        unsigned char out[64], out2[64], out3[64];
        size_t o1 = sizeof out, o2 = sizeof out2, o3 = sizeof out3;
        uint32_t u1 = upd(r, bin, 4, out, &o1);
        snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)u1, o1, HEXBUF(out, o1));
        linef("cnencode.upd1", val);
        uint32_t u2 = upd(r, bin + 4, 6, out2, &o2);
        snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)u2, o2, HEXBUF(out2, o2));
        linef("cnencode.upd2", val);
        uint32_t frc = fin(r, out3, &o3);
        snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)frc, o3, HEXBUF(out3, o3));
        linef("cnencode.final", val);
        uint32_t rrc = rel(&r);
        snprintf(val, sizeof val, "rc=%d,ref=%d", (int32_t)rrc, r != NULL);
        linef("cnencode.release", val);
    }
    {
        void *r = NULL;
        uint32_t crc = custom("hex", 16, "0123456789abcdef", 0, 1, &r);
        snprintf(val, sizeof val, "rc=%d,ref=%d", (int32_t)crc, r != NULL);
        linef("cnencode.custom", val);
        if (r) {
            unsigned char out[64];
            size_t olen = sizeof out;
            uint32_t rc = upd(r, "abc", 3, out, &olen);
            snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)rc, olen, HEXBUF(out, olen));
            linef("cnencode.custom_enc", val);
            rel(&r);
        }
        r = NULL;
        crc = custom(NULL, 64, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/", '=', 1, &r);
        if (r) {
            unsigned char out[64];
            size_t olen = sizeof out;
            uint32_t rc = upd(r, "abc", 3, out, &olen);
            snprintf(val, sizeof val, "rc=%d,len=%zu,hex=%s", (int32_t)rc, olen, HEXBUF(out, olen));
            linef("cnencode.custom64", val);
            rel(&r);
        }
        r = NULL;
        crc = custom("x", 10, "0123456789", '=', 1, &r);
        snprintf(val, sizeof val, "rc=%d,ref=%d", (int32_t)crc, r != NULL);
        linef("cnencode.custom_badbase", val);
        r = NULL;
        crc = custom("x", 16, NULL, '=', 1, &r);
        snprintf(val, sizeof val, "rc=%d,ref=%d", (int32_t)crc, r != NULL);
        linef("cnencode.custom_nullmap", val);
    }
}

static const char *const present_syms[] = {
    "CCBigNumAddI", "CCBigNumSubI", "CCBigNumMulI",
    "CCCryptorChaCha20", "CCCryptorChaCha20Poly1305OneshotEncrypt",
    "CCCryptorChaCha20Poly1305OneshotDecrypt",
    "CCCKGGetCommitmentSize", "CCCKGGetShareSize", "CCCKGGetOpeningSize",
    "CCCKGContributorCreate", "CCCKGContributorDestroy",
    "CCCKGOwnerCreate", "CCCKGOwnerDestroy", "CCCKGContributorCommit",
    "CCCKGOwnerGenerateShare", "CCCKGContributorFinish", "CCCKGOwnerFinish",
    "CCCKG2ParamsP224Sha256Version2", "CCCKG2GetCommitmentSize",
    "CCCKG2GetShareSize", "CCCKG2GetOpeningSize", "CCCKG2ContributorCreate",
    "CCCKG2ContributorDestroy", "CCCKG2OwnerCreate", "CCCKG2OwnerDestroy",
    "CCCKG2ContributorCommit", "CCCKG2OwnerGenerateShare",
    "CCCKG2ContributorFinish", "CCCKG2OwnerFinish",
    "CC_MD4", "CC_MD4_Init", "CC_MD4_Update", "CC_MD4_Final", "MD5Final",
    "CCCryptorGetIV", "CCCryptorEncryptDataBlock", "CCCryptorDecryptDataBlock",
    "CCCryptorCreateFromData", "CCCryptorCreateFromDataWithMode",
    "CCCryptorGCM", "CCCryptorGCMAddIV", "CCCryptorGCMSetIV",
    "CCCryptorGCMAddAAD", "CCCryptorGCMaddAAD", "CCCryptorGCMAddADD",
    "CCCryptorGCMEncrypt", "CCCryptorGCMDecrypt", "CCCryptorGCMFinal",
    "CCCryptorGCMFinalize", "CCCryptorGCMReset",
    "CCCryptorAddParameter", "CCCryptorGetParameter",
    "CNCRC", "CNCRCInit", "CNCRCUpdate", "CNCRCFinal", "CNCRCRelease",
    "CNCRCWeakTest", "CNCRCDumpTable",
    "CNEncode", "CNEncoderBlocksize", "CNEncoderBlocksizeFromRef",
    "CNEncoderCreate", "CNEncoderCreateCustom", "CNEncoderFinal",
    "CNEncoderGetOutputLength", "CNEncoderGetOutputLengthFromEncoding",
    "CNEncoderRelease", "CNEncoderUpdate",
};

static void run_all(void) {
    for (unsigned i = 0; i < sizeof present_syms / sizeof present_syms[0]; i++) {
        char name[128];
        snprintf(name, sizeof name, "present.%s", present_syms[i]);
        linef(name, sym(present_syms[i]) ? "1" : "0");
    }
    test_bignum();
    test_chacha();
    test_md4();
    test_ckg1();
    test_ckg2();
    test_twin();
    test_rsa_crt();
    test_cryptor_spi();
    test_cn_crc();
    test_cn_encode();
    emit("c71.end=1");
}

int main(int argc, char **argv) {
    const char *path = getenv("C71_LIB");
    if (!path) path = "/usr/lib/system/libcommonCrypto.dylib";
    lib = dlopen(path, RTLD_NOW);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    run_all();
    if (argc > 2 && strcmp(argv[1], "--check") == 0) {
        FILE *f = fopen(argv[2], "rb");
        if (!f) { printf("C71-CHECK FAIL cannot open golden\n"); return 1; }
        char golden[300000];
        size_t gl = fread(golden, 1, sizeof golden - 1, f);
        fclose(f);
        golden[gl] = 0;
        if (strcmp(golden, outbuf) == 0) {
            int lines = 0;
            for (size_t i = 0; outbuf[i]; i++) if (outbuf[i] == '\n') lines++;
            printf("C71-CHECK PASS n=%d matched=%d\n", lines, lines);
            return 0;
        }
        printf("C71-CHECK FAIL\n");
        /* print first differing lines */
        char *g = golden, *o = outbuf;
        int shown = 0;
        while (*g && *o && shown < 10) {
            char *ge = strchr(g, '\n'), *oe = strchr(o, '\n');
            size_t gl2 = ge ? (size_t)(ge - g) : strlen(g);
            size_t ol2 = oe ? (size_t)(oe - o) : strlen(o);
            if (gl2 != ol2 || memcmp(g, o, gl2)) {
                printf("DIFF golden=%.*s\nDIFF got=%.*s\n", (int)gl2, g, (int)ol2, o);
                shown++;
            }
            g = ge ? ge + 1 : g + gl2;
            o = oe ? oe + 1 : o + ol2;
        }
        return 1;
    }
    fputs(outbuf, stdout);
    return 0;
}
