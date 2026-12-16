// SPDX-License-Identifier: MPL-2.0
// B55 Security breadth probe: SecCertificateCopyValues/LongDescription,
// SecIdentity matched/preference surfaces, SecTrustCopyResult semantics,
// SecKeychain item attribute round-trips, SecAccessControl constraints.
// One deterministic dump per check; no raw dates tied to wall clock.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include "B45-cert.h"
#include "B55-id.h"
#include "B55-ext.h"

#if !defined(EDEN_BUILD)
extern CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef, SecCertificateRef, CFErrorRef *);
extern CFDictionaryRef SecTrustCopyResult(SecTrustRef);
extern CFTypeRef SecAccessControlGetProtection(SecAccessControlRef);
extern CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef);
#endif

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static void dump(CFTypeRef v, int depth, const char *keyHint);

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
        printf("data:%ld/%08x", (long)CFDataGetLength((CFDataRef)v), fnv1a(CFDataGetBytePtr((CFDataRef)v), CFDataGetLength((CFDataRef)v)));
    } else if (t == CFDateGetTypeID()) {
        printf("date:%lld", (long long)llround(CFDateGetAbsoluteTime((CFDateRef)v)));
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
        CFIndex n = CFDictionaryGetCount(d);
        CFStringRef keys[64];
        if (n > 64) n = 64;
        CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
        for (CFIndex i = 0; i < n; i++) for (CFIndex j = i + 1; j < n; j++) {
            if (CFGetTypeID(keys[i]) != CFStringGetTypeID() || CFGetTypeID(keys[j]) != CFStringGetTypeID()) continue;
            if (CFStringCompare(keys[i], keys[j], 0) == kCFCompareGreaterThan) { CFStringRef tt = keys[i]; keys[i] = keys[j]; keys[j] = tt; }
        }
        printf("dict%ld{", (long)CFDictionaryGetCount(d));
        for (CFIndex i = 0; i < n; i++) {
            char kb[256] = {0};
            if (CFGetTypeID(keys[i]) == CFStringGetTypeID()) CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
            else snprintf(kb, sizeof kb, "t%lu", (unsigned long)CFGetTypeID(keys[i]));
            printf("\n%s  %s=", ind, kb);
            dump(CFDictionaryGetValue(d, keys[i]), depth + 1, kb);
        }
        printf("\n%s}", ind);
    } else {
        printf("type%lu", (unsigned long)t);
    }
}

static SecCertificateRef make_cert(const unsigned char *der, size_t len) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, len);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}

static void cert_checks(void) {
    SecCertificateRef c = make_cert(kB45CertDer, sizeof kB45CertDer);
    if (!c) { printf("cert.create=0\n"); return; }
    CFErrorRef err = NULL;
    CFStringRef ld = SecCertificateCopyLongDescription(kCFAllocatorDefault, c, &err);
    char lb[256] = "(null)";
    if (ld) CFStringGetCString(ld, lb, sizeof lb, kCFStringEncodingUTF8);
    printf("cert.longdesc=%s err=%ld\n", lb, err ? (long)CFErrorGetCode(err) : 0L);
    if (ld) CFRelease(ld);
    if (err) CFRelease(err);
    err = NULL;
    ld = SecCertificateCopyLongDescription(kCFAllocatorDefault, NULL, &err);
    printf("cert.longdesc.null=%d err=%ld\n", ld != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (ld) CFRelease(ld);
    if (err) CFRelease(err);
    err = NULL;
    CFDictionaryRef vals = SecCertificateCopyValues(c, NULL, &err);
    printf("cert.values err=%ld\n", err ? (long)CFErrorGetCode(err) : 0L);
    dump(vals, 0, NULL);
    printf("\n");
    if (vals) CFRelease(vals);
    if (err) CFRelease(err);
    const char *filters[3] = { "2.5.4.3", "9.9.9", "2.16.840.1.113741.2.1.1.1.2" };
    for (int i = 0; i < 3; i++) {
        CFStringRef fk = CFStringCreateWithCString(kCFAllocatorDefault, filters[i], kCFStringEncodingUTF8);
        const void *kk[1] = { fk };
        CFArrayRef ka = CFArrayCreate(kCFAllocatorDefault, kk, 1, &kCFTypeArrayCallBacks);
        CFRelease(fk);
        err = NULL;
        vals = SecCertificateCopyValues(c, ka, &err);
        printf("cert.values.filter.%d err=%ld n=%ld ", i, err ? (long)CFErrorGetCode(err) : 0L, vals ? (long)CFDictionaryGetCount(vals) : -1L);
        dump(vals, 0, NULL);
        printf("\n");
        if (vals) CFRelease(vals);
        if (err) CFRelease(err);
        CFRelease(ka);
    }
    err = NULL;
    vals = SecCertificateCopyValues(NULL, NULL, &err);
    printf("cert.values.nullcert err=%ld v=%d\n", err ? (long)CFErrorGetCode(err) : 0L, vals != NULL);
    if (vals) CFRelease(vals);
    if (err) CFRelease(err);
#ifdef EDEN_BUILD
    SecKeyRef pk = SecCertificateCopyPublicKey(c);
#else
    SecKeyRef pk = NULL;
    SecCertificateCopyPublicKey(c, &pk);
#endif
    printf("cert.pubkey pk=%d typeid_ok=%d\n", pk != NULL, pk ? (CFGetTypeID(pk) == SecKeyGetTypeID()) : -1);
    if (pk) {
        CFDictionaryRef at = SecKeyCopyAttributes(pk);
        printf("cert.pubkey.attrs ");
        dump(at, 0, NULL);
        printf("\n");
        if (at) CFRelease(at);
        CFRelease(pk);
    }
    CFRelease(c);
}

static void ext_checks(void) {
    SecCertificateRef c = make_cert(kB55ExtCertDer, sizeof kB55ExtCertDer);
    if (!c) { printf("ext.create=0\n"); return; }
    CFErrorRef err = NULL;
    CFDictionaryRef vals = SecCertificateCopyValues(c, NULL, &err);
    printf("ext.values err=%ld\n", err ? (long)CFErrorGetCode(err) : 0L);
    dump(vals, 0, NULL);
    printf("\n");
    if (vals) CFRelease(vals);
    if (err) CFRelease(err);
    CFRelease(c);
}

static uint32_t der_hash(SecCertificateRef c) {
    CFDataRef d = c ? SecCertificateCopyData(c) : NULL;
    uint32_t h = d ? fnv1a(CFDataGetBytePtr(d), CFDataGetLength(d)) : 0;
    if (d) CFRelease(d);
    return h;
}

static void identity_checks(void) {
    SecCertificateRef cert = make_cert(kB55IdCertDer, sizeof kB55IdCertDer);
    SecCertificateRef b45 = make_cert(kB45CertDer, sizeof kB45CertDer);
    if (!cert || !b45) { printf("id.fix=0\n"); return; }
    CFDataRef kd = CFDataCreate(kCFAllocatorDefault, kB55IdKeyDer, sizeof kB55IdKeyDer);
    CFMutableDictionaryRef kat = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(kat, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(kat, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFErrorRef err = NULL;
    SecKeyRef key = kd ? SecKeyCreateWithData(kd, kat, &err) : NULL;
    if (kd) CFRelease(kd);
    CFRelease(kat);
    printf("id.keyimport k=%d err=%ld\n", key != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    if (!key) { CFRelease(cert); CFRelease(b45); return; }
    SecIdentityRef mismatched = SecIdentityCreate(kCFAllocatorDefault, b45, key);
    printf("id.create.mismatched=%d\n", mismatched != NULL);
    if (mismatched) CFRelease(mismatched);
    SecIdentityRef id = SecIdentityCreate(kCFAllocatorDefault, cert, key);
    printf("id.create matched=%d typeok=%d\n", id != NULL, id ? (CFGetTypeID(id) == SecIdentityGetTypeID()) : -1);
    if (!id) { CFRelease(key); CFRelease(cert); CFRelease(b45); return; }
    SecCertificateRef ic = NULL;
    OSStatus st = SecIdentityCopyCertificate(id, &ic);
    printf("id.copycert st=%d hash=%08x\n", (int)st, der_hash(ic));
    if (ic) CFRelease(ic);
    SecKeyRef ik = NULL;
    st = SecIdentityCopyPrivateKey(id, &ik);
    printf("id.copypriv st=%d same=%d\n", (int)st, ik == key);
    if (ik) {
        CFDictionaryRef at = SecKeyCopyAttributes(ik);
        printf("id.privattrs ");
        dump(at, 0, NULL);
        printf("\n");
        if (at) CFRelease(at);
        CFRelease(ik);
    }
    st = SecIdentitySetPreferred(NULL, CFSTR("b55id"), NULL);
    printf("id.preferred.clear st=%d\n", (int)st);
    printf("id.preferred.never=%d\n", SecIdentityCopyPreferred(CFSTR("b55-never-set-xyz"), NULL, NULL) != NULL);
    SecIdentityRef unset = NULL;
    OSStatus lst = SecIdentityCopyPreference(CFSTR("b55-never-legacy-xyz"), 0, NULL, &unset);
    printf("id.legacy.unset st=%d idnull=%d\n", (int)lst, unset == NULL);
    printf("id.setpref.nullid=%d\n", (int)SecIdentitySetPreference(NULL, CFSTR("b55legacy"), 0));
    printf("id.setpreferred.nullid=%d\n", (int)SecIdentitySetPreferred(NULL, CFSTR("b55id"), NULL));
    SecIdentityRef wc = NULL;
    st = SecIdentityCreateWithCertificate(NULL, cert, &wc);
    printf("id.createwithcert st=%d id=%d\n", (int)st, wc != NULL);
    if (wc) CFRelease(wc);
    CFRelease(id);
    CFRelease(key);
    CFRelease(cert);
    CFRelease(b45);
}

static void trust_case(const char *tag, SecCertificateRef c, int mode) {
    const void *v[1] = { c };
    CFArrayRef certs = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    SecPolicyRef pol = SecPolicyCreateBasicX509();
    SecTrustRef tr = NULL;
    OSStatus st = SecTrustCreateWithCertificates(certs, pol, &tr);
    printf("%s create st=%d\n", tag, (int)st);
    if (!tr) { CFRelease(pol); CFRelease(certs); return; }
    if (mode == 1 || mode == 4) {
        CFArrayRef anchors = CFArrayCreate(kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
        OSStatus ast = SecTrustSetAnchorCertificates(tr, anchors);
        printf("%s setanchor st=%d\n", tag, (int)ast);
        CFRelease(anchors);
    }
    if (mode == 2 || mode == 5) SecTrustSetVerifyDate(tr, CFDateCreate(kCFAllocatorDefault, 0));
    if (mode == 3 || mode == 4) SecTrustSetVerifyDate(tr, CFDateCreate(kCFAllocatorDefault, 5049129600.0 - 978307200.0));
    CFDictionaryRef res = SecTrustCopyResult(tr);
    printf("%s result ", tag);
    dump(res, 0, NULL);
    printf("\n");
    if (res) CFRelease(res);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(tr, &err);
    printf("%s evalwitherr ok=%d err=%ld\n", tag, ok, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    CFRelease(tr);
    CFRelease(pol);
    CFRelease(certs);
}

static void trust_checks(void) {
    SecCertificateRef c = make_cert(kB45CertDer, sizeof kB45CertDer);
    if (!c) return;
    trust_case("trust.unanchored", c, 0);
    trust_case("trust.anchored", c, 1);
    trust_case("trust.unanchored.early", c, 2);
    trust_case("trust.anchored.late", c, 4);
    trust_case("trust.unanchored.late", c, 3);
    CFRelease(c);
}

static int cdat_ok(const void *data, uint32_t len) {
    if (!data || len != 16) return 0;
    const char *p = data;
    for (int i = 0; i < 14; i++) if (p[i] < '0' || p[i] > '9') return 0;
    return p[14] == 'Z' && p[15] == 0;
}

static void kitem_checks(void) {
    char path[512]; sec_test_temp_kc_path(path, sizeof path, "B55");
    char pwpath[300];
    snprintf(pwpath, sizeof pwpath, "%s.pw", path);
    unlink(path);
    unlink(pwpath);
    SecKeychainRef kc = NULL;
    OSStatus st = SecKeychainCreate(path, 0, NULL, false, NULL, &kc);
    printf("kc.create.nopw st=%d kc=%d\n", (int)st, kc != NULL);
    if (kc) { CFRelease(kc); kc = NULL; }
    st = SecKeychainCreate(path, 8, "password", false, NULL, &kc);
    printf("kc.create.pw st=%d kc=%d\n", (int)st, kc != NULL);
    if (!kc) return;
    SecKeychainAttribute attrs[2];
    attrs[0].tag = (uint32_t)'acct'; attrs[0].length = 5; attrs[0].data = (void *)"alice";
    attrs[1].tag = (uint32_t)'svce'; attrs[1].length = 6; attrs[1].data = (void *)"b55svc";
    SecKeychainAttributeList list;
    list.count = 2; list.attr = attrs;
    SecKeychainItemRef item = NULL;
    st = SecKeychainItemCreateFromContent((SecItemClass)'genp', &list, 7, (const void *)"secret1", kc, NULL, &item);
    printf("kcitem.create st=%d item=%d\n", (int)st, item != NULL);
    if (item) {
        SecKeychainAttribute ra[4];
        uint32_t tags[4] = { (uint32_t)'acct', (uint32_t)'svce', (uint32_t)'labl', (uint32_t)'cdat' };
        for (int i = 0; i < 4; i++) { ra[i].tag = tags[i]; ra[i].length = 999; ra[i].data = NULL; }
        SecKeychainAttributeList rl;
        rl.count = 4; rl.attr = ra;
        uint32_t iclass = 0, len = 999;
        void *data = NULL;
        st = SecKeychainItemCopyContent(item, &iclass, &rl, &len, &data);
        printf("kcitem.copy st=%d class=%08x len=%u data=%.*s acct=%.*s svce=%.*s labl=%.*s cdatlen=%u cdatok=%d\n",
               (int)st, iclass, len, data ? (int)len : 0, data ? (const char *)data : "(null)",
               ra[0].data ? (int)ra[0].length : 0, ra[0].data ? (const char *)ra[0].data : "(null)",
               ra[1].data ? (int)ra[1].length : 0, ra[1].data ? (const char *)ra[1].data : "(null)",
               ra[2].data ? (int)ra[2].length : 0, ra[2].data ? (const char *)ra[2].data : "(null)",
               ra[3].length, cdat_ok(ra[3].data, ra[3].length));
        SecKeychainItemFreeContent(&rl, data);
        SecKeychainAttribute ma[1];
        ma[0].tag = (uint32_t)'acct'; ma[0].length = 3; ma[0].data = (void *)"bob";
        SecKeychainAttributeList ml;
        ml.count = 1; ml.attr = ma;
        st = SecKeychainItemModifyContent(item, &ml, 7, (const void *)"secret2");
        printf("kcitem.modify st=%d\n", (int)st);
        for (int i = 0; i < 4; i++) { ra[i].length = 999; ra[i].data = NULL; }
        len = 999; data = NULL;
        st = SecKeychainItemCopyContent(item, &iclass, &rl, &len, &data);
        printf("kcitem.copy2 st=%d len=%u data=%.*s acct=%.*s labl=%.*s\n", (int)st, len,
               data ? (int)len : 0, data ? (const char *)data : "(null)",
               ra[0].data ? (int)ra[0].length : 0, ra[0].data ? (const char *)ra[0].data : "(null)",
               ra[2].data ? (int)ra[2].length : 0, ra[2].data ? (const char *)ra[2].data : "(null)");
        SecKeychainItemFreeContent(&rl, data);
        uint32_t plen = 0;
        void *pdata = NULL;
        SecKeychainItemRef fitem = NULL;
        st = SecKeychainFindGenericPassword(kc, 6, "b55svc", 3, "bob", &plen, &pdata, &fitem);
        printf("kc.find st=%d len=%u data=%.*s item=%d\n", (int)st, plen, pdata ? (int)plen : 0, pdata ? (const char *)pdata : "(null)", fitem != NULL);
        if (pdata) free(pdata);
        if (fitem) CFRelease(fitem);
        CFDataRef pref = NULL;
        st = SecKeychainItemCreatePersistentReference(item, &pref);
        SecKeychainItemRef pitem = NULL;
        OSStatus pst = pref ? SecKeychainItemCopyFromPersistentReference(pref, &pitem) : -9999;
        printf("kc.persref st=%d copy=%d item=%d\n", (int)st, (int)pst, pitem != NULL);
        if (pref) CFRelease(pref);
        if (pitem) CFRelease(pitem);
        st = SecKeychainItemDelete(item);
        printf("kcitem.delete st=%d\n", (int)st);
        for (int i = 0; i < 4; i++) { ra[i].length = 999; ra[i].data = NULL; }
        len = 999; data = NULL;
        st = SecKeychainItemCopyContent(item, &iclass, &rl, &len, &data);
        printf("kcitem.copydeleted st=%d\n", (int)st);
        SecKeychainItemFreeContent(&rl, data);
        CFRelease(item);
    }
    CFRelease(kc);
    unlink(path);
    unlink(pwpath);
}

static void access_checks(void) {
    CFErrorRef err = NULL;
    SecAccessControlRef ac = SecAccessControlCreateWithFlags(kCFAllocatorDefault, kSecAttrAccessibleWhenUnlocked, kSecAccessControlUserPresence, &err);
    printf("ac.create=%d err=%ld\n", ac != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    if (ac) {
        CFTypeRef prot = SecAccessControlGetProtection(ac);
        char pb[128] = "(null)";
        if (prot && CFGetTypeID(prot) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)prot, pb, sizeof pb, kCFStringEncodingUTF8);
        printf("ac.type=%d prot=%s\n", CFGetTypeID(ac) == SecAccessControlGetTypeID(), pb);
        CFDictionaryRef cons = SecAccessControlGetConstraints(ac);
        printf("ac.cons ");
        dump(cons, 0, NULL);
        printf("\n");
        CFRelease(ac);
    }
    err = NULL;
    SecAccessControlRef bad = SecAccessControlCreateWithFlags(kCFAllocatorDefault, CFSTR("bogus-protection"), 0, &err);
    printf("ac.badprot=%d err=%ld\n", bad != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (bad) CFRelease(bad);
    if (err) CFRelease(err);
    err = NULL;
    SecAccessControlRef none = SecAccessControlCreateWithFlags(kCFAllocatorDefault, NULL, 0, &err);
    printf("ac.nullprot=%d err=%ld\n", none != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (none) CFRelease(none);
    if (err) CFRelease(err);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");
    if (all || !strcmp(sel, "cert")) cert_checks();
    if (all || !strcmp(sel, "ext")) ext_checks();
    if (all || !strcmp(sel, "identity")) identity_checks();
    if (all || !strcmp(sel, "trust")) trust_checks();
    if (all || !strcmp(sel, "kitem")) kitem_checks();
    if (all || !strcmp(sel, "access")) access_checks();
    return 0;
}
