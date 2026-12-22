#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include "B4-certs.h"
#include "B4-certs-bad.h"

static void pstr(const char *name, CFStringRef s) {
    char buf[256] = "";
    if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s=%s\n", name, buf);
}
static unsigned long fnv(const unsigned char *p, CFIndex n) {
    unsigned long h = 1469598103934665603UL;
    for (CFIndex i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211UL; }
    return h;
}
static SecCertificateRef cert(const unsigned char *d, unsigned int n) {
    return SecCertificateCreateWithData(kCFAllocatorDefault, CFDataCreate(kCFAllocatorDefault, d, n));
}
static void trustcheck(const char *name, SecCertificateRef leaf, SecCertificateRef ca) {
    CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, (const void *[]){leaf, ca}, 2, &kCFTypeArrayCallBacks);
    SecPolicyRef pol = SecPolicyCreateSSL(true, CFSTR("localhost"));
    SecTrustRef t = NULL;
    OSStatus st = SecTrustCreateWithCertificates(arr, pol, &t);
    CFErrorRef err = NULL;
    int ok = 0; OSStatus ev = -1;
    if (t) {
        CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, (const void *[]){ca}, 1, &kCFTypeArrayCallBacks);
        SecTrustSetAnchorCertificates(t, anchors);
        SecTrustSetAnchorCertificatesOnly(t, true);
        ok = SecTrustEvaluateWithError(t, &err) ? 1 : 0;
        if (err) ev = (OSStatus)CFErrorGetCode(err);
        printf("%s.ok=%d err=%ld count=%ld\n", name, ok, (long)ev, (long)SecTrustGetCertificateCount(t));
        CFRelease(anchors);
    } else printf("%s.create=%ld\n", name, (long)st);
    if (t) CFRelease(t);
    CFRelease(arr); CFRelease(pol);
}
static void keyrep(const char *name, SecCertificateRef c) {
    SecKeyRef k = SecCertificateCopyKey(c);
    printf("%s.key=%d typeIDmatch=%d\n", name, k ? 1 : 0, k ? (CFGetTypeID(k) == SecKeyGetTypeID() ? 1 : 0) : -1);
    if (k) {
        CFErrorRef err = NULL;
        CFDataRef d = SecKeyCopyExternalRepresentation(k, &err);
        if (d) {
            printf("%s.replen=%ld rephash=%lu first8=", name, (long)CFDataGetLength(d), fnv(CFDataGetBytePtr(d), CFDataGetLength(d)));
            const unsigned char *p = CFDataGetBytePtr(d);
            for (int i = 0; i < 8 && i < CFDataGetLength(d); i++) printf("%02x", p[i]);
            printf("\n");
            CFRelease(d);
        } else printf("%s.rep=NULL err=%ld\n", name, err ? (long)CFErrorGetCode(err) : -999L);
        if (err) CFRelease(err);
        CFRelease(k);
    }
}
int main(void) { sec_test_disable_ui();
    pstr("kSecAttrApplicationLabel", kSecAttrApplicationLabel);
    pstr("kSecAttrPublicKeyHash", kSecAttrPublicKeyHash);
    pstr("kSecImportItemIdentity", kSecImportItemIdentity);
    pstr("kSecMatchPolicy", kSecMatchPolicy);
    pstr("kSecClass", kSecClass);
    pstr("kSecClassIdentity", kSecClassIdentity);
    pstr("kSecReturnRef", kSecReturnRef);
    pstr("kSecMatchLimitAll", kSecMatchLimitAll);
    pstr("kSecAttrLabel", kSecAttrLabel);
    pstr("kSecValueRef", kSecValueRef);
    SecCertificateRef ecca = cert(DER_ECCA, DERL_ECCA);
    SecCertificateRef ecca384 = cert(DER_ECCA384, DERL_ECCA384);
    SecCertificateRef rsaca = cert(DER_RSACA, DERL_RSACA);
    SecCertificateRef ecleaf = cert(DER_ECLEAF, DERL_ECLEAF);
    SecCertificateRef rsaleafbyec = cert(DER_RSALEAFBYEC, DERL_RSALEAFBYEC);
    SecCertificateRef ecleafbyrsa = cert(DER_ECLEAFBYRSA, DERL_ECLEAFBYRSA);
    SecCertificateRef ecleaf384 = cert(DER_ECLEAF384, DERL_ECLEAF384);
    SecCertificateRef rsaleaf = cert(DER_RSALEAF, DERL_RSALEAF);
    SecCertificateRef badleaf = cert(DER_ECLEAF_BADSIG, DERL_ECLEAF_BADSIG);
    printf("certs=%d%d%d%d%d%d%d%d%d\n", !!ecca, !!ecca384, !!rsaca, !!ecleaf, !!rsaleafbyec, !!ecleafbyrsa, !!ecleaf384, !!rsaleaf, !!badleaf);
    trustcheck("ec256", ecleaf, ecca);
    trustcheck("rsa-by-ec", rsaleafbyec, ecca);
    trustcheck("ec-by-rsa", ecleafbyrsa, rsaca);
    trustcheck("ec384", ecleaf384, ecca384);
    trustcheck("rsa", rsaleaf, rsaca);
    trustcheck("ec-badsig", badleaf, ecca);
    keyrep("ecleaf", ecleaf);
    keyrep("rsaleaf", rsaleaf);
    keyrep("ecca", ecca);
    printf("done\n");
    return 0;
}
