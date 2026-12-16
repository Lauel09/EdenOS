/* SPDX-License-Identifier: MPL-2.0 */
/* B33 probe: real SecTrust evaluation semantics - X509 chain building from
 * anchor certificates + verify date, trust result codes, policy OIDs and
 * properties, DER validation, exceptions round-trip, properties/summary.
 * Prints one deterministic line per check; run on the macOS host and in Eden. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "B28-certs.h"

extern void SecTrustSetNeedsEvaluation(SecTrustRef);
#ifdef EDEN_BUILD
extern CFStringRef kSecTrustResultDetails;
#else
extern const CFStringRef kSecTrustResultDetails;
#endif

static const char *S(CFStringRef s) {
    static char bufs[8][256];
    static int ix = 0;
    char *b = bufs[ix++ & 7];
    if (!s) return "(null)";
    if (!CFStringGetCString(s, b, 255, kCFStringEncodingUTF8)) return "(badstr)";
    return b;
}
static int cmpstr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void dict_keys(CFDictionaryRef d, char *out, size_t cap) {
    out[0] = 0;
    if (!d) { snprintf(out, cap, "(nodict)"); return; }
    CFIndex n = CFDictionaryGetCount(d);
    const void **keys = malloc(sizeof(void *) * (n ? n : 1));
    CFDictionaryGetKeysAndValues(d, keys, NULL);
    char **names = malloc(sizeof(char *) * (n ? n : 1));
    for (CFIndex i = 0; i < n; i++) {
        char buf[128] = "";
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)keys[i], buf, sizeof buf, kCFStringEncodingUTF8);
        names[i] = strdup(buf);
    }
    qsort(names, n, sizeof(char *), cmpstr);
    for (CFIndex i = 0; i < n; i++) { if (i) strncat(out, ",", cap - strlen(out) - 1); strncat(out, names[i], cap - strlen(out) - 1); free(names[i]); }
    free(names); free(keys);
    if (n == 0) snprintf(out, cap, "(empty)");
}
static SecCertificateRef cert_from(const unsigned char *d, unsigned int n) {
    CFDataRef data = CFDataCreate(NULL, d, n);
    SecCertificateRef c = data ? SecCertificateCreateWithData(NULL, data) : NULL;
    if (data) CFRelease(data);
    return c;
}
static CFArrayRef arr1(CFTypeRef a) { const void *v[1] = { a }; return CFArrayCreate(NULL, v, 1, &kCFTypeArrayCallBacks); }
static CFArrayRef arr2(CFTypeRef a, CFTypeRef b) { const void *v[2] = { a, b }; return CFArrayCreate(NULL, v, 2, &kCFTypeArrayCallBacks); }
static CFDateRef shifted(CFDateRef base, double secs) {
    return CFDateCreate(NULL, CFDateGetAbsoluteTime(base) + secs);
}

static SecCertificateRef CA, LEAF, CLIENT, LONGC, SELF, WRONG;
static CFDateRef MID; /* leaf notBefore + 1h */

typedef struct {
    const char *label;
    CFArrayRef certs;
    CFTypeRef policies;
    CFArrayRef anchors; /* NULL = do not set */
    int anchorsOnly; /* -1 = do not set */
    CFDateRef date; /* NULL = MID */
    uint32_t options;
    int useOptions;
} Case;

static void run_case(const Case *c) {
    SecTrustRef t = NULL;
    OSStatus st = SecTrustCreateWithCertificates(c->certs, c->policies, &t);
    if (!t) { printf("%s.create=%d nonnull=0\n", c->label, (int)st); return; }
    if (c->anchors) SecTrustSetAnchorCertificates(t, c->anchors);
    if (c->anchorsOnly >= 0) SecTrustSetAnchorCertificatesOnly(t, c->anchorsOnly != 0);
    SecTrustSetVerifyDate(t, c->date ? c->date : MID);
    if (c->useOptions) SecTrustSetOptions(t, c->options);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(t, &err);
    SecTrustResultType res = 99;
    OSStatus gst = SecTrustGetTrustResult(t, &res);
    CFIndex cnt = SecTrustGetCertificateCount(t);
    CFArrayRef chain = SecTrustCopyCertificateChain(t);
    char chainbuf[512] = "";
    if (chain) {
        for (CFIndex i = 0; i < CFArrayGetCount(chain); i++) {
            SecCertificateRef cc = (SecCertificateRef)CFArrayGetValueAtIndex(chain, i);
            CFStringRef sm = cc ? SecCertificateCopySubjectSummary(cc) : NULL;
            if (i) strncat(chainbuf, ",", sizeof chainbuf - strlen(chainbuf) - 1);
            strncat(chainbuf, S(sm), sizeof chainbuf - strlen(chainbuf) - 1);
            if (sm) CFRelease(sm);
        }
    }
    printf("%s.create=%d ok=%d err=%ld result=%d gst=%d count=%ld chain=%s\n", c->label, (int)st, ok ? 1 : 0,
           err ? (long)CFErrorGetCode(err) : 0L, (int)res, (int)gst, (long)cnt, chain ? chainbuf : "(null)");
    if (err) CFRelease(err);
    if (chain) CFRelease(chain);
    CFRelease(t);
}

static void section_der(void) {
    CFDataRef valid = CFDataCreate(NULL, b28cert_leaf, b28cert_leaf_len);
    unsigned char *trunc = malloc(b28cert_leaf_len);
    memcpy(trunc, b28cert_leaf, b28cert_leaf_len - 1);
    unsigned char *trail = malloc(b28cert_leaf_len + 4);
    memcpy(trail, b28cert_leaf, b28cert_leaf_len);
    memset(trail + b28cert_leaf_len, 0, 4);
    unsigned char *flip = malloc(b28cert_leaf_len);
    memcpy(flip, b28cert_leaf, b28cert_leaf_len);
    flip[b28cert_leaf_len - 1] ^= 0xff;
    unsigned char *badlen = malloc(b28cert_leaf_len);
    memcpy(badlen, b28cert_leaf, b28cert_leaf_len);
    badlen[1] ^= 0x01;
    struct { const char *name; CFDataRef d; } cases[] = {
        {"valid", valid},
        {"null", NULL},
        {"empty", CFDataCreate(NULL, NULL, 0)},
        {"short", CFDataCreate(NULL, (const UInt8 *)"\x30\x03\x02\x01\x00", 5)},
        {"trunc", CFDataCreate(NULL, trunc, b28cert_leaf_len - 1)},
        {"trailing", CFDataCreate(NULL, trail, b28cert_leaf_len + 4)},
        {"sigflip", CFDataCreate(NULL, flip, b28cert_leaf_len)},
        {"badlen", CFDataCreate(NULL, badlen, b28cert_leaf_len)},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        SecCertificateRef c = SecCertificateCreateWithData(NULL, cases[i].d);
        printf("der.%s nonnull=%d", cases[i].name, c != NULL);
        if (c) {
            CFStringRef sm = SecCertificateCopySubjectSummary(c);
            printf(" subject=%s", S(sm));
            if (sm) CFRelease(sm);
            CFRelease(c);
        }
        printf("\n");
        if (cases[i].d) CFRelease(cases[i].d);
    }
    free(trunc); free(trail); free(flip); free(badlen);
}

static void policy_line(const char *label, SecPolicyRef p) {
    if (!p) { printf("policy.%s=null\n", label); return; }
    CSSM_OID oid = {0, NULL};
    OSStatus st = SecPolicyGetOID(p, &oid);
    CFDictionaryRef props = SecPolicyCopyProperties(p);
    char kb[512]; dict_keys(props, kb, sizeof kb);
    CFStringRef name = props ? (CFStringRef)CFDictionaryGetValue(props, kSecPolicyName) : NULL;
    CFStringRef poid = props ? (CFStringRef)CFDictionaryGetValue(props, kSecPolicyOid) : NULL;
    CFTypeRef client = props ? CFDictionaryGetValue(props, CFSTR("SecPolicyClient")) : NULL;
    CFTypeRef flags = props ? CFDictionaryGetValue(props, kSecPolicyRevocationFlags) : NULL;
    long long fv = -1;
    if (flags && CFGetTypeID(flags) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)flags, kCFNumberLongLongType, &fv);
    printf("policy.%s st=%d oid=", label, (int)st);
    if (st == 0) { for (size_t i = 0; i < oid.Length; i++) printf("%02x", oid.Data[i]); }
    else printf("-");
    printf(" props.keys=%s propoid=%s name=%s client=%d flags=%lld\n",
           kb, S(poid), name ? S(name) : "(none)", client ? 1 : 0, fv);
    if (props) CFRelease(props);
    CFRelease(p);
}

static void section_policy(void) {
    policy_line("basic", SecPolicyCreateBasicX509());
    policy_line("ssl", SecPolicyCreateSSL(true, CFSTR("example.test")));
    policy_line("ssl-nohost", SecPolicyCreateSSL(true, NULL));
    policy_line("ssl-client", SecPolicyCreateSSL(false, CFSTR("example.test")));
    policy_line("revocation", SecPolicyCreateRevocation(kSecRevocationOCSPMethod | kSecRevocationCRLMethod));
    policy_line("revocation0", SecPolicyCreateRevocation(0));
    policy_line("withoid-ssl", SecPolicyCreateWithOID(kSecPolicyAppleSSL));
    policy_line("withoid-basic", SecPolicyCreateWithOID(kSecPolicyAppleX509Basic));
    policy_line("withoid-rev", SecPolicyCreateWithOID(kSecPolicyAppleRevocation));
    policy_line("withoid-bogus", SecPolicyCreateWithOID(CFSTR("1.2.3.4")));
    CFMutableDictionaryRef pd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(pd, kSecPolicyName, CFSTR("props.example.test"));
    policy_line("withprops", SecPolicyCreateWithProperties(kSecPolicyAppleSSL, pd));
    CFRelease(pd);
    printf("policy.constants basic=%s ssl=%s rev=%s\n", S(kSecPolicyAppleX509Basic), S(kSecPolicyAppleSSL), S(kSecPolicyAppleRevocation));
    SecPolicyRef bp = SecPolicyCreateBasicX509();
    printf("policy.getoid.nullout st=%d\n", (int)SecPolicyGetOID(bp, NULL));
    CSSM_OID noid = {0, NULL};
    printf("policy.getoid.null st=%d\n", (int)SecPolicyGetOID(NULL, &noid));
    CFRelease(bp);
}

static void section_trust(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslwww = SecPolicyCreateSSL(true, CFSTR("www.example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    SecPolicyRef sslnohost = SecPolicyCreateSSL(true, NULL);
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG), selfa = arr1(SELF);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF);
    CFArrayRef selfonly = arr1(SELF), caonly = arr1(CA);
    CFDateRef after = SecCertificateCopyNotValidAfterDate(LEAF);
    CFDateRef before = SecCertificateCopyNotValidBeforeDate(LEAF);
    CFDateRef expiredDate = shifted(after, 2 * 86400.0);
    CFDateRef notyetDate = shifted(before, -86400.0);
    CFDateRef atAfter = CFDateCreate(NULL, CFDateGetAbsoluteTime(after));
    CFDateRef afterAfter = shifted(after, 1.0);
    CFDateRef atBefore = CFDateCreate(NULL, CFDateGetAbsoluteTime(before));
    CFDateRef beforeBefore = shifted(before, -1.0);
    CFDateRef far = CFDateCreate(NULL, 2500000000.0); /* ~2049 */
    SecPolicyRef multiarr[2] = { basic, sslgood };
    CFArrayRef multi = CFArrayCreate(NULL, (const void **)multiarr, 2, &kCFTypeArrayCallBacks);

    Case cases[] = {
        { "good", leafca, basic, caa, 1, NULL, 0, 0 },
        { "good-nononly", leafca, basic, caa, 0, NULL, 0, 0 },
        { "good-ssl", leafca, sslgood, caa, 1, NULL, 0, 0 },
        { "good-ssl-www", leafca, sslwww, caa, 1, NULL, 0, 0 },
        { "good-ssl-nohost", leafca, sslnohost, caa, 1, NULL, 0, 0 },
        { "badhost", leafca, sslbad, caa, 1, NULL, 0, 0 },
        { "expired", leafca, basic, caa, 1, expiredDate, 0, 0 },
        { "expired-far", leafca, basic, caa, 1, far, 0, 0 },
        { "expired-allow", leafca, basic, caa, 1, expiredDate, 0x1, 1 },
        { "boundary-at", leafca, basic, caa, 1, atAfter, 0, 0 },
        { "boundary-after", leafca, basic, caa, 1, afterAfter, 0, 0 },
        { "boundary-at-before", leafca, basic, caa, 1, atBefore, 0, 0 },
        { "boundary-pre", leafca, basic, caa, 1, beforeBefore, 0, 0 },
        { "notyet", leafca, basic, caa, 1, notyetDate, 0, 0 },
        { "untrusted-anchor", leafca, basic, wronga, 1, NULL, 0, 0 },
        { "untrusted-anchor-nononly", leafca, basic, wronga, 0, NULL, 0, 0 },
        { "no-anchors", leafca, basic, NULL, -1, NULL, 0, 0 },
        { "self-untrusted", selfonly, basic, NULL, -1, NULL, 0, 0 },
        { "self-anchored", selfonly, basic, selfa, 1, NULL, 0, 0 },
        { "ca-leaf-ssl", caonly, sslgood, caa, 1, NULL, 0, 0 },
        { "ca-leaf-ssl-leafiCA", caonly, sslgood, caa, 1, NULL, 0x2, 1 },
        { "multi-policy", leafca, multi, caa, 1, NULL, 0, 0 },
        { "leaf-only-anchor", leafonly, basic, caa, 1, NULL, 0, 0 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) run_case(&cases[i]);

    /* legacy SecTrustEvaluate path on a fresh trust */
    SecTrustRef t = NULL;
    if (SecTrustCreateWithCertificates(leafca, basic, &t) == 0 && t) {
        SecTrustSetAnchorCertificates(t, caa);
        SecTrustSetVerifyDate(t, MID);
        SecTrustResultType r = 99;
        OSStatus st = SecTrustEvaluate(t, &r);
        printf("legacy.good st=%d r=%d\n", (int)st, (int)r);
        SecTrustSetVerifyDate(t, expiredDate);
        SecTrustSetNeedsEvaluation(t);
        st = SecTrustEvaluate(t, &r);
        printf("legacy.expired st=%d r=%d\n", (int)st, (int)r);
        OSStatus erc = 0;
        SecTrustGetCssmResultCode(t, &erc);
        printf("legacy.expired.cssmrc=%d\n", (int)erc);
        CFRelease(t);
    }
    CFRelease(after); CFRelease(before); CFRelease(expiredDate); CFRelease(notyetDate); CFRelease(far);
    CFRelease(atAfter); CFRelease(afterAfter); CFRelease(atBefore); CFRelease(beforeBefore);
    CFRelease(multi); CFRelease(leafca); CFRelease(leafonly); CFRelease(selfonly); CFRelease(caonly);
    CFRelease(caa); CFRelease(wronga); CFRelease(selfa);
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslwww); CFRelease(sslbad); CFRelease(sslnohost);
}

static void section_exc(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA);
    CFArrayRef leafca = arr2(LEAF, CA);
    SecTrustRef t1 = NULL;
    if (SecTrustCreateWithCertificates(leafca, sslbad, &t1) != 0 || !t1) { printf("exc.create1=FAIL\n"); return; }
    SecTrustSetAnchorCertificates(t1, caa);
    SecTrustSetVerifyDate(t1, MID);
    SecTrustResultType r1 = 99;
    SecTrustEvaluate(t1, &r1);
    CFDataRef cookie = SecTrustCopyExceptions(t1);
    printf("exc.fail.result=%d cookie=%d\n", (int)r1, cookie != NULL);
    SecTrustRef t2 = NULL;
    if (SecTrustCreateWithCertificates(leafca, sslbad, &t2) == 0 && t2) {
        SecTrustSetAnchorCertificates(t2, caa);
        SecTrustSetVerifyDate(t2, MID);
        int set = SecTrustSetExceptions(t2, cookie);
        SecTrustResultType r2 = 99;
        SecTrustEvaluate(t2, &r2);
        printf("exc.reuse.set=%d result=%d\n", set, (int)r2);
        CFDataRef cookie2 = SecTrustCopyExceptions(t2);
        printf("exc.reuse.cookie=%d\n", cookie2 != NULL);
        if (cookie2) CFRelease(cookie2);
        SecTrustResultType r3 = 99;
        printf("exc.clear.set=%d\n", SecTrustSetExceptions(t2, NULL));
        SecTrustEvaluate(t2, &r3);
        printf("exc.clear.result=%d\n", (int)r3);
        CFRelease(t2);
    }
    SecTrustRef t3 = NULL;
    if (SecTrustCreateWithCertificates(CLIENT, sslbad, &t3) == 0 && t3) {
        printf("exc.mismatch.set=%d\n", SecTrustSetExceptions(t3, cookie));
        CFRelease(t3);
    }
    SecTrustRef t4 = NULL;
    if (SecTrustCreateWithCertificates(leafca, sslbad, &t4) == 0 && t4) {
        CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"garbage", 7);
        printf("exc.garbage.set=%d\n", SecTrustSetExceptions(t4, junk));
        CFRelease(junk);
        CFRelease(t4);
    }
    SecTrustRef t5 = NULL;
    if (SecTrustCreateWithCertificates(leafca, basic, &t5) == 0 && t5) {
        SecTrustSetAnchorCertificates(t5, caa);
        SecTrustSetVerifyDate(t5, MID);
        SecTrustResultType r5 = 99;
        SecTrustEvaluate(t5, &r5);
        CFDataRef c5 = SecTrustCopyExceptions(t5);
        printf("exc.good.result=%d cookie=%d\n", (int)r5, c5 != NULL);
        if (c5) CFRelease(c5);
        CFRelease(t5);
    }
    if (cookie) CFRelease(cookie);
    CFRelease(t1); CFRelease(leafca); CFRelease(caa); CFRelease(basic); CFRelease(sslbad);
}

static void props_for(const char *label, SecTrustRef t) {
    CFArrayRef props = SecTrustCopyProperties(t);
    if (!props) printf("%s.props=null\n", label);
    else {
        printf("%s.props.count=%ld\n", label, (long)CFArrayGetCount(props));
        for (CFIndex i = 0; i < CFArrayGetCount(props); i++) {
            CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(props, i);
            if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) { printf("%s.props[%ld]=non-dict\n", label, (long)i); continue; }
            char kb[512]; dict_keys(d, kb, sizeof kb);
            CFStringRef title = (CFStringRef)CFDictionaryGetValue(d, CFSTR("title"));
            CFStringRef estr = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error"));
            printf("%s.props[%ld].keys=%s title=%s error=%s\n", label, (long)i, kb, S(title), S(estr));
        }
        CFRelease(props);
    }
    CFDictionaryRef rd = SecTrustCopyResult(t);
    if (!rd) printf("%s.result=null\n", label);
    else {
        long long rv = -99999;
        CFTypeRef v = CFDictionaryGetValue(rd, kSecTrustResultValue);
        if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &rv);
        CFTypeRef det = CFDictionaryGetValue(rd, kSecTrustResultDetails);
        long detn = (det && CFGetTypeID(det) == CFArrayGetTypeID()) ? (long)CFArrayGetCount((CFArrayRef)det) : -1;
        char kb[512]; dict_keys(rd, kb, sizeof kb);
        printf("%s.result.value=%lld details=%ld keys=%s\n", label, rv, detn, kb);
        CFRelease(rd);
    }
}

static void section_props(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA);
    CFArrayRef leafca = arr2(LEAF, CA);
    SecTrustRef t = NULL;
    if (SecTrustCreateWithCertificates(leafca, basic, &t) == 0 && t) {
        props_for("pre", t);
        SecTrustSetAnchorCertificates(t, caa);
        SecTrustSetVerifyDate(t, MID);
        SecTrustResultType r = 99;
        SecTrustEvaluate(t, &r);
        props_for("good", t);
        CFRelease(t); t = NULL;
    }
    if (SecTrustCreateWithCertificates(leafca, sslbad, &t) == 0 && t) {
        SecTrustSetAnchorCertificates(t, caa);
        SecTrustSetVerifyDate(t, MID);
        SecTrustResultType r = 99;
        SecTrustEvaluate(t, &r);
        props_for("badhost", t);
        CFRelease(t); t = NULL;
    }
    if (SecTrustCreateWithCertificates(leafca, basic, &t) == 0 && t) {
        SecTrustSetAnchorCertificates(t, caa);
        CFDateRef after = SecCertificateCopyNotValidAfterDate(LEAF);
        CFDateRef d = shifted(after, 2 * 86400.0);
        SecTrustSetVerifyDate(t, d);
        CFRelease(after); CFRelease(d);
        SecTrustResultType r = 99;
        SecTrustEvaluate(t, &r);
        props_for("expired", t);
        CFRelease(t); t = NULL;
    }
    if (SecTrustCreateWithCertificates(leafca, basic, &t) == 0 && t) {
        SecTrustSetAnchorCertificates(t, arr1(WRONG));
        SecTrustSetVerifyDate(t, MID);
        SecTrustResultType r = 99;
        SecTrustEvaluate(t, &r);
        props_for("untrusted", t);
        CFRelease(t); t = NULL;
    }
    SecCertificateRef certs[3] = { CA, LEAF, SELF };
    const char *names[3] = { "ca", "leaf", "self" };
    for (int i = 0; i < 3; i++) {
        CFStringRef sm = SecCertificateCopySubjectSummary(certs[i]);
        printf("summary.%s=%s\n", names[i], S(sm));
        if (sm) CFRelease(sm);
    }
    CFRelease(leafca); CFRelease(caa); CFRelease(basic); CFRelease(sslbad);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    CA = cert_from(b28cert_ca, b28cert_ca_len);
    LEAF = cert_from(b28cert_leaf, b28cert_leaf_len);
    CLIENT = cert_from(b28cert_client, b28cert_client_len);
    LONGC = cert_from(b28cert_long, b28cert_long_len);
    SELF = cert_from(b28cert_self, b28cert_self_len);
    WRONG = cert_from(b28cert_wrong, b28cert_wrong_len);
    CFDateRef nb = SecCertificateCopyNotValidBeforeDate(LEAF);
    MID = shifted(nb, 3600.0);
    CFRelease(nb);
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "der")) section_der();
    if (!strcmp(which, "all") || !strcmp(which, "policy")) section_policy();
    if (!strcmp(which, "all") || !strcmp(which, "trust")) section_trust();
    if (!strcmp(which, "all") || !strcmp(which, "exc")) section_exc();
    if (!strcmp(which, "all") || !strcmp(which, "props")) section_props();
    (void)LONGC;
    return 0;
}
