// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "B57-certs.h"

extern OSStatus SecPKCS12Import(CFDataRef, CFDictionaryRef, CFArrayRef *);

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static CFDataRef dref(const unsigned char *d, size_t n) {
    return CFDataCreate(kCFAllocatorDefault, d, (CFIndex)n);
}

static void data_info(const char *tag, CFDataRef d) {
    printf("%s len=%ld fnv=%08x\n", tag, d ? (long)CFDataGetLength(d) : -1L,
           d ? fnv1a(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d)) : 0);
}

static CFDataRef cert_der(SecCertificateRef c) {
    return c ? SecCertificateCopyData(c) : NULL;
}

static CFDataRef key_ext(SecKeyRef k) {
    return k ? SecKeyCopyExternalRepresentation(k, NULL) : NULL;
}

/* Re-import an exported PKCS12 blob with SecPKCS12Import; print shape and,
 * for identity items, whether key/cert match the originals. */
static void reimp(const char *tag, CFDataRef blob, int mode, const char *pass,
                  CFDataRef origKeyExt, CFDataRef origCertDer) {
    CFArrayRef items = NULL;
    CFDictionaryRef opts = NULL;
    if (mode == 2 || mode == 4) {
        CFMutableDictionaryRef m = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef ps = CFStringCreateWithCString(kCFAllocatorDefault, mode == 4 ? "" : pass,
                                                   kCFStringEncodingUTF8);
        CFDictionarySetValue(m, kSecImportExportPassphrase, ps);
        CFRelease(ps);
        opts = m;
    }
    OSStatus st = SecPKCS12Import(blob, opts, &items);
    if (items) printf("%s ok=1 n=%ld\n", tag, (long)CFArrayGetCount(items));
    else printf("%s ok=0 st=%d n=-1\n", tag, (int)st);
    if (items) {
        for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
            CFDictionaryRef it = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            CFTypeRef idv = CFDictionaryGetValue(it, kSecImportItemIdentity);
            CFArrayRef chain = (CFArrayRef)CFDictionaryGetValue(it, kSecImportItemCertChain);
            printf("%s i%ld ident=%d label=%d keyid=%d trust=%d chain=%ld dictn=%ld\n",
                   tag, (long)i, idv != NULL,
                   CFDictionaryGetValue(it, kSecImportItemLabel) != NULL,
                   CFDictionaryGetValue(it, kSecImportItemKeyID) != NULL,
                   CFDictionaryGetValue(it, kSecImportItemTrust) != NULL,
                   chain ? (long)CFArrayGetCount(chain) : -1L, (long)CFDictionaryGetCount(it));
            if (chain) {
                for (CFIndex j = 0; j < CFArrayGetCount(chain); j++) {
                    CFDataRef cd = cert_der((SecCertificateRef)CFArrayGetValueAtIndex(chain, j));
                    int eq = (cd && origCertDer && CFEqual(cd, origCertDer)) ? 1 : 0;
                    printf("%s i%ld chain%ld eq=%d ", tag, (long)i, (long)j, eq);
                    data_info("der", cd);
                    if (cd) CFRelease(cd);
                }
            }
            if (idv && CFGetTypeID(idv) == SecIdentityGetTypeID()) {
                SecKeyRef kk = NULL;
                SecIdentityCopyPrivateKey((SecIdentityRef)idv, &kk);
                CFDataRef ex = key_ext(kk);
                int eq = (ex && origKeyExt && CFEqual(ex, origKeyExt)) ? 1 : 0;
                printf("%s i%ld keyeq=%d ", tag, (long)i, eq);
                data_info("keyext", ex);
                if (ex) CFRelease(ex);
                if (kk) CFRelease(kk);
            }
        }
        CFRelease(items);
    }
    if (opts) CFRelease(opts);
}

/* mode: 1=CFString pass, 2=CFData pass, 0=kp with NULL passphrase, 9=NULL kp, 5=CFNumber pass */
static void doexp(const char *tag, CFTypeRef item, SecExternalFormat fmt, uint32_t flags,
                  int mode, const char *pass, int keep, CFDataRef origKeyExt, CFDataRef origCertDer) {
    SecItemImportExportKeyParameters kp;
    memset(&kp, 0, sizeof kp);
    if (mode == 1) kp.passphrase = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, pass ? pass : "", kCFStringEncodingUTF8);
    else if (mode == 2) kp.passphrase = (CFTypeRef)CFDataCreate(kCFAllocatorDefault, (const uint8_t *)(pass ? pass : ""), pass ? (CFIndex)strlen(pass) : 0);
    else if (mode == 5) kp.passphrase = (CFTypeRef)CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &(int){42});
    CFDataRef out = (CFDataRef)(uintptr_t)0x1;
    OSStatus st = SecItemExport(item, fmt, flags, mode == 9 ? NULL : &kp, &out);
    int untouched = (out == (CFDataRef)(uintptr_t)0x1);
    printf("%s st=%d out=%d untouched=%d\n", tag, (int)st, (!untouched && out) ? 1 : 0, untouched);
    if (!untouched && out) {
        if (keep && !strcmp(tag, "exp.emptystr")) {
            reimp("exp.emptystr.emptyopts", out, 4, NULL, origKeyExt, origCertDer);
            reimp("exp.emptystr.nullopts", out, 0, NULL, origKeyExt, origCertDer);
            reimp("exp.emptystr.wrong", out, 2, "pw123", origKeyExt, origCertDer);
        } else if (keep) {
            reimp(tag, out, 2, pass && pass[0] ? pass : "pw123", origKeyExt, origCertDer);
            if (!strcmp(tag, "exp.arrCert")) {
                reimp("exp.arrCert.wrong", out, 2, "wrong", origKeyExt, origCertDer);
                reimp("exp.arrCert.nullopts", out, 0, NULL, origKeyExt, origCertDer);
            }
        }
        CFRelease(out);
    }
    if (kp.passphrase) CFRelease(kp.passphrase);
}

static SecKeychainRef make_kc(void) {
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B59");
    const char *pwpath = "/tmp/B59-probe.keychain.pw";
    unlink(path);
    unlink(pwpath);
    SecKeychainRef kc = NULL;
    OSStatus st = SecKeychainCreate(path, 6, "kcpass", false, NULL, &kc);
    printf("kc.create st=%d kc=%d\n", (int)st, kc != NULL);
    if (kc) {
        st = SecKeychainUnlock(kc, 6, "kcpass", true);
        printf("kc.unlock st=%d\n", (int)st);
    }
    return kc;
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");

    SecKeychainRef kc = make_kc();
    if (!kc) { printf("kc.missing\n"); return 0; }

    /* Floating identity from SecPKCS12Import (modern fixture): originals. */
    CFDataRef modern = dref(kB57ModernP12Der, sizeof kB57ModernP12Der);
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kSecImportExportPassphrase, CFSTR("pw123"));
    CFArrayRef mitems = NULL;
    SecPKCS12Import(modern, opts, &mitems);
    SecIdentityRef floatId = NULL;
    SecCertificateRef floatCert = NULL;
    SecKeyRef floatKey = NULL;
    if (mitems && CFArrayGetCount(mitems)) {
        floatId = (SecIdentityRef)CFDictionaryGetValue((CFDictionaryRef)CFArrayGetValueAtIndex(mitems, 0),
                                                       kSecImportItemIdentity);
        if (floatId) {
            SecIdentityCopyCertificate(floatId, &floatCert);
            SecIdentityCopyPrivateKey(floatId, &floatKey);
        }
    }
    CFDataRef origKeyExt = key_ext(floatKey);
    CFDataRef origCertDer = cert_der(floatCert);
    printf("float ident=%d\n", floatId != NULL);
    data_info("float.keyext", origKeyExt);
    data_info("float.cert", origCertDer);

    /* Mask floating DER cert/key. */
    SecCertificateRef derCert = NULL;
    SecKeyRef derKey = NULL;
    {
        CFDataRef cd = dref(kB57PkCertDer, sizeof kB57PkCertDer);
        derCert = SecCertificateCreateWithData(kCFAllocatorDefault, cd);
        CFRelease(cd);
        CFDataRef kd = dref(kB57PkKey1Der, sizeof kB57PkKey1Der);
        CFMutableDictionaryRef ka = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(ka, kSecAttrKeyType, kSecAttrKeyTypeRSA);
        CFDictionarySetValue(ka, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
        derKey = SecKeyCreateWithData(kd, ka, NULL);
        CFRelease(kd);
        CFRelease(ka);
    }
    printf("der cert=%d key=%d\n", derCert != NULL, derKey != NULL);

    /* Keychain-backed identity: import legacy3 into the keychain. */
    CFDataRef legacy = dref(kB57Legacy3P12Der, sizeof kB57Legacy3P12Der);
    SecExternalFormat fmt = kSecFormatPKCS12;
    SecExternalItemType itype = kSecItemTypeUnknown;
    SecItemImportExportKeyParameters ikp;
    memset(&ikp, 0, sizeof ikp);
    ikp.passphrase = (CFTypeRef)CFSTR("pw123");
    CFArrayRef kitems = NULL;
    OSStatus ist = SecItemImport(legacy, NULL, &fmt, &itype, 0, &ikp, kc, &kitems);
    printf("kcimp st=%d fmt=%u type=%u n=%ld\n", (int)ist, (unsigned)fmt, (unsigned)itype,
           kitems ? (long)CFArrayGetCount(kitems) : -1L);
    CFTypeRef kcFirst = (kitems && CFArrayGetCount(kitems)) ? CFArrayGetValueAtIndex(kitems, 0) : NULL;
    SecCertificateRef kcCert = NULL;
    SecKeyRef kcKey = NULL;
    if (kcFirst && CFGetTypeID(kcFirst) == SecIdentityGetTypeID()) {
        SecIdentityCopyCertificate((SecIdentityRef)kcFirst, &kcCert);
        SecIdentityCopyPrivateKey((SecIdentityRef)kcFirst, &kcKey);
    }
    printf("kcimp ident=%d cert=%d key=%d\n", kcFirst && CFGetTypeID(kcFirst) == SecIdentityGetTypeID(),
           kcCert != NULL, kcKey != NULL);
    if (kcCert) {
        CFDataRef cd = cert_der(kcCert);
        printf("kcimp.certeq=%d\n", (cd && origCertDer && CFEqual(cd, origCertDer)) ? 1 : 0);
        if (cd) CFRelease(cd);
    }
    if (!kcFirst) { printf("kcimp.missing\n"); return 0; }

    const void *vI[1] = { kcFirst };
    CFArrayRef aIdent = CFArrayCreate(kCFAllocatorDefault, vI, 1, &kCFTypeArrayCallBacks);
    const void *vCK[2] = { kcCert, kcKey };
    CFArrayRef aCK = CFArrayCreate(kCFAllocatorDefault, vCK, 2, &kCFTypeArrayCallBacks);
    const void *vC[1] = { kcCert };
    CFArrayRef aCert = CFArrayCreate(kCFAllocatorDefault, vC, 1, &kCFTypeArrayCallBacks);
    const void *vK[1] = { kcKey };
    CFArrayRef aKey = CFArrayCreate(kCFAllocatorDefault, vK, 1, &kCFTypeArrayCallBacks);
    const void *vFI[1] = { floatId };
    CFArrayRef aFloat = CFArrayCreate(kCFAllocatorDefault, vFI, 1, &kCFTypeArrayCallBacks);
    const void *vFC[1] = { derCert };
    CFArrayRef aFloatCert = CFArrayCreate(kCFAllocatorDefault, vFC, 1, &kCFTypeArrayCallBacks);
    CFArrayRef aEmpty = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    const void *vS[1] = { (void *)CFSTR("hi") };
    CFArrayRef aStr = CFArrayCreate(kCFAllocatorDefault, vS, 1, &kCFTypeArrayCallBacks);

    if (all || !strcmp(sel, "export")) {
        doexp("exp.arrIdent", aIdent, kSecFormatPKCS12, 0, 1, "pw123", 1, origKeyExt, origCertDer);
        doexp("exp.singleIdent", kcFirst, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("exp.arrCK", aCK, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("exp.arrCert", aCert, kSecFormatPKCS12, 0, 1, "pw123", 1, origKeyExt, origCertDer);
        doexp("exp.arrKey", aKey, kSecFormatPKCS12, 0, 1, "pw123", 1, origKeyExt, origCertDer);
        doexp("exp.singleCert", kcCert, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("exp.singleKey", kcKey, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("exp.dataPass", aIdent, kSecFormatPKCS12, 0, 2, "pw123", 1, origKeyExt, origCertDer);
        doexp("exp.emptystr", aIdent, kSecFormatPKCS12, 0, 1, "", 1, origKeyExt, origCertDer);
        doexp("exp.pemflag", aIdent, kSecFormatPKCS12, kSecItemPemArmour, 1, "pw123", 0, origKeyExt, origCertDer);
    }
    if (all || !strcmp(sel, "errors")) {
        doexp("err.nullkp", aIdent, kSecFormatPKCS12, 0, 9, NULL, 0, origKeyExt, origCertDer);
        doexp("err.nopass", aIdent, kSecFormatPKCS12, 0, 0, NULL, 0, origKeyExt, origCertDer);
        doexp("err.numpass", aIdent, kSecFormatPKCS12, 0, 5, NULL, 0, origKeyExt, origCertDer);
        doexp("err.certNopkp", aCert, kSecFormatPKCS12, 0, 9, NULL, 0, origKeyExt, origCertDer);
        doexp("err.emptyArr", aEmpty, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.bogus999", aIdent, 999, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.bogusNeg", aIdent, (SecExternalFormat)-1, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.arrString", aStr, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.floatIdent", aFloat, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.floatCert", aFloatCert, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
        doexp("err.floatKey", derKey, kSecFormatPKCS12, 0, 1, "pw123", 0, origKeyExt, origCertDer);
    }
    printf("done\n");
    return 0;
}
