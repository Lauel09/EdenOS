// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include "B56-certs.h"

#if !defined(EDEN_BUILD)
extern CFDictionaryRef SecTrustCopyResult(SecTrustRef);
#endif
extern SecKeyRef SecKeyGenerateSymmetric(CFDictionaryRef, CFErrorRef *);
extern SecKeyRef SecKeyCreateFromData(CFDictionaryRef, CFDataRef, CFErrorRef *);

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static void dump(CFTypeRef v, int depth, const char *keyHint) {
    if (!v) { printf("(null)"); return; }
    CFTypeID t = CFGetTypeID(v);
    char ind[32];
    memset(ind, ' ', (size_t)depth * 2);
    ind[depth * 2] = 0;
    if (keyHint && !strcmp(keyHint, "TrustEvaluationDate")) { printf("date:present"); return; }
    if (t == CFStringGetTypeID()) {
        char b[1024] = {0};
        CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8);
        printf("str:%s", b);
    } else if (t == CFNumberGetTypeID()) {
        long long x = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x);
        printf("num:%lld", x);
    } else if (t == CFBooleanGetTypeID()) {
        printf("bool:%d", CFBooleanGetValue((CFBooleanRef)v));
    } else if (t == CFDataGetTypeID()) {
        printf("data:%ld/%08x", (long)CFDataGetLength((CFDataRef)v), fnv1a(CFDataGetBytePtr((CFDataRef)v), CFDataGetLength((CFDataRef)v)));
    } else if (t == CFDateGetTypeID()) {
        printf("date:%lld", (long long)llround(CFDateGetAbsoluteTime((CFDateRef)v)));
    } else if (t == CFURLGetTypeID()) {
        char b[1024] = {0};
        CFStringRef s = CFURLGetString((CFURLRef)v);
        if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
        printf("url:%s", b);
    } else if (t == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)v;
        printf("arr%ld[", (long)CFArrayGetCount(a));
        for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
            if (i) printf(",");
            dump(CFArrayGetValueAtIndex(a, i), depth + 1, NULL);
        }
        printf("]");
    } else if (t == CFDictionaryGetTypeID()) {
        CFDictionaryRef d = (CFDictionaryRef)v;
        CFIndex n = CFDictionaryGetCount(d);
        CFStringRef keys[64];
        if (n > 64) n = 64;
        CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
        for (CFIndex i = 0; i < n; i++) for (CFIndex j = i + 1; j < n; j++) {
            if (CFGetTypeID(keys[i]) != CFStringGetTypeID() || CFGetTypeID(keys[j]) != CFStringGetTypeID()) continue;
            if (CFStringCompare(keys[i], keys[j], 0) == kCFCompareGreaterThan) { CFStringRef tt = keys[i]; keys[i] = keys[j]; keys[j] = tt; }
        }
        printf("dict%ld{", (long)CFDictionaryGetCount(d));
        for (CFIndex i = 0; i < n; i++) {
            char kb[256] = {0};
            if (CFGetTypeID(keys[i]) == CFStringGetTypeID()) CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
            else snprintf(kb, sizeof kb, "t%lu", (unsigned long)CFGetTypeID(keys[i]));
            printf("\n%s  %s=", ind, kb);
            dump(CFDictionaryGetValue(d, keys[i]), depth + 1, kb);
        }
        printf("\n%s}", ind);
    } else {
        printf("type%lu", (unsigned long)t);
    }
}

static SecCertificateRef make_cert(const unsigned char *der, size_t len) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, len);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}

static uint32_t cert_hash(SecCertificateRef c) {
    CFDataRef d = c ? SecCertificateCopyData(c) : NULL;
    uint32_t h = d ? fnv1a(CFDataGetBytePtr(d), CFDataGetLength(d)) : 0;
    if (d) CFRelease(d);
    return h;
}

static void serial_line(const char *tag, SecCertificateRef c) {
#ifdef EDEN_BUILD
    CFDataRef sn = c ? SecCertificateCopySerialNumber(c) : NULL;
    printf("%s.serialerr=%ld ", tag, sn ? 0L : -67690L);
#else
    CFErrorRef sne = NULL;
    CFDataRef sn = SecCertificateCopySerialNumber(c, &sne);
    printf("%s.serialerr=%ld ", tag, sne ? (long)CFErrorGetCode(sne) : 0L);
    if (sne) CFRelease(sne);
#endif
    dump(sn, 0, NULL);
    printf("\n");
    if (sn) CFRelease(sn);
}

static void values_one(const char *tag, const unsigned char *der, size_t len) {
    SecCertificateRef c = make_cert(der, len);
    printf("%s cert=%d\n", tag, c != NULL);
    if (!c) return;
    CFErrorRef err = NULL;
    CFDictionaryRef vals = SecCertificateCopyValues(c, NULL, &err);
    printf("%s.values err=%ld\n", tag, err ? (long)CFErrorGetCode(err) : 0L);
    dump(vals, 0, NULL);
    printf("\n");
    if (vals) CFRelease(vals);
    if (err) CFRelease(err);
    serial_line(tag, c);
    CFRelease(c);
}

static void values_checks(void) {
    values_one("mega", kB56MegaDer, sizeof kB56MegaDer);
    values_one("var2", kB56Var2Der, sizeof kB56Var2Der);
    values_one("v3", kB56V3Der, sizeof kB56V3Der);
    values_one("v4", kB56V4Der, sizeof kB56V4Der);
    values_one("v5", kB56V5Der, sizeof kB56V5Der);
    values_one("v6", kB56V6Der, sizeof kB56V6Der);
    serial_line("nullcert", NULL);
}

static void trust_one(const char *tag, SecCertificateRef c, int anchored, const char *host, int vmode) {
    SecPolicyRef pol;
    if (host) {
        CFStringRef hn = CFStringCreateWithCString(kCFAllocatorDefault, host, kCFStringEncodingUTF8);
        pol = SecPolicyCreateSSL(true, hn);
        CFRelease(hn);
    } else {
        pol = SecPolicyCreateBasicX509();
    }
    const void *v[1] = { c };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    SecTrustRef tr = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs, pol, &tr);
    printf("%s create=%d ", tag, (int)st);
    if (!tr) { printf("\n"); CFRelease(pol); CFRelease(certs); return; }
    if (anchored) {
        CFArrayRef a = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
        printf("anchor=%d ", (int)SecTrustSetAnchorCertificates(tr, a));
        CFRelease(a);
    }
    if (vmode == 1 || vmode == 2) {
        CFDateRef dd = CFDateCreate(kCFAllocatorDefault, vmode == 1 ? (5049129600.0 - 978307200.0) : 0);
        SecTrustSetVerifyDate(tr, dd);
        CFRelease(dd);
    }
    CFDictionaryRef res = SecTrustCopyResult(tr);
    printf("result ");
    dump(res, 0, NULL);
    printf("\n");
    if (res) CFRelease(res);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(tr, &err);
    printf("%s eval ok=%d err=%ld\n", tag, ok, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    CFRelease(tr);
    CFRelease(pol);
    CFRelease(certs);
}

#define TCASE(tag, der, anch, host, vm) do { \
    SecCertificateRef cc = make_cert(der, sizeof der); \
    if (cc) { trust_one(tag, cc, anch, host, vm); CFRelease(cc); } else printf("%s cert=0\n", tag); \
} while (0)

static void trust_checks(void) {
    TCASE("t7.sslgood.anch", kB56T7Der, 1, "example.com", 0);
    TCASE("t7.sslbad.anch", kB56T7Der, 1, "mismatch.example", 0);
    TCASE("t7.basic.anch", kB56T7Der, 1, NULL, 0);
    TCASE("t8.sslgood.anch", kB56T8Der, 1, "example.com", 0);
    TCASE("t8.sslbad.anch", kB56T8Der, 1, "mismatch.example", 0);
    TCASE("t8.sslbad.unanch", kB56T8Der, 0, "mismatch.example", 0);
    TCASE("t1.sslgood.anch", kB56T1Der, 1, "example.com", 0);
    TCASE("t1.sslbad.anch", kB56T1Der, 1, "mismatch.example", 0);
    TCASE("t1.sslbad.unanch", kB56T1Der, 0, "mismatch.example", 0);
    TCASE("t5.sslgood.anch", kB56T5Der, 1, "example.com", 0);
    TCASE("t5.sslbad.anch", kB56T5Der, 1, "mismatch.example", 0);
    TCASE("t5.sslbad.unanch", kB56T5Der, 0, "mismatch.example", 0);
    TCASE("t2.sslgood.anch", kB56T2Der, 1, "example.com", 0);
    TCASE("t2.sslbad.unanch", kB56T2Der, 0, "mismatch.example", 0);
    TCASE("t3.sslgood.anch", kB56T3Der, 1, "example.com", 0);
    TCASE("t4.basic.anch", kB56T4Der, 1, NULL, 0);
    TCASE("t4.sslgood.anch", kB56T4Der, 1, "example.com", 0);
    TCASE("t4.sslbad.anch", kB56T4Der, 1, "mismatch.example", 0);
    TCASE("t4.sslbad.unanch", kB56T4Der, 0, "mismatch.example", 0);
    TCASE("t4.sslgood.anch.late", kB56T4Der, 1, "example.com", 1);
    TCASE("t4.sslbad.anch.late", kB56T4Der, 1, "mismatch.example", 1);
    TCASE("t4.sslgood.anch.early", kB56T4Der, 1, "example.com", 2);
    TCASE("t4.sslbad.anch.early", kB56T4Der, 1, "mismatch.example", 2);
    TCASE("t6.sslgood.anch", kB56T6Der, 1, "example.com", 0);
    TCASE("t6.sslbad.anch", kB56T6Der, 1, "mismatch.example", 0);
    TCASE("t9.sslgood.anch", kB56T9Der, 1, "example.com", 0);
    TCASE("t9.sslbad.anch", kB56T9Der, 1, "mismatch.example", 0);
}

static void identity_checks(void) {
    SecCertificateRef cert = make_cert(kB56T4Der, sizeof kB56T4Der);
    SecCertificateRef other = make_cert(kB56MegaDer, sizeof kB56MegaDer);
    if (!cert || !other) { printf("id.fix=0\n"); return; }
    CFDataRef kd = CFDataCreate(kCFAllocatorDefault, kB56T4KeyDer, sizeof kB56T4KeyDer);
    CFMutableDictionaryRef kat = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(kat, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(kat, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFErrorRef err = NULL;
    SecKeyRef key = kd ? SecKeyCreateWithData(kd, kat, &err) : NULL;
    if (kd) CFRelease(kd);
    CFRelease(kat);
    printf("id.keyimport k=%d err=%ld\n", key != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    if (!key) { CFRelease(cert); CFRelease(other); return; }
    SecIdentityRef mismatched = SecIdentityCreate(kCFAllocatorDefault, other, key);
    printf("id.create.mismatched=%d\n", mismatched != NULL);
    if (mismatched) CFRelease(mismatched);
    SecIdentityRef id = SecIdentityCreate(kCFAllocatorDefault, cert, key);
    printf("id.create matched=%d\n", id != NULL);
    if (!id) { CFRelease(key); CFRelease(cert); CFRelease(other); return; }
    CFStringRef name = CFSTR("b56idtest");
    printf("id.pref.clear=%d\n", (int)SecIdentitySetPreferred(NULL, name, NULL));
    printf("id.pref.copyunset=%d\n", SecIdentityCopyPreferred(name, NULL, NULL) != NULL);
    printf("id.pref.setnullname=%d\n", (int)SecIdentitySetPreferred(id, NULL, NULL));
    printf("id.pref.copynullname=%d\n", SecIdentityCopyPreferred(NULL, NULL, NULL) != NULL);
    printf("id.pref.setnull=%d\n", (int)SecIdentitySetPreferred(NULL, name, NULL));
    SecIdentityRef unset = NULL;
    OSStatus lst = SecIdentityCopyPreference(name, 0, NULL, &unset);
    printf("id.legacy.copyunset st=%d idnull=%d\n", (int)lst, unset == NULL);
    if (unset) CFRelease(unset);
    printf("id.legacy.setnull=%d\n", (int)SecIdentitySetPreference(NULL, name, 0));
    unset = (SecIdentityRef)(uintptr_t)0x1;
    lst = SecIdentityCopyPreference(name, 0, NULL, &unset);
    printf("id.legacy.copyafterclear st=%d untouched=%d\n", (int)lst, unset == (SecIdentityRef)(uintptr_t)0x1);
    if (unset && unset != (SecIdentityRef)(uintptr_t)0x1) CFRelease(unset);
    unset = (SecIdentityRef)(uintptr_t)0x1;
    lst = SecIdentityCopyPreference(NULL, 0, NULL, &unset);
    printf("id.legacy.copynullname st=%d untouched=%d\n", (int)lst, unset == (SecIdentityRef)(uintptr_t)0x1);
    if (unset && unset != (SecIdentityRef)(uintptr_t)0x1) CFRelease(unset);
    printf("id.legacy.setnullname=%d\n", (int)SecIdentitySetPreference(id, NULL, 0));
    printf("id.legacy.copynullout=%d\n", (int)SecIdentityCopyPreference(name, 0, NULL, NULL));
    CFRelease(id);
    CFRelease(key);
    CFRelease(cert);
    CFRelease(other);
}

static void symkey_dump(const char *tag, SecKeyRef k, CFErrorRef *errIn) {
    printf("%s k=%d err=%ld ", tag, k != NULL, errIn && *errIn ? (long)CFErrorGetCode(*errIn) : 0L);
    if (errIn && *errIn) { CFRelease(*errIn); *errIn = NULL; }
    if (k) {
        CFDictionaryRef at = SecKeyCopyAttributes(k);
        printf("attrs ");
        dump(at, 0, NULL);
        printf(" ");
        if (at) CFRelease(at);
        CFErrorRef e2 = NULL;
        CFDataRef er = SecKeyCopyExternalRepresentation(k, &e2);
        printf("extrep ");
        dump(er, 0, NULL);
        printf(" e2=%ld", e2 ? (long)CFErrorGetCode(e2) : 0L);
        if (er) CFRelease(er);
        if (e2) CFRelease(e2);
        CFRelease(k);
    }
    printf("\n");
}

static void symgen_checks(void) {
    struct { const char *tag; CFTypeRef type; int bits; int useBits; } cases[] = {
        { "symgen.aes256", kSecAttrKeyTypeAES, 256, 1 },
        { "symgen.aes128", kSecAttrKeyTypeAES, 128, 1 },
        { "symgen.aes129", kSecAttrKeyTypeAES, 129, 1 },
        { "symgen.des56", kSecAttrKeyTypeDES, 56, 1 },
        { "symgen.rsa2048", kSecAttrKeyTypeRSA, 2048, 1 },
        { "symgen.aesnosize", kSecAttrKeyTypeAES, 0, 0 },
        { "symgen.notype256", NULL, 256, 1 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (cases[i].type) CFDictionarySetValue(p, kSecAttrKeyType, cases[i].type);
        if (cases[i].useBits) {
            CFNumberRef b = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &cases[i].bits);
            CFDictionarySetValue(p, kSecAttrKeySizeInBits, b);
            CFRelease(b);
        }
        CFErrorRef err = NULL;
        SecKeyRef k = SecKeyGenerateSymmetric(p, &err);
        symkey_dump(cases[i].tag, k, &err);
        CFRelease(p);
    }
    struct { const char *tag; CFTypeRef type; int bits; long datalen; } fc[] = {
        { "symfrom.aes128data16", kSecAttrKeyTypeAES, 128, 16 },
        { "symfrom.aes128data8", kSecAttrKeyTypeAES, 128, 8 },
        { "symfrom.desdata8", kSecAttrKeyTypeDES, 56, 8 },
    };
    for (size_t i = 0; i < sizeof fc / sizeof fc[0]; i++) {
        CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(p, kSecAttrKeyType, fc[i].type);
        CFNumberRef b = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &fc[i].bits);
        CFDictionarySetValue(p, kSecAttrKeySizeInBits, b);
        CFRelease(b);
        uint8_t buf[64];
        for (int j = 0; j < 64; j++) buf[j] = (uint8_t)j;
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, fc[i].datalen);
        CFErrorRef err = NULL;
        SecKeyRef k = SecKeyCreateFromData(p, d, &err);
        symkey_dump(fc[i].tag, k, &err);
        CFRelease(d);
        CFRelease(p);
    }
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");
    if (all || !strcmp(sel, "values")) values_checks();
    if (all || !strcmp(sel, "trust")) trust_checks();
    if (all || !strcmp(sel, "identity")) identity_checks();
    if (all || !strcmp(sel, "symgen")) symgen_checks();
    return 0;
}
