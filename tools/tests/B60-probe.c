/* SPDX-License-Identifier: MPL-2.0 */
/* B60 probe: lazy-evaluation shapes of SecTrustGetResult /
 * SecTrustGetTrustResult / SecTrustGetCssmResult(Code) on fresh
 * (never explicitly evaluated) trusts, post-evaluation getters,
 * SetNeedsEvaluation resets, and NULL-out shapes. Re-goldens the
 * B31 trust fixture against a healthy host.
 * Prints one deterministic line per check; run on the macOS host and in Eden. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#include "B28-certs.h"

extern OSStatus SecTrustGetResult(SecTrustRef, SecTrustResultType *, CFArrayRef *, CSSM_TP_APPLE_EVIDENCE_INFO **);
extern OSStatus SecTrustGetCssmResult(SecTrustRef, CSSM_TP_VERIFY_CONTEXT_RESULT_PTR *);
extern OSStatus SecTrustGetCssmResultCode(SecTrustRef, OSStatus *);
extern void SecTrustSetNeedsEvaluation(SecTrustRef);

static SecCertificateRef CA, LEAF, WRONG;
static CFDateRef MID, EXPIRED60, NYET60;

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

/* anchorsOnly=1 and explicit verify date, as in B58 fixtures. */
static SecTrustRef mk60(CFArrayRef certs, SecPolicyRef pol, CFArrayRef anchors, CFDateRef date) {
    SecTrustRef t = NULL;
    if (SecTrustCreateWithCertificates(certs, pol, &t) != 0 || !t) return NULL;
    if (anchors) SecTrustSetAnchorCertificates(t, anchors);
    SecTrustSetAnchorCertificatesOnly(t, true);
    if (date) SecTrustSetVerifyDate(t, date);
    return t;
}

#define SENT_CHAIN ((CFArrayRef)(uintptr_t)1)
#define SENT_RES ((CSSM_TP_VERIFY_CONTEXT_RESULT_PTR)(uintptr_t)1)
#define SENT_STATUS ((CSSM_TP_APPLE_EVIDENCE_INFO *)(uintptr_t)1)

static void do_gtr(const char *label, SecTrustRef t) {
    SecTrustResultType r = 99;
    OSStatus st = t ? SecTrustGetTrustResult(t, &r) : -9999;
    printf("%s st=%d r=%d\n", label, (int)st, (int)r);
}
static void do_cssmrc(const char *label, SecTrustRef t) {
    OSStatus code = 777;
    OSStatus st = t ? SecTrustGetCssmResultCode(t, &code) : -9999;
    printf("%s st=%d code=%d\n", label, (int)st, (int)code);
}
static void do_cssmres(const char *label, SecTrustRef t) {
    CSSM_TP_VERIFY_CONTEXT_RESULT_PTR res = SENT_RES;
    OSStatus st = t ? SecTrustGetCssmResult(t, &res) : -9999;
    printf("%s st=%d resnull=%d ressent=%d\n", label, (int)st, res == NULL, res == SENT_RES);
    if (res && res != SENT_RES) CFRelease(res);
}
static void do_getresult(const char *label, SecTrustRef t) {
    SecTrustResultType r = 99;
    CFArrayRef chain = SENT_CHAIN;
    CSSM_TP_APPLE_EVIDENCE_INFO *status = SENT_STATUS;
    OSStatus st = t ? SecTrustGetResult(t, &r, &chain, &status) : -9999;
    int cs = chain == SENT_CHAIN ? 0 : chain == NULL ? 1 : 2;
    long cn = cs == 2 ? (long)CFArrayGetCount(chain) : -1L;
    int ss = status == SENT_STATUS ? 0 : status == NULL ? 1 : 2;
    printf("%s st=%d r=%d chain=%d/%ld status=%d\n", label, (int)st, (int)r, cs, cn, ss);
    if (cs == 2) CFRelease(chain);
}

typedef struct {
    const char *label;
    CFArrayRef certs;
    SecPolicyRef pol;
    CFArrayRef anchors;
    CFDateRef date;
} Fx;

static void fixture_lines(const Fx *f) {
    char buf[256];
    SecTrustRef t;
    snprintf(buf, sizeof buf, "%s.gtr.pre", f->label);
    t = mk60(f->certs, f->pol, f->anchors, f->date); do_gtr(buf, t); if (t) CFRelease(t);
    snprintf(buf, sizeof buf, "%s.cssmrc.pre", f->label);
    t = mk60(f->certs, f->pol, f->anchors, f->date); do_cssmrc(buf, t); if (t) CFRelease(t);
    snprintf(buf, sizeof buf, "%s.cssmres.pre", f->label);
    t = mk60(f->certs, f->pol, f->anchors, f->date); do_cssmres(buf, t); if (t) CFRelease(t);
    snprintf(buf, sizeof buf, "%s.getresult.pre", f->label);
    t = mk60(f->certs, f->pol, f->anchors, f->date); do_getresult(buf, t); if (t) CFRelease(t);
    t = mk60(f->certs, f->pol, f->anchors, f->date);
    printf("%s.cnt.pre n=%ld\n", f->label, t ? (long)SecTrustGetCertificateCount(t) : -1L);
    snprintf(buf, sizeof buf, "%s.gtr.aftercnt", f->label); do_gtr(buf, t);
    if (t) CFRelease(t);
    t = mk60(f->certs, f->pol, f->anchors, f->date);
    SecTrustResultType r = 99;
    OSStatus st = t ? SecTrustEvaluate(t, &r) : -9999;
    printf("%s.eval st=%d r=%d\n", f->label, (int)st, (int)r);
    snprintf(buf, sizeof buf, "%s.gtr.post", f->label); do_gtr(buf, t);
    snprintf(buf, sizeof buf, "%s.cssmrc.post", f->label); do_cssmrc(buf, t);
    snprintf(buf, sizeof buf, "%s.cssmres.post", f->label); do_cssmres(buf, t);
    snprintf(buf, sizeof buf, "%s.getresult.post", f->label); do_getresult(buf, t);
    if (t) SecTrustSetNeedsEvaluation(t);
    snprintf(buf, sizeof buf, "%s.gtr.afterneeds", f->label); do_gtr(buf, t);
    if (t) CFRelease(t);
    t = mk60(f->certs, f->pol, f->anchors, f->date);
    if (t) { SecTrustResultType r2 = 99; SecTrustEvaluate(t, &r2); SecTrustSetNeedsEvaluation(t); }
    snprintf(buf, sizeof buf, "%s.cssmrc.afterneeds", f->label); do_cssmrc(buf, t);
    if (t) CFRelease(t);
    t = mk60(f->certs, f->pol, f->anchors, f->date);
    if (t) { SecTrustResultType r3 = 99; SecTrustEvaluate(t, &r3); SecTrustSetNeedsEvaluation(t); }
    snprintf(buf, sizeof buf, "%s.getresult.afterneeds", f->label); do_getresult(buf, t);
    if (t) CFRelease(t);
}

static void section_lazy(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF), caonly = arr1(CA);
    Fx fx[] = {
        { "good", leafca, basic, caa, MID },
        { "expired", leafca, basic, caa, EXPIRED60 },
        { "nyet", leafca, basic, caa, NYET60 },
        { "untrusted", leafca, basic, wronga, MID },
        { "missing", leafonly, basic, wronga, MID },
        { "badhost", leafca, sslbad, caa, MID },
        { "caleafssl", caonly, sslgood, caa, MID },
    };
    for (size_t i = 0; i < sizeof fx / sizeof fx[0]; i++) fixture_lines(&fx[i]);
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca); CFRelease(leafonly); CFRelease(caonly);
}

/* Exact B31 fixture/order: leaf+CA, BasicX509, anchors=[CA], no verify
 * date, no anchors-only; getters before the explicit evaluate. */
static void section_b31(void) {
    SecPolicyRef bp = SecPolicyCreateBasicX509();
    CFArrayRef certs = arr2(LEAF, CA);
    CFArrayRef anchors = arr1(CA);
    SecTrustRef t = NULL;
    printf("b31.create st=%d\n", (int)SecTrustCreateWithCertificates(certs, bp, &t));
    printf("b31.setanchors st=%d\n", t ? (int)SecTrustSetAnchorCertificates(t, anchors) : -9999);
    do_getresult("b31.getresult.pre", t);
    do_cssmres("b31.cssmres.pre", t);
    do_cssmrc("b31.cssmrc.pre", t);
    SecTrustResultType r = 99;
    printf("b31.evaluate st=%d r=%d\n", t ? (int)SecTrustEvaluate(t, &r) : -9999, (int)r);
    do_getresult("b31.getresult.post", t);
    do_cssmres("b31.cssmres.post", t);
    do_cssmrc("b31.cssmrc.post", t);
    if (t) CFRelease(t);
    CFRelease(bp); CFRelease(certs); CFRelease(anchors);
}

static void status_lines(const char *label, CFArrayRef certs, SecPolicyRef pol, CFArrayRef anchors, CFDateRef date) {
    SecTrustRef t = mk60(certs, pol, anchors, date);
    if (!t) { printf("status.%s.createfail\n", label); return; }
    SecTrustResultType r = 99;
    CFArrayRef chain = NULL;
    CSSM_TP_APPLE_EVIDENCE_INFO *st = NULL;
    OSStatus s = SecTrustGetResult(t, &r, &chain, &st);
    long n = chain ? (long)CFArrayGetCount(chain) : -1L;
    printf("status.%s st=%d r=%d n=%ld stnull=%d\n", label, (int)s, (int)r, n, st == NULL);
    if (st && chain) {
        for (long i = 0; i < n; i++) {
#ifdef EDEN_BUILD
            struct B60Ev { uint32_t bits; uint32_t ncodes; int32_t *codes; uint32_t idx; uint32_t pad; unsigned char dl[16]; void *uniq; };
            struct B60Ev *e = &((struct B60Ev *)st)[i];
            unsigned bits = e->bits, idx = e->idx, ncodes = e->ncodes;
            int32_t *codes = e->codes;
            unsigned char *dl = e->dl;
            int uniqnull = e->uniq == NULL;
            size_t dln = sizeof e->dl;
#else
            unsigned bits = (unsigned)st[i].StatusBits, idx = (unsigned)st[i].Index, ncodes = (unsigned)st[i].NumStatusCodes;
            int32_t *codes = (int32_t *)st[i].StatusCodes;
            unsigned char *dl = (unsigned char *)&st[i].DlDbHandle;
            int uniqnull = st[i].UniqueRecord == NULL;
            size_t dln = sizeof st[i].DlDbHandle;
#endif
            int c0 = codes && ncodes > 0 ? (int)codes[0] : -9999;
            int c1 = codes && ncodes > 1 ? (int)codes[1] : -9999;
            int dlzero = 1;
            for (size_t k = 0; k < dln; k++) if (dl[k]) dlzero = 0;
            printf("status.%s[%ld] bits=0x%x idx=%u ncodes=%u code0=%d code1=%d dlzero=%d uniqnull=%d\n",
                   label, i, bits, idx, ncodes, c0, c1, dlzero, uniqnull);
        }
    }
    if (chain) CFRelease(chain);
    CFRelease(t);
}

static void section_status(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF), caonly = arr1(CA);
    status_lines("good", leafca, basic, caa, MID);
    status_lines("expired", leafca, basic, caa, EXPIRED60);
    status_lines("nyet", leafca, basic, caa, NYET60);
    status_lines("untrusted", leafca, basic, wronga, MID);
    status_lines("missing", leafonly, basic, wronga, MID);
    status_lines("badhost", leafca, sslbad, caa, MID);
    status_lines("caleafssl", caonly, sslgood, caa, MID);
    status_lines("expbadhost", leafca, sslbad, caa, EXPIRED60);
    CFRelease(basic); CFRelease(sslgood); CFRelease(sslbad);
    CFRelease(caa); CFRelease(wronga); CFRelease(leafca); CFRelease(leafonly); CFRelease(caonly);
}

static void section_nulls(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    CFArrayRef caa = arr1(CA);
    CFArrayRef leafca = arr2(LEAF, CA);
    SecTrustRef t = mk60(leafca, basic, caa, MID);
    SecTrustResultType r = 99;
    printf("null.gtr.nulltrust st=%d r=%d\n", (int)SecTrustGetTrustResult(NULL, &r), (int)r);
    printf("null.gtr.nullout st=%d\n", t ? (int)SecTrustGetTrustResult(t, NULL) : -9999);
    OSStatus code = 777;
    printf("null.cssmrc.nulltrust st=%d code=%d\n", (int)SecTrustGetCssmResultCode(NULL, &code), (int)code);
    printf("null.cssmrc.nullout st=%d\n", t ? (int)SecTrustGetCssmResultCode(t, NULL) : -9999);
    CSSM_TP_VERIFY_CONTEXT_RESULT_PTR res = SENT_RES;
    printf("null.cssmres.nulltrust st=%d ressent=%d\n", (int)SecTrustGetCssmResult(NULL, &res), res == SENT_RES);
    printf("null.cssmres.nullout st=%d\n", t ? (int)SecTrustGetCssmResult(t, NULL) : -9999);
    r = 99;
    printf("null.getresult.nulltrust st=%d r=%d\n", (int)SecTrustGetResult(NULL, &r, NULL, NULL), (int)r);
    printf("null.getresult.nullouts st=%d\n", t ? (int)SecTrustGetResult(t, NULL, NULL, NULL) : -9999);
    r = 99;
    printf("null.getresult.allnull st=%d r=%d\n", (int)SecTrustGetResult(NULL, NULL, NULL, NULL), (int)r);
    if (t) CFRelease(t);
    CFRelease(basic); CFRelease(caa); CFRelease(leafca);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    CA = cert_from(b28cert_ca, b28cert_ca_len);
    LEAF = cert_from(b28cert_leaf, b28cert_leaf_len);
    WRONG = cert_from(b28cert_wrong, b28cert_wrong_len);
    CFDateRef nb = SecCertificateCopyNotValidBeforeDate(LEAF);
    CFDateRef na = SecCertificateCopyNotValidAfterDate(LEAF);
    MID = shifted(nb, 3600.0);
    EXPIRED60 = shifted(na, 2 * 86400.0);
    NYET60 = shifted(nb, -86400.0);
    CFRelease(nb); CFRelease(na);
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "lazy")) section_lazy();
    if (!strcmp(which, "all") || !strcmp(which, "status")) section_status();
    if (!strcmp(which, "all") || !strcmp(which, "b31")) section_b31();
    if (!strcmp(which, "all") || !strcmp(which, "nulls")) section_nulls();
    return 0;
}
