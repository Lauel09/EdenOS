/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_BUILD)
#include <Security/cssmtype.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "B26-keys.h"
#include "B26-certs.h"

extern const SecRandomRef kSecRandomDefault;

#if !defined(EDEN_BUILD)
CFDataRef SecKeyCopyModulus(SecKeyRef);
CFDataRef SecKeyCopyExponent(SecKeyRef);
OSStatus SecKeyCopyPublicBytes(SecKeyRef, CFDataRef *);
CFDataRef SecKeyCopySubjectPublicKeyInfo(SecKeyRef);
CFDataRef SecKeyCopyPublicKeyHash(SecKeyRef);
OSStatus SecKeyCopyPersistentRef(SecKeyRef, CFDataRef *);
CFDictionaryRef SecKeyCopyAttributeDictionary(SecKeyRef);
OSStatus SecKeyEncrypt(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
OSStatus SecKeyDecrypt(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
OSStatus SecKeyRawSign(SecKeyRef, SecPadding, const uint8_t *, size_t, uint8_t *, size_t *);
OSStatus SecKeyRawVerify(SecKeyRef, SecPadding, const uint8_t *, size_t, const uint8_t *, size_t);
CFTypeRef SecAccessControlGetProtection(SecAccessControlRef);
CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef);
SecAccessControlRef SecAccessControlCreateFromData(CFAllocatorRef, CFDataRef, CFErrorRef *);
CFDataRef SecAccessControlCopyData(SecAccessControlRef);
bool SecAccessControlIsBound(SecAccessControlRef);
void SecAccessControlSetBound(SecAccessControlRef, bool);
bool SecAccessControlGetRequirePassword(SecAccessControlRef);
CFDataRef SecRandomCopyData(SecRandomRef, size_t);
#else
CFDataRef SecRandomCopyData(SecRandomRef, size_t);
#endif

static void hexline(const char *tag, CFDataRef d) {
    if (!d) { printf("%s=(null)\n", tag); return; }
    const uint8_t *p = CFDataGetBytePtr(d);
    CFIndex n = CFDataGetLength(d);
    printf("%s len=%ld ", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static const char *cfstr(CFStringRef s, char *buf, size_t bufsz) {
    buf[0] = 0;
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, buf, bufsz, kCFStringEncodingUTF8);
    return buf;
}
static void print_value(const char *name, CFTypeRef v) {
    char b[256];
    if (!v) { printf("  %s=(null)\n", name); return; }
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
        printf("  %s=%d\n", name, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long x = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x);
        printf("  %s=%lld\n", name, x);
    } else if (CFGetTypeID(v) == CFStringGetTypeID()) {
        printf("  %s=%s\n", name, cfstr((CFStringRef)v, b, sizeof b));
    } else if (CFGetTypeID(v) == CFDataGetTypeID()) {
        char tag[64]; snprintf(tag, sizeof tag, "  %s", name); hexline(tag, (CFDataRef)v);
    } else {
        printf("  %s=(type %lu)\n", name, (unsigned long)CFGetTypeID(v));
    }
}
static int cmp_cstr(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static void attrdict(SecKeyRef k) {
    CFDictionaryRef d = k ? SecKeyCopyAttributeDictionary(k) : NULL;
    printf("key.attrdict.count=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L);
    if (!d) return;
    CFIndex n = CFDictionaryGetCount(d);
    const void **ks = malloc(sizeof(void *) * (size_t)n), **vs = malloc(sizeof(void *) * (size_t)n);
    char **names = malloc(sizeof(char *) * (size_t)n);
    CFDictionaryGetKeysAndValues(d, ks, vs);
    for (CFIndex i = 0; i < n; i++) {
        char b[64]; cfstr((CFStringRef)ks[i], b, sizeof b);
        names[i] = strdup(b);
    }
    qsort(names, (size_t)n, sizeof(char *), cmp_cstr);
    for (CFIndex i = 0; i < n; i++) {
        for (CFIndex j = 0; j < n; j++) {
            char b[64]; cfstr((CFStringRef)ks[j], b, sizeof b);
            if (!strcmp(b, names[i])) { print_value(b, vs[j]); break; }
        }
    }
    for (CFIndex i = 0; i < n; i++) free(names[i]);
    free(names); free(ks); free(vs);
    CFRelease(d);
}
static SecKeyRef mk(const unsigned char *b, unsigned int n, CFStringRef t, CFStringRef c) {
    CFDataRef d = CFDataCreate(NULL, b, n);
    const void *ks[2] = { kSecAttrKeyType, kSecAttrKeyClass };
    const void *vs[2] = { t, c };
    CFDictionaryRef a = CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    SecKeyRef k = SecKeyCreateWithData(d, a, NULL);
    CFRelease(a); CFRelease(d);
    return k;
}
static void rawsign(const char *tag, SecKeyRef priv, SecKeyRef pub, SecPadding pad, const uint8_t *dg, size_t dgn) {
    uint8_t sig[512]; size_t sigl = sizeof sig;
    OSStatus st = priv ? SecKeyRawSign(priv, pad, dg, dgn, sig, &sigl) : -1;
    printf("key.%s.sign=%d len=%zu", tag, (int)st, sigl);
    if (pub && !st) {
        printf(" verify=%d", (int)SecKeyRawVerify(pub, pad, dg, dgn, sig, sigl));
        uint8_t bad[32]; memset(bad, 0x5a, sizeof bad);
        printf(" bad=%d", (int)SecKeyRawVerify(pub, pad, dg, dgn, bad, sigl));
    }
    printf("\n");
}

static void section_key(void) {
    SecKeyRef rpub = mk(b26rsa_pub, b26rsa_pub_len, kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic);
    SecKeyRef rpriv = mk(b26rsa_priv, b26rsa_priv_len, kSecAttrKeyTypeRSA, kSecAttrKeyClassPrivate);
    SecKeyRef epub = mk(b26ec_pub, b26ec_pub_len, kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPublic);
    SecKeyRef epriv = mk(b26ec_priv, b26ec_priv_len, kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPrivate);
    printf("key.import=%d%d%d%d\n", rpub != NULL, rpriv != NULL, epub != NULL, epriv != NULL);
    hexline("key.rsa.modulus", rpub ? SecKeyCopyModulus(rpub) : NULL);
    hexline("key.rsa.exponent", rpub ? SecKeyCopyExponent(rpub) : NULL);
    hexline("key.rsa.modulus.priv", rpriv ? SecKeyCopyModulus(rpriv) : NULL);
    if (rpub) { CFDataRef pb = NULL; OSStatus st = SecKeyCopyPublicBytes(rpub, &pb); printf("key.rsa.publicbytes.st=%d\n", (int)st); hexline("key.rsa.publicbytes", pb); if (pb) CFRelease(pb); }
    if (rpriv) { CFDataRef pb = NULL; OSStatus st = SecKeyCopyPublicBytes(rpriv, &pb); printf("key.rsa.priv.publicbytes.st=%d\n", (int)st); hexline("key.rsa.priv.publicbytes", pb); if (pb) CFRelease(pb); }
    hexline("key.rsa.spki", rpub ? SecKeyCopySubjectPublicKeyInfo(rpub) : NULL);
    hexline("key.rsa.pkhash", rpub ? SecKeyCopyPublicKeyHash(rpub) : NULL);
    hexline("key.ec.modulus", epub ? SecKeyCopyModulus(epub) : NULL);
    hexline("key.ec.exponent", epub ? SecKeyCopyExponent(epub) : NULL);
    if (epub) { CFDataRef pb = NULL; OSStatus st = SecKeyCopyPublicBytes(epub, &pb); printf("key.ec.publicbytes.st=%d\n", (int)st); hexline("key.ec.publicbytes", pb); if (pb) CFRelease(pb); }
    hexline("key.ec.spki", epub ? SecKeyCopySubjectPublicKeyInfo(epub) : NULL);
    hexline("key.ec.pkhash", epub ? SecKeyCopyPublicKeyHash(epub) : NULL);
    if (epriv) { CFDataRef pb = NULL; OSStatus st = SecKeyCopyPublicBytes(epriv, &pb); printf("key.ec.priv.publicbytes.st=%d\n", (int)st); hexline("key.ec.priv.publicbytes", pb); if (pb) CFRelease(pb); }
    attrdict(rpub);
    attrdict(rpriv);
    attrdict(epub);
    attrdict(epriv);
    if (rpub) { CFDataRef pr = NULL; OSStatus st = SecKeyCopyPersistentRef(rpub, &pr); printf("key.persistentref=%d nonnull=%d\n", (int)st, pr != NULL); if (pr) CFRelease(pr); }
    uint8_t dg32[32], dg20[20], dg48[48], dg64[64];
    for (int i = 0; i < 32; i++) dg32[i] = (uint8_t)(i * 7 + 1);
    for (int i = 0; i < 20; i++) dg20[i] = (uint8_t)(i * 5 + 3);
    for (int i = 0; i < 48; i++) dg48[i] = (uint8_t)(i * 3 + 2);
    for (int i = 0; i < 64; i++) dg64[i] = (uint8_t)(i * 11 + 4);
    rawsign("raw.none", rpriv, rpub, kSecPaddingNone, dg32, 32);
    rawsign("raw.pkcs1", rpriv, rpub, kSecPaddingPKCS1, dg32, 32);
    rawsign("raw.sha1", rpriv, rpub, kSecPaddingPKCS1SHA1, dg20, 20);
    rawsign("raw.sha256", rpriv, rpub, kSecPaddingPKCS1SHA256, dg32, 32);
    rawsign("raw.sha384", rpriv, rpub, kSecPaddingPKCS1SHA384, dg48, 48);
    rawsign("raw.sha512", rpriv, rpub, kSecPaddingPKCS1SHA512, dg64, 64);
    {
        uint8_t pt[32]; memset(pt, 'B', sizeof pt);
        uint8_t ct[512]; size_t ctl = sizeof ct;
        OSStatus st = rpub ? SecKeyEncrypt(rpub, kSecPaddingPKCS1, pt, sizeof pt, ct, &ctl) : -1;
        printf("key.encrypt.pkcs1=%d ctlen=%zu\n", (int)st, ctl);
        if (!st) {
            uint8_t rt[512]; size_t rtl = sizeof rt;
            st = rpriv ? SecKeyDecrypt(rpriv, kSecPaddingPKCS1, ct, ctl, rt, &rtl) : -1;
            printf("key.decrypt.pkcs1=%d rtlen=%zu same=%d\n", (int)st, rtl, rtl == sizeof pt && !memcmp(rt, pt, sizeof pt));
        }
        ctl = sizeof ct;
        st = rpub ? SecKeyEncrypt(rpub, kSecPaddingOAEP, pt, sizeof pt, ct, &ctl) : -1;
        printf("key.encrypt.oaep=%d ctlen=%zu\n", (int)st, ctl);
        if (!st) {
            uint8_t rt[512]; size_t rtl = sizeof rt;
            st = rpriv ? SecKeyDecrypt(rpriv, kSecPaddingOAEP, ct, ctl, rt, &rtl) : -1;
            printf("key.decrypt.oaep=%d rtlen=%zu same=%d\n", (int)st, rtl, rtl == sizeof pt && !memcmp(rt, pt, sizeof pt));
        }
    }
    {
        int bits = 1024; CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
        const void *ks[2] = { kSecAttrKeyType, kSecAttrKeySizeInBits };
        const void *vs[2] = { kSecAttrKeyTypeRSA, nb };
        CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        SecKeyRef pub = NULL, priv = NULL;
        OSStatus st = SecKeyGeneratePair(p, &pub, &priv);
        printf("key.genpair=%d pub=%d priv=%d\n", (int)st, pub != NULL, priv != NULL);
        if (pub) CFRelease(pub);
        if (priv) CFRelease(priv);
        CFRelease(p); CFRelease(nb);
    }
    {
        int bits = 128; CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
        const void *ks[2] = { kSecAttrKeyType, kSecAttrKeySizeInBits };
        const void *vs[2] = { kSecAttrKeyTypeAES, nb };
        CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        uint8_t raw[16]; memset(raw, 7, sizeof raw);
        CFDataRef d = CFDataCreate(NULL, raw, sizeof raw);
        SecKeyRef k = SecKeyCreateFromData(p, d, NULL);
        printf("key.createfromdata=%d", k != NULL);
        if (k) printf(" block=%zu", SecKeyGetBlockSize(k));
        printf("\n");
        if (k) CFRelease(k);
        CFRelease(d); CFRelease(p); CFRelease(nb);
    }
    if (rpub) CFRelease(rpub);
    if (rpriv) CFRelease(rpriv);
    if (epub) CFRelease(epub);
    if (epriv) CFRelease(epriv);
}

static void section_ac(void) {
    const char *prots[] = { "aku", "akpu", "cku", "dk", "bogus", NULL };
    SecAccessControlCreateFlags flagsets[] = {
        0, kSecAccessControlUserPresence, kSecAccessControlBiometryAny,
        kSecAccessControlDevicePasscode, kSecAccessControlApplicationPassword,
        kSecAccessControlUserPresence | kSecAccessControlOr | kSecAccessControlDevicePasscode,
        kSecAccessControlPrivateKeyUsage | kSecAccessControlUserPresence
    };
    {
        static const uint8_t hostData[] = {0x31,0x54,0x30,0x0b,0x0c,0x04,0x70,0x72,0x6f,0x74,0x0c,0x03,0x61,0x6b,0x75,0x30,0x45,0x0c,0x03,0x61,0x63,0x6c,0x31,0x3e,0x30,0x07,0x0c,0x02,0x6f,0x65,0x01,0x01,0x01,0x30,0x09,0x0c,0x04,0x6f,0x64,0x65,0x6c,0x01,0x01,0x01,0x30,0x28,0x0c,0x02,0x6f,0x64,0x31,0x22,0x30,0x20,0x0c,0x03,0x63,0x70,0x6f,0x0c,0x19,0x44,0x65,0x76,0x69,0x63,0x65,0x4f,0x77,0x6e,0x65,0x72,0x41,0x75,0x74,0x68,0x65,0x6e,0x74,0x69,0x63,0x61,0x74,0x69,0x6f,0x6e};
        CFDataRef hd = CFDataCreate(NULL, hostData, sizeof hostData);
        CFErrorRef he = NULL;
        SecAccessControlRef hac = SecAccessControlCreateFromData(NULL, hd, &he);
        printf("ac.hostdata=%d", hac != NULL);
        if (hac) {
            char b[64];
            CFTypeRef hp = SecAccessControlGetProtection(hac);
            CFDictionaryRef hc = SecAccessControlGetConstraints(hac);
            printf(" prot=%s cons=%ld bound=%d", hp && CFGetTypeID(hp) == CFStringGetTypeID() ? cfstr((CFStringRef)hp, b, sizeof b) : "(nonstr)",
                   hc ? (long)CFDictionaryGetCount(hc) : -1L, (int)SecAccessControlIsBound(hac));
            CFRelease(hac);
        }
        if (he) { printf(" err=%ld", (long)CFErrorGetCode(he)); CFRelease(he); }
        printf("\n");
        CFRelease(hd);
    }
    for (int pi = 0; prots[pi]; pi++) {
        CFStringRef p = CFStringCreateWithCString(NULL, prots[pi], kCFStringEncodingUTF8);
        for (int fi = 0; fi < 7; fi++) {
            CFErrorRef e = NULL;
            SecAccessControlRef ac = SecAccessControlCreateWithFlags(NULL, p, flagsets[fi], &e);
            printf("ac.%s.%d=%d", prots[pi], fi, ac != NULL);
            if (!ac) printf(" err=%ld", e ? (long)CFErrorGetCode(e) : 0L);
            if (ac) {
                char b[64];
                CFTypeRef pr = SecAccessControlGetProtection(ac);
                CFDictionaryRef c = SecAccessControlGetConstraints(ac);
                CFDataRef d = SecAccessControlCopyData(ac);
                printf(" prot=%s cons=%ld bound=%d rpw=%d datalen=%ld",
                       pr && CFGetTypeID(pr) == CFStringGetTypeID() ? cfstr((CFStringRef)pr, b, sizeof b) : "(nonstr)",
                       c ? (long)CFDictionaryGetCount(c) : -1L,
                       (int)SecAccessControlIsBound(ac), (int)SecAccessControlGetRequirePassword(ac),
                       d ? (long)CFDataGetLength(d) : -1L);
                SecAccessControlSetBound(ac, true);
                printf(" bound2=%d", (int)SecAccessControlIsBound(ac));
                if (d) {
                    CFErrorRef e2 = NULL;
                    SecAccessControlRef ac2 = SecAccessControlCreateFromData(NULL, d, &e2);
                    printf(" rt=%d", ac2 != NULL);
                    if (ac2) {
                        CFTypeRef pr2 = SecAccessControlGetProtection(ac2);
                        CFDictionaryRef c2 = SecAccessControlGetConstraints(ac2);
                        CFDataRef d2 = SecAccessControlCopyData(ac2);
                        printf(" rtprot=%d rtcons=%ld rtbound=%d rtdataeq=%d",
                               pr2 && pr && CFEqual(pr2, pr), c2 ? (long)CFDictionaryGetCount(c2) : -1L,
                               (int)SecAccessControlIsBound(ac2),
                               d2 && d && CFEqual(d2, d));
                        if (d2) CFRelease(d2);
                        CFRelease(ac2);
                    }
                    if (e2) CFRelease(e2);
                    CFRelease(d);
                }
                CFRelease(ac);
            }
            if (e) CFRelease(e);
            printf("\n");
        }
        CFRelease(p);
    }
}


static void section_misc(void) {
    SecCertificateRef cert = NULL;
    {
        CFDataRef d = CFDataCreate(NULL, b26cert_ca, b26cert_ca_len);
        cert = SecCertificateCreateWithData(NULL, d);
        CFRelease(d);
    }
    printf("misc.cert=%d\n", cert != NULL);
    if (cert) {
        SecCertificateRef pc = NULL;
        OSStatus st = SecCertificateCopyPreference(CFSTR("B35 probe"), 0, &pc);
        printf("misc.cert.copypref=%d nonnull=%d\n", (int)st, pc != NULL);
        if (pc) CFRelease(pc);
        pc = SecCertificateCopyPreferred(CFSTR("B35 probe"), NULL);
        printf("misc.cert.copypreferred nonnull=%d\n", pc != NULL);
        if (pc) CFRelease(pc);
        char kcp[512]; sec_test_temp_kc_path(kcp, sizeof kcp, "B35-misc");
        remove(kcp);
        SecKeychainRef kc = NULL;
        st = SecKeychainCreate(kcp, 8, "b35test!", false, NULL, &kc);
        printf("misc.kc.create=%d nonnull=%d\n", (int)st, kc != NULL);
        printf("misc.cert.addtkc=%d\n", (int)SecCertificateAddToKeychain(cert, kc));
        printf("misc.cert.setpref=%d\n", (int)SecCertificateSetPreference(cert, CFSTR("B35 probe"), 0, NULL));
        printf("misc.cert.setpreferred=%d\n", (int)SecCertificateSetPreferred(cert, CFSTR("B35 probe"), NULL));
        if (kc) { CFRelease(kc); remove(kcp); }
    }
    SecIdentityRef id = NULL;
    CFStringRef actual = NULL;
    OSStatus st = SecIdentityCopySystemIdentity(CFSTR("com.apple.security.B35probe"), &id, &actual);
    printf("misc.id.sys=%d nonnull=%d actual=%d\n", (int)st, id != NULL, actual != NULL);
    if (id) CFRelease(id);
    if (actual) CFRelease(actual);
    printf("misc.id.setpref=%d\n", (int)SecIdentitySetPreference(NULL, CFSTR("x"), 0));
    CFStringRef xn = CFStringCreateWithCString(NULL, "x", kCFStringEncodingUTF8);
    printf("misc.id.setpreferred=%d\n", (int)SecIdentitySetPreferred(NULL, xn, NULL));
    if (xn) CFRelease(xn);
    printf("misc.id.setssys=%d\n", (int)SecIdentitySetSystemIdentity(CFSTR("x"), NULL));
    SSLContextRef ctx = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
    CFArrayRef names = NULL;
    printf("misc.ssl.dns=%d names=%d\n", (int)SSLCopyDistinguishedNames(ctx, &names), names != NULL);
    if (names) CFRelease(names);
    if (ctx) SSLDisposeContext(ctx);
    SSLContextRef ctx2 = NULL;
    st = SSLNewContext(true, &ctx2);
    printf("misc.ssl.new=%d nonnull=%d\n", (int)st, ctx2 != NULL);
    if (ctx2) SSLDisposeContext(ctx2);
    if (cert) CFRelease(cert);
}

struct KV { const void *k; const void *v; };
struct KVCollect { struct KV *arr; CFIndex idx; };
static void collect_kv(const void *key, const void *value, void *ctx) {
    struct KVCollect *c = (struct KVCollect*)ctx;
    c->arr[c->idx].k = key; c->arr[c->idx].v = value; c->idx++;
}
static void print_keys(const char *tag, CFDictionaryRef d) {
    if (!d) { printf("%s=(null)\n", tag); return; }
    CFIndex n = CFDictionaryGetCount(d);
    struct KV *pairs = malloc(sizeof(struct KV) * (n ? n : 1));
    const void **keys = malloc(sizeof(void*) * (n ? n : 1));
    const void **vals = malloc(sizeof(void*) * (n ? n : 1));
    struct KVCollect coll = { pairs, 0 };
    CFDictionaryApplyFunction(d, collect_kv, &coll);
    for (CFIndex i = 0; i < n; i++) { keys[i] = pairs[i].k; vals[i] = pairs[i].v; }
    free(pairs);
    for (CFIndex i = 0; i < n; i++) for (CFIndex j = i + 1; j < n; j++) {
        CFStringRef a = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), keys[i]);
        CFStringRef b = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), keys[j]);
        if (a && b && CFStringCompare(b, a, 0) == kCFCompareLessThan) { const void *t = keys[i]; keys[i] = keys[j]; keys[j] = t; t = vals[i]; vals[i] = vals[j]; vals[j] = t; }
        if (a) CFRelease(a); if (b) CFRelease(b);
    }
    printf("%s.count=%ld keys=", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef ks = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), keys[i]);
        char buf[128]; if (ks) { CFStringGetCString(ks, buf, sizeof buf, kCFStringEncodingUTF8); printf("%s%s", i ? "," : "", buf); CFRelease(ks); }
    }
    printf("\n");
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef ks = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), keys[i]);
        char buf[128]; buf[0] = 0; if (ks) CFStringGetCString(ks, buf, sizeof buf, kCFStringEncodingUTF8);
        CFTypeID tid = CFGetTypeID(vals[i]);
        printf(" %s.type=%d", buf, (int)(tid == CFStringGetTypeID() ? 1 : tid == CFDataGetTypeID() ? 2 : tid == CFNumberGetTypeID() ? 3 : tid == CFBooleanGetTypeID() ? 4 : tid == CFDateGetTypeID() ? 5 : tid == CFURLGetTypeID() ? 6 : 0));
        if (tid == CFStringGetTypeID() && strcmp(buf, "identifier")) { char v[128]; CFStringGetCString((CFStringRef)vals[i], v, sizeof v, kCFStringEncodingUTF8); printf(" val=%s", v); }
        if (tid == CFStringGetTypeID() && !strcmp(buf, "identifier")) { char iv[128]; CFStringGetCString((CFStringRef)vals[i], iv, sizeof iv, kCFStringEncodingUTF8); printf(" isprobe=%d", strstr(iv, "B35-probe") != NULL); }
        if (tid == CFDataGetTypeID()) printf(" len=%ld", (long)CFDataGetLength((CFDataRef)vals[i]));
        if (tid == CFNumberGetTypeID()) { long long v = 0; CFNumberGetValue((CFNumberRef)vals[i], kCFNumberLongLongType, &v); printf(" val=%lld", v); }
        if (tid == CFBooleanGetTypeID()) printf(" val=%d", (int)CFBooleanGetValue((CFBooleanRef)vals[i]));
        printf("\n");
        if (ks) CFRelease(ks);
    }
    free(keys); free(vals);
}

static void pol_info(const char *name, SecPolicyRef p) {
    printf("pol.%s.nonnull=%d\n", name, p != NULL);
    if (!p) return;
    CSSM_OID oid; memset(&oid, 0, sizeof oid);
    OSStatus st = SecPolicyGetOID(p, &oid);
    printf("pol.%s.oidst=%d oidlen=%u hex=", name, (int)st, (unsigned)oid.Length);
    for (uint32_t i = 0; i < oid.Length && i < 16; i++) printf("%02x", oid.Data[i]);
    printf("\n");
    CFDictionaryRef props = SecPolicyCopyProperties(p);
    char tag[64]; snprintf(tag, sizeof tag, "pol.%s.props", name);
    print_keys(tag, props);
    if (props) CFRelease(props);
}

static void section_policy(void) {
    SecPolicyRef p = SecPolicyCreateBasicX509();
    pol_info("basic", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateSSL(true, CFSTR("example.com"));
    pol_info("ssl", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateSSL(false, NULL);
    pol_info("sslclient", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateWithOID(CFSTR("1.2.3.4"));
    pol_info("oidstr", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateRevocation(0);
    pol_info("rev0", p);
    if (p) CFRelease(p);
    p = SecPolicyCreateBasicX509();
    if (p) {
        CFMutableDictionaryRef m = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(m, CFSTR("bogus"), kCFBooleanTrue);
        printf("pol.setprops.bogus=%d\n", (int)SecPolicySetProperties(p, m));
        CFRelease(m);
        CFRelease(p);
    }
    printf("pol.typeid_nonzero=%d\n", SecPolicyGetTypeID() != 0);
}

static CFDictionaryRef item_query(bool attrs, bool data) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, CFSTR("B35svc"));
    CFDictionarySetValue(q, kSecAttrAccount, CFSTR("b35acct"));
    if (attrs) CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    if (data) CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    return q;
}

static void section_item(void) {
    CFMutableDictionaryRef add = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(add, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(add, kSecAttrService, CFSTR("B35svc"));
    CFDictionarySetValue(add, kSecAttrAccount, CFSTR("b35acct"));
    CFDictionarySetValue(add, kSecAttrLabel, CFSTR("B35 label"));
    CFDictionarySetValue(add, kSecAttrDescription, CFSTR("B35 desc"));
    CFDictionarySetValue(add, kSecAttrComment, CFSTR("B35 cmt"));
    const char *secret = "secret123";
    CFDataRef sd = CFDataCreate(NULL, (const uint8_t*)secret, strlen(secret));
    CFDictionarySetValue(add, kSecValueData, sd);
    CFTypeRef res = NULL;
    printf("item.add=%d res=%d\n", (int)SecItemAdd(add, &res), res != NULL);
    if (res) CFRelease(res);
    printf("item.adddup=%d\n", (int)SecItemAdd(add, NULL));
    CFDictionaryRef q = item_query(true, true);
    CFTypeRef found = NULL;
    OSStatus st = SecItemCopyMatching(q, &found);
    printf("item.copy=%d nonnull=%d\n", (int)st, found != NULL);
    if (found && CFGetTypeID(found) == CFDictionaryGetTypeID()) print_keys("item.attrs", (CFDictionaryRef)found);
    if (found) CFRelease(found);
    CFRelease(q); CFRelease(sd); CFRelease(add);
    CFMutableDictionaryRef uq = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(uq, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(uq, kSecAttrService, CFSTR("B35svc"));
    CFDictionarySetValue(uq, kSecAttrAccount, CFSTR("b35acct"));
    CFMutableDictionaryRef up = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(up, kSecAttrLabel, CFSTR("B35 label2"));
    printf("item.update=%d\n", (int)SecItemUpdate(uq, up));
    CFRelease(uq); CFRelease(up);
    q = item_query(true, false);
    found = NULL;
    st = SecItemCopyMatching(q, &found);
    printf("item.copy2=%d\n", (int)st);
    if (found && CFGetTypeID(found) == CFDictionaryGetTypeID()) {
        CFStringRef lab = CFDictionaryGetValue((CFDictionaryRef)found, kSecAttrLabel);
        char buf[128] = "(null)";
        if (lab) CFStringGetCString(lab, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("item.label2=%s\n", buf);
    }
    if (found) CFRelease(found);
    CFRelease(q);
    q = item_query(false, false);
    printf("item.delete=%d\n", (int)SecItemDelete(q));
    found = NULL;
    printf("item.copy3=%d\n", (int)SecItemCopyMatching(q, &found));
    if (found) CFRelease(found);
    CFRelease(q);
}

static void req_str(const char *name, CFStringRef text) {
    SecRequirementRef r = NULL;
    OSStatus st = SecRequirementCreateWithString(text, 0, &r);
    printf("req.%s.st=%d nonnull=%d\n", name, (int)st, r != NULL);
    if (r) {
        CFStringRef s = NULL;
        printf("req.%s.copystr=%d\n", name, (int)SecRequirementCopyString(r, 0, &s));
        char b1[256] = "";
        if (s) { CFStringGetCString(s, b1, sizeof b1, kCFStringEncodingUTF8); printf("req.%s.str=%s\n", name, b1); CFRelease(s); }
        CFDataRef d = NULL;
        printf("req.%s.copydata=%d\n", name, (int)SecRequirementCopyData(r, 0, &d));
        if (d) {
            printf("req.%s.datalen=%ld\n", name, (long)CFDataGetLength(d));
            SecRequirementRef r2 = NULL;
            printf("req.%s.rt=%d\n", name, (int)SecRequirementCreateWithData(d, 0, &r2));
            if (r2) {
                CFStringRef s2 = NULL;
                SecRequirementCopyString(r2, 0, &s2);
                if (s2) { char b2[256]; CFStringGetCString(s2, b2, sizeof b2, kCFStringEncodingUTF8); printf("req.%s.rteq=%d\n", name, strcmp(b1, b2) == 0); CFRelease(s2); }
                CFRelease(r2);
            }
            CFRelease(d);
        }
        CFRelease(r);
    }
}

static void section_code(void) {
    req_str("anchor", CFSTR("anchor apple"));
    req_str("ident", CFSTR("identifier \"com.example.b35\" and anchor apple"));
    req_str("bogus", CFSTR("bogus !!!"));
    SecCodeRef self = NULL;
    printf("code.self=%d nonnull=%d\n", (int)SecCodeCopySelf(0, &self), self != NULL);
    SecStaticCodeRef stc = NULL;
    if (self) {
        printf("code.static=%d nonnull=%d\n", (int)SecCodeCopyStaticCode(self, 0, &stc), stc != NULL);
        printf("code.selfvalid=%d\n", (int)SecCodeCheckValidity(self, 0, NULL));
        CFURLRef path = NULL;
        printf("code.path=%d nonnull=%d\n", (int)SecCodeCopyPath(stc, 0, &path), path != NULL);
        if (path) {
            CFStringRef last = CFURLCopyLastPathComponent(path);
            char buf[128] = "?"; if (last) { CFStringGetCString(last, buf, sizeof buf, kCFStringEncodingUTF8); CFRelease(last); }
            printf("code.pathlast.isprobe=%d\n", strstr(buf, "B35-probe") != NULL);
            CFRelease(path);
        }
        CFDictionaryRef info = NULL;
        printf("code.signinfo=%d nonnull=%d\n", (int)SecCodeCopySigningInformation(stc, 0, &info), info != NULL);
        if (info) { print_keys("code.info", info); CFRelease(info); }
        SecRequirementRef dr = NULL;
        printf("code.dr=%d nonnull=%d\n", (int)SecCodeCopyDesignatedRequirement(stc, 0, &dr), dr != NULL);
        if (dr) {
            CFStringRef ds = NULL;
            SecRequirementCopyString(dr, 0, &ds);
            if (ds) {
                char buf[256]; CFStringGetCString(ds, buf, sizeof buf, kCFStringEncodingUTF8);
                size_t bl = strlen(buf);
                printf("code.drstr.iscdhash=%d len=%ld\n", strncmp(buf, "cdhash H\"", 9) == 0 && bl > 10 && buf[bl - 1] == '"', (long)bl);
                CFRelease(ds);
            }
            CFRelease(dr);
        }
        printf("code.staticvalid=%d\n", (int)SecStaticCodeCheckValidity(stc, 0, NULL));
        printf("code.mapmemory=%d\n", (int)SecCodeMapMemory(stc, 0));
        CFDataRef dummy = CFDataCreate(NULL, (const uint8_t*)"x", 1);
        printf("code.validatefile=%d\n", (int)SecCodeValidateFileResource(stc, CFSTR("Info.plist"), dummy, 0));
        CFRelease(dummy);
        CFRelease(stc);
        CFRelease(self);
    }
    SecCodeRef xc = NULL;
    printf("code.xpcnull=%d nonnull=%d\n", (int)SecCodeCreateWithXPCMessage(NULL, 0, &xc), xc != NULL);
    if (xc) CFRelease(xc);
}

static void section_random(void) {
    printf("random.default_nonnull=%d\n", kSecRandomDefault != NULL);
    uint8_t buf[16]; memset(buf, 0, sizeof buf);
    printf("random.copybytes.null=%d\n", (int)SecRandomCopyBytes(NULL, sizeof buf, buf));
    printf("random.copybytes.default=%d\n", (int)SecRandomCopyBytes(kSecRandomDefault, sizeof buf, buf));
    printf("random.copybytes.zero=%d\n", (int)SecRandomCopyBytes(NULL, 0, NULL));
    printf("random.copybytes.nullbuf=%d\n", (int)SecRandomCopyBytes(NULL, 4, NULL));
    CFDataRef d = SecRandomCopyData(kSecRandomDefault, 8);
    printf("random.copydata.default=%ld\n", d ? (long)CFDataGetLength(d) : -1L);
    if (d) CFRelease(d);
    d = SecRandomCopyData(NULL, 8);
    printf("random.copydata.null=%ld\n", d ? (long)CFDataGetLength(d) : -1L);
    if (d) CFRelease(d);
    d = SecRandomCopyData(kSecRandomDefault, 0);
    printf("random.copydata.zero=%ld\n", d ? (long)CFDataGetLength(d) : -1L);
    if (d) CFRelease(d);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "key")) section_key();
    if (!strcmp(which, "all") || !strcmp(which, "ac")) section_ac();
    if (!strcmp(which, "all") || !strcmp(which, "misc")) section_misc();
    if (!strcmp(which, "all") || !strcmp(which, "policy")) section_policy();
    if (!strcmp(which, "all") || !strcmp(which, "item")) section_item();
    if (!strcmp(which, "all") || !strcmp(which, "code")) section_code();
    if (!strcmp(which, "all") || !strcmp(which, "random")) section_random();
    return 0;
}
