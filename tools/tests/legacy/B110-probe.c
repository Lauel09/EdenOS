// SPDX-License-Identifier: MPL-2.0
/* B110 probe: Security breadth 47, corners beyond B92-B108.
 * Groups: access/ACL list contents and getters plus owner copy, legacy
 * certificate getters and export formats, transform external-representation
 * count and direct execute, ASN.1 alloc/copy/decode/OID compare, policy
 * value and trust OCSP-response setters, CMS encoder/decoder edges. One
 * forked child per case; only coarse CF kinds, lengths, counts, hex and
 * equality booleans are printed.
 * Host golden: tools/tests/B110-probe.host.txt (two identical runs). */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if !defined(EDEN_SECURITY_H)
#include <Security/SecAccess.h>
#include <Security/SecACL.h>
#include <Security/SecCertificate.h>
#include <Security/SecImportExport.h>
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#include <Security/SecAsn1Types.h>
#include <Security/SecPolicy.h>
#include <Security/SecTrust.h>
#include <Security/CMSEncoder.h>
#include <Security/CMSDecoder.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include "B84-certs.h"

static SecCertificateRef certs[8];

static SecCertificateRef make(const uint8_t *der, size_t len) { CFDataRef d = CFDataCreate(NULL, der, len); SecCertificateRef c = SecCertificateCreateWithData(NULL, d); CFRelease(d); return c; }
static long errc(CFErrorRef e) { return e ? (long)CFErrorGetCode(e) : 0L; }
static const char *kind(CFTypeRef v) {
    if (!v) return "null";
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) return "str";
    if (t == CFDataGetTypeID()) return "data";
    if (t == CFArrayGetTypeID()) return "arr";
    if (t == CFDictionaryGetTypeID()) return "dict";
    if (t == CFNumberGetTypeID()) return "num";
    if (t == CFBooleanGetTypeID()) return "bool";
    if (t == CFDateGetTypeID()) return "date";
    return "other";
}
static void run(const char *n, void (*fn)(void)) {
    fflush(stdout); pid_t p = fork();
    if (p == 0) { sec_test_disable_ui(); int dn = open("/dev/null", 1); if (dn >= 0) dup2(dn, 2); fn(); fflush(stdout); _exit(0); }
    int st = 0, t = 0; pid_t w;
    while ((w = waitpid(p, &st, WNOHANG)) == 0 && t < 120) { usleep(100000); t++; }
    if (w == 0) { kill(p, SIGKILL); waitpid(p, &st, 0); printf("%s: child timeout\n", n); return; }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
        printf("%s: child %s %d\n", n, WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
}
static void hexout(const char *tag, const void *p, size_t n, size_t max) {
    printf("%s len=%zu hex=", tag, n);
    const uint8_t *b = p;
    for (size_t i = 0; i < n && i < max; i++) printf("%02x", b[i]);
    putchar('\n');
}
static void strout(const char *tag, CFStringRef s) {
    printf("%s nn=%d", tag, s ? 1 : 0);
    if (s) { char b[200]; b[0] = 0; CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); printf("(%s)", b); }
    putchar('\n');
}

/* ---- access and ACL contents, getters, owner copy ---- */
static void sort_strings(CFStringRef *v, CFIndex n) {
    for (CFIndex i = 1; i < n; i++) for (CFIndex j = i; j > 0; j--) {
        if (CFStringCompare(v[j - 1], v[j], 0) != kCFCompareGreaterThan) break;
        CFStringRef t = v[j]; v[j] = v[j - 1]; v[j - 1] = t;
    }
}
static int cmp_lines(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static void acl_dump(const char *pre, CFArrayRef acls) {
    printf("%s-list cnt=%ld\n", pre, acls ? (long)CFArrayGetCount(acls) : -1L);
    if (!acls) return;
    char *lines[16]; CFIndex nl = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(acls) && nl < 16; i++) {
        SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(acls, i);
        char line[512]; size_t off = 0;
        off += (size_t)snprintf(line + off, sizeof line - off, "tid=%d", acl && CFGetTypeID(acl) == SecACLGetTypeID() ? 1 : 0);
        if (!acl) { lines[nl++] = strdup(line); continue; }
        CFArrayRef apps = NULL; CFStringRef desc = NULL; SecKeychainPromptSelector ps = 0;
        OSStatus st = SecACLCopyContents(acl, &apps, &desc, &ps);
        char db[120] = {0};
        if (desc) CFStringGetCString(desc, db, sizeof db, kCFStringEncodingUTF8);
        off += (size_t)snprintf(line + off, sizeof line - off, " cont=%d apps=%ld ps=%u desc=%s", (int)st, apps ? (long)CFArrayGetCount(apps) : -1L, (unsigned)ps, db);
        if (desc) CFRelease(desc);
        if (apps) CFRelease(apps);
        CFArrayRef auth = SecACLCopyAuthorizations(acl);
        CFStringRef sv[64]; CFIndex svn = 0;
        for (CFIndex j = 0; auth && j < CFArrayGetCount(auth) && svn < 64; j++) {
            CFTypeRef v = CFArrayGetValueAtIndex(auth, j);
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) sv[svn++] = (CFStringRef)v;
        }
        sort_strings(sv, svn);
        off += (size_t)snprintf(line + off, sizeof line - off, " auth=%ld:", auth ? (long)CFArrayGetCount(auth) : -1L);
        for (CFIndex j = 0; j < svn; j++) { char b[80] = {0}; CFStringGetCString(sv[j], b, sizeof b, kCFStringEncodingUTF8); off += (size_t)snprintf(line + off, sizeof line - off, " %s", b); }
        if (auth) CFRelease(auth);
        uint32_t n = 0;
        st = SecACLGetAuthorizations(acl, NULL, &n);
        off += (size_t)snprintf(line + off, sizeof line - off, " ga-null=%d/%u", (int)st, (unsigned)n);
        if (n > 0 && n < 32) {
            CSSM_ACL_AUTHORIZATION_TAG tags[32];
            st = SecACLGetAuthorizations(acl, tags, &n);
            int min = -1;
            for (uint32_t j = 0; j < n; j++) if (min < 0 || (int)tags[j] < min) min = (int)tags[j];
            off += (size_t)snprintf(line + off, sizeof line - off, " ga=%d/%u/min=%d", (int)st, (unsigned)n, min);
        }
        lines[nl++] = strdup(line);
    }
    qsort(lines, (size_t)nl, sizeof lines[0], cmp_lines);
    for (CFIndex i = 0; i < nl; i++) { printf("%s-acl %s\n", pre, lines[i]); free(lines[i]); }
}
static void acl_more(void) {
    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(CFSTR("B110acc"), NULL, &acc);
    printf("ac-create st=%d nn=%d\n", (int)st, acc ? 1 : 0);
    if (!acc) return;
    printf("ac-tid %d\n", CFGetTypeID(acc) == SecAccessGetTypeID() ? 1 : 0);
    CFArrayRef acls = NULL;
    st = SecAccessCopyACLList(acc, &acls);
    printf("ac-copy st=%d\n", (int)st);
    acl_dump("ac", acls);
    uid_t u = 111; gid_t g = 222; SecAccessOwnerType ot = 9; CFArrayRef ol = NULL;
    st = SecAccessCopyOwnerAndACL(acc, &u, &g, &ot, &ol);
    printf("ac-owner st=%d u-same=%d g-same=%d ot-same=%d cnt=%ld\n", (int)st, u == 111 ? 1 : 0, g == 222 ? 1 : 0, (int)ot == 9 ? 1 : 0, ol ? (long)CFArrayGetCount(ol) : -1L);
    if (ol) {
        CFStringRef sv[64]; CFIndex svn = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(ol) && svn < 64; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex(ol, i);
            printf("ac-owner-el%ld str=%d\n", (long)i, e && CFGetTypeID(e) == CFStringGetTypeID() ? 1 : 0);
            if (e && CFGetTypeID(e) == CFStringGetTypeID()) sv[svn++] = (CFStringRef)e;
        }
        sort_strings(sv, svn);
        for (CFIndex i = 0; i < svn; i++) strout("ac-owner-s", sv[i]);
        CFRelease(ol);
    }
    CFArrayRef m = SecAccessCopyMatchingACLList(acc, kSecACLAuthorizationDecrypt);
    printf("ac-match-decrypt cnt=%ld\n", m ? (long)CFArrayGetCount(m) : -1L);
    if (m) CFRelease(m);
    m = SecAccessCopyMatchingACLList(acc, kSecACLAuthorizationAny);
    printf("ac-match-any cnt=%ld\n", m ? (long)CFArrayGetCount(m) : -1L);
    if (m) CFRelease(m);
    CFArrayRef sel = NULL;
    st = SecAccessCopySelectedACLList(acc, 24, &sel);
    printf("ac-selected24 st=%d cnt=%ld\n", (int)st, sel ? (long)CFArrayGetCount(sel) : -1L);
    if (sel) CFRelease(sel);
    if (acls && CFArrayGetCount(acls)) {
        SecACLRef a0 = (SecACLRef)CFArrayGetValueAtIndex(acls, 0);
        st = SecACLRemove(a0);
        printf("ac-remove0 st=%d\n", (int)st);
        CFArrayRef after = NULL;
        st = SecAccessCopyACLList(acc, &after);
        printf("ac-after-remove st=%d cnt=%ld\n", (int)st, after ? (long)CFArrayGetCount(after) : -1L);
        if (after) CFRelease(after);
    }
    if (acls) CFRelease(acls);
    CFRelease(acc);
    CFStringRef two[2] = { kSecACLAuthorizationDecrypt, kSecACLAuthorizationEncrypt };
    CFArrayRef al = CFArrayCreate(NULL, (const void **)two, 2, &kCFTypeArrayCallBacks);
    CFErrorRef e = NULL;
    SecAccessRef oacc = SecAccessCreateWithOwnerAndACL(501, 20, 1, al, &e);
    printf("ac-owner2-create nn=%d err=%ld\n", oacc ? 1 : 0, errc(e));
    if (e) CFRelease(e);
    if (oacc) {
        u = 111; g = 222; ot = 9; ol = NULL;
        st = SecAccessCopyOwnerAndACL(oacc, &u, &g, &ot, &ol);
        printf("ac-owner2 st=%d u=%d g=%d ot=%d cnt=%ld\n", (int)st, (int)u, (int)g, (int)ot, ol ? (long)CFArrayGetCount(ol) : -1L);
        for (CFIndex i = 0; ol && i < CFArrayGetCount(ol); i++) {
            CFTypeRef el = CFArrayGetValueAtIndex(ol, i);
            if (el && CFGetTypeID(el) == CFStringGetTypeID()) strout("ac-owner2-s", (CFStringRef)el);
        }
        if (ol) CFRelease(ol);
        CFArrayRef oacls = NULL;
        SecAccessCopyACLList(oacc, &oacls);
        acl_dump("ac-owner2", oacls);
        if (oacls) CFRelease(oacls);
        CFRelease(oacc);
    }
    CFRelease(al);
}

/* ---- legacy certificate getters and export formats ---- */
static void cert_legacy(void) {
    SecCertificateRef c = certs[0];
    CSSM_DATA d = { 0, NULL };
    OSStatus st = SecCertificateGetData(c, &d);
    printf("ce-getdata st=%d len=%lu\n", (int)st, (unsigned long)d.Length);
    CFErrorRef e = NULL;
#if defined(EDEN_SECURITY_H)
    extern CFDataRef SecCertificateCopySerialNumberLegacy(SecCertificateRef, CFErrorRef *) __asm("_SecCertificateCopySerialNumber$LEGACYMAC");
    CFDataRef ser = SecCertificateCopySerialNumberLegacy(c, &e);
#else
    CFDataRef ser = SecCertificateCopySerialNumber(c, &e);
#endif
    printf("ce-serial nn=%d err=%ld len=%ld\n", ser ? 1 : 0, errc(e), ser ? (long)CFDataGetLength(ser) : -1L);
    if (e) CFRelease(e);
    if (ser) CFRelease(ser);
    CSSM_DATA in = { (uint32_t)cert_leaf_rsa_len, (uint8_t *)cert_leaf_rsa };
    SecCertificateRef c2 = NULL;
    st = SecCertificateCreateFromData(&in, CSSM_CERT_X_509v3, CSSM_CERT_ENCODING_DER, &c2);
    printf("ce-fromdata st=%d nn=%d eq=%d\n", (int)st, c2 ? 1 : 0, c2 && CFEqual(c2, c) ? 1 : 0);
    if (c2) CFRelease(c2);
    CFDataRef out = NULL;
    st = SecItemExport(c, kSecFormatX509Cert, 0, NULL, &out);
    printf("ce-exp-der st=%d nn=%d len=%ld\n", (int)st, out ? 1 : 0, out ? (long)CFDataGetLength(out) : -1L);
    if (out) CFRelease(out);
    out = NULL;
    st = SecItemExport(c, kSecFormatPEMSequence, kSecItemPemArmour, NULL, &out);
    printf("ce-exp-pem st=%d nn=%d len=%ld\n", (int)st, out ? 1 : 0, out ? (long)CFDataGetLength(out) : -1L);
    if (out) { hexout("ce-exp-pem-head", CFDataGetBytePtr(out), 16, 16); CFRelease(out); }
    out = NULL;
    st = SecItemExport(c, kSecFormatOpenSSL, 0, NULL, &out);
    printf("ce-exp-ossl st=%d nn=%d len=%ld\n", (int)st, out ? 1 : 0, out ? (long)CFDataGetLength(out) : -1L);
    if (out) CFRelease(out);
}

/* ---- transform external representation roundtrip ---- */
static void tr_extra(void) {
    SecTransformRef d = SecDigestTransformCreate(kSecDigestSHA2, 256, NULL);
    printf("tr-digest nn=%d\n", d ? 1 : 0);
    if (!d) return;
    CFDictionaryRef rep = SecTransformCopyExternalRepresentation(d);
    printf("tr-rep nn=%d kind=%s cnt=%ld\n", rep ? 1 : 0, kind(rep), rep ? (long)CFDictionaryGetCount(rep) : -1L);
    CFDataRef in = CFDataCreate(NULL, (const uint8_t *)"abc", 3);
    SecTransformSetAttribute(d, kSecTransformInputAttributeName, in, NULL);
    /* SecTransformCreateFromExternalRepresentation SIGSEGVs on the host for
     * this representation, so no golden exists; the roundtrip is dropped. */
    if (rep) CFRelease(rep);
    CFErrorRef e = NULL;
    CFTypeRef r = SecTransformExecute(d, &e);
    printf("tr-direct-exec nn=%d err=%ld kind=%s", r ? 1 : 0, errc(e), kind(r));
    if (r && CFGetTypeID(r) == CFDataGetTypeID()) {
        const uint8_t *p = CFDataGetBytePtr((CFDataRef)r);
        printf(" hex=");
        for (CFIndex i = 0; i < CFDataGetLength((CFDataRef)r); i++) printf("%02x", p[i]);
    }
    putchar('\n');
    if (e) CFRelease(e);
    if (r) CFRelease(r);
    CFRelease(in);
    CFRelease(d);
}

/* ---- ASN.1 alloc, copy, decode, OID compare ---- */
static void asn1_more(void) {
    SecAsn1CoderRef c = NULL;
    OSStatus st = SecAsn1CoderCreate(&c);
    printf("as-create st=%d nn=%d\n", (int)st, c ? 1 : 0);
    if (!c) return;
    uint8_t oid_a[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d };
    uint8_t oid_pre[] = { 0x2a, 0x86, 0x48 };
    uint8_t oid_b[] = { 0x2b, 0x06, 0x01, 0x05, 0x05 };
    SecAsn1Oid a = { sizeof oid_a, oid_a }, a2 = { sizeof oid_a, oid_a };
    SecAsn1Oid pre = { sizeof oid_pre, oid_pre }, b = { sizeof oid_b, oid_b };
    printf("as-oid eq=%d prefix=%d diff=%d\n", SecAsn1OidCompare(&a, &a2) ? 1 : 0, SecAsn1OidCompare(&a, &pre) ? 1 : 0, SecAsn1OidCompare(&a, &b) ? 1 : 0);
    void *m = SecAsn1Malloc(c, 16);
    printf("as-malloc nn=%d\n", m ? 1 : 0);
    uint8_t srcbuf[] = "abcd";
    SecAsn1Item src = { 4, srcbuf }, dst = { 0, NULL };
    st = SecAsn1AllocCopyItem(c, &src, &dst);
    printf("as-copy st=%d len=%zu eq=%d\n", (int)st, (size_t)dst.Length, dst.Length == 4 && dst.Data && memcmp(dst.Data, srcbuf, 4) == 0 ? 1 : 0);
    uint8_t int_der[] = { 0x02, 0x01, 0x2a };
    SecAsn1Item in = { sizeof int_der, int_der }, out = { 0, NULL };
    st = SecAsn1DecodeData(c, &in, kSecAsn1IntegerTemplate, &out);
    printf("as-dec st=%d len=%zu\n", (int)st, (size_t)out.Length);
    if (out.Data && out.Length) hexout("as-dec-data", out.Data, out.Length, 8);
    uint8_t bad_der[] = { 0x02, 0x05, 0x2a };
    SecAsn1Item bad = { sizeof bad_der, bad_der }, out2 = { 0, NULL };
    st = SecAsn1DecodeData(c, &bad, kSecAsn1IntegerTemplate, &out2);
    printf("as-dec-bad st=%d\n", (int)st);
    SecAsn1CoderRelease(c);
}

/* ---- policy value and trust OCSP-response setters ---- */
static void pol_trust(void) {
    SecPolicyRef p = SecPolicyCreateBasicX509();
    printf("pt-pol nn=%d\n", p ? 1 : 0);
    if (p) {
        CSSM_DATA v = { 0, NULL };
        OSStatus st = SecPolicyGetValue(p, &v);
        printf("pt-pol-get st=%d len=%lu\n", (int)st, (unsigned long)v.Length);
        uint8_t pv[] = "polval";
        CSSM_DATA sv = { 6, pv };
        st = SecPolicySetValue(p, &sv);
        printf("pt-pol-set st=%d\n", (int)st);
        v.Length = 0; v.Data = NULL;
        st = SecPolicyGetValue(p, &v);
        printf("pt-pol-get2 st=%d len=%lu\n", (int)st, (unsigned long)v.Length);
        CFRelease(p);
    }
    SecTrustRef t = NULL;
    CFArrayRef ca = CFArrayCreate(NULL, (const void **)&certs[0], 1, &kCFTypeArrayCallBacks);
    OSStatus st = SecTrustCreateWithCertificates(ca, NULL, &t);
    printf("pt-trust-create st=%d nn=%d\n", (int)st, t ? 1 : 0);
    if (t) {
        printf("pt-ocsp-null st=%d\n", (int)SecTrustSetOCSPResponse(t, NULL));
        CFDataRef empty = CFDataCreate(NULL, NULL, 0);
        printf("pt-ocsp-data st=%d\n", (int)SecTrustSetOCSPResponse(t, empty));
        CFRelease(empty);
        CFMutableDictionaryRef dd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        printf("pt-ocsp-dict st=%d\n", (int)SecTrustSetOCSPResponse(t, dd));
        CFRelease(dd);
        CFRelease(t);
    }
    CFRelease(ca);
}

/* ---- CMS encoder and decoder edges ---- */
static const uint8_t cms_data_blob[] = {
    0x30, 0x14, 0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x01,
    0xa0, 0x07, 0x04, 0x05, 'h', 'e', 'l', 'l', 'o'
};
static void cms_decode(void) {
    CMSDecoderRef dec = NULL;
    OSStatus st = CMSDecoderCreate(&dec);
    printf("cm-create st=%d nn=%d\n", (int)st, dec ? 1 : 0);
    if (dec) {
        st = CMSDecoderUpdateMessage(dec, cms_data_blob, sizeof cms_data_blob);
        printf("cm-update st=%d\n", (int)st);
        st = CMSDecoderFinalizeMessage(dec);
        printf("cm-final st=%d\n", (int)st);
        CFDataRef c = NULL;
        st = CMSDecoderCopyContent(dec, &c);
        printf("cm-content st=%d nn=%d len=%ld eq=%d\n", (int)st, c ? 1 : 0, c ? (long)CFDataGetLength(c) : -1L,
               c && CFDataGetLength(c) == 5 && memcmp(CFDataGetBytePtr(c), "hello", 5) == 0 ? 1 : 0);
        if (c) CFRelease(c);
        size_t n = 99;
        st = CMSDecoderGetNumSigners(dec, &n);
        printf("cm-signers st=%d n=%zu\n", (int)st, n);
        CFArrayRef cc = NULL;
        st = CMSDecoderCopyAllCerts(dec, &cc);
        printf("cm-certs st=%d cnt=%ld\n", (int)st, cc ? (long)CFArrayGetCount(cc) : -1L);
        if (cc) CFRelease(cc);
        CFRelease(dec);
    }
    CMSDecoderRef j = NULL;
    CMSDecoderCreate(&j);
    if (j) {
        st = CMSDecoderUpdateMessage(j, (const UInt8 *)"junk", 4);
        printf("cm-junk-update st=%d\n", (int)st);
        st = CMSDecoderFinalizeMessage(j);
        printf("cm-junk-final st=%d\n", (int)st);
        CFRelease(j);
    }
    CMSEncoderRef enc = NULL;
    st = CMSEncoderCreate(&enc);
    printf("cm-enc-create st=%d nn=%d\n", (int)st, enc ? 1 : 0);
    if (enc) {
        st = CMSEncoderUpdateContent(enc, (const UInt8 *)"hello", 5);
        printf("cm-enc-update st=%d\n", (int)st);
        CFDataRef out = NULL;
        st = CMSEncoderCopyEncodedContent(enc, &out);
        printf("cm-enc-copy st=%d nn=%d len=%ld\n", (int)st, out ? 1 : 0, out ? (long)CFDataGetLength(out) : -1L);
        if (out) CFRelease(out);
        CFRelease(enc);
    }
}

int main(void) { 
    setbuf(stdout, NULL);
    certs[0] = make(cert_leaf_rsa, cert_leaf_rsa_len);
    certs[1] = make(cert_ca_ec, cert_ca_ec_len);
    certs[2] = make(cert_san_only, cert_san_only_len);
    certs[3] = make(cert_email_order, cert_email_order_len);
    certs[4] = make(cert_expired_rsa, cert_expired_rsa_len);
    certs[5] = make(cert_future_rsa, cert_future_rsa_len);
    certs[6] = make(cert_multi_cn, cert_multi_cn_len);
    certs[7] = make(cert_desc_cn, cert_desc_cn_len);
    run("acl-more", acl_more);
    run("cert-legacy", cert_legacy);
    run("tr-extra", tr_extra);
    run("asn1-more", asn1_more);
    run("pol-trust", pol_trust);
    run("cms-decode", cms_decode);
    return 0;
}
