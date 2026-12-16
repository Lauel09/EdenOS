// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/wait.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include "B28-certs.h"
extern CFStringRef kSecTrustResultDetails;

static const char *S(CFStringRef s) {
    static char bufs[4][256];
    static int ix = 0;
    char *b = bufs[ix++ & 3];
    if (!s) return "(null)";
    if (!CFStringGetCString(s, b, 255, kCFStringEncodingUTF8)) return "(badstr)";
    return b;
}
static SecCertificateRef cert_from(const unsigned char *d, unsigned int n) {
    CFDataRef data = CFDataCreate(NULL, d, n);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, data);
    if (data) CFRelease(data);
    return c;
}
static CFDateRef date_of(SecCertificateRef c, int after) {
    return after ? SecCertificateCopyNotValidAfterDate(c) : SecCertificateCopyNotValidBeforeDate(c);
}
static CFDateRef shifted(CFDateRef base, double secs) {
    return CFDateCreate(NULL, CFDateGetAbsoluteTime(base) + secs);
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
        char buf[256] = "";
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)keys[i], buf, sizeof buf, kCFStringEncodingUTF8);
        names[i] = strdup(buf);
    }
    qsort(names, n, sizeof(char *), cmpstr);
    for (CFIndex i = 0; i < n; i++) { if (i) strncat(out, ",", cap - strlen(out) - 1); strncat(out, names[i], cap - strlen(out) - 1); free(names[i]); }
    free(names); free(keys);
    if (n == 0) snprintf(out, cap, "(empty)");
}
static CFArrayRef arr1(CFTypeRef a) { const void *v[1] = { a }; return CFArrayCreate(NULL, v, 1, &kCFTypeArrayCallBacks); }
static CFArrayRef arr2(CFTypeRef a, CFTypeRef b) { const void *v[2] = { a, b }; return CFArrayCreate(NULL, v, 2, &kCFTypeArrayCallBacks); }

static SecCertificateRef CA, LEAF, CLIENT, LONGC, SELF, WRONG;
static CFDateRef MID; /* leaf notBefore + 1h */

typedef struct {
    const char *label;
    CFArrayRef certs; /* retained by caller */
    CFTypeRef policies;
    CFArrayRef anchors; /* NULL = do not set */
    int anchorsOnly; /* -1 = do not set */
    double dateShift; /* seconds from MID; 0 = none set */
    CFDateRef fixedDate; /* overrides */
    uint32_t options;
    int useOptions;
} Case;

static void run_case(const Case *c) {
    SecTrustRef t = NULL;
    OSStatus st = SecTrustCreateWithCertificates(c->certs, c->policies, &t);
    if (!t) { printf("%s.create=%d nonnull=0\n", c->label, (int)st); return; }
    if (c->anchors) SecTrustSetAnchorCertificates(t, c->anchors);
    if (c->anchorsOnly >= 0) SecTrustSetAnchorCertificatesOnly(t, c->anchorsOnly != 0);
    if (c->fixedDate) SecTrustSetVerifyDate(t, c->fixedDate);
    else if (c->dateShift != 0) { CFDateRef d = shifted(MID, c->dateShift); SecTrustSetVerifyDate(t, d); CFRelease(d); }
    else SecTrustSetVerifyDate(t, MID);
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
    CFArrayRef props = SecTrustCopyProperties(t);
    if (!props) printf("%s.props=null\n", c->label);
    else {
        printf("%s.props.count=%ld\n", c->label, (long)CFArrayGetCount(props));
        for (CFIndex i = 0; i < CFArrayGetCount(props); i++) {
            CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(props, i);
            char kb[512]; dict_keys(d, kb, sizeof kb);
            CFStringRef title = d ? (CFStringRef)CFDictionaryGetValue(d, CFSTR("title")) : NULL;
            CFStringRef estr = d ? (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")) : NULL;
            printf("%s.props[%ld].keys=%s title=%s error=%s\n", c->label, (long)i, kb, S(title), S(estr));
        }
        CFRelease(props);
    }
    CFDictionaryRef rd = SecTrustCopyResult(t);
    if (!rd) printf("%s.result=null\n", c->label);
    else {
        long long rv = -99999;
        CFTypeRef v = CFDictionaryGetValue(rd, kSecTrustResultValue);
        if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &rv);
        CFTypeRef det = CFDictionaryGetValue(rd, kSecTrustResultDetails);
        long detn = (det && CFGetTypeID(det) == CFArrayGetTypeID()) ? (long)CFArrayGetCount((CFArrayRef)det) : -1;
        char kb[512]; dict_keys(rd, kb, sizeof kb);
        printf("%s.result.value=%lld details=%ld keys=%s\n", c->label, rv, detn, kb);
        CFRelease(rd);
    }
    if (chain) CFRelease(chain);
    if (err) CFRelease(err);
    CFRelease(t);
}

static void section_params(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecTrustRef t = NULL;
    CFArrayRef empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    printf("param.empty.create=%d nonnull=%d\n", (int)SecTrustCreateWithCertificates(empty, basic, &t), t != NULL);
    if (t) CFRelease(t); t = NULL; CFRelease(empty);
    printf("param.nullout.create=%d\n", (int)SecTrustCreateWithCertificates(LEAF, basic, NULL));
    printf("param.single.create=%d nonnull=%d\n", (int)SecTrustCreateWithCertificates(LEAF, basic, &t), t != NULL);
    if (!t) return;
    SecTrustResultType res = 99;
    printf("param.preeval.getresult.st=%d result=%d\n", (int)SecTrustGetTrustResult(t, &res), (int)res);
    printf("param.preeval.verifytime.pos=%d\n", SecTrustGetVerifyTime(t) > 0);
    CFArrayRef props = SecTrustCopyProperties(t);
    printf("param.preeval.props.count=%ld\n", props ? (long)CFArrayGetCount(props) : -1L);
    if (props && CFArrayGetCount(props) > 0) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(props, 0);
        char kb[512]; dict_keys(d, kb, sizeof kb);
        printf("param.preeval.props0.keys=%s title=%s error=%s\n", kb,
               S(d ? (CFStringRef)CFDictionaryGetValue(d, CFSTR("title")) : NULL),
               S(d ? (CFStringRef)CFDictionaryGetValue(d, CFSTR("error")) : NULL));
    }
    if (props) CFRelease(props);
    CFDictionaryRef rd = SecTrustCopyResult(t);
    printf("param.preeval.result.nonnull=%d\n", rd != NULL);
    if (rd) CFRelease(rd);
    SecTrustSetVerifyDate(t, MID);
    printf("param.verifytime.eq=%d\n", SecTrustGetVerifyTime(t) == CFDateGetAbsoluteTime(MID));
    Boolean fetch = (Boolean)77;
    printf("param.fetch.basic.st=%d val=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &fetch), fetch ? 1 : 0);
    printf("param.fetch.setfalse.st=%d\n", (int)SecTrustSetNetworkFetchAllowed(t, false));
    fetch = (Boolean)77;
    printf("param.fetch.afterfalse.st=%d val=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &fetch), fetch ? 1 : 0);
    printf("param.fetch.settrue.st=%d\n", (int)SecTrustSetNetworkFetchAllowed(t, true));
    fetch = (Boolean)77;
    printf("param.fetch.aftertrue.st=%d val=%d\n", (int)SecTrustGetNetworkFetchAllowed(t, &fetch), fetch ? 1 : 0);
    CFArrayRef custom = NULL;
    printf("param.customanchors.pre.st=%d nonnull=%d\n", (int)SecTrustCopyCustomAnchorCertificates(t, &custom), custom != NULL);
    if (custom) CFRelease(custom); custom = NULL;
    CFArrayRef pols = NULL;
    printf("param.copypolicies.st=%d count=%ld\n", (int)SecTrustCopyPolicies(t, &pols), pols ? (long)CFArrayGetCount(pols) : -1L);
    if (pols) CFRelease(pols);
    printf("param.setoptions0=%d setoptionsBad=%d\n", (int)SecTrustSetOptions(t, 0), (int)SecTrustSetOptions(t, 0xffffffffu));
    CFRelease(t); t = NULL;
    /* SSL-policy fetch default */
    SecPolicyRef ssl = SecPolicyCreateSSL(true, NULL);
    SecTrustRef t2 = NULL;
    if (SecTrustCreateWithCertificates(LEAF, ssl, &t2) == 0 && t2) {
        Boolean f2 = (Boolean)77;
        printf("param.fetch.ssl.st=%d val=%d\n", (int)SecTrustGetNetworkFetchAllowed(t2, &f2), f2 ? 1 : 0);
        CFRelease(t2);
    }
    if (ssl) CFRelease(ssl);
    CFArrayRef sysa = NULL;
    OSStatus sst = SecTrustCopyAnchorCertificates(&sysa);
    printf("param.sysanchors.st=%d countpos=%d\n", (int)sst, sysa && CFArrayGetCount(sysa) > 0);
    if (sysa) CFRelease(sysa);
    if (basic) CFRelease(basic);
}

static void section_evaluate(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("example.test"));
    SecPolicyRef sslwww = SecPolicyCreateSSL(true, CFSTR("www.example.test"));
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    SecPolicyRef sslnohost = SecPolicyCreateSSL(true, NULL);
    SecPolicyRef sslclient = SecPolicyCreateSSL(false, CFSTR("example.test"));
    SecPolicyRef sslclient2 = SecPolicyCreateSSL(false, CFSTR("client.example.test"));
    CFArrayRef caa = arr1(CA), wronga = arr1(WRONG), selfa = arr1(SELF);
    CFArrayRef leafca = arr2(LEAF, CA), leafonly = arr1(LEAF);
    CFArrayRef clientonly = arr1(CLIENT), longonly = arr1(LONGC), selfonly = arr1(SELF), caonly = arr1(CA);
    CFDateRef after = date_of(LEAF, 1), before = date_of(LEAF, 0);
    CFDateRef expiredDate = shifted(after, 86400.0), notyetDate = shifted(before, -86400.0);
    SecPolicyRef multiarr[2] = { basic, sslgood };
    CFArrayRef multi = CFArrayCreate(NULL, (const void **)multiarr, 2, &kCFTypeArrayCallBacks);

    Case cases[] = {
        { "good", leafca, basic, caa, 1, 0, NULL, 0, 0 },
        { "good-single", leafonly, basic, caa, 1, 0, NULL, 0, 0 },
        { "wrong-anchor", leafca, basic, wronga, 1, 0, NULL, 0, 0 },
        { "default-anchors", leafca, basic, NULL, -1, 0, NULL, 0, 0 },
        { "self-as-anchor", selfonly, basic, selfa, 1, 0, NULL, 0, 0 },
        { "self-default", selfonly, basic, NULL, -1, 0, NULL, 0, 0 },
        { "expired", leafca, basic, caa, 1, 0, expiredDate, 0, 0 },
        { "expired-allow", leafca, basic, caa, 1, 0, expiredDate, 0x1, 1 },
        { "notyet", leafca, basic, caa, 1, 0, notyetDate, 0, 0 },
        { "ssl-good", leafca, sslgood, caa, 1, 0, NULL, 0, 0 },
        { "ssl-www", leafca, sslwww, caa, 1, 0, NULL, 0, 0 },
        { "ssl-bad", leafca, sslbad, caa, 1, 0, NULL, 0, 0 },
        { "ssl-nohost", leafca, sslnohost, caa, 1, 0, NULL, 0, 0 },
        { "ssl-clientpol", leafca, sslclient, caa, 1, 0, NULL, 0, 0 },
        { "clientcert-ssl", clientonly, sslgood, caa, 1, 0, NULL, 0, 0 },
        { "clientcert-sslclient", clientonly, sslclient2, caa, 1, 0, NULL, 0, 0 },
        { "long-ssl", longonly, sslgood, caa, 1, 0, NULL, 0, 0 },
        { "long-basic", longonly, basic, caa, 1, 0, NULL, 0, 0 },
        { "ca-as-leaf-basic", caonly, basic, caa, 1, 0, NULL, 0, 0 },
        { "ca-as-leaf-ssl", caonly, sslgood, caa, 1, 0, NULL, 0, 0 },
        { "ca-as-leaf-ssl-opt", caonly, sslgood, caa, 1, 0, NULL, 0x2, 1 },
        { "multi-policy", leafca, multi, caa, 1, 0, NULL, 0, 0 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) run_case(&cases[i]);

    /* legacy SecTrustEvaluate on fresh trusts */
    struct { const char *label; CFArrayRef certs; CFArrayRef anchors; } leg[] = {
        { "legacy-good", leafca, caa }, { "legacy-wrong", leafca, wronga },
    };
    for (size_t i = 0; i < 2; i++) {
        SecTrustRef t = NULL;
        SecTrustCreateWithCertificates(leg[i].certs, basic, &t);
        if (!t) continue;
        SecTrustSetAnchorCertificates(t, leg[i].anchors);
        SecTrustSetAnchorCertificatesOnly(t, true);
        SecTrustSetVerifyDate(t, MID);
        SecTrustResultType r = 99;
        OSStatus lst = SecTrustEvaluate(t, &r);
        SecTrustResultType gr = 99;
        SecTrustGetTrustResult(t, &gr);
        printf("%s.st=%d result=%d getresult=%d count=%ld\n", leg[i].label, (int)lst, (int)r, (int)gr, (long)SecTrustGetCertificateCount(t));
        CFRelease(t);
    }
    CFRelease(after); CFRelease(before); CFRelease(expiredDate); CFRelease(notyetDate);
    CFRelease(caa); CFRelease(wronga); CFRelease(selfa); CFRelease(leafca); CFRelease(leafonly);
    CFRelease(clientonly); CFRelease(longonly); CFRelease(selfonly); CFRelease(caonly); CFRelease(multi);
    for (SecPolicyRef p = basic; p; ) break;
    if (basic) CFRelease(basic); if (sslgood) CFRelease(sslgood); if (sslwww) CFRelease(sslwww);
    if (sslbad) CFRelease(sslbad); if (sslnohost) CFRelease(sslnohost); if (sslclient) CFRelease(sslclient);
    if (sslclient2) CFRelease(sslclient2);
}

static void section_exceptions(void) {
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    CFArrayRef leafca = arr2(LEAF, CA), wronga = arr1(WRONG), caa = arr1(CA);
    SecTrustRef t = NULL;
    SecTrustCreateWithCertificates(leafca, basic, &t);
    SecTrustSetAnchorCertificates(t, wronga);
    SecTrustSetAnchorCertificatesOnly(t, true);
    SecTrustSetVerifyDate(t, MID);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(t, &err);
    CFDataRef cookie = t ? SecTrustCopyExceptions(t) : NULL;
    printf("exc.evalok=%d cookie.nonnull=%d lenpos=%d\n", ok ? 1 : 0, cookie != NULL, cookie && CFDataGetLength(cookie) > 0);
    SecTrustRef t2 = NULL;
    SecTrustCreateWithCertificates(leafca, basic, &t2);
    SecTrustSetAnchorCertificates(t2, wronga);
    SecTrustSetAnchorCertificatesOnly(t2, true);
    SecTrustSetVerifyDate(t2, MID);
    int setres = t2 ? (SecTrustSetExceptions(t2, cookie) ? 1 : 0) : -1;
    SecTrustResultType r = 99;
    OSStatus lst = t2 ? SecTrustEvaluate(t2, &r) : -9999;
    printf("exc.reuse.set=%d evalst=%d result=%d\n", setres, (int)lst, (int)r);
    /* mismatched leaf */
    CFArrayRef selfonly = arr1(SELF);
    SecTrustRef t3 = NULL;
    SecTrustCreateWithCertificates(selfonly, basic, &t3);
    printf("exc.mismatch.set=%d\n", t3 ? (SecTrustSetExceptions(t3, cookie) ? 1 : 0) : -1);
    /* garbage cookie */
    unsigned char junk[4] = { 1, 2, 3, 4 };
    CFDataRef junkd = CFDataCreate(NULL, junk, 4);
    SecTrustRef t4 = NULL;
    SecTrustCreateWithCertificates(leafca, basic, &t4);
    printf("exc.garbage.set=%d\n", t4 ? (SecTrustSetExceptions(t4, junkd) ? 1 : 0) : -1);
    SecTrustRef t5 = NULL;
    SecTrustCreateWithCertificates(leafca, basic, &t5);
    printf("exc.nullcookie.set=%d\n", t5 ? (SecTrustSetExceptions(t5, NULL) ? 1 : 0) : -1);
    if (cookie) CFRelease(cookie);
    if (junkd) CFRelease(junkd);
    if (t) CFRelease(t); if (t2) CFRelease(t2); if (t3) CFRelease(t3); if (t4) CFRelease(t4); if (t5) CFRelease(t5);
    CFRelease(leafca); CFRelease(wronga); CFRelease(caa); CFRelease(selfonly);
    if (err) CFRelease(err);
    if (basic) CFRelease(basic);
}

static void section_identity(void) {
    SecIdentityRef id = NULL;
    OSStatus st = SecIdentityCreateWithCertificate(NULL, LEAF, &id);
    printf("id.withcert.st=%d nonnull=%d\n", (int)st, id != NULL);
    if (id) {
        SecCertificateRef cc = NULL;
        OSStatus cst = SecIdentityCopyCertificate(id, &cc);
        CFDataRef d1 = cc ? SecCertificateCopyData(cc) : NULL, d2 = SecCertificateCopyData(LEAF);
        int eq = d1 && d2 && CFDataGetLength(d1) == CFDataGetLength(d2) && !memcmp(CFDataGetBytePtr(d1), CFDataGetBytePtr(d2), CFDataGetLength(d1));
        printf("id.withcert.copycert.st=%d eq=%d\n", (int)cst, eq);
        if (d1) CFRelease(d1); if (d2) CFRelease(d2); if (cc) CFRelease(cc);
        SecKeyRef pk = NULL;
        OSStatus pst = SecIdentityCopyPrivateKey(id, &pk);
        printf("id.withcert.copypriv.st=%d nonnull=%d\n", (int)pst, pk != NULL);
        if (pk) CFRelease(pk);
        CFRelease(id); id = NULL;
    }
    printf("id.withcert.nullcert.st=%d\n", (int)SecIdentityCreateWithCertificate(NULL, NULL, &id));
    /* private key from fixture -> SecIdentityCreate */
    CFDataRef priv = CFDataCreate(NULL, b28key_leaf_rsa, b28key_leaf_rsa_len);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(attrs, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFErrorRef err = NULL;
    SecKeyRef key = SecKeyCreateWithData(priv, attrs, &err);
    printf("id.privkey.nonnull=%d err=%ld\n", key != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecIdentityRef id2 = key ? SecIdentityCreate(NULL, LEAF, key) : NULL;
    if (!key) printf("id.create.skipped=1\n");
    printf("id.create.nonnull=%d\n", id2 != NULL);
    if (id2) {
        SecCertificateRef cc = NULL;
        OSStatus cst = SecIdentityCopyCertificate(id2, &cc);
        CFDataRef d1 = cc ? SecCertificateCopyData(cc) : NULL, d2 = SecCertificateCopyData(LEAF);
        int eq = d1 && d2 && CFDataGetLength(d1) == CFDataGetLength(d2) && !memcmp(CFDataGetBytePtr(d1), CFDataGetBytePtr(d2), CFDataGetLength(d1));
        printf("id.create.copycert.st=%d eq=%d\n", (int)cst, eq);
        if (d1) CFRelease(d1); if (d2) CFRelease(d2); if (cc) CFRelease(cc);
        SecKeyRef pk = NULL;
        OSStatus pst = SecIdentityCopyPrivateKey(id2, &pk);
        printf("id.create.copypriv.st=%d nonnull=%d\n", (int)pst, pk != NULL);
        if (pk) CFRelease(pk);
        CFRelease(id2);
    }
    /* mismatched key: the public half of the leaf key is not its private key */
    SecKeyRef cafake = key ? SecKeyCopyPublicKey(key) : NULL;
    SecIdentityRef id3 = SecIdentityCreate(NULL, LEAF, cafake);
    printf("id.create.mismatch.nonnull=%d\n", id3 != NULL);
    if (id3) CFRelease(id3);
    if (cafake) CFRelease(cafake);
    /* truly wrong private key (CA key with leaf cert) */
    CFDataRef capriv = CFDataCreate(NULL, b28key_ca_rsa, b28key_ca_rsa_len);
    SecKeyRef cakey = SecKeyCreateWithData(capriv, attrs, &err);
    printf("id.capriv.nonnull=%d err=%ld\n", cakey != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecIdentityRef id4 = cakey ? SecIdentityCreate(NULL, LEAF, cakey) : NULL;
    printf("id.create.wrongpriv.nonnull=%d\n", id4 != NULL);
    if (id4) CFRelease(id4);
    if (cakey) CFRelease(cakey);
    if (capriv) CFRelease(capriv);
    printf("types.trust=%d identity=%d accesscontrol=%d access=%d acl=%d\n",
           SecTrustGetTypeID() != 0, SecIdentityGetTypeID() != 0, SecAccessControlGetTypeID() != 0,
           SecAccessGetTypeID() != 0, SecACLGetTypeID() != 0);
    if (key) CFRelease(key);
    if (priv) CFRelease(priv);
    if (attrs) CFRelease(attrs);
}

static void ac_case(const char *label, CFTypeRef prot, uint32_t flags) {
    CFErrorRef err = NULL;
    SecAccessControlRef ac = SecAccessControlCreateWithFlags(NULL, prot, flags, &err);
    printf("%s.nonnull=%d err=%ld\n", label, ac != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (ac) CFRelease(ac);
    if (err) CFRelease(err);
}
static void section_accesscontrol(void) {
    ac_case("ac.flags0", kSecAttrAccessibleWhenUnlocked, 0);
    ac_case("ac.userpresence", kSecAttrAccessibleWhenUnlocked, (uint32_t)kSecAccessControlUserPresence);
    ac_case("ac.biometryany", kSecAttrAccessibleWhenUnlockedThisDeviceOnly, (uint32_t)kSecAccessControlBiometryAny);
    ac_case("ac.devicepasscode", kSecAttrAccessibleWhenUnlocked, (uint32_t)kSecAccessControlDevicePasscode);
    ac_case("ac.or", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlUserPresence | kSecAccessControlBiometryAny | kSecAccessControlOr));
    ac_case("ac.and", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlUserPresence | kSecAccessControlBiometryAny | kSecAccessControlAnd));
    ac_case("ac.privkeyusage", kSecAttrAccessibleWhenUnlocked, (uint32_t)kSecAccessControlPrivateKeyUsage);
    ac_case("ac.nullprot", NULL, 0);
    ac_case("ac.badprot", CFSTR("bogus.class"), 0);
    ac_case("ac.badflag", kSecAttrAccessibleWhenUnlocked, (1u << 10));
    ac_case("ac.or.biometryonly", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlBiometryAny | kSecAccessControlOr));
    ac_case("ac.and.biometryonly", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlBiometryAny | kSecAccessControlAnd));
    ac_case("ac.userpresence.biometry", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlUserPresence | kSecAccessControlBiometryAny));
    ac_case("ac.devicepasscode.biometry.or", kSecAttrAccessibleWhenUnlocked, (uint32_t)(kSecAccessControlDevicePasscode | kSecAccessControlBiometryAny | kSecAccessControlOr));
}

static void section_access(void) {
    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(CFSTR("B28desc"), NULL, &acc);
    printf("access.create.st=%d nonnull=%d\n", (int)st, acc != NULL);
    if (!acc) return;
    CFArrayRef acls = NULL;
    OSStatus lst = SecAccessCopyACLList(acc, &acls);
    printf("access.acllist.st=%d count=%ld\n", (int)lst, acls ? (long)CFArrayGetCount(acls) : -1L);
    if (acls) {
        long appcounts[16]; int napps = 0, hastrusted = 0, alldesc = 1;
        for (CFIndex ai = 0; ai < CFArrayGetCount(acls); ai++) {
            SecACLRef aclx = (SecACLRef)CFArrayGetValueAtIndex(acls, ai);
            CFArrayRef ax = NULL; CFStringRef dx = NULL; SecKeychainPromptSelector sx = 0;
            OSStatus cx = SecACLCopyContents(aclx, &ax, &dx, &sx);
            if (cx != 0 || !dx || strcmp(S(dx), "B28desc") != 0) alldesc = 0;
            if (ax && CFArrayGetCount(ax) > 0 && CFGetTypeID(CFArrayGetValueAtIndex(ax, 0)) == SecTrustedApplicationGetTypeID()) hastrusted = 1;
            if (napps < 16) appcounts[napps++] = ax ? (long)CFArrayGetCount(ax) : -1L;
            if (ax) CFRelease(ax); if (dx) CFRelease(dx);
        }
        for (int i = 0; i < napps; i++) for (int j = i + 1; j < napps; j++) if (appcounts[j] < appcounts[i]) { long t = appcounts[i]; appcounts[i] = appcounts[j]; appcounts[j] = t; }
        printf("access.acls.alldesc=%d hastrusted=%d appscounts=%ld,%ld,%ld\n", alldesc, hastrusted, appcounts[0], napps > 1 ? appcounts[1] : -99L, napps > 2 ? appcounts[2] : -99L);
    }
    if (acls && CFArrayGetCount(acls) > 0) {
        SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(acls, 0);
        CFArrayRef apps = NULL; CFStringRef descr = NULL; SecKeychainPromptSelector sel = 0;
        OSStatus cst = SecACLCopyContents(acl, &apps, &descr, &sel);
        printf("access.acl0.contents.st=%d desc=%s sel=%u\n", (int)cst, S(descr), (unsigned)sel);
        if (apps) CFRelease(apps); if (descr) CFRelease(descr);
    }
    uid_t uid = 0; gid_t gid = 0; SecAccessOwnerType ot = 0; CFArrayRef al2 = NULL;
    OSStatus ost = SecAccessCopyOwnerAndACL(acc, &uid, &gid, &ot, &al2);
    printf("access.owner.st=%d uid=%d gid=%d ownertype=%u aclcount=%ld\n", (int)ost,
           (int)uid, (int)gid, (unsigned)ot, al2 ? (long)CFArrayGetCount(al2) : -1L);
    if (al2) for (CFIndex ai = 0; ai < CFArrayGetCount(al2); ai++) {
        CFTypeRef entry = CFArrayGetValueAtIndex(al2, ai);
        printf("access.owneracl[%ld].isacl=%d typeidpos=%d\n", (long)ai, entry && CFGetTypeID(entry) == SecACLGetTypeID(), entry && CFGetTypeID(entry) != 0);
    }
    if (al2) CFRelease(al2);
    if (acls) CFRelease(acls);
    /* add an ACL entry */
    SecACLRef newacl = NULL;
    OSStatus ast = SecACLCreateWithSimpleContents(acc, NULL, CFSTR("B28acl"), (SecKeychainPromptSelector)0, &newacl);
    printf("access.acladd.st=%d nonnull=%d\n", (int)ast, newacl != NULL);
    if (newacl) {
        CFRelease(newacl);
        CFArrayRef a3 = NULL;
        OSStatus l3 = SecAccessCopyACLList(acc, &a3);
        printf("access.acllist.afteradd.st=%d count=%ld\n", (int)l3, a3 ? (long)CFArrayGetCount(a3) : -1L);
        if (a3) CFRelease(a3);
    }
    CFRelease(acc);
}

typedef void *B28Queue;
typedef void *B28Sem;
static void section_async_inner(void) {
    void *(*p_get_global)(long, unsigned long) = (void *)dlsym(RTLD_DEFAULT, "dispatch_get_global_queue");
    void *(*p_sem_create)(long) = (void *)dlsym(RTLD_DEFAULT, "dispatch_semaphore_create");
    long (*p_sem_wait)(void *, uint64_t) = (void *)dlsym(RTLD_DEFAULT, "dispatch_semaphore_wait");
    void (*p_sem_signal)(void *) = (void *)dlsym(RTLD_DEFAULT, "dispatch_semaphore_signal");
    uint64_t (*p_time)(uint64_t, int64_t) = (void *)dlsym(RTLD_DEFAULT, "dispatch_time");
    void (*p_rel)(void *) = (void *)dlsym(RTLD_DEFAULT, "dispatch_release");
    if (!p_get_global || !p_sem_create || !p_sem_wait || !p_sem_signal || !p_time || !p_rel) { printf("async.unavailable=1\n"); return; }
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    CFArrayRef leafca = arr2(LEAF, CA), caa = arr1(CA);
    SecTrustRef t = NULL;
    SecTrustCreateWithCertificates(leafca, basic, &t);
    if (!t) { printf("async.create=0\n"); return; }
    SecTrustSetAnchorCertificates(t, caa);
    SecTrustSetAnchorCertificatesOnly(t, true);
    SecTrustSetVerifyDate(t, MID);
    B28Queue q = (B28Queue)p_get_global(0, 0);
    __block int called = 0;
    __block int okv = -1;
    __block long errv = -9999;
    B28Sem sem = (B28Sem)p_sem_create(0);
    OSStatus (*p_async_e)(SecTrustRef, B28Queue, void (^)(SecTrustRef, bool, CFErrorRef)) = (void *)dlsym(RTLD_DEFAULT, "SecTrustEvaluateAsyncWithError");
    OSStatus st = p_async_e ? p_async_e(t, q, ^(SecTrustRef tr, bool ok, CFErrorRef err) {
        (void)tr;
        called = 1;
        okv = ok ? 1 : 0;
        errv = err ? (long)CFErrorGetCode(err) : 0;
        p_sem_signal(sem);
    }) : -9999;
    long w = p_sem_wait(sem, p_time(0, (int64_t)10 * 1000000000ll));
    printf("async.st=%d called=%d ok=%d err=%ld wait=%ld\n", (int)st, called, okv, errv, w);
    p_rel(sem);
    __block SecTrustResultType r2 = 99;
    B28Sem sem2 = (B28Sem)p_sem_create(0);
    OSStatus (*p_async)(SecTrustRef, B28Queue, void (^)(SecTrustRef, SecTrustResultType)) = (void *)dlsym(RTLD_DEFAULT, "SecTrustEvaluateAsync");
    OSStatus st2 = p_async ? p_async(t, q, ^(SecTrustRef tr, SecTrustResultType r) {
        (void)tr;
        r2 = r;
        p_sem_signal(sem2);
    }) : -9999;
    long w2 = p_sem_wait(sem2, p_time(0, (int64_t)10 * 1000000000ll));
    printf("async.legacy.st=%d result=%d wait=%ld\n", (int)st2, (int)r2, w2);
    p_rel(sem2);
    CFRelease(leafca); CFRelease(caa); CFRelease(t);
    if (basic) CFRelease(basic);
}
static void section_async(void) {
    pid_t pid = fork();
    if (pid == 0) { sec_test_disable_ui(); section_async_inner(); fflush(stdout); _exit(0); }
    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) < 0) { printf("async.forkfail=1\n"); return; }
    printf("async.raised=%d\n", WIFSIGNALED(status) ? WTERMSIG(status) : 0);
}

static void section_symbols(void) {
    const char *names[] = { "SecPolicyCreateGoldenGate", "SecTrustCreateWithOptions", "SecTrustEvaluateAsyncWithError", "SecAccessControlCopyAccessControlList", "SecTrustCopyAnchorCertificates", "SecTrustSetOptions", "SecAccessControlCreateWithFlags", "SecIdentityCreate" };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        printf("sym.%s=%d\n", names[i], dlsym(RTLD_DEFAULT, names[i]) != NULL);
    printf("ksec.trustresultvalue=%s details=%s\n", S(kSecTrustResultValue), S(kSecTrustResultDetails));
}

int main(int argc, char **argv) { 
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *sec = argc > 1 ? argv[1] : "all";
    int all = strcmp(sec, "all") == 0;
    CA = cert_from(b28cert_ca, b28cert_ca_len);
    LEAF = cert_from(b28cert_leaf, b28cert_leaf_len);
    CLIENT = cert_from(b28cert_client, b28cert_client_len);
    LONGC = cert_from(b28cert_long, b28cert_long_len);
    SELF = cert_from(b28cert_self, b28cert_self_len);
    WRONG = cert_from(b28cert_wrong, b28cert_wrong_len);
    printf("certs=%d%d%d%d%d%d\n", CA != NULL, LEAF != NULL, CLIENT != NULL, LONGC != NULL, SELF != NULL, WRONG != NULL);
    if (!CA || !LEAF) return 1;
    CFDateRef nb = date_of(LEAF, 0);
    MID = shifted(nb, 3600.0);
    if (all || strcmp(sec, "params") == 0) section_params();
    if (all || strcmp(sec, "evaluate") == 0) section_evaluate();
    if (all || strcmp(sec, "exceptions") == 0) section_exceptions();
    if (all || strcmp(sec, "identity") == 0) section_identity();
    if (all || strcmp(sec, "accesscontrol") == 0) section_accesscontrol();
    if (all || strcmp(sec, "access") == 0) section_access();
    if (all || strcmp(sec, "async") == 0) section_async();
    if (all || strcmp(sec, "symbols") == 0) section_symbols();
    printf("B28-probe done\n");
    return 0;
}
