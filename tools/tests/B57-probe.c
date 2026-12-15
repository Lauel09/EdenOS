// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include "B57-certs.h"

#if !defined(EDEN_BUILD)
extern CFDictionaryRef SecTrustCopyResult(SecTrustRef);
#else
typedef void CSSM_KEY;
OSStatus SecTrustGetTPHandle(SecTrustRef, CSSM_TP_HANDLE *);
#endif
extern OSStatus SecPKCS12Import(CFDataRef, CFDictionaryRef, CFArrayRef *);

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
        printf("data:%ld/%08x", (long)CFDataGetLength((CFDataRef)v), fnv1a(CFDataGetBytePtr((CFDataRef)v), (size_t)CFDataGetLength((CFDataRef)v)));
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
        printf("dict%ld{\n", (long)CFDictionaryGetCount(d));
        const void *keys[64];
        const void *vals[64];
        CFIndex n = CFDictionaryGetCount(d);
        if (n > 64) n = 64;
        CFDictionaryGetKeysAndValues(d, keys, vals);
        for (CFIndex i = 0; i < n; i++) {
            char kb[256] = {0};
            CFStringGetCString((CFStringRef)keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
            printf("%s%s%s=", ind, depth == 0 ? "" : "  ", kb);
            dump((CFTypeRef)vals[i], depth + 1, kb);
            printf("\n");
        }
        printf("%s}", ind);
    } else if (t == SecCertificateGetTypeID()) {
        CFDataRef d = SecCertificateCopyData((SecCertificateRef)v);
        printf("cert:%ld/%08x", d ? (long)CFDataGetLength(d) : -1L, d ? fnv1a(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d)) : 0);
        if (d) CFRelease(d);
    } else if (t == SecKeyGetTypeID()) {
        printf("key");
    } else if (t == SecIdentityGetTypeID()) {
        SecCertificateRef c = NULL;
        SecKeyRef k = NULL;
        OSStatus s1 = SecIdentityCopyCertificate((SecIdentityRef)v, &c);
        OSStatus s2 = SecIdentityCopyPrivateKey((SecIdentityRef)v, &k);
        printf("ident{certst=%d keyst=%d ", (int)s1, (int)s2);
        if (c) dump(c, depth + 1, NULL);
        printf("}");
        if (c) CFRelease(c);
        if (k) CFRelease(k);
    } else if (t == SecTrustGetTypeID()) {
        printf("trust");
    } else {
        printf("othertype:%lu", (unsigned long)t);
    }
}

static SecCertificateRef mk(const unsigned char *d, size_t n) {
    CFDataRef cd = CFDataCreate(kCFAllocatorDefault, d, (CFIndex)n);
    SecCertificateRef c = cd ? SecCertificateCreateWithData(kCFAllocatorDefault, cd) : NULL;
    if (cd) CFRelease(cd);
    return c;
}

static void values_one(const char *tag, const unsigned char *der, size_t len) {
    SecCertificateRef c = mk(der, len);
    printf("%s cert=%d\n", tag, c != NULL);
    if (!c) return;
    CFDictionaryRef v = SecCertificateCopyValues(c, NULL, NULL);
    printf("%s.values ", tag);
    dump(v, 0, NULL);
    printf("\n");
    if (v) CFRelease(v);
    CFRelease(c);
}

static void values_checks(void) {
    values_one("othername", kB57OtherNameDer, sizeof kB57OtherNameDer);
    values_one("polqual", kB57PolQualDer, sizeof kB57PolQualDer);
    values_one("triple", kB57TripleDer, sizeof kB57TripleDer);
}

static SecIdentityRef make_id(SecCertificateRef *outCert, SecKeyRef *outKey) {
    SecCertificateRef cert = mk(kB57PkCertDer, sizeof kB57PkCertDer);
    CFDataRef kd = CFDataCreate(kCFAllocatorDefault, kB57PkKey1Der, sizeof kB57PkKey1Der);
    CFMutableDictionaryRef kat = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(kat, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(kat, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFErrorRef err = NULL;
    SecKeyRef key = kd ? SecKeyCreateWithData(kd, kat, &err) : NULL;
    if (kd) CFRelease(kd);
    CFRelease(kat);
    printf("mkid key=%d err=%ld\n", key != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    SecIdentityRef id = (cert && key) ? SecIdentityCreate(kCFAllocatorDefault, cert, key) : NULL;
    printf("mkid ident=%d\n", id != NULL);
    *outCert = cert;
    *outKey = key;
    return id;
}

static void certpref_checks(void) {
    SecCertificateRef c = mk(kB57PkCertDer, sizeof kB57PkCertDer);
    SecCertificateRef out = (SecCertificateRef)(uintptr_t)0x1;
    OSStatus st = SecCertificateCopyPreference(CFSTR("b57cert@test"), 0, &out);
    printf("certpref.copyunset st=%d untouched=%d\n", (int)st, out == (SecCertificateRef)(uintptr_t)0x1);
    if (out && out != (SecCertificateRef)(uintptr_t)0x1) CFRelease(out);
    out = (SecCertificateRef)(uintptr_t)0x1;
    st = SecCertificateCopyPreference(NULL, 0, &out);
    printf("certpref.copynullname st=%d untouched=%d\n", (int)st, out == (SecCertificateRef)(uintptr_t)0x1);
    if (out && out != (SecCertificateRef)(uintptr_t)0x1) CFRelease(out);
    printf("certpref.copynullout st=%d\n", (int)SecCertificateCopyPreference(CFSTR("b57cert@test"), 0, NULL));
    printf("certpref.setnullname st=%d\n", (int)SecCertificateSetPreference(c, NULL, 0, NULL));
    printf("certpref.setpreferrednullname st=%d\n", (int)SecCertificateSetPreferred(c, NULL, NULL));
    printf("certpreferred.copyunset nonnull=%d\n", SecCertificateCopyPreferred(CFSTR("b57cert@test"), NULL) != NULL);
    printf("certpreferred.copynullname nonnull=%d\n", SecCertificateCopyPreferred(NULL, NULL) != NULL);
    if (c) CFRelease(c);
}

static void cssm_checks(void) {
    SecCertificateRef c = mk(kB57PkCertDer, sizeof kB57PkCertDer);
    const CSSM_X509_NAME *nm = NULL;
    printf("cert.getsubject st=%d nm=%d\n", (int)SecCertificateGetSubject(c, &nm), nm != NULL);
    nm = NULL;
    printf("cert.getissuer st=%d nm=%d\n", (int)SecCertificateGetIssuer(c, &nm), nm != NULL);
    const CSSM_X509_ALGORITHM_IDENTIFIER *alg = NULL;
    CSSM_CL_HANDLE clh = 0;
    printf("cert.getalg st=%d alg=%d\n", (int)SecCertificateGetAlgorithmID(c, &alg), alg != NULL);
    printf("cert.getclh st=%d h=%llu\n", (int)SecCertificateGetCLHandle(c, &clh), (unsigned long long)clh);
    printf("cert.getsubject.null st=%d\n", (int)SecCertificateGetSubject(NULL, &nm));
    printf("cert.getissuer.null st=%d\n", (int)SecCertificateGetIssuer(NULL, &nm));
    printf("cert.getalg.null st=%d\n", (int)SecCertificateGetAlgorithmID(NULL, &alg));
    printf("cert.getclh.null st=%d\n", (int)SecCertificateGetCLHandle(NULL, &clh));
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    const void *v[1] = { c };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    SecTrustRef tr = NULL;
    printf("trust.create=%d\n", (int)SecTrustCreateWithCertificates(certs, pol, &tr));
    if (tr) {
        uint64_t tph = 0;
        printf("trust.gettph st=%d h=%llu\n", (int)SecTrustGetTPHandle(tr, (CSSM_TP_HANDLE *)&tph), (unsigned long long)tph);
        CFTypeRef cssmres = NULL;
        printf("trust.getcssmresult st=%d res=%d\n", (int)SecTrustGetCssmResult(tr, &cssmres), cssmres != NULL);
        if (cssmres) CFRelease(cssmres);
        OSStatus rc = 0;
        printf("trust.getcssmcode st=%d code=%d\n", (int)SecTrustGetCssmResultCode(tr, &rc), (int)rc);
        CFRelease(tr);
    }
    CFRelease(certs);
    SecPolicyRef p2 = SecPolicyCreateBasicX509();
    CSSM_DATA val = { 0, NULL };
    printf("policy.setvalue st=%d\n", (int)SecPolicySetValue(p2, &val));
    uint64_t ph = 0;
    printf("policy.gettp st=%d h=%llu\n", (int)SecPolicyGetTPHandle(p2, (CSSM_TP_HANDLE *)&ph), (unsigned long long)ph);
    CFRelease(p2);
    CFRelease(pol);
    if (c) CFRelease(c);
}

static void handles_checks(void) {
    SecCertificateRef cert;
    SecKeyRef key;
    SecIdentityRef id = make_id(&cert, &key);
    CSSM_KEY *ck = NULL;
    printf("key.getcssmkey st=%d ck=%d\n", (int)SecKeyGetCSSMKey(key, &ck), ck != NULL);
    if (ck) free(ck);
    CSSM_CSP_HANDLE ch = 0;
    printf("key.getcsp st=%d h=%llu\n", (int)SecKeyGetCSPHandle(key, &ch), (unsigned long long)ch);
    printf("key.getcssmkey.null st=%d\n", (int)SecKeyGetCSSMKey(NULL, &ck));
    SecKeychainRef kc = NULL;
    printf("kc.default st=%d kc=%d\n", (int)SecKeychainCopyDefault(&kc), kc != NULL);
    if (kc) {
        CSSM_CSP_HANDLE h1 = 0;
        printf("kc.getcsp st=%d h=%llu\n", (int)SecKeychainGetCSPHandle(kc, &h1), (unsigned long long)h1);
        uint64_t h2 = 0;
        printf("kc.getdldb st=%d h=%llu\n", (int)SecKeychainGetDLDBHandle(kc, (CSSM_DL_DB_HANDLE *)&h2), (unsigned long long)h2);
        CFRelease(kc);
    }
    if (key) {
        CFDataRef uid = NULL;
        printf("keyitem.getuid st=%d uid=%d\n", (int)SecKeychainItemGetUniqueRecordID((SecKeychainItemRef)key, &uid), uid != NULL);
        if (uid) CFRelease(uid);
    }
    if (key) CFRelease(key);
    if (cert) CFRelease(cert);
    if (id) CFRelease(id);
}

static void trustcopykey_checks(void) {
    SecCertificateRef c = mk(kB57PkCertDer, sizeof kB57PkCertDer);
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    const void *v[1] = { c };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    SecTrustRef tr = NULL;
    printf("trust.create=%d\n", (int)SecTrustCreateWithCertificates(certs, pol, &tr));
    if (tr) {
        SecKeyRef k1 = SecTrustCopyPublicKey(tr);
        printf("trust.copypubkey.preeval=%d\n", k1 != NULL);
        if (k1) CFRelease(k1);
        SecKeyRef k2 = SecTrustCopyKey(tr);
        printf("trust.copykey=%d ", k2 != NULL);
        if (k2) {
            CFDataRef d = SecKeyCopyExternalRepresentation(k2, NULL);
            printf("extlen=%ld fnv=%08x\n", d ? (long)CFDataGetLength(d) : -1L, d ? fnv1a(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d)) : 0);
            if (d) CFRelease(d);
            CFRelease(k2);
        } else printf("\n");
        const void *pv[1] = { pol };
        CFArrayRef pa = CFArrayCreate(kCFAllocatorDefault, pv, 1, &kCFTypeArrayCallBacks);
        printf("trust.setpolicies.array st=%d\n", (int)SecTrustSetPolicies(tr, pa));
        printf("trust.setpolicies.single st=%d\n", (int)SecTrustSetPolicies(tr, (CFTypeRef)pol));
        printf("trust.setpolicies.null st=%d\n", (int)SecTrustSetPolicies(tr, NULL));
        CFRelease(pa);
        printf("trust.setsct.null st=%d\n", (int)SecTrustSetSignedCertificateTimestamps(tr, NULL));
        CFMutableArrayRef sd = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        printf("trust.setsct.emptyarr st=%d\n", (int)SecTrustSetSignedCertificateTimestamps(tr, sd));
        CFRelease(sd);
        CFMutableDictionaryRef sctd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        const void *sv[1] = { sctd };
        CFArrayRef sa = CFArrayCreate(kCFAllocatorDefault, sv, 1, &kCFTypeArrayCallBacks);
        printf("trust.setsct.dictarr st=%d\n", (int)SecTrustSetSignedCertificateTimestamps(tr, sa));
        CFRelease(sa);
        CFRelease(sctd);
        CFRelease(tr);
    }
    CFRelease(certs);
    CFRelease(pol);
    if (c) CFRelease(c);
}

static void kcsurface_checks(void) {
    SecKeychainRef kc = NULL;
    OSStatus st = SecKeychainCopyDefault(&kc);
    printf("kc.default st=%d kc=%d\n", (int)st, kc != NULL);
    if (kc) {
        printf("kc.getstatus.null st=%d\n", (int)SecKeychainGetStatus(kc, NULL));
        SecPreferencesDomain dom = 0;
        printf("kc.prefdom st=%d dom=%d\n", (int)SecKeychainGetPreferenceDomain(&dom), (int)dom);
        Boolean ia = true;
        printf("kc.interact st=%d allowed=%d\n", (int)SecKeychainGetUserInteractionAllowed(&ia), (int)ia);
        CFRelease(kc);
    }
    kc = NULL;
    st = SecKeychainCopyDomainDefault(kSecPreferencesDomainUser, &kc);
    printf("kc.domdefault st=%d kc=%d\n", (int)st, kc != NULL);
    if (kc) CFRelease(kc);
    CFArrayRef sl = NULL;
    printf("kc.searchlist st=%d slnull=%d\n", (int)SecKeychainCopySearchList(&sl), sl == NULL);
    if (sl) CFRelease(sl);
    sl = NULL;
    st = SecKeychainCopyDomainSearchList(kSecPreferencesDomainUser, &sl);
    printf("kc.domsearchlist st=%d count=%ld\n", (int)st, sl ? (long)CFArrayGetCount(sl) : -1L);
    if (sl) CFRelease(sl);
    uint32_t ver = 0;
    printf("kc.version st=%d ver=%u\n", (int)SecKeychainGetVersion(&ver), (unsigned)ver);
    printf("kc.version.null st=%d\n", (int)SecKeychainGetVersion(NULL));
}

static void pkcs12_one(const char *tag, const unsigned char *d, size_t n, const char *pass, int usePass, int useOpts) {
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, d, (CFIndex)n);
    CFMutableDictionaryRef opts = NULL;
    if (useOpts) {
        opts = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (usePass) {
            CFStringRef ps = CFStringCreateWithCString(kCFAllocatorDefault, pass, kCFStringEncodingUTF8);
            CFDictionarySetValue(opts, kSecImportExportPassphrase, ps);
            CFRelease(ps);
        }
    }
    CFArrayRef items = NULL;
    OSStatus st = SecPKCS12Import(data, opts, &items);
    printf("%s ok=%d items=%ld\n", tag, items != NULL, items ? (long)CFArrayGetCount(items) : -1L);
    if (!items) printf("%s st=%d\n", tag, (int)st);
    if (items) {
        for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
            CFDictionaryRef it = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            printf("%s item%ld ", tag, (long)i);
            dump(it, 0, NULL);
            printf("\n");
            CFTypeRef idv = CFDictionaryGetValue(it, kSecImportItemIdentity);
            if (idv && CFGetTypeID(idv) == SecIdentityGetTypeID()) {
                SecKeyRef kk = NULL;
                if (SecIdentityCopyPrivateKey((SecIdentityRef)idv, &kk) == 0 && kk) {
                    CFDataRef ex = SecKeyCopyExternalRepresentation(kk, NULL);
                    printf("%s item%ld keyext len=%ld fnv=%08x\n", tag, (long)i, ex ? (long)CFDataGetLength(ex) : -1L, ex ? fnv1a(CFDataGetBytePtr(ex), (size_t)CFDataGetLength(ex)) : 0);
                    if (ex) CFRelease(ex);
                    CFRelease(kk);
                }
            }
            printf("%s item%ld label=%d keyid=%d trust=%d chain=%d\n", tag, (long)i,
                   CFDictionaryGetValue(it, kSecImportItemLabel) != NULL,
                   CFDictionaryGetValue(it, kSecImportItemKeyID) != NULL,
                   CFDictionaryGetValue(it, kSecImportItemTrust) != NULL,
                   CFDictionaryGetValue(it, kSecImportItemCertChain) != NULL);
        }
        CFRelease(items);
    }
    if (opts) CFRelease(opts);
    CFRelease(data);
}

static void pkcs12_checks(void) {
    pkcs12_one("p12modern.ok", kB57ModernP12Der, sizeof kB57ModernP12Der, "pw123", 1, 1);
    pkcs12_one("p12modern.wrong", kB57ModernP12Der, sizeof kB57ModernP12Der, "wrong", 1, 1);
    pkcs12_one("p12modern.nopass", kB57ModernP12Der, sizeof kB57ModernP12Der, NULL, 0, 1);
    pkcs12_one("p12modern.nullopts", kB57ModernP12Der, sizeof kB57ModernP12Der, NULL, 0, 0);
    pkcs12_one("p12legacy3.ok", kB57Legacy3P12Der, sizeof kB57Legacy3P12Der, "pw123", 1, 1);
    pkcs12_one("p12legacy3.wrong", kB57Legacy3P12Der, sizeof kB57Legacy3P12Der, "wrong", 1, 1);
    pkcs12_one("p12certonly.ok", kB57CertOnlyP12Der, sizeof kB57CertOnlyP12Der, "pw123", 1, 1);
    pkcs12_one("p12chain.ok", kB57ChainP12Der, sizeof kB57ChainP12Der, "pw123", 1, 1);
    pkcs12_one("p12empty", (const unsigned char *)"", 0, "pw123", 1, 1);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");
    if (all || !strcmp(sel, "values")) values_checks();
    if (all || !strcmp(sel, "certpref")) certpref_checks();
    if (all || !strcmp(sel, "cssm")) cssm_checks();
    if (all || !strcmp(sel, "handles")) handles_checks();
    if (all || !strcmp(sel, "trustcopykey")) trustcopykey_checks();
    if (all || !strcmp(sel, "kcsurface")) kcsurface_checks();
    if (all || !strcmp(sel, "pkcs12")) pkcs12_checks();
    return 0;
}
