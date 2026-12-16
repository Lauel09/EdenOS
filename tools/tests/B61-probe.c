// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "B57-certs.h"
#include "B28-certs.h"
#if defined(EDEN_BUILD)
typedef void CSSM_KEY;
#ifndef CSSM_ALGID_RSA
#define CSSM_ALGID_RSA 42
#endif
#ifndef CSSM_KEYUSE_ENCRYPT
#define CSSM_KEYUSE_ENCRYPT 1
#endif
#ifndef CSSM_KEYUSE_VERIFY
#define CSSM_KEYUSE_VERIFY 8
#endif
#endif
extern CFDictionaryRef SecTrustCopyInfo(SecTrustRef);
extern CFDictionaryRef SecTrustCopyResult(SecTrustRef);
struct b61_pair { CSSM_DATA type; uint32_t valueType; CSSM_DATA value; };
struct b61_rdn { uint32_t numberOfPairs; struct b61_pair *pairs; };
struct b61_name { uint32_t numberOfRDNs; struct b61_rdn *rdns; };
struct b61_algid { CSSM_DATA algorithm; CSSM_DATA parameters; };
struct b61_keyheader { uint32_t ver; uint32_t guid[4]; uint32_t blobtype, format, algid, kclass, bits, attr, usage; uint8_t start[8], end[8]; uint32_t wrapalg, wrapmode, reserved; };
struct b61_key { struct b61_keyheader hdr; CSSM_DATA data; };
_Static_assert(sizeof(struct b61_pair) == 40, "pair");
_Static_assert(sizeof(struct b61_rdn) == 16, "rdn");
_Static_assert(sizeof(struct b61_name) == 16, "name");
_Static_assert(sizeof(struct b61_algid) == 32, "algid");
_Static_assert(sizeof(struct b61_keyheader) == 76, "keyheader");
_Static_assert(sizeof(struct b61_key) == 96, "key");
_Static_assert(offsetof(struct b61_keyheader, blobtype) == 20, "blobtype");
_Static_assert(offsetof(struct b61_keyheader, algid) == 28, "algid");
_Static_assert(offsetof(struct b61_keyheader, kclass) == 32, "kclass");
_Static_assert(offsetof(struct b61_keyheader, bits) == 36, "bits");
static uint32_t fnv(const void *p, size_t n) { const uint8_t *b = p; uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } return h; }
static SecCertificateRef mk(const unsigned char *d, size_t n) { CFDataRef cd = CFDataCreate(kCFAllocatorDefault, d, (CFIndex)n); SecCertificateRef c = cd ? SecCertificateCreateWithData(kCFAllocatorDefault, cd) : NULL; if (cd) CFRelease(cd); return c; }
static void dumpname(const char *tag, const CSSM_X509_NAME *nm) {
    if (!nm) { printf("%s null\n", tag); return; }
    const struct b61_name *n = (const struct b61_name *)nm;
    printf("%s nrdn=%u\n", tag, n->numberOfRDNs);
    for (uint32_t i = 0; i < n->numberOfRDNs; i++) {
        const struct b61_rdn *r = &n->rdns[i];
        printf("%s rdn%u pairs=%u\n", tag, i, r->numberOfPairs);
        for (uint32_t j = 0; j < r->numberOfPairs; j++) {
            const struct b61_pair *p = &r->pairs[j];
            printf("%s rdn%u pair%u tag=%u type=%lu/%08x value=%lu/%08x\n", tag, i, j, p->valueType,
                   (unsigned long)p->type.Length, p->type.Length && p->type.Data ? fnv(p->type.Data, p->type.Length) : 0,
                   (unsigned long)p->value.Length, p->value.Length && p->value.Data ? fnv(p->value.Data, p->value.Length) : 0);
        }
    }
}
static void cssmcert_checks(void) {
    SecCertificateRef leaf = mk(b28cert_leaf, b28cert_leaf_len);
    printf("leaf cert=%d\n", leaf != NULL);
    if (!leaf) return;
    const CSSM_X509_NAME *nm = NULL;
    printf("leaf.getsubject st=%d\n", (int)SecCertificateGetSubject(leaf, &nm));
    dumpname("leaf.subject", nm);
    nm = NULL;
    printf("leaf.getissuer st=%d\n", (int)SecCertificateGetIssuer(leaf, &nm));
    dumpname("leaf.issuer", nm);
    const CSSM_X509_ALGORITHM_IDENTIFIER *alg = NULL;
    printf("leaf.getalg st=%d\n", (int)SecCertificateGetAlgorithmID(leaf, &alg));
    if (alg) {
        const struct b61_algid *a = (const struct b61_algid *)alg;
        printf("leaf.alg oid=%lu/%08x params=%lu/%08x\n", (unsigned long)a->algorithm.Length,
               a->algorithm.Length && a->algorithm.Data ? fnv(a->algorithm.Data, a->algorithm.Length) : 0,
               (unsigned long)a->parameters.Length, a->parameters.Length && a->parameters.Data ? fnv(a->parameters.Data, a->parameters.Length) : 0);
    }
    CSSM_CL_HANDLE clh = 0;
    printf("leaf.getclh st=%d h!=0=%d\n", (int)SecCertificateGetCLHandle(leaf, &clh), clh != 0);
    printf("leaf.getsubject.nullout st=%d\n", (int)SecCertificateGetSubject(leaf, NULL));
    printf("leaf.getalg.nullout st=%d\n", (int)SecCertificateGetAlgorithmID(leaf, NULL));
    printf("leaf.getclh.nullout st=%d\n", (int)SecCertificateGetCLHandle(leaf, NULL));
    CFRelease(leaf);
}
static SecKeyRef mkpriv(void) {
    CFDataRef kd = CFDataCreate(kCFAllocatorDefault, kB57PkKey1Der, sizeof kB57PkKey1Der);
    CFMutableDictionaryRef a = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFErrorRef e = NULL;
    SecKeyRef k = kd ? SecKeyCreateWithData(kd, a, &e) : NULL;
    if (kd) CFRelease(kd);
    CFRelease(a);
    if (e) CFRelease(e);
    return k;
}
static void showcssmkey(const char *tag, SecKeyRef k) {
    const void *ck = NULL;
    OSStatus st = SecKeyGetCSSMKey(k, &ck);
    printf("%s.getcssmkey st=%d ck=%d\n", tag, (int)st, ck != NULL);
    if (ck) {
        const struct b61_key *key = (const struct b61_key *)ck;
        printf("%s.hdr blob=%u fmt=%u algid=%u class=%u bits=%u datalen=%lu\n", tag, key->hdr.blobtype, key->hdr.format,
               key->hdr.algid, key->hdr.kclass, key->hdr.bits, (unsigned long)key->data.Length);
    }
}
static void cssmkey_checks(void) {
    SecKeyRef priv = mkpriv();
    printf("priv=%d\n", priv != NULL);
    if (priv) {
        showcssmkey("rsapriv", priv);
        printf("rsapriv.getcssmkey.nullout st=%d\n", (int)SecKeyGetCSSMKey(priv, NULL));
        CSSM_CSP_HANDLE h = 0;
        printf("rsapriv.getcsp st=%d h!=0=%d\n", (int)SecKeyGetCSPHandle(priv, &h), h != 0);
        printf("rsapriv.getcsp.nullout st=%d\n", (int)SecKeyGetCSPHandle(priv, NULL));
        CFRelease(priv);
    }
    printf("getcssmkey.nullkey st=%d\n", (int)SecKeyGetCSSMKey(NULL, (const void **)&priv));
    CSSM_CSP_HANDLE h = 777;
    printf("getcsp.nullkey st=%d untouched=%d\n", (int)SecKeyGetCSPHandle(NULL, &h), h == 777);
    SecCertificateRef c = mk(kB57PkCertDer, sizeof kB57PkCertDer);
    SecKeyRef pub = NULL;
#if defined(EDEN_BUILD)
    if (c) pub = SecCertificateCopyPublicKey(c);
#else
    if (c) SecCertificateCopyPublicKey(c, &pub);
#endif
    printf("pub=%d\n", pub != NULL);
    if (pub) { showcssmkey("rsapub", pub); CFRelease(pub); }
    if (c) CFRelease(c);
    CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(p, kSecAttrKeyType, kSecAttrKeyTypeAES);
    int bb = 128; CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bb);
    CFDictionarySetValue(p, kSecAttrKeySizeInBits, bn); CFRelease(bn);
    CFErrorRef e = NULL;
    SecKeyRef sym = SecKeyGenerateSymmetric(p, &e);
    printf("aesgen key=%d err=%ld\n", sym != NULL, e ? (long)CFErrorGetCode(e) : 0L);
    if (e) CFRelease(e);
    if (sym) { showcssmkey("aesgen", sym); CFRelease(sym); }
    CFRelease(p);
}
static CFDictionaryRef mkparams(int salt, int rounds, int bits, int prf256) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (salt) { CFDataRef sd = CFDataCreate(kCFAllocatorDefault, (const uint8_t *)"salt1234", 8); CFDictionarySetValue(d, kSecAttrSalt, sd); CFRelease(sd); }
    if (rounds >= 0) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &rounds); CFDictionarySetValue(d, kSecAttrRounds, n); CFRelease(n); }
    if (bits > 0) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits); CFDictionarySetValue(d, kSecAttrKeySizeInBits, n); CFRelease(n); }
    if (prf256) CFDictionarySetValue(d, kSecAttrPRF, kSecAttrPRFHmacAlgSHA256);
    return d;
}
static void derive_one(const char *tag, CFDictionaryRef p) {
    CFStringRef pw = CFStringCreateWithCString(kCFAllocatorDefault, "pw123", kCFStringEncodingUTF8);
    CFErrorRef e = NULL;
    SecKeyRef k = SecKeyDeriveFromPassword(pw, p, &e);
    long long bits = -1;
    if (k) { CFDictionaryRef a = SecKeyCopyAttributes(k); if (a) { CFTypeRef v = CFDictionaryGetValue(a, kSecAttrKeySizeInBits); if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &bits); CFRelease(a); } }
    printf("%s key=%d bits=%lld err=%ld\n", tag, k != NULL, bits, e ? (long)CFErrorGetCode(e) : 0L);
    if (k) CFRelease(k);
    if (e) CFRelease(e);
    CFRelease(pw);
}
static void derive_checks(void) {
    derive_one("derive.ok128", mkparams(1, 1, 128, 0));
    derive_one("derive.nobits", mkparams(1, 1, 0, 0));
    derive_one("derive.norounds", mkparams(1, -1, 128, 0));
    derive_one("derive.rounds0", mkparams(1, 0, 128, 0));
    derive_one("derive.sha256", mkparams(1, 1, 128, 1));
    derive_one("derive.bits512", mkparams(1, 1, 512, 0));
    derive_one("derive.empty", mkparams(0, -1, 0, 0));
    derive_one("derive.nosalt", mkparams(0, 1, 128, 0));
    derive_one("derive.bits7", mkparams(1, 1, 7, 0));
}
static void wrap_checks(void) {
    CFDictionaryRef p = mkparams(1, 1, 128, 0);
    CFStringRef pw = CFStringCreateWithCString(kCFAllocatorDefault, "wrap-pw", kCFStringEncodingUTF8);
    CFErrorRef e = NULL;
    SecKeyRef wrapk = SecKeyDeriveFromPassword(pw, p, &e);
    printf("wrapkey key=%d err=%ld\n", wrapk != NULL, e ? (long)CFErrorGetCode(e) : 0L);
    if (e) CFRelease(e);
    CFRelease(pw); CFRelease(p);
    CFMutableDictionaryRef gp = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(gp, kSecAttrKeyType, kSecAttrKeyTypeAES);
    int bb = 128; CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bb);
    CFDictionarySetValue(gp, kSecAttrKeySizeInBits, bn); CFRelease(bn);
    e = NULL;
    SecKeyRef gen = SecKeyGenerateSymmetric(gp, &e);
    printf("genaes key=%d err=%ld\n", gen != NULL, e ? (long)CFErrorGetCode(e) : 0L);
    if (e) CFRelease(e);
    CFRelease(gp);
    CFErrorRef we = NULL;
    CFDataRef d = SecKeyWrapSymmetric(gen, wrapk, NULL, &we);
    printf("wrap.ok d=%d err=%ld\n", d != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (d) CFRelease(d);
    if (we) CFRelease(we);
    we = NULL;
    d = SecKeyWrapSymmetric(gen, NULL, NULL, &we);
    printf("wrap.nullwrap d=%d err=%ld\n", d != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (d) CFRelease(d);
    if (we) CFRelease(we);
    we = NULL;
    d = SecKeyWrapSymmetric(NULL, wrapk, NULL, &we);
    printf("wrap.nullkey d=%d err=%ld\n", d != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (d) CFRelease(d);
    if (we) CFRelease(we);
    const uint8_t zero[8] = {0};
    CFDataRef dd = CFDataCreate(kCFAllocatorDefault, zero, 8);
    we = NULL;
    SecKeyRef u = SecKeyUnwrapSymmetric(&dd, wrapk, NULL, &we);
    printf("unwrap.empty key=%d err=%ld\n", u != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (u) CFRelease(u);
    if (we) CFRelease(we);
    we = NULL;
    u = SecKeyUnwrapSymmetric(NULL, wrapk, NULL, &we);
    printf("unwrap.nulldata key=%d err=%ld\n", u != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (u) CFRelease(u);
    if (we) CFRelease(we);
    we = NULL;
    u = SecKeyUnwrapSymmetric(&dd, NULL, NULL, &we);
    printf("unwrap.nullkey key=%d err=%ld\n", u != NULL, we ? (long)CFErrorGetCode(we) : 0L);
    if (u) CFRelease(u);
    if (we) CFRelease(we);
    CFRelease(dd);
    if (gen) CFRelease(gen);
    if (wrapk) CFRelease(wrapk);
}
static void pair_one(const char *tag, CSSM_ALGORITHMS alg, uint32_t bits, CSSM_CC_HANDLE ctx, CSSM_KEYUSE usage, int nullouts) {
    SecKeyRef pub = NULL, priv = NULL;
    OSStatus st = SecKeyCreatePair(NULL, alg, bits, ctx, usage, 0, usage, 0, NULL, nullouts ? NULL : &pub, nullouts ? NULL : &priv);
    printf("%s st=%d pub=%d priv=%d\n", tag, (int)st, pub != NULL, priv != NULL);
    if (pub) CFRelease(pub);
    if (priv) CFRelease(priv);
}
static void pair_checks(void) {
    pair_one("pair.nulls", 0, 0, 0, 0, 1);
    pair_one("pair.alg0", 0, 128, 0, 0, 0);
    pair_one("pair.badalg", 0x7fffffff, 128, 0, 0, 0);
    pair_one("pair.rsa0", CSSM_ALGID_RSA, 0, 0, 0, 0);
    pair_one("pair.rsa128", CSSM_ALGID_RSA, 128, 0, 0, 0);
    pair_one("pair.rsa2048", CSSM_ALGID_RSA, 2048, 0, CSSM_KEYUSE_ENCRYPT | CSSM_KEYUSE_VERIFY, 0);
    pair_one("pair.ctx1", CSSM_ALGID_RSA, 2048, 1, 0, 0);
}
int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");
    if (all || !strcmp(sel, "cssmcert")) cssmcert_checks();
    if (all || !strcmp(sel, "cssmkey")) cssmkey_checks();
    if (all || !strcmp(sel, "derive")) derive_checks();
    if (all || !strcmp(sel, "wrap")) wrap_checks();
    if (all || !strcmp(sel, "pair")) pair_checks();
    return 0;
}
