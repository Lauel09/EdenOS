/* SPDX-License-Identifier: MPL-2.0 */
/* B31 probe: SecCertificate/SecPolicy/SecTrust residual APIs.
 * Prints one deterministic line per check; run on the macOS host and in Eden. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>

#include "B28-certs.h"

/* Residual APIs not declared by the current SDK headers (or declared only in
 * private headers); prototypes follow the host's private headers. */
extern CFDataRef SecCertificateCopyIssuerSequence(SecCertificateRef);
extern CFDataRef SecCertificateCopySubjectSequence(SecCertificateRef);
extern CFDataRef SecCertificateCopyNormalizedIssuerContent(SecCertificateRef, CFErrorRef *);
extern CFDataRef SecCertificateCopyNormalizedSubjectContent(SecCertificateRef, CFErrorRef *);
extern CFDataRef SecCertificateGetNormalizedIssuerContent(SecCertificateRef);
extern CFDataRef SecCertificateGetNormalizedSubjectContent(SecCertificateRef);
extern CFArrayRef SecCertificateCopyDNSNames(SecCertificateRef);
extern CFArrayRef SecCertificateCopyIPAddresses(SecCertificateRef);
extern CFArrayRef SecCertificateCopyCommonNames(SecCertificateRef);
extern CFArrayRef SecCertificateCopyOrganization(SecCertificateRef);
extern CFArrayRef SecCertificateCopyOrganizationalUnit(SecCertificateRef);
extern CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef);
extern CFAbsoluteTime SecCertificateNotValidBefore(SecCertificateRef);
extern CFAbsoluteTime SecCertificateNotValidAfter(SecCertificateRef);
extern OSStatus SecCertificateIsSelfSigned(SecCertificateRef, Boolean *);
extern bool SecCertificateIsSelfSignedCA(SecCertificateRef);
extern bool SecCertificateIsCA(SecCertificateRef);
extern CFDataRef SecCertificateCopyExtensionValue(SecCertificateRef, CFTypeRef, bool *);
extern CFDataRef SecCertificateCopyPrecertTBS(SecCertificateRef);
extern CFDataRef SecCertificateGetSubjectKeyID(SecCertificateRef);
extern CFDataRef SecCertificateGetSHA1Digest(SecCertificateRef);
extern CFDataRef SecCertificateCopySHA256Digest(SecCertificateRef);
extern CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef, SecCertificateRef, CFErrorRef *);
extern CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef, SecCertificateRef, CFErrorRef *);
extern SecKeyRef SecCertificateCopyPublicKey_ios(SecCertificateRef);
extern SecKeyRef SecCertificateCopyPublicKey_1(SecCertificateRef) __asm("_SecCertificateCopyPublicKey");
extern OSStatus SecCertificateCopyPublicKey_legacy(SecCertificateRef, SecKeyRef *) __asm("_SecCertificateCopyPublicKey$LEGACYMAC");
extern CFDataRef SecCertificateCopySerialNumber_1(SecCertificateRef) __asm("_SecCertificateCopySerialNumber");
extern CFDataRef SecCertificateCopySerialNumber_legacy(SecCertificateRef, CFErrorRef *) __asm("_SecCertificateCopySerialNumber$LEGACYMAC");
extern OSStatus SecPolicyGetValue(SecPolicyRef, CSSM_DATA *);
extern OSStatus SecPolicySetValue(SecPolicyRef, const CSSM_DATA *);
extern OSStatus SecPolicySetProperties(SecPolicyRef, CFDictionaryRef);
extern OSStatus SecPolicyGetTPHandle(SecPolicyRef, CSSM_TP_HANDLE *);
typedef struct OpaquePolicySearchRef *SecPolicySearchRef;
extern CFTypeID SecPolicySearchGetTypeID(void);
extern OSStatus SecPolicySearchCreate(CSSM_CERT_TYPE, const CSSM_OID *, const CSSM_DATA *, SecPolicySearchRef *);
extern OSStatus SecPolicySearchCopyNext(SecPolicySearchRef, SecPolicyRef *);
extern OSStatus SecTrustCopyInputCertificates(SecTrustRef, CFArrayRef *);
extern OSStatus SecTrustGetResult(SecTrustRef, SecTrustResultType *, CFArrayRef *, CSSM_TP_APPLE_EVIDENCE_INFO **);
extern OSStatus SecTrustGetCssmResult(SecTrustRef, CSSM_TP_VERIFY_CONTEXT_RESULT_PTR *);
extern OSStatus SecTrustGetCssmResultCode(SecTrustRef, OSStatus *);
extern OSStatus SecTrustSetParameters(SecTrustRef, CSSM_TP_ACTION, CFDataRef);
extern OSStatus SecTrustSetKeychains(SecTrustRef, CFTypeRef);
extern OSStatus SecTrustGetKeychainsAllowed(SecTrustRef, Boolean *);
extern OSStatus SecTrustSetKeychainsAllowed(SecTrustRef, Boolean);
extern CFDictionaryRef SecTrustCopyInfo(SecTrustRef);
extern Boolean SecTrustIsExpiredOnly(SecTrustRef);
extern void SecTrustSetNeedsEvaluation(SecTrustRef);
extern OSStatus SecTrustCopyExtendedResult(SecTrustRef, CFDictionaryRef *);
extern CFStringRef SecTrustCopyFailureDescription(SecTrustRef);
extern OSStatus SecTrustedApplicationCopyData(SecTrustedApplicationRef, CFDataRef *);
extern OSStatus SecTrustedApplicationSetData(SecTrustedApplicationRef, CFDataRef);
extern OSStatus SecTrustedApplicationCopyRequirement(SecTrustedApplicationRef, SecRequirementRef *);
extern OSStatus SecTrustedApplicationValidateWithPath(SecTrustedApplicationRef, const char *);
extern OSStatus SecTrustedApplicationCreateApplicationGroup(const char *, SecRequirementRef, SecTrustedApplicationRef *);

static void hex(const char *tag, CFDataRef d) {
    if (!d) { printf("%s=NULL\n", tag); return; }
    CFIndex n = CFDataGetLength(d);
    const UInt8 *p = CFDataGetBytePtr(d);
    printf("%s=len%ld:", tag, (long)n);
    for (CFIndex i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static void hexpre(const char *tag, CFDataRef d) {
    if (!d) { printf("%s=NULL\n", tag); return; }
    CFIndex n = CFDataGetLength(d);
    const UInt8 *p = CFDataGetBytePtr(d);
    printf("%s=len%ld:", tag, (long)n);
    for (CFIndex i = 0; i < n && i < 12; i++) printf("%02x", p[i]);
    printf("\n");
}
static void str1(const char *tag, CFStringRef s) {
    if (!s) { printf("%s=NULL\n", tag); return; }
    char buf[512]; buf[0] = 0;
    CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s=\"%s\"\n", tag, buf);
}
static void arr(const char *tag, CFArrayRef a) {
    if (!a) { printf("%s=NULL\n", tag); return; }
    printf("%s=n%ld", tag, (long)CFArrayGetCount(a));
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, i);
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            char buf[256]; buf[0] = 0;
            CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8);
            printf(" [%s]", buf);
        } else printf(" [t%lu]", v ? (unsigned long)CFGetTypeID(v) : 0UL);
    }
    printf("\n");
}
static SecCertificateRef make(const unsigned char *d, unsigned int n) {
    return SecCertificateCreateWithData(NULL, CFDataCreate(NULL, d, n));
}

static void cert_section(void) {
    const char *names[3] = {"ca", "leaf", "self"};
    SecCertificateRef cs[3] = {
        make(b28cert_ca, b28cert_ca_len),
        make(b28cert_leaf, b28cert_leaf_len),
        make(b28cert_self, b28cert_self_len),
    };
    for (int i = 0; i < 3; i++) {
        SecCertificateRef c = cs[i];
        char k[64];
#define P(fmt, ...) do { snprintf(k, sizeof k, "%s." fmt, names[i], ##__VA_ARGS__); printf("%s", k); } while (0)
        CFErrorRef e = NULL;
        CFDataRef ni = SecCertificateCopyNormalizedIssuerContent(c, &e);
        snprintf(k, sizeof k, "%s.nic", names[i]); hexpre(k, ni);
        if (e) printf("%s.nic.err=%ld\n", names[i], (long)CFErrorGetCode(e));
        CFDataRef ns = SecCertificateCopyNormalizedSubjectContent(c, NULL);
        snprintf(k, sizeof k, "%s.nsc", names[i]); hexpre(k, ns);
        CFDataRef is = SecCertificateCopyIssuerSequence(c);
        CFDataRef ss = SecCertificateCopySubjectSequence(c);
        printf("%s.nic==is %d nsc==ss %d\n", names[i],
               ni && is && CFEqual(ni, is), ns && ss && CFEqual(ns, ss));
        CFDataRef gin = SecCertificateGetNormalizedIssuerContent(c);
        CFDataRef gsn = SecCertificateGetNormalizedSubjectContent(c);
        printf("%s.getnic len=%ld eq=%d getnsc len=%ld eq=%d\n", names[i],
               gin ? (long)CFDataGetLength(gin) : -1L, gin && ni && CFEqual(gin, ni),
               gsn ? (long)CFDataGetLength(gsn) : -1L, gsn && ns && CFEqual(gsn, ns));
        CFDataRef ser = SecCertificateCopySerialNumber_1(c);
        snprintf(k, sizeof k, "%s.ser", names[i]); hex(k, ser);
        CFDataRef ser2 = SecCertificateCopySerialNumber_legacy(c, NULL);
        snprintf(k, sizeof k, "%s.ser.legacy", names[i]); hex(k, ser2);
        snprintf(k, sizeof k, "%s.dns", names[i]); arr(k, SecCertificateCopyDNSNames(c));
        snprintf(k, sizeof k, "%s.ip", names[i]); arr(k, SecCertificateCopyIPAddresses(c));
        snprintf(k, sizeof k, "%s.cn", names[i]); arr(k, SecCertificateCopyCommonNames(c));
        snprintf(k, sizeof k, "%s.org", names[i]); arr(k, SecCertificateCopyOrganization(c));
        snprintf(k, sizeof k, "%s.ou", names[i]); arr(k, SecCertificateCopyOrganizationalUnit(c));
        snprintf(k, sizeof k, "%s.email", names[i]); arr(k, SecCertificateCopyRFC822Names(c));
        printf("%s.nvb=%.0f nva=%.0f\n", names[i], SecCertificateNotValidBefore(c), SecCertificateNotValidAfter(c));
        Boolean ss2 = 0; OSStatus st = SecCertificateIsSelfSigned(c, &ss2);
        printf("%s.selfsigned st=%d v=%d selfca=%d ca=%d\n", names[i], (int)st, (int)ss2,
               (int)SecCertificateIsSelfSignedCA(c), (int)SecCertificateIsCA(c));
        bool crit = false;
        CFDataRef ev = SecCertificateCopyExtensionValue(c, CFSTR("2.5.29.17"), &crit);
        snprintf(k, sizeof k, "%s.extSAN", names[i]); hex(k, ev);
        printf("%s.extSAN.crit=%d\n", names[i], (int)crit);
        CFDataRef bc = SecCertificateCopyExtensionValue(c, CFSTR("2.5.29.19"), NULL);
        snprintf(k, sizeof k, "%s.extBC", names[i]); hex(k, bc);
        CFDataRef evd = SecCertificateCopyExtensionValue(c, CFDataCreate(NULL, (const UInt8 *)"\x55\x1d\x13", 3), NULL);
        snprintf(k, sizeof k, "%s.extBC.data", names[i]); hex(k, evd);
        CFDataRef evmiss = SecCertificateCopyExtensionValue(c, CFSTR("1.2.3.4.5"), NULL);
        snprintf(k, sizeof k, "%s.extmiss", names[i]); hex(k, evmiss);
        snprintf(k, sizeof k, "%s.precert", names[i]); hexpre(k, SecCertificateCopyPrecertTBS(c));
        snprintf(k, sizeof k, "%s.skid", names[i]); hex(k, SecCertificateGetSubjectKeyID(c));
        snprintf(k, sizeof k, "%s.sha1", names[i]); hex(k, SecCertificateGetSHA1Digest(c));
        snprintf(k, sizeof k, "%s.sha256", names[i]); hex(k, SecCertificateCopySHA256Digest(c));
        snprintf(k, sizeof k, "%s.short", names[i]); str1(k, SecCertificateCopyShortDescription(NULL, c, NULL));
        snprintf(k, sizeof k, "%s.long", names[i]); str1(k, SecCertificateCopyLongDescription(NULL, c, NULL));
        CSSM_DATA cd = {0, NULL};
        OSStatus gd = SecCertificateGetData(c, &cd);
        printf("%s.getdata st=%d len=%lu\n", names[i], (int)gd, (unsigned long)(gd == 0 ? cd.Length : 0));
        CSSM_CERT_TYPE ct = 0;
        printf("%s.gettype st=%d t=%d\n", names[i], (int)SecCertificateGetType(c, &ct), (int)ct);
        const CSSM_X509_NAME *nm = NULL;
        printf("%s.getsubject st=%d p=%d\n", names[i], (int)SecCertificateGetSubject(c, &nm), nm != NULL);
        nm = NULL;
        printf("%s.getissuer st=%d p=%d\n", names[i], (int)SecCertificateGetIssuer(c, &nm), nm != NULL);
        CSSM_X509_ALGORITHM_IDENTIFIER *alg = NULL;
        printf("%s.getalgid st=%d\n", names[i], (int)SecCertificateGetAlgorithmID(c, &alg));
        CSSM_CL_HANDLE clh = 0;
        printf("%s.getclhandle st=%d h=%d\n", names[i], (int)SecCertificateGetCLHandle(c, &clh), clh != 0);
        SecKeyRef pk = SecCertificateCopyPublicKey_1(c);
        printf("%s.copypubkey k=%d\n", names[i], pk != NULL);
        SecKeyRef pk1 = SecCertificateCopyPublicKey_ios(c);
        printf("%s.copypubkey.ios k=%d\n", names[i], pk1 != NULL);
        SecKeyRef pk2 = NULL;
        printf("%s.copypubkey.legacy st=%d k=%d\n", names[i], (int)SecCertificateCopyPublicKey_legacy(c, &pk2), pk2 != NULL);
        SecCertificateRef back = NULL;
        CSSM_DATA src = {cd.Length, cd.Data};
        OSStatus cf = SecCertificateCreateFromData(&src, ct, CSSM_CERT_X_509v3, &back);
        printf("%s.createfromdata st=%d eq=%d\n", names[i], (int)cf, back && CFEqual(back, c));
#undef P
    }
    printf("== cert null ==\n");
    CFErrorRef e = NULL;
    hex("null.nic", SecCertificateCopyNormalizedIssuerContent(NULL, &e));
    printf("null.nic.err=%ld\n", e ? (long)CFErrorGetCode(e) : 0);
    hex("null.ser", SecCertificateCopySerialNumber_1(NULL));
}

static void policy_section(void) {
    SecPolicyRef bp = SecPolicyCreateBasicX509();
    CSSM_DATA pv = {0, NULL};
    OSStatus pg = SecPolicyGetValue(bp, &pv);
    printf("policy.getvalue st=%d len=%lu\n", (int)pg, (unsigned long)(pg == 0 ? pv.Length : 0));
    CSSM_DATA sv = {5, (uint8_t *)"hello"};
    printf("policy.setvalue st=%d\n", (int)SecPolicySetValue(bp, &sv));
    CFDictionaryRef props = CFDictionaryCreate(NULL, NULL, NULL, 0, NULL, NULL);
    printf("policy.setprops st=%d\n", (int)SecPolicySetProperties(bp, props));
    CSSM_TP_HANDLE tp = 0;
    printf("policy.gettphandle st=%d h=%d\n", (int)SecPolicyGetTPHandle(bp, &tp), tp != 0);
    CSSM_OID oid = {9, (uint8_t *)"\x2a\x86\x48\x86\xf7\x0d\x01\x01\x05"};
    SecPolicySearchRef srch = NULL;
    OSStatus sc = SecPolicySearchCreate(CSSM_CERT_X_509v3, &oid, NULL, &srch);
    printf("policy.searchcreate st=%d p=%d\n", (int)sc, srch != NULL);
    if (srch) {
        SecPolicyRef next = NULL;
        OSStatus sn = SecPolicySearchCopyNext(srch, &next);
        printf("policy.searchnext st=%d p=%d\n", (int)sn, next != NULL);
    }
    printf("policy.searchtypeid=%d\n", (int)(SecPolicySearchGetTypeID() != 0));
    printf("policy.getvalue.null st=%d\n", (int)SecPolicyGetValue(NULL, &pv));
}

static void trust_section(void) {
    SecCertificateRef ca = make(b28cert_ca, b28cert_ca_len);
    SecCertificateRef leaf = make(b28cert_leaf, b28cert_leaf_len);
    SecPolicyRef bp = SecPolicyCreateBasicX509();
    SecTrustRef trust = NULL;
    CFMutableArrayRef certs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(certs, leaf);
    CFArrayAppendValue(certs, ca);
    CFArrayRef anchors = CFArrayCreate(NULL, (const void **)&ca, 1, &kCFTypeArrayCallBacks);
    printf("trust.create st=%d\n", (int)SecTrustCreateWithCertificates(certs, bp, &trust));
    printf("trust.setanchors st=%d\n", (int)SecTrustSetAnchorCertificates(trust, anchors));
    CFArrayRef ic = NULL;
    printf("trust.copyinput st=%d n=%ld\n", (int)SecTrustCopyInputCertificates(trust, &ic), ic ? (long)CFArrayGetCount(ic) : -1L);
    SecTrustResultType tr = 99;
    printf("trust.getresult st=%d r=%d\n", (int)SecTrustGetResult(trust, &tr, NULL, NULL), (int)tr);
    CSSM_TP_VERIFY_CONTEXT_RESULT_PTR evi = NULL;
    printf("trust.getcssmresult st=%d\n", (int)SecTrustGetCssmResult(trust, &evi));
    OSStatus crc = 0;
    printf("trust.getcssmresultcode st=%d rc=%d\n", (int)SecTrustGetCssmResultCode(trust, &crc), (int)crc);
    Boolean ka = true;
    printf("trust.getkeychainsallowed st=%d v=%d\n", (int)SecTrustGetKeychainsAllowed(trust, &ka), (int)ka);
    printf("trust.setkeychainsallowed st=%d\n", (int)SecTrustSetKeychainsAllowed(trust, false));
    printf("trust.setkeychains st=%d\n", (int)SecTrustSetKeychains(trust, NULL));
    printf("trust.setparameters st=%d\n", (int)SecTrustSetParameters(trust, CSSM_TP_ACTION_FETCH_CERT_FROM_NET, NULL));
    CFDictionaryRef info = SecTrustCopyInfo(trust);
    printf("trust.copyinfo p=%d\n", info != NULL);
    printf("trust.isexpiredonly=%d\n", (int)SecTrustIsExpiredOnly(trust));
    CFDictionaryRef extres = NULL;
    printf("trust.copyextended st=%d p=%d\n", (int)SecTrustCopyExtendedResult(trust, &extres), extres != NULL);
    SecTrustSetNeedsEvaluation(trust);
    OSStatus er = SecTrustEvaluate(trust, &tr);
    printf("trust.evaluate st=%d r=%d\n", (int)er, (int)tr);
    str1("trust.failure", SecTrustCopyFailureDescription(trust));
    CFArrayRef ic2 = NULL;
    printf("trust.copyinput2 st=%d n=%ld\n", (int)SecTrustCopyInputCertificates(trust, &ic2), ic2 ? (long)CFArrayGetCount(ic2) : -1L);
    printf("trust.copyinput.null st=%d\n", (int)SecTrustCopyInputCertificates(NULL, &ic2));
    Boolean kb = true;
    printf("trust.getkeychainsallowed.null st=%d\n", (int)SecTrustGetKeychainsAllowed(NULL, &kb));
}

static void tapp_section(void) {
    SecTrustedApplicationRef app = NULL;
    OSStatus ac = SecTrustedApplicationCreateFromPath("/bin/ls", &app);
    printf("tapp.create st=%d p=%d\n", (int)ac, app != NULL);
    if (!app) return;
    CFDataRef ad = NULL;
    printf("tapp.copydata st=%d ", (int)SecTrustedApplicationCopyData(app, &ad));
    hex("", ad);
    CFDataRef nd = CFDataCreate(NULL, (const UInt8 *)"hello", 5);
    printf("tapp.setdata st=%d\n", (int)SecTrustedApplicationSetData(app, nd));
    SecRequirementRef req = NULL;
    printf("tapp.copyreq st=%d p=%d\n", (int)SecTrustedApplicationCopyRequirement(app, &req), req != NULL);
    printf("tapp.validate st=%d\n", (int)SecTrustedApplicationValidateWithPath(app, "/bin/ls"));
    SecTrustedApplicationRef grp = NULL;
    printf("tapp.creategroup st=%d p=%d\n", (int)SecTrustedApplicationCreateApplicationGroup("com.apple.test", NULL, &grp), grp != NULL);
}

static void trustsettings_section(void) {
    CFDataRef ts = NULL;
    OSStatus tsc = SecTrustSettingsCreateExternalRepresentation(kSecTrustSettingsDomainUser, &ts);
    printf("trustsettings.createext st=%d", (int)tsc);
    if (ts) printf(" len=%ld", (long)CFDataGetLength(ts));
    printf("\n");
    OSStatus tsi = SecTrustSettingsImportExternalRepresentation(kSecTrustSettingsDomainUser, ts ? ts : CFDataCreate(NULL, (const UInt8 *)"", 0));
    printf("trustsettings.importext st=%d\n", (int)tsi);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "cert")) cert_section();
    if (!strcmp(which, "all") || !strcmp(which, "policy")) policy_section();
    if (!strcmp(which, "all") || !strcmp(which, "trust")) trust_section();
    if (!strcmp(which, "all") || !strcmp(which, "tapp")) tapp_section();
    if (!strcmp(which, "all") || !strcmp(which, "trustsettings")) trustsettings_section();
    return 0;
}
