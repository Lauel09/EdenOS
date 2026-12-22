#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include "B2-sectrust-certs.h"

static const unsigned char *embedded_cert(const char *name, CFIndex *len_out) {
    if (strcmp(name, "leaf.der") == 0) { *len_out = b2cert_leaf_len; return b2cert_leaf; }
    if (strcmp(name, "leaf-badsig.der") == 0) { *len_out = b2cert_leaf_badsig_len; return b2cert_leaf_badsig; }
    if (strcmp(name, "int.der") == 0) { *len_out = b2cert_inter_len; return b2cert_inter; }
    if (strcmp(name, "root.der") == 0) { *len_out = b2cert_root_len; return b2cert_root; }
    return NULL;
}

static SecCertificateRef load_cert(const char *dir, const char *name, CFIndex *len_out) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        CFIndex elen = 0;
        const unsigned char *eb = embedded_cert(name, &elen);
        if (!eb) { printf("loadfail %s\n", name); exit(2); }
        if (len_out) *len_out = elen;
        CFDataRef ed = CFDataCreate(kCFAllocatorDefault, eb, elen);
        SecCertificateRef ec = SecCertificateCreateWithData(kCFAllocatorDefault, ed);
        CFRelease(ed);
        if (!ec) printf("certparsefail %s\n", name);
        return ec;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) { printf("readfail %s\n", name); exit(2); }
    fclose(f);
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, n);
    free(buf);
    if (len_out) *len_out = n;
    SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, d);
    CFRelease(d);
    if (!c) printf("certparsefail %s\n", name);
    return c;
}

static void eval_case(const char *label, SecCertificateRef leaf, SecCertificateRef inter,
                      SecCertificateRef anchor, bool anchors_only, bool future_date) {
    SecCertificateRef certs_arr[2];
    CFTypeRef certs;
    certs_arr[0] = leaf; certs_arr[1] = inter;
    certs = inter ? (CFTypeRef)CFArrayCreate(kCFAllocatorDefault, certs_arr, 2, &kCFTypeArrayCallBacks) : (CFTypeRef)leaf;
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs, pol, &trust);
    printf("%s.create=%d\n", label, (int)st);
    if (st != 0 || !trust) return;
    if (anchor) {
        SecCertificateRef aa[1] = { anchor };
        CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, aa, 1, &kCFTypeArrayCallBacks);
        st = SecTrustSetAnchorCertificates(trust, anchors);
        CFRelease(anchors);
        printf("%s.setanchors=%d\n", label, (int)st);
    }
    if (anchors_only) SecTrustSetAnchorCertificatesOnly(trust, true);
    if (future_date) {
        CFDateRef d = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + 1000.0 * 86400.0);
        SecTrustSetVerifyDate(trust, d);
        CFRelease(d);
    }
    printf("%s.count=%ld\n", label, (long)SecTrustGetCertificateCount(trust));
    CFErrorRef err = NULL;
    bool ok = SecTrustEvaluateWithError(trust, &err);
    SecTrustResultType res = kSecTrustResultInvalid;
    SecTrustGetTrustResult(trust, &res);
    printf("%s.ok=%d\n", label, ok ? 1 : 0);
    printf("%s.result=%d\n", label, (int)res);
    if (err) {
        CFStringRef dom = CFErrorGetDomain(err);
        char buf[128] = {0};
        CFStringGetCString(dom, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("%s.errdomain=%s\n", label, buf);
        printf("%s.errcode=%ld\n", label, (long)CFErrorGetCode(err));
        CFRelease(err);
    } else {
        printf("%s.errdomain=NONE\n%s.errcode=0\n", label, label);
    }
    CFRelease(trust);
    CFRelease(pol);
    if (inter) CFRelease(certs);
}

static void legacy_case(const char *label, SecCertificateRef leaf, SecCertificateRef inter, SecCertificateRef anchor) {
    SecCertificateRef arr[2] = { leaf, inter };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, arr, 2, &kCFTypeArrayCallBacks);
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecTrustRef trust = NULL;
    SecTrustCreateWithCertificates(certs, pol, &trust);
    SecCertificateRef aa[1] = { anchor };
    CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, aa, 1, &kCFTypeArrayCallBacks);
    SecTrustSetAnchorCertificates(trust, anchors);
    SecTrustSetAnchorCertificatesOnly(trust, true);
    SecTrustResultType res = kSecTrustResultInvalid;
    OSStatus st = SecTrustEvaluate(trust, &res);
    printf("%s.status=%d\n%s.result=%d\n", label, (int)st, label, (int)res);
    CFRelease(anchors); CFRelease(certs); CFRelease(pol); CFRelease(trust);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    if (argc < 2) { printf("usage: %s CERTDIR\n", argv[0]); return 2; }
    const char *dir = argv[1];
    CFIndex leaf_len = 0;
    SecCertificateRef leaf = load_cert(dir, "leaf.der", &leaf_len);
    SecCertificateRef bad = load_cert(dir, "leaf-badsig.der", NULL);
    SecCertificateRef inter = load_cert(dir, "int.der", NULL);
    SecCertificateRef root = load_cert(dir, "root.der", NULL);
    printf("certs.parsed=%d\n", (leaf && bad && inter && root) ? 1 : 0);
    if (leaf) {
        CFDataRef d = SecCertificateCopyData(leaf);
        printf("leaf.datalen=%ld\nleaf.filelen=%ld\n", d ? (long)CFDataGetLength(d) : -1L, (long)leaf_len);
        if (d) CFRelease(d);
    }
    eval_case("valid", leaf, inter, root, true, false);
    eval_case("badsig", bad, inter, root, true, false);
    eval_case("expired", leaf, inter, root, true, true);
    eval_case("unanchored", leaf, inter, NULL, true, false);
    if (leaf && inter && root) legacy_case("legacy", leaf, inter, root);
    if (bad && inter && root) legacy_case("legacybad", bad, inter, root);
    printf("done\n");
    return 0;
}
