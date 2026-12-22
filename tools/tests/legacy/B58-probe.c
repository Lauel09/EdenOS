/* SPDX-License-Identifier: MPL-2.0 */
/* B58 probe: SecTrust evaluation semantics on a healthy host (B33 cases
 * re-goldened) plus cssm result codes, property error strings, trust
 * options, exceptions cookies, lazy evaluation, and error messages.
 * Prints one deterministic line per check; run on the macOS host and in Eden. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "B28-certs.h"
#include "B56-certs.h"

extern void SecTrustSetNeedsEvaluation(SecTrustRef);
extern Boolean SecTrustIsExpiredOnly(SecTrustRef);
extern OSStatus SecTrustGetResult(SecTrustRef, SecTrustResultType *, CFArrayRef *, CSSM_TP_APPLE_EVIDENCE_INFO **);
extern CFDataRef SecCertificateGetSHA1Digest(SecCertificateRef);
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

static CFDateRef EXPIRED58, NYET58, FAR58;
static SecTrustRef mk58(CFArrayRef certs, SecPolicyRef pol, CFArrayRef anchors, int only, CFDateRef date, uint32_t opts) {
    SecTrustRef t = NULL;
    if (SecTrustCreateWithCertificates(certs, pol, &t) != 0 || !t) return NULL;
    if (anchors) SecTrustSetAnchorCertificates(t, anchors);
    if (only >= 0) SecTrustSetAnchorCertificatesOnly(t, only != 0);
    if (date) SecTrustSetVerifyDate(t, date);
    if (opts) SecTrustSetOptions(t, opts);
    return t;
}
static void eval_line58(const char *label, SecTrustRef t) {
    if (!t) { printf("%s.createfail\n", label); return; }
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(t, &err);
    SecTrustResultType res = 99;
    OSStatus gst = SecTrustGetTrustResult(t, &res);
    printf("%s ok=%d err=%ld result=%d gst=%d\n", label, ok ? 1 : 0,
           err ? (long)CFErrorGetCode(err) : 0L, (int)res, (int)gst);
    if (err) CFRelease(err);
}
static void section_errmsg58(void) {
    int codes[] = {0,-2147409654,-2147409622,-2147408896,-2147408889,-2147409651,-2147408890,
                   -2147408893,-2147408887,-2147409652,-2147408842,-2147408894,-2147408840,
                   -2147408841,-2147408892,-2147409643,-2147408895,-2147408849,-2147408891,
                   -2147408888,-2147408886};
    for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++) {
        CFStringRef s = SecCopyErrorMessageString(codes[i], NULL);
        printf("msg.%d=%s\n", codes[i], S(s));
        if (s) CFRelease(s);
    }
}
static void section_options58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA), caonly = arr1(CA);
    struct { const char *l; CFArrayRef certs; SecPolicyRef pol; CFArrayRef anch; CFDateRef date; uint32_t opts; } cs[] = {
        {"opt.good.allowexp", leafca, basic, caa, NULL, 0x1},
        {"opt.good.allowexproot", leafca, basic, caa, NULL, 0x8},
        {"opt.good.leafisca", leafca, basic, caa, NULL, 0x2},
        {"opt.exp.allowexp", leafca, basic, caa, EXPIRED58, 0x1},
        {"opt.exp.allowexproot", leafca, basic, caa, EXPIRED58, 0x8},
        {"opt.far.allowexp", leafca, basic, caa, FAR58, 0x1},
        {"opt.far.allowexproot", leafca, basic, caa, FAR58, 0x8},
        {"opt.far.allowboth", leafca, basic, caa, FAR58, 0x9},
        {"opt.far.none", leafca, basic, caa, FAR58, 0},
        {"opt.nyet.allowexp", leafca, basic, caa, NYET58, 0x1},
        {"opt.caleaf.basic", caonly, basic, caa, NULL, 0},
        {"opt.caleaf.basic.leafisca", caonly, basic, caa, NULL, 0x2},
        {"opt.caleaf.ssl", caonly, sslgood, caa, NULL, 0},
        {"opt.caleaf.ssl.leafisca", caonly, sslgood, caa, NULL, 0x2},
        {"opt.caleaf.ssl.allowexp", caonly, sslgood, caa, NULL, 0x1},
        {"opt.exp.badhost.allowexp", leafca, sslbad, caa, EXPIRED58, 0x1},
        {"opt.exp.untrusted.allowexp", leafca, basic, wronga, EXPIRED58, 0x1},
    };
    for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        SecTrustRef t = mk58(cs[i].certs, cs[i].pol, cs[i].anch, 1, cs[i].date ? cs[i].date : MID, cs[i].opts);
        eval_line58(cs[i].l, t);
        if (t) CFRelease(t);
    }
    uint32_t bits[] = {4,16,32,64,0x41,0x3,0xA,0x20|0x1};
    const char *names[] = {"fetch","reqrev","usets","implicit","impl+allowexp","allowexp+leafisca","exproot+leafisca","usets+allowexp"};
    for (int i = 0; i < 8; i++) {
        SecTrustRef t = mk58(leafca, basic, caa, 1, MID, bits[i]);
        char lab[64]; snprintf(lab, sizeof lab, "optbit.good.%s", names[i]);
        eval_line58(lab, t); if (t) CFRelease(t);
    }
    for (int i = 0; i < 4; i++) {
        SecTrustRef t = mk58(leafca, basic, caa, 1, EXPIRED58, bits[i]);
        char lab[64]; snprintf(lab, sizeof lab, "optbit.exp.%s", names[i]);
        eval_line58(lab, t); if (t) CFRelease(t);
    }
    struct { const char *l; CFArrayRef certs; SecPolicyRef pol; CFArrayRef anch; CFDateRef date; } es[] = {
        {"ieo.good", leafca, basic, caa, NULL},
        {"ieo.expired", leafca, basic, caa, EXPIRED58},
        {"ieo.nyet", leafca, basic, caa, NYET58},
        {"ieo.exp.badhost", leafca, sslbad, caa, EXPIRED58},
        {"ieo.exp.untrusted", leafca, basic, wronga, EXPIRED58},
        {"ieo.caleafssl", caonly, sslgood, caa, NULL},
    };
    for (size_t i = 0; i < sizeof es / sizeof es[0]; i++) {
        SecTrustRef t = mk58(es[i].certs, es[i].pol, es[i].anch, 1, es[i].date ? es[i].date : MID, 0);
        if (!t) { printf("%s.createfail\n", es[i].l); continue; }
        Boolean v = SecTrustIsExpiredOnly(t);
        printf("%s val=%d\n", es[i].l, v ? 1 : 0);
        eval_line58(es[i].l, t);
        CFRelease(t);
    }
    {   /* SetOptions trigger bits are sticky for non-trigger calls */
        SecTrustRef t = mk58(leafca, basic, caa, 1, EXPIRED58, 0x1);
        SecTrustResultType r = 99;
        if (t) SecTrustEvaluate(t, &r);
        printf("opt1.result=%d\n", (int)r);
        OSStatus st = t ? SecTrustSetOptions(t, 0) : -99;
        r = 99; if (t) SecTrustEvaluate(t, &r);
        printf("opt1then0 setst=%d result=%d\n", (int)st, (int)r);
        if (t) CFRelease(t);
    }
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca); CFRelease(caonly);
}
static void cssm_for58(const char *label, SecTrustRef t, int doeval) {
    if (!t) { printf("%s.createfail\n", label); return; }
    if (doeval) { SecTrustResultType r = 99; SecTrustEvaluate(t, &r); printf("%s.evalresult=%d ", label, (int)r); }
    OSStatus code = 777;
    OSStatus st = SecTrustGetCssmResultCode(t, &code);
    printf("%s.cssmrc st=%d code=%d\n", label, (int)st, (int)code);
    CFRelease(t);
}
static void section_cssm58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF), caonly = arr1(CA);
    cssm_for58("cssm.pre.good", mk58(leafca, basic, caa, 1, MID, 0), 0);
    cssm_for58("cssm.good", mk58(leafca, basic, caa, 1, MID, 0), 1);
    cssm_for58("cssm.expired", mk58(leafca, basic, caa, 1, EXPIRED58, 0), 1);
    cssm_for58("cssm.nyet", mk58(leafca, basic, caa, 1, NYET58, 0), 1);
    cssm_for58("cssm.badhost", mk58(leafca, sslbad, caa, 1, MID, 0), 1);
    cssm_for58("cssm.untrusted", mk58(leafca, basic, wronga, 1, MID, 0), 1);
    cssm_for58("cssm.missing", mk58(leafonly, basic, wronga, 1, MID, 0), 1);
    cssm_for58("cssm.caleafssl", mk58(caonly, sslgood, caa, 1, MID, 0), 1);
    cssm_for58("cssm.exp.allowexp", mk58(leafca, basic, caa, 1, EXPIRED58, 0x1), 1);
    struct { const char *l; CFArrayRef certs; SecPolicyRef pol; CFArrayRef anch; CFDateRef date; } cs[] = {
        {"combo.exp+badhost", leafca, sslbad, caa, EXPIRED58},
        {"combo.exp+untrusted", leafca, basic, wronga, EXPIRED58},
        {"combo.badhost+untrusted", leafca, sslbad, wronga, MID},
        {"combo.nyet+badhost", leafca, sslbad, caa, NYET58},
        {"combo.missing+badhost", leafonly, sslbad, wronga, MID},
        {"combo.caleafssl", caonly, sslgood, caa, MID},
    };
    for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        SecTrustRef t = mk58(cs[i].certs, cs[i].pol, cs[i].anch, 1, cs[i].date, 0);
        if (!t) { printf("%s.createfail\n", cs[i].l); continue; }
        SecTrustResultType r = 99; SecTrustEvaluate(t, &r);
        OSStatus code = 777; SecTrustGetCssmResultCode(t, &code);
        CFArrayRef p = SecTrustCopyProperties(t);
        CFStringRef e = NULL;
        if (p && CFArrayGetCount(p) > 0) {
            CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(p, 0);
            if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) e = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error"));
        }
        printf("%s evalres=%d cssmrc=%d props0error=%s\n", cs[i].l, (int)r, (int)code, S(e));
        if (p) CFRelease(p);
        CFRelease(t);
    }
    {   /* fresh anchored good: GetResult / cssmrc before explicit evaluate */
        SecTrustRef t = mk58(leafca, basic, caa, 1, MID, 0);
        SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
        printf("freshanchored.getresult st=%d r=%d\n", (int)st, (int)r);
        if (t) CFRelease(t);
        t = mk58(leafca, basic, caa, 1, MID, 0);
        OSStatus code = 777; st = t ? SecTrustGetCssmResultCode(t, &code) : -1;
        printf("freshanchored.cssmrc st=%d code=%d\n", (int)st, (int)code);
        if (t) CFRelease(t);
    }
    {   /* cssmrc NULL handling */
        OSStatus code = 777;
        printf("cssmrc.nulltrust st=%d code=%d\n", (int)SecTrustGetCssmResultCode(NULL, &code), (int)code);
        SecTrustRef t = mk58(leafca, basic, caa, 1, MID, 0);
        printf("cssmrc.nullout st=%d\n", t ? (int)SecTrustGetCssmResultCode(t, NULL) : -99);
        if (t) CFRelease(t);
    }
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca); CFRelease(leafonly); CFRelease(caonly);
}
static void section_lazy58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA);
    CFArrayRef leafca = arr2(LEAF, CA);
    /* baseline: legacy GetResult on a fresh unanchored trust */
    { SecTrustRef t = mk58(leafca, basic, NULL, -1, NULL, 0); SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
      printf("lazy.baseline grst=%d r=%d\n", (int)st, (int)r); if (t) CFRelease(t); }
    /* CopyProperties first, then GetResult observer */
    { SecTrustRef t = mk58(leafca, basic, NULL, -1, NULL, 0); CFArrayRef p = t ? SecTrustCopyProperties(t) : NULL;
      SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
      printf("lazy.propsfirst grst=%d r=%d props=%ld\n", (int)st, (int)r, p ? (long)CFArrayGetCount(p) : -1L);
      if (p) CFRelease(p); if (t) CFRelease(t); }
    /* CopyResult first */
    { SecTrustRef t = mk58(leafca, basic, NULL, -1, NULL, 0); CFDictionaryRef rd = t ? SecTrustCopyResult(t) : NULL;
      SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
      long long rv = -9; if (rd) { CFTypeRef v = CFDictionaryGetValue(rd, kSecTrustResultValue); if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &rv); }
      printf("lazy.resultfirst grst=%d r=%d value=%lld\n", (int)st, (int)r, rv);
      if (rd) CFRelease(rd); if (t) CFRelease(t); }
    /* CopyExceptions first on a fresh anchored bad-host trust */
    { SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0); CFDataRef c = t ? SecTrustCopyExceptions(t) : NULL;
      SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
      printf("lazy.excfirst cookie=%d grst=%d r=%d\n", c ? 1 : 0, (int)st, (int)r);
      if (c) CFRelease(c); if (t) CFRelease(t); }
    /* CopyProperties on a fresh anchored good trust */
    { SecTrustRef t = mk58(leafca, basic, caa, 1, MID, 0); CFArrayRef p = t ? SecTrustCopyProperties(t) : NULL;
      CFStringRef e = NULL; if (p && CFArrayGetCount(p) > 0) { CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(p, 0); if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) e = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")); }
      SecTrustResultType r = 99; OSStatus st = t ? SecTrustGetResult(t, &r, NULL, NULL) : -1;
      printf("lazy.propsgood errstr=%s grst=%d r=%d\n", S(e), (int)st, (int)r);
      if (p) CFRelease(p); if (t) CFRelease(t); }
    CFRelease(basic); CFRelease(sslbad); CFRelease(caa); CFRelease(leafca);
}
static void dump_details58(const char *label, SecTrustRef t) {
    CFDictionaryRef rd = t ? SecTrustCopyResult(t) : NULL;
    if (!rd) { printf("%s.result=null\n", label); return; }
    long long rv = -9;
    CFTypeRef v = CFDictionaryGetValue(rd, kSecTrustResultValue);
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &rv);
    CFArrayRef det = (CFArrayRef)CFDictionaryGetValue(rd, kSecTrustResultDetails);
    printf("%s.result.value=%lld details=%ld\n", label, rv, det ? (long)CFArrayGetCount(det) : -1L);
    if (det) for (CFIndex i = 0; i < CFArrayGetCount(det); i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(det, i);
        char kb[512]; dict_keys(d, kb, sizeof kb);
        printf("%s.det[%ld].keys=%s\n", label, (long)i, kb);
        CFTypeRef sc = d ? CFDictionaryGetValue(d, CFSTR("StatusCodes")) : NULL;
        if (sc && CFGetTypeID(sc) == CFArrayGetTypeID()) {
            printf("%s.det[%ld].codes=", label, (long)i);
            for (CFIndex j = 0; j < CFArrayGetCount((CFArrayRef)sc); j++) {
                CFTypeRef cn = CFArrayGetValueAtIndex((CFArrayRef)sc, j);
                long long cv = 0;
                if (cn && CFGetTypeID(cn) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)cn, kCFNumberLongLongType, &cv);
                if (j) printf(",");
                printf("%lld", cv);
            }
            printf("\n");
        }
    }
    CFRelease(rd);
}
static void section_details58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF), caonly = arr1(CA);
    struct { const char *l; CFArrayRef certs; SecPolicyRef pol; CFArrayRef anch; CFDateRef date; } cs[] = {
        {"d.good", leafca, basic, caa, MID},
        {"d.untrusted", leafca, basic, wronga, MID},
        {"d.missing", leafonly, basic, wronga, MID},
        {"d.far", leafca, basic, caa, FAR58},
        {"d.expired", leafca, basic, caa, EXPIRED58},
        {"d.exp+untrusted", leafca, basic, wronga, EXPIRED58},
        {"d.bad+untrusted", leafca, sslbad, wronga, MID},
        {"d.caleafssl", caonly, sslgood, caa, MID},
        {"d.caleafbasic", caonly, basic, caa, MID},
    };
    for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        SecTrustRef t = mk58(cs[i].certs, cs[i].pol, cs[i].anch, 1, cs[i].date, 0);
        if (!t) { printf("%s.createfail\n", cs[i].l); continue; }
        SecTrustResultType r = 99; SecTrustEvaluate(t, &r);
        printf("%s.evalresult=%d\n", cs[i].l, (int)r);
        dump_details58(cs[i].l, t);
        CFRelease(t);
    }
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca); CFRelease(leafonly); CFRelease(caonly);
}
static SecTrustRef mk_eval58(CFArrayRef certs, SecPolicyRef pol, CFArrayRef anch, CFDateRef date) {
    SecTrustRef t = mk58(certs, pol, anch, 1, date, 0);
    if (!t) return NULL;
    SecTrustResultType r = 99; SecTrustEvaluate(t, &r);
    return t;
}
static void section_exc58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA);
    CFArrayRef leafca = arr2(LEAF, CA);
    CFArrayRef clientarr = arr1(CLIENT);
    SecTrustRef t1 = mk_eval58(leafca, sslbad, caa, MID);
    SecTrustResultType r = 99; if (t1) SecTrustGetTrustResult(t1, &r);
    printf("exc.fail.result=%d\n", (int)r);
    CFDataRef cookie = t1 ? SecTrustCopyExceptions(t1) : NULL;
    printf("exc.fail.cookie=%d\n", cookie ? 1 : 0);
    { SecTrustRef tg = mk_eval58(leafca, basic, caa, MID); CFDataRef c = tg ? SecTrustCopyExceptions(tg) : NULL;
      printf("exc.good.cookie=%d\n", c ? 1 : 0); if (c) CFRelease(c); if (tg) CFRelease(tg); }
    { SecTrustRef te = mk_eval58(leafca, basic, caa, EXPIRED58); CFDataRef c = te ? SecTrustCopyExceptions(te) : NULL;
      printf("exc.expired.cookie=%d\n", c ? 1 : 0); if (c) CFRelease(c); if (te) CFRelease(te); }
    { SecTrustRef tp = mk58(leafca, sslbad, caa, 1, MID, 0); CFDataRef c = tp ? SecTrustCopyExceptions(tp) : NULL;
      printf("exc.pre.cookie=%d\n", c ? 1 : 0); if (c) CFRelease(c); if (tp) CFRelease(tp); }
    { SecTrustRef t2 = mk58(leafca, sslbad, caa, 1, MID, 0);
      int set = t2 ? SecTrustSetExceptions(t2, cookie) : -1;
      SecTrustResultType r2 = 99; if (t2) SecTrustEvaluate(t2, &r2);
      CFDataRef c2 = t2 ? SecTrustCopyExceptions(t2) : NULL;
      printf("exc.reuse.set=%d result=%d cookie=%d\n", set, (int)r2, c2 ? 1 : 0);
      if (c2) CFRelease(c2);
      int setc = t2 ? SecTrustSetExceptions(t2, NULL) : -1;
      SecTrustResultType r3 = 99; if (t2) SecTrustEvaluate(t2, &r3);
      CFDataRef c3 = t2 ? SecTrustCopyExceptions(t2) : NULL;
      printf("exc.clear.set=%d result=%d cookie=%d\n", setc, (int)r3, c3 ? 1 : 0);
      if (c3) CFRelease(c3);
      if (t2) CFRelease(t2); }
    { SecTrustRef t4 = mk58(leafca, sslbad, caa, 1, MID, 0);
      CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"garbage", 7);
      int set = t4 ? SecTrustSetExceptions(t4, junk) : -1;
      SecTrustResultType r4 = 99; if (t4) SecTrustEvaluate(t4, &r4);
      printf("exc.garbage.set=%d result=%d\n", set, (int)r4);
      if (junk) CFRelease(junk); if (t4) CFRelease(t4); }
    { SecTrustRef t5 = mk58(leafca, sslbad, caa, 1, MID, 0);
      CFDataRef emp = CFDataCreate(NULL, NULL, 0);
      int set = t5 ? SecTrustSetExceptions(t5, emp) : -1;
      SecTrustResultType r5 = 99; if (t5) SecTrustEvaluate(t5, &r5);
      printf("exc.empty.set=%d result=%d\n", set, (int)r5);
      if (emp) CFRelease(emp); if (t5) CFRelease(t5); }
    { SecTrustRef t3 = mk58(clientarr, sslbad, NULL, -1, NULL, 0);
      int set = t3 ? SecTrustSetExceptions(t3, cookie) : -1;
      SecTrustResultType r6 = 99; OSStatus st = t3 ? SecTrustEvaluate(t3, &r6) : -1;
      printf("exc.mismatch.set=%d evalst=%d result=%d\n", set, (int)st, (int)r6);
      if (t3) CFRelease(t3); }
    { SecTrustRef tg = mk58(leafca, basic, caa, 1, MID, 0);
      int set = tg ? SecTrustSetExceptions(tg, cookie) : -1;
      SecTrustResultType rg = 99; if (tg) SecTrustEvaluate(tg, &rg);
      printf("exc.goodpre.set=%d result=%d\n", set, (int)rg);
      if (tg) CFRelease(tg); }
    { SecTrustRef te0 = mk_eval58(leafca, basic, caa, EXPIRED58);
      CFDataRef ce = te0 ? SecTrustCopyExceptions(te0) : NULL;
      SecTrustRef te1 = mk58(leafca, basic, caa, 1, EXPIRED58, 0);
      int set = te1 ? SecTrustSetExceptions(te1, ce) : -1;
      SecTrustResultType re = 99; if (te1) SecTrustEvaluate(te1, &re);
      printf("exc.expreuse.set=%d result=%d\n", set, (int)re);
      if (ce) CFRelease(ce); if (te0) CFRelease(te0); if (te1) CFRelease(te1); }
    { SecTrustRef tn = mk58(leafca, sslbad, caa, 1, MID, 0);
      int set = tn ? SecTrustSetExceptions(tn, NULL) : -1;
      SecTrustResultType rn = 99; if (tn) SecTrustEvaluate(tn, &rn);
      printf("exc.nullfresh.set=%d result=%d\n", set, (int)rn);
      if (tn) CFRelease(tn); }
    { SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      CFDataRef expcookie = NULL;
      { SecTrustRef te = mk_eval58(leafca, basic, caa, EXPIRED58); expcookie = te ? SecTrustCopyExceptions(te) : NULL; if (te) CFRelease(te); }
      int s = t ? SecTrustSetExceptions(t, expcookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.badhost+expcookie set=%d result=%d\n", s, (int)rr);
      if (expcookie) CFRelease(expcookie); if (t) CFRelease(t); }
    { SecTrustRef t = mk58(leafca, basic, caa, 1, EXPIRED58, 0);
      int s = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.expired+badcookie set=%d result=%d\n", s, (int)rr);
      if (t) CFRelease(t); }
    { SecTrustRef t = mk58(leafca, sslbad, caa, 1, EXPIRED58, 0);
      int s = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.exp+bad+badcookie set=%d result=%d\n", s, (int)rr);
      if (t) CFRelease(t); }
    { SecTrustRef tg = mk_eval58(leafca, basic, caa, MID);
      CFDataRef gc = tg ? SecTrustCopyExceptions(tg) : NULL;
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      int s = t ? SecTrustSetExceptions(t, gc) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.badhost+goodcookie set=%d result=%d\n", s, (int)rr);
      if (gc) CFRelease(gc); if (tg) CFRelease(tg); if (t) CFRelease(t); }
    { /* set valid, eval, set NULL, eval, set NULL, eval */
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      int s1 = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr); int r1 = (int)rr;
      int s2 = t ? SecTrustSetExceptions(t, NULL) : -1;
      rr = 99; if (t) SecTrustEvaluate(t, &rr); int r2 = (int)rr;
      int s3 = t ? SecTrustSetExceptions(t, NULL) : -1;
      rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.seq.setnull s1=%d r1=%d s2=%d r2=%d s3=%d r3=%d\n", s1, r1, s2, r2, s3, (int)rr);
      if (t) CFRelease(t); }
    { /* garbage then valid */
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"garbage", 7);
      int s1 = t ? SecTrustSetExceptions(t, junk) : -1;
      int s2 = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.seq.garbage+valid s1=%d s2=%d result=%d\n", s1, s2, (int)rr);
      if (junk) CFRelease(junk); if (t) CFRelease(t); }
    { /* valid then garbage */
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"garbage", 7);
      int s1 = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr); int r1 = (int)rr;
      int s2 = t ? SecTrustSetExceptions(t, junk) : -1;
      rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.seq.valid+garbage s1=%d r1=%d s2=%d r2=%d\n", s1, r1, s2, (int)rr);
      if (junk) CFRelease(junk); if (t) CFRelease(t); }
    { /* valid then mismatch (client cookie) */
      SecTrustRef tc = mk_eval58(clientarr, basic, caa, MID);
      CFDataRef cc = tc ? SecTrustCopyExceptions(tc) : NULL;
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      int s1 = t ? SecTrustSetExceptions(t, cookie) : -1;
      SecTrustResultType rr = 99; if (t) SecTrustEvaluate(t, &rr); int r1 = (int)rr;
      int s2 = t ? SecTrustSetExceptions(t, cc) : -1;
      rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("exc2.seq.valid+mismatch s1=%d r1=%d s2=%d r2=%d\n", s1, r1, s2, (int)rr);
      if (cc) CFRelease(cc); if (tc) CFRelease(tc); if (t) CFRelease(t); }
    { /* post-exception observables */
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, MID, 0);
      int s = t ? SecTrustSetExceptions(t, cookie) : -1;
      CFErrorRef err = NULL; Boolean ok = t ? SecTrustEvaluateWithError(t, &err) : 0;
      SecTrustResultType rr = 99; if (t) SecTrustGetTrustResult(t, &rr);
      OSStatus code = 777; if (t) SecTrustGetCssmResultCode(t, &code);
      printf("px.set=%d evalwitherr ok=%d err=%ld result=%d cssmrc=%d\n", s, ok ? 1 : 0,
             err ? (long)CFErrorGetCode(err) : 0L, (int)rr, (int)code);
      if (err) CFRelease(err);
      dump_details58("px.after", t);
      CFArrayRef p = t ? SecTrustCopyProperties(t) : NULL;
      CFStringRef e = NULL;
      if (p && CFArrayGetCount(p) > 0) { CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(p, 0); if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) e = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")); }
      printf("px.props0error=%s\n", S(e));
      if (p) CFRelease(p);
      CFDataRef c2 = t ? SecTrustCopyExceptions(t) : NULL;
      printf("px.reuse.cookie=%d\n", c2 ? 1 : 0);
      if (c2) CFRelease(c2);
      rr = 99; if (t) SecTrustEvaluate(t, &rr);
      printf("px.aftercookie.result=%d\n", (int)rr);
      if (t) CFRelease(t); }
    { CFDataRef c = SecTrustCopyExceptions(NULL); printf("exc.nulltrust.cookie=%d\n", c ? 1 : 0); if (c) CFRelease(c); }
    if (cookie) CFRelease(cookie);
    if (t1) CFRelease(t1);
    CFRelease(basic); CFRelease(sslbad);
    CFRelease(caa); CFRelease(leafca); CFRelease(clientarr);
}
static CFDataRef make_cookie58(CFArrayRef arr) {
    return CFPropertyListCreateData(NULL, arr, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
}
static CFMutableDictionaryRef dict58(const char *k1, CFTypeRef v1, const char *k2, CFTypeRef v2) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (k1 && v1) { CFStringRef ks = CFStringCreateWithCString(NULL, k1, kCFStringEncodingUTF8); CFDictionarySetValue(d, ks, v1); CFRelease(ks); }
    if (k2 && v2) { CFStringRef ks = CFStringCreateWithCString(NULL, k2, kCFStringEncodingUTF8); CFDictionarySetValue(d, ks, v2); CFRelease(ks); }
    return d;
}
static void set_eval58(const char *label, SecTrustRef t, CFDataRef cookie) {
    if (!t) { printf("%s.createfail\n", label); return; }
    int s = SecTrustSetExceptions(t, cookie);
    SecTrustResultType r = 99; SecTrustEvaluate(t, &r);
    CFErrorRef err = NULL; Boolean ok = SecTrustEvaluateWithError(t, &err);
    OSStatus code = 777; SecTrustGetCssmResultCode(t, &code);
    printf("%s set=%d ok=%d err=%ld result=%d cssmrc=%d\n", label, s, ok ? 1 : 0,
           err ? (long)CFErrorGetCode(err) : 0L, (int)r, (int)code);
    if (err) CFRelease(err);
    CFRelease(t);
}
static void section_hand58(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA);
    CFDataRef leafsha = SecCertificateGetSHA1Digest(LEAF);
    CFDataRef casha = SecCertificateGetSHA1Digest(CA);
    CFDataRef wrongsha = CFDataCreate(NULL, (const unsigned char *)"01234567890123456789", 20);
    { CFMutableDictionaryRef d = dict58("SSLHostname", kCFBooleanTrue, "SHA1Digest", leafsha);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("hc1.true", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = dict58("SSLHostname", kCFBooleanFalse, NULL, NULL);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("hc2.nosha", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("hc3.emptydict", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = dict58("SHA1Digest", leafsha, NULL, NULL);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("hc4.goodshape.badhost", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      set_eval58("hc4.goodshape.good", mk58(leafca, basic, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = dict58("SSLHostname", kCFBooleanFalse, "SHA1Digest", wrongsha);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("hc5.wrongsha", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = dict58("SHA1Digest", leafsha, NULL, NULL);
      CFDataRef ck = make_cookie58(d);
      set_eval58("hc6.dictplist", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(ck); }
    { CFArrayRef a = arr1(CFSTR("x")); CFDataRef ck = make_cookie58(a);
      set_eval58("hc7.strarr", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d0 = dict58("SHA1Digest", leafsha, NULL, NULL);
      CFMutableDictionaryRef d1 = dict58("AnchorTrusted", kCFBooleanFalse, "SHA1Digest", casha);
      CFArrayRef a = arr2(d0, d1); CFDataRef ck = make_cookie58(a);
      set_eval58("hc8.untrusted", mk58(leafca, basic, wronga, 1, MID, 0), ck);
      CFRelease(d0); CFRelease(d1); CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d0 = dict58("AnchorTrusted", kCFBooleanFalse, "SHA1Digest", leafsha);
      CFArrayRef a = arr1(d0); CFDataRef ck = make_cookie58(a);
      set_eval58("hc9.untrusted.leaffail", mk58(leafca, basic, wronga, 1, MID, 0), ck);
      CFRelease(d0); CFRelease(a); CFRelease(ck); }
    { SecTrustRef t = mk58(leafca, basic, caa, 1, MID, 0);
      CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"garbage", 7);
      set_eval58("misc.good+garbage", t, junk);
      CFRelease(junk); }
    { /* exp+bad trust with badhost cookie: filtered details/primary */
      SecTrustRef t0 = mk_eval58(leafca, sslbad, caa, MID);
      CFDataRef ck = t0 ? SecTrustCopyExceptions(t0) : NULL;
      if (t0) CFRelease(t0);
      SecTrustRef t = mk58(leafca, sslbad, caa, 1, EXPIRED58, 0);
      int s = t ? SecTrustSetExceptions(t, ck) : -1;
      CFErrorRef err = NULL; Boolean ok = t ? SecTrustEvaluateWithError(t, &err) : 0;
      OSStatus code = 777; if (t) SecTrustGetCssmResultCode(t, &code);
      CFArrayRef p = t ? SecTrustCopyProperties(t) : NULL;
      CFStringRef e = NULL;
      if (p && CFArrayGetCount(p) > 0) { CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(p, 0); if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) e = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")); }
      printf("misc.exp+bad+badcookie set=%d ok=%d err=%ld cssmrc=%d props0error=%s\n", s, ok ? 1 : 0,
             err ? (long)CFErrorGetCode(err) : 0L, (int)code, S(e));
      if (err) CFRelease(err); if (p) CFRelease(p); if (ck) CFRelease(ck); if (t) CFRelease(t); }
    { /* empty-array and wrong-sha cookies on good/badhost trusts */
      CFArrayRef a = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
      CFDataRef ck = make_cookie58(a);
      set_eval58("x5.emptyarr.badhost", mk58(leafca, sslbad, caa, 1, MID, 0), ck);
      set_eval58("x5.emptyarr.good", mk58(leafca, basic, caa, 1, MID, 0), ck);
      CFRelease(a); CFRelease(ck); }
    { CFMutableDictionaryRef d = dict58("SHA1Digest", wrongsha, NULL, NULL);
      CFArrayRef a = arr1(d); CFDataRef ck = make_cookie58(a);
      set_eval58("x5.wrongsha.good", mk58(leafca, basic, caa, 1, MID, 0), ck);
      CFRelease(d); CFRelease(a); CFRelease(ck); }
    if (leafsha) CFRelease(leafsha);
    if (casha) CFRelease(casha);
    if (wrongsha) CFRelease(wrongsha);
    CFRelease(basic); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca);
}
static void section_b56certs58(void) {
    struct { const char *l; const unsigned char *d; unsigned int n; int anch; const char *host; } cs[] = {
        {"b56.t5.sslgood.anch", kB56T5Der, sizeof kB56T5Der, 1, "example.com"},
        {"b56.t8.sslgood.anch", kB56T8Der, sizeof kB56T8Der, 1, "example.com"},
        {"b56.t2.sslgood.anch", kB56T2Der, sizeof kB56T2Der, 1, "example.com"},
        {"b56.t3.sslgood.anch", kB56T3Der, sizeof kB56T3Der, 1, "example.com"},
        {"b56.t1.sslbad.unanch", kB56T1Der, sizeof kB56T1Der, 0, "mismatch.example"},
        {"b56.t7.sslbad.anch", kB56T7Der, sizeof kB56T7Der, 1, "mismatch.example"},
        {"b56.t6.sslgood.anch", kB56T6Der, sizeof kB56T6Der, 1, "example.com"},
    };
    for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        SecCertificateRef c = cert_from(cs[i].d, cs[i].n);
        if (!c) { printf("%s.certfail\n", cs[i].l); continue; }
        SecPolicyRef pol = SecPolicyCreateSSL(true, CFSTR("example.com"));
        if (strcmp(cs[i].host, "mismatch.example") == 0) { CFRelease(pol); pol = SecPolicyCreateSSL(true, CFSTR("mismatch.example")); }
        CFArrayRef certs = arr1(c);
        SecTrustRef t = NULL;
        SecTrustCreateWithCertificates(certs, pol, &t);
        if (t && cs[i].anch) { CFArrayRef a = arr1(c); SecTrustSetAnchorCertificates(t, a); CFRelease(a); }
        if (!t) { printf("%s.createfail\n", cs[i].l); CFRelease(pol); CFRelease(certs); CFRelease(c); continue; }
        SecTrustResultType r = 99; SecTrustEvaluate(t, &r);
        CFErrorRef err = NULL; Boolean ok = SecTrustEvaluateWithError(t, &err);
        OSStatus code = 777; SecTrustGetCssmResultCode(t, &code);
        CFArrayRef p = SecTrustCopyProperties(t);
        CFStringRef e = NULL;
        if (p && CFArrayGetCount(p) > 0) { CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(p, 0); if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) e = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")); }
        printf("%s ok=%d err=%ld result=%d cssmrc=%d props0error=%s\n", cs[i].l, ok ? 1 : 0,
               err ? (long)CFErrorGetCode(err) : 0L, (int)r, (int)code, S(e));
        if (err) CFRelease(err); if (p) CFRelease(p);
        CFRelease(t); CFRelease(pol); CFRelease(certs); CFRelease(c);
    }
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
    CFDateRef na = SecCertificateCopyNotValidAfterDate(LEAF);
    MID = shifted(nb, 3600.0);
    EXPIRED58 = shifted(na, 2 * 86400.0);
    NYET58 = shifted(nb, -86400.0);
    FAR58 = CFDateCreate(NULL, 2500000000.0);
    CFRelease(nb);
    CFRelease(na);
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "der")) section_der();
    if (!strcmp(which, "all") || !strcmp(which, "policy")) section_policy();
    if (!strcmp(which, "all") || !strcmp(which, "trust")) section_trust();
    if (!strcmp(which, "all") || !strcmp(which, "exc")) section_exc();
    if (!strcmp(which, "all") || !strcmp(which, "props")) section_props();
    if (!strcmp(which, "all") || !strcmp(which, "b58")) {
        section_errmsg58();
        section_options58();
        section_cssm58();
        section_lazy58();
        section_details58();
        section_exc58();
        section_hand58();
        section_b56certs58();
    }
    (void)LONGC;
    return 0;
}
