/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach-o/dyld.h>
#include "B16-certs.h"

static char gbuf[4][4096];
static int grot;
static const char *S(CFStringRef s) {
    if (!s) return "(null)";
    char *b = gbuf[grot++ & 3];
    b[0] = 0;
    if (!CFStringGetCString(s, b, 4096, kCFStringEncodingUTF8)) return "(unconvertible)";
    return b;
}
static SecCertificateRef cert_from(const unsigned char *b, unsigned int n) {
    CFDataRef d = CFDataCreate(NULL, b, n);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}
static void section_random(void) {
    uint8_t buf[32];
    memset(buf, 0, sizeof buf);
    int st = (int)SecRandomCopyBytes(kSecRandomDefault, 16, buf);
    int nonzero = 0;
    for (int i = 0; i < 16; i++) if (buf[i]) nonzero = 1;
    printf("random.ok=%d nonzero=%d\n", st, nonzero);
    printf("random.zero=%d\n", (int)SecRandomCopyBytes(kSecRandomDefault, 0, buf));
    printf("random.zero.nullptr=%d\n", (int)SecRandomCopyBytes(kSecRandomDefault, 0, NULL));
    printf("random.nullbytes=%d\n", (int)SecRandomCopyBytes(kSecRandomDefault, 8, NULL));
    printf("random.nullref=%d\n", (int)SecRandomCopyBytes(NULL, 8, buf));
    printf("random.badref=%d\n", (int)SecRandomCopyBytes((SecRandomRef)(void *)0xdead, 8, buf));
}
static void section_cert(void) {
    SecCertificateRef leaf = cert_from(b16cert_leaf, b16cert_leaf_len);
    printf("cert.leaf=%d\n", leaf != NULL);
    if (!leaf) return;
    CFStringRef cn = NULL;
    int st = (int)SecCertificateCopyCommonName(leaf, &cn);
    printf("cert.cn.st=%d cn=%s\n", st, S(cn));
    if (cn) CFRelease(cn);
    CFStringRef cn2 = (CFStringRef)(void *)0x1;
    st = (int)SecCertificateCopyCommonName(NULL, &cn2);
    printf("cert.cn.nullcert=%d cnnonnull=%d\n", st, cn2 != NULL);
    printf("cert.cn.nullnull=%d\n", (int)SecCertificateCopyCommonName(NULL, NULL));
    printf("cert.cn.valid.nullout=%d\n", (int)SecCertificateCopyCommonName(leaf, NULL));
    printf("cert.create.nulldata=%d\n", SecCertificateCreateWithData(NULL, NULL) != NULL);
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"junkjunk", 8);
    SecCertificateRef bad = SecCertificateCreateWithData(NULL, junk);
    printf("cert.create.junk=%d\n", bad != NULL);
    if (bad) CFRelease(bad);
    CFRelease(junk);
    CFDataRef empty = CFDataCreate(NULL, (const UInt8 *)"", 0);
    SecCertificateRef ec = SecCertificateCreateWithData(NULL, empty);
    printf("cert.create.empty=%d\n", ec != NULL);
    if (ec) CFRelease(ec);
    CFRelease(empty);
    printf("cert.copydata.null=%d\n", SecCertificateCopyData(NULL) != NULL);
    printf("cert.summary.null=%d\n", SecCertificateCopySubjectSummary(NULL) != NULL);
    CFStringRef sum = SecCertificateCopySubjectSummary(leaf);
    printf("cert.summary=%s\n", S(sum));
    if (sum) CFRelease(sum);
    CFDataRef ser = SecCertificateCopySerialNumberData(leaf, NULL);
    printf("cert.serial.len=%ld\n", ser ? (long)CFDataGetLength(ser) : -1L);
    if (ser) CFRelease(ser);
    printf("cert.emails.nullout=%d\n", (int)SecCertificateCopyEmailAddresses(leaf, NULL));
    CFArrayRef emails = NULL;
    printf("cert.emails.nullcert=%d\n", (int)SecCertificateCopyEmailAddresses(NULL, &emails));
    CFRelease(leaf);
}
static void section_policy(void) {
    SecPolicyRef ssl = SecPolicyCreateSSL(true, CFSTR("example.com"));
    printf("policy.ssl.host.nonnull=%d typeid=%d\n", ssl != NULL, ssl ? CFGetTypeID(ssl) == SecPolicyGetTypeID() : 0);
    if (ssl) {
        CFDictionaryRef d = SecPolicyCopyProperties(ssl);
        CFStringRef oid = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyOid) : NULL;
        CFStringRef nm = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyName) : NULL;
        printf("policy.ssl.props.count=%ld oid=%s name=%s\n", d ? (long)CFDictionaryGetCount(d) : -1L, S(oid), S(nm));
        if (d) CFRelease(d);
        CFRelease(ssl);
    }
    SecPolicyRef ssln = SecPolicyCreateSSL(true, NULL);
    printf("policy.ssl.nullhost.nonnull=%d\n", ssln != NULL);
    if (ssln) {
        CFDictionaryRef d = SecPolicyCopyProperties(ssln);
        printf("policy.sslnull.props.count=%ld\n", d ? (long)CFDictionaryGetCount(d) : -1L);
        if (d) CFRelease(d);
        CFRelease(ssln);
    }
    SecPolicyRef sslf = SecPolicyCreateSSL(false, NULL);
    printf("policy.ssl.false.nonnull=%d\n", sslf != NULL);
    if (sslf) CFRelease(sslf);
    SecPolicyRef ssle = SecPolicyCreateSSL(true, CFSTR(""));
    printf("policy.ssl.empty.nonnull=%d\n", ssle != NULL);
    if (ssle) CFRelease(ssle);
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    printf("policy.basic.nonnull=%d\n", basic != NULL);
    if (basic) {
        CFDictionaryRef d = SecPolicyCopyProperties(basic);
        CFStringRef oid = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyOid) : NULL;
        CFStringRef nm = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyName) : NULL;
        printf("policy.basic.props.count=%ld oid=%s namenonnull=%d\n", d ? (long)CFDictionaryGetCount(d) : -1L, S(oid), nm != NULL);
        if (d) CFRelease(d);
        CFRelease(basic);
    }
}
static void trust_eval_lines(const char *label, SecTrustRef t, int with_create_status, int create_st, int anchors_st, int only_st) {
    printf("%s.create=%d\n", label, create_st);
    if (!t) return;
    printf("%s.setanchors=%d\n", label, anchors_st);
    printf("%s.only=%d\n", label, only_st);
    (void)with_create_status;
    printf("%s.count=%ld\n", label, (long)SecTrustGetCertificateCount(t));
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(t, &err);
    printf("%s.ok=%d\n", label, ok ? 1 : 0);
    SecTrustResultType res = 99;
    SecTrustGetTrustResult(t, &res);
    printf("%s.result=%d\n", label, (int)res);
    printf("%s.errcode=%ld\n", label, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
}
static void section_trust_edges(SecCertificateRef leaf) {
    SecTrustResultType res = 99;
    printf("trust.eval.null=%d res=%d\n", (int)SecTrustEvaluate(NULL, &res), (int)res);
    CFErrorRef err = (CFErrorRef)(void *)0x1;
    Boolean ok = SecTrustEvaluateWithError(NULL, &err);
    printf("trust.evalwitherr.null.ok=%d errnonnull=%d\n", ok ? 1 : 0, err != NULL);
    printf("trust.count.null=%ld\n", (long)SecTrustGetCertificateCount(NULL));
    printf("trust.atindex.null=%d\n", SecTrustGetCertificateAtIndex(NULL, 0) != NULL);
    SecTrustRef t = NULL;
    int st = (int)SecTrustCreateWithCertificates(leaf, NULL, &t);
    printf("trust.create.valid=%d tnonnull=%d\n", st, t != NULL);
    printf("trust.create.valid.nullout=%d\n", (int)SecTrustCreateWithCertificates(leaf, NULL, NULL));
    CFArrayRef empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    SecTrustRef t2 = NULL;
    printf("trust.create.emptyarray=%d tnonnull=%d\n", (int)SecTrustCreateWithCertificates(empty, NULL, &t2), t2 != NULL);
    CFRelease(empty);
    printf("trust.create.string.nullout=%d\n", (int)SecTrustCreateWithCertificates(CFSTR("x"), NULL, NULL));
    if (t) {
        printf("trust.getresult.nullres=%d\n", (int)SecTrustGetTrustResult(t, NULL));
        printf("trust.eval.nullresult.status=%d\n", (int)SecTrustEvaluate(t, NULL));
        CFRelease(t);
    }
}
static void trust_case(const char *label, SecCertificateRef leaf, SecCertificateRef anchor) {
    SecTrustRef t = NULL;
    int st = (int)SecTrustCreateWithCertificates(leaf, NULL, &t);
    int ast = 0, ost = 0;
    if (t && anchor) {
        CFArrayRef aa = CFArrayCreate(NULL, (const void **)&anchor, 1, &kCFTypeArrayCallBacks);
        ast = (int)SecTrustSetAnchorCertificates(t, aa);
        ost = (int)SecTrustSetAnchorCertificatesOnly(t, true);
        CFRelease(aa);
    }
    trust_eval_lines(label, t, 1, st, ast, ost);
    if (t) {
        SecTrustResultType res = 99;
        int lst = (int)SecTrustEvaluate(t, &res);
        if (strcmp(label, "trust.good") == 0) printf("%s.legacy.status=%d result=%d\n", label, lst, (int)res);
        CFRelease(t);
    }
}
static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static SecCertificateRef *pem_load(const char *path, long *blocks_out, long *count_out) {
    *blocks_out = 0;
    *count_out = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    char *pem = malloc(sz + 1);
    if (!pem || fread(pem, 1, sz, f) != (size_t)sz) { fclose(f); free(pem); return NULL; }
    pem[sz] = 0;
    fclose(f);
    SecCertificateRef *certs = NULL;
    long cap = 0;
    const char *p = pem;
    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----")) != NULL) {
        (*blocks_out)++;
        p += 27;
        const char *e = strstr(p, "-----END CERTIFICATE-----");
        if (!e) break;
        size_t dcap = 8192, n = 0;
        uint8_t *der = malloc(dcap);
        int acc = 0, nacc = 0;
        for (const char *q = p; q < e && der; q++) {
            int v = b64val((unsigned char)*q);
            if (v < 0) continue;
            acc = (acc << 6) | v;
            nacc += 6;
            if (nacc >= 8) {
                nacc -= 8;
                if (n >= dcap) { dcap *= 2; der = realloc(der, dcap); if (!der) break; }
                der[n++] = (uint8_t)(acc >> nacc);
            }
        }
        if (der && n > 0) {
            SecCertificateRef c = cert_from(der, (unsigned int)n);
            if (c) {
                if (*count_out >= cap) {
                    cap = cap ? cap * 2 : 64;
                    certs = realloc(certs, sizeof(SecCertificateRef) * cap);
                }
                certs[(*count_out)++] = c;
            }
        }
        free(der);
        p = e + 25;
    }
    free(pem);
    return certs;
}
static void section_pem(SecCertificateRef leaf) {
    long blocks = 0, count = 0;
    SecCertificateRef *certs = pem_load("/etc/ssl/cert.pem", &blocks, &count);
    printf("pem.blocks=%ld parsedgt0=%d\n", blocks, count > 0);
    printf("pem.first.nonnull=%d\n", count > 0);
    if (count > 0) {
        CFStringRef cn = NULL;
        int st = (int)SecCertificateCopyCommonName(certs[0], &cn);
        printf("pem.first.cn.st=%d cn=%s\n", st, S(cn));
        if (cn) CFRelease(cn);
        CFDataRef ser = SecCertificateCopySerialNumberData(certs[0], NULL);
        printf("pem.first.serial.len=%ld\n", ser ? (long)CFDataGetLength(ser) : -1L);
        if (ser) CFRelease(ser);
        SecPolicyRef basic = SecPolicyCreateBasicX509();
        SecTrustRef t = NULL;
        int cst = (int)SecTrustCreateWithCertificates(certs[0], basic, &t);
        trust_eval_lines("pemtrust", t, 1, cst, 0, 0);
        if (t) CFRelease(t);
        if (basic) CFRelease(basic);
        SecTrustRef t2 = NULL;
        int cst2 = (int)SecTrustCreateWithCertificates(leaf, NULL, &t2);
        int ast = 0, ost = 0;
        if (t2) {
            CFArrayRef aa = CFArrayCreate(NULL, (const void **)certs, count, &kCFTypeArrayCallBacks);
            ast = (int)SecTrustSetAnchorCertificates(t2, aa);
            ost = (int)SecTrustSetAnchorCertificatesOnly(t2, true);
            CFRelease(aa);
        }
        trust_eval_lines("pemanchor", t2, 1, cst2, ast, ost);
        if (t2) CFRelease(t2);
    }
    for (long i = 0; i < count; i++) CFRelease(certs[i]);
    free(certs);
}
static void section_items(void) {
    CFStringRef svc = CFSTR("B24-secprobe-svc");
    CFStringRef acct = CFSTR("B24-secprobe-acct");
    CFDataRef d1 = CFDataCreate(NULL, (const UInt8 *)"secret1", 7);
    CFDataRef d2 = CFDataCreate(NULL, (const UInt8 *)"secret2", 7);
    char kcpath[512]; SecKeychainRef kc = NULL;
    sec_test_create_temp_keychain(kcpath, sizeof kcpath, "B24", "b24test", &kc);
    CFArrayRef ksl = sec_test_make_search_list(kc);
    CFMutableDictionaryRef base = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(base, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(base, kSecAttrService, svc);
    CFDictionarySetValue(base, kSecAttrAccount, acct);
    if (ksl) CFDictionarySetValue(base, kSecMatchSearchList, ksl);
    SecItemDelete(base);
    CFMutableDictionaryRef add = CFDictionaryCreateMutableCopy(NULL, 0, base);
    CFDictionaryRemoveValue(add, kSecMatchSearchList);
    if (kc) CFDictionarySetValue(add, kSecUseKeychain, kc);
    CFDictionarySetValue(add, kSecValueData, d1);
    printf("item.add=%d\n", (int)SecItemAdd(add, NULL));
    CFMutableDictionaryRef qd = CFDictionaryCreateMutableCopy(NULL, 0, base);
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    CFTypeRef out = NULL;
    int st = (int)SecItemCopyMatching(qd, &out);
    const char *txt = "(none)";
    if (out && CFGetTypeID(out) == CFDataGetTypeID()) {
        CFStringRef s = CFStringCreateWithBytes(NULL, CFDataGetBytePtr((CFDataRef)out), CFDataGetLength((CFDataRef)out), kCFStringEncodingUTF8, false);
        txt = S(s);
        if (s) CFRelease(s);
    }
    printf("item.copy=%d data=%s\n", st, txt);
    if (out) { CFRelease(out); out = NULL; }
    printf("item.dup=%d\n", (int)SecItemAdd(add, NULL));
    const void *ukeys[1] = { kSecValueData };
    const void *uvals[1] = { d2 };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, ukeys, uvals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("item.update=%d\n", (int)SecItemUpdate(base, attrs));
    st = (int)SecItemCopyMatching(qd, &out);
    txt = "(none)";
    if (out && CFGetTypeID(out) == CFDataGetTypeID()) {
        CFStringRef s = CFStringCreateWithBytes(NULL, CFDataGetBytePtr((CFDataRef)out), CFDataGetLength((CFDataRef)out), kCFStringEncodingUTF8, false);
        txt = S(s);
        if (s) CFRelease(s);
    }
    printf("item.copy2=%d data=%s\n", st, txt);
    if (out) { CFRelease(out); out = NULL; }
    printf("item.delete=%d\n", (int)SecItemDelete(base));
    printf("item.delete2=%d\n", (int)SecItemDelete(base));
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.deleted=%d out=%d\n", st, out != NULL);
    if (out) CFRelease(out);
    CFTypeRef dummy = NULL;
    printf("item.nullcopy=%d\n", (int)SecItemCopyMatching(NULL, &dummy));
    printf("item.nulladd=%d\n", (int)SecItemAdd(NULL, NULL));
    printf("item.nulldelete=%d\n", (int)SecItemDelete(NULL));
    printf("item.nullupdate=%d\n", (int)SecItemUpdate(NULL, NULL));
    CFDictionaryRef empty = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    dummy = NULL;
    printf("item.empty.copy=%d out=%d\n", (int)SecItemCopyMatching(empty, &dummy), dummy != NULL);
    printf("item.empty.delete=%d\n", (int)SecItemDelete(empty));
    CFRelease(empty);
    CFRelease(attrs); CFRelease(add); CFRelease(qd); CFRelease(base);
    CFRelease(d1); CFRelease(d2);
}
static const char *selfPath(void) {
    static char path[4096];
    uint32_t sz = sizeof path;
    if (_NSGetExecutablePath(path, &sz) != 0) return NULL;
    return path;
}
static void section_code(void) {
    printf("code.typeids=%d%d%d\n", SecCodeGetTypeID() != 0, SecStaticCodeGetTypeID() != 0, SecRequirementGetTypeID() != 0);
    SecCodeRef self = NULL;
    printf("code.self=%d\n", (int)SecCodeCopySelf(0, &self));
    printf("code.self.nullout=%d\n", (int)SecCodeCopySelf(0, NULL));
    SecStaticCodeRef nullstatic = NULL;
    printf("code.null.copyStatic=%d\n", (int)SecCodeCopyStaticCode(NULL, 0, &nullstatic));
    printf("code.null.check=%d\n", (int)SecCodeCheckValidity(NULL, 0, NULL));
    printf("static.null.check=%d\n", (int)SecStaticCodeCheckValidity(NULL, 0, NULL));
    CFURLRef pout = NULL;
    printf("code.null.copyPath=%d\n", (int)SecCodeCopyPath(NULL, 0, &pout));
    SecStaticCodeRef sc = NULL;
    printf("static.nullpath=%d\n", (int)SecStaticCodeCreateWithPath(NULL, 0, &sc));
    const char *sp = selfPath();
    CFURLRef surl = sp ? CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)sp, (CFIndex)strlen(sp), false) : NULL;
    printf("static.self.nullout=%d\n", surl ? (int)SecStaticCodeCreateWithPath(surl, 0, NULL) : -9999);
    CFURLRef missurl = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/nonexistent/B24", 17, false);
    printf("static.missing=%d\n", (int)SecStaticCodeCreateWithPath(missurl, 0, &sc));
    if (missurl) CFRelease(missurl);
    if (!self) { if (surl) CFRelease(surl); return; }
    printf("code.self.valid=%d\n", (int)SecCodeCheckValidity(self, 0, NULL));
    printf("code.static=%d\n", (int)SecCodeCopyStaticCode(self, 0, &sc));
    if (sc) {
        printf("code.path.nullout=%d\n", (int)SecCodeCopyPath(sc, 0, NULL));
        printf("code.static.valid=%d\n", (int)SecStaticCodeCheckValidity(sc, 0, NULL));
        SecRequirementRef req = NULL;
        int rst = (int)SecRequirementCreateWithString(CFSTR("identifier \"B24-probe\""), 0, &req);
        printf("code.req.self.create=%d match=%d\n", rst, (!rst && req) ? (int)SecStaticCodeCheckValidity(sc, 0, req) : -1);
        if (req) CFRelease(req);
        CFRelease(sc);
    }
    CFRelease(self);
    if (surl) CFRelease(surl);
}
static void section_errmsg(void) {
    const int codes[4] = { 0, -50, -25300, -999999 };
    for (int i = 0; i < 4; i++) {
        CFStringRef s = SecCopyErrorMessageString(codes[i], NULL);
        printf("errmsg.%d=%s\n", codes[i], S(s));
        if (s) CFRelease(s);
    }
}
int main(void) { sec_test_disable_ui();
    printf("B24-probe start\n");
    section_random();
    section_cert();
    section_policy();
    SecCertificateRef leaf = cert_from(b16cert_leaf, b16cert_leaf_len);
    SecCertificateRef anchor = cert_from(b16cert_anchor, b16cert_anchor_len);
    SecCertificateRef anchor2 = cert_from(b16cert_anchor2, b16cert_anchor2_len);
    section_trust_edges(leaf);
    section_pem(leaf);
    trust_case("trust.good", leaf, anchor);
    trust_case("trust.wrong", leaf, anchor2);
    if (anchor) CFRelease(anchor);
    if (anchor2) CFRelease(anchor2);
    if (leaf) CFRelease(leaf);
    section_items();
    section_code();
    section_errmsg();
    printf("B24-probe done\n");
    return 0;
}
