/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "B16-certs.h"
#include "B26-keys.h"
#include "B26-certs.h"

static char gbuf[4][4096];
static int grot;
static const char *S(CFStringRef s) {
    if (!s) return "(null)";
    char *b = gbuf[grot++ & 3];
    b[0] = 0;
    if (!CFStringGetCString(s, b, 4096, kCFStringEncodingUTF8)) return "(unconvertible)";
    return b;
}
static long boolget(CFTypeRef v) {
    if (!v) return -99999;
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue(v) ? 1 : 0;
    return -99998;
}
static long numget(CFTypeRef v) {
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return -99999;
    long long x = -99999;
    CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x);
    return (long)x;
}
static const char *datatxt(CFTypeRef o) {
    if (!o || CFGetTypeID(o) != CFDataGetTypeID()) return "(none)";
    CFStringRef s = CFStringCreateWithBytes(NULL, CFDataGetBytePtr((CFDataRef)o), CFDataGetLength((CFDataRef)o), kCFStringEncodingUTF8, false);
    const char *r = S(s);
    if (s) CFRelease(s);
    return r;
}
static SecKeyRef rsa_random_priv(CFErrorRef *err) {
    int bits = 2048;
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    const void *ks[3] = { kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent };
    const void *vs[3] = { kSecAttrKeyTypeRSA, nb, kCFBooleanFalse };
    CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    SecKeyRef k = SecKeyCreateRandomKey(p, err);
    CFRelease(p); CFRelease(nb);
    return k;
}
static SecKeyRef ec_random_priv(CFErrorRef *err) {
    int bits = 256;
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    const void *ks[3] = { kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent };
    const void *vs[3] = { kSecAttrKeyTypeECSECPrimeRandom, nb, kCFBooleanFalse };
    CFDictionaryRef p = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    SecKeyRef k = SecKeyCreateRandomKey(p, err);
    CFRelease(p); CFRelease(nb);
    return k;
}
static CFDictionaryRef key_attrs(CFStringRef type, CFStringRef cls) {
    const void *ks[2] = { kSecAttrKeyType, kSecAttrKeyClass };
    const void *vs[2] = { type, cls };
    return CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static int sign_verify(SecKeyRef priv, SecKeyRef pub, CFStringRef alg) {
    CFErrorRef err = NULL;
    CFDataRef msg = CFDataCreate(NULL, (const UInt8 *)"B26 message to sign", 19);
    CFDataRef sig = priv ? SecKeyCreateSignature(priv, alg, msg, &err) : NULL;
    if (err) CFRelease(err);
    int ok = 0;
    if (sig && pub) {
        err = NULL;
        ok = SecKeyVerifySignature(pub, alg, msg, sig, &err) ? 1 : 0;
        if (err) CFRelease(err);
    }
    if (sig) CFRelease(sig);
    if (msg) CFRelease(msg);
    return ok;
}

static void section_item(const char *kcpath) {
    remove(kcpath);
    SecKeychainRef kc = NULL;
    int st = (int)SecKeychainCreate(kcpath, 8, "b26test!", false, NULL, &kc);
    printf("kc.create=%d nonnull=%d\n", st, kc != NULL);
    if (kc) printf("kc.unlock=%d\n", (int)SecKeychainUnlock(kc, 8, "b26test!", true));
    CFStringRef svc = CFSTR("B26-svc"), acct = CFSTR("B26-acct"), acct2 = CFSTR("B26-acct2");
    CFDataRef d1 = CFDataCreate(NULL, (const UInt8 *)"secret1", 7);
    CFDataRef d2 = CFDataCreate(NULL, (const UInt8 *)"secret2", 7);
    CFMutableDictionaryRef base = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(base, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(base, kSecAttrService, svc);
    CFDictionarySetValue(base, kSecAttrAccount, acct);
    if (kc) CFDictionarySetValue(base, kSecUseKeychain, kc);
    printf("item.predelete=%d\n", (int)SecItemDelete(base));
    CFMutableDictionaryRef add = CFDictionaryCreateMutableCopy(NULL, 0, base);
    CFDictionarySetValue(add, kSecValueData, d1);
    CFDictionarySetValue(add, kSecReturnRef, kCFBooleanTrue);
    CFTypeRef res = NULL;
    st = (int)SecItemAdd(add, &res);
    printf("item.add=%d res_isitem=%d\n", st, res && CFGetTypeID(res) == SecKeychainItemGetTypeID());
    if (res) { CFRelease(res); res = NULL; }
    CFDictionarySetValue(add, kSecReturnRef, kCFBooleanFalse);
    CFDictionarySetValue(add, kSecReturnAttributes, kCFBooleanTrue);
    CFDictionarySetValue(add, kSecReturnData, kCFBooleanTrue);
    st = (int)SecItemAdd(add, &res);
    printf("item.add.dup=%d\n", st);
    if (res) { CFRelease(res); res = NULL; }
    CFMutableDictionaryRef add2 = CFDictionaryCreateMutableCopy(NULL, 0, add);
    CFDictionarySetValue(add2, kSecAttrAccount, acct2);
    st = (int)SecItemAdd(add2, &res);
    printf("item.add2attrs=%d isdict=%d hasdata=%d hassvc=%d\n", st,
           res && CFGetTypeID(res) == CFDictionaryGetTypeID(),
           res && CFGetTypeID(res) == CFDictionaryGetTypeID() && CFDictionaryContainsKey((CFDictionaryRef)res, kSecValueData),
           res && CFGetTypeID(res) == CFDictionaryGetTypeID() && CFDictionaryContainsKey((CFDictionaryRef)res, kSecAttrService));
    if (res) { CFRelease(res); res = NULL; }
    CFDictionaryRemoveValue(add, kSecReturnAttributes);
    CFDictionaryRemoveValue(add, kSecReturnRef);
    CFMutableDictionaryRef qd = CFDictionaryCreateMutableCopy(NULL, 0, base);
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    CFTypeRef out = NULL;
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.data=%d data=%s\n", st, datatxt(out));
    if (out) { CFRelease(out); out = NULL; }
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanFalse);
    CFDictionarySetValue(qd, kSecReturnAttributes, kCFBooleanTrue);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.attrs=%d svc=%d acct=%d class=%d label=%d\n", st,
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrService),
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrAccount),
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecClass),
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrLabel));
    if (out) { CFRelease(out); out = NULL; }
    CFDictionarySetValue(qd, kSecReturnAttributes, kCFBooleanFalse);
    CFDictionarySetValue(qd, kSecReturnRef, kCFBooleanTrue);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.ref=%d isitem=%d\n", st, out && CFGetTypeID(out) == SecKeychainItemGetTypeID());
    if (out) { CFRelease(out); out = NULL; }
    CFDictionarySetValue(qd, kSecReturnRef, kCFBooleanFalse);
    CFDictionaryRemoveValue(qd, kSecAttrAccount);
    CFDictionarySetValue(qd, kSecMatchLimit, kSecMatchLimitAll);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.all=%d count=%ld\n", st, out && CFGetTypeID(out) == CFArrayGetTypeID() ? (long)CFArrayGetCount((CFArrayRef)out) : -1L);
    if (out) { CFRelease(out); out = NULL; }
    CFDictionaryRemoveValue(qd, kSecMatchLimit);
    CFDictionarySetValue(qd, kSecAttrAccount, CFSTR("B26-absent"));
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.missing=%d outnull=%d\n", st, out == NULL);
    if (out) { CFRelease(out); out = NULL; }
    CFDictionarySetValue(qd, kSecMatchLimit, kSecMatchLimitAll);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.missingall=%d outnull=%d\n", st, out == NULL);
    if (out) { CFRelease(out); out = NULL; }
    CFDictionaryRemoveValue(qd, kSecMatchLimit);
    CFDictionarySetValue(qd, kSecAttrAccount, acct);
    const void *uk[1] = { kSecValueData };
    const void *uv[1] = { d2 };
    CFDictionaryRef upd = CFDictionaryCreate(NULL, uk, uv, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("item.update=%d\n", (int)SecItemUpdate(base, upd));
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.data2=%d data=%s\n", st, datatxt(out));
    if (out) { CFRelease(out); out = NULL; }
    CFMutableDictionaryRef qmiss = CFDictionaryCreateMutableCopy(NULL, 0, base);
    CFDictionarySetValue(qmiss, kSecAttrAccount, CFSTR("B26-absent"));
    printf("item.update.missing=%d\n", (int)SecItemUpdate(qmiss, upd));
    CFRelease(qmiss);
    printf("item.delete=%d\n", (int)SecItemDelete(base));
    printf("item.delete.again=%d\n", (int)SecItemDelete(base));
    CFDictionarySetValue(base, kSecAttrAccount, acct2);
    printf("item.delete2=%d\n", (int)SecItemDelete(base));
    CFDictionaryRemoveValue(base, kSecAttrAccount);
    CFRelease(upd);
    CFErrorRef kerr = NULL;
    CFDataRef eext = CFDataCreate(NULL, b26ec_priv, b26ec_priv_len);
    CFDictionaryRef eat = key_attrs(kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPrivate);
    SecKeyRef epriv = SecKeyCreateWithData(eext, eat, &kerr);
    CFRelease(eext); CFRelease(eat);
    if (kerr) CFRelease(kerr);
    SecKeyRef epub = epriv ? SecKeyCopyPublicKey(epriv) : NULL;
    printf("item.key.import=%d pub=%d\n", epriv != NULL, epub != NULL);
    if (epriv) {
        CFMutableDictionaryRef kadd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(kadd, kSecClass, kSecClassKey);
        CFDictionarySetValue(kadd, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom);
        CFDictionarySetValue(kadd, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
        CFDictionarySetValue(kadd, kSecAttrApplicationTag, CFDataCreate(NULL, (const UInt8 *)"B26tag", 6));
        CFDictionarySetValue(kadd, kSecValueRef, epriv);
        CFDictionarySetValue(kadd, kSecReturnRef, kCFBooleanTrue);
        if (kc) CFDictionarySetValue(kadd, kSecUseKeychain, kc);
        res = NULL;
        st = (int)SecItemAdd(kadd, &res);
        int iskey = res && CFGetTypeID(res) == SecKeyGetTypeID();
        int sv = res && iskey ? sign_verify((SecKeyRef)res, epub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256) : 0;
        printf("item.key.add=%d iskey=%d signverify=%d\n", st, iskey, sv);
        if (res) { CFRelease(res); res = NULL; }
        CFMutableDictionaryRef kq = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(kq, kSecClass, kSecClassKey);
        CFDictionarySetValue(kq, kSecAttrApplicationTag, CFDataCreate(NULL, (const UInt8 *)"B26tag", 6));
        CFDictionarySetValue(kq, kSecReturnRef, kCFBooleanTrue);
        if (kc) CFDictionarySetValue(kq, kSecUseKeychain, kc);
        out = NULL;
        st = (int)SecItemCopyMatching(kq, &out);
        iskey = out && CFGetTypeID(out) == SecKeyGetTypeID();
        sv = out && iskey ? sign_verify((SecKeyRef)out, epub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256) : 0;
        printf("item.key.copy=%d iskey=%d signverify=%d\n", st, iskey, sv);
        if (out) { CFRelease(out); out = NULL; }
        CFDictionarySetValue(kq, kSecReturnRef, kCFBooleanFalse);
        CFDictionarySetValue(kq, kSecReturnAttributes, kCFBooleanTrue);
        st = (int)SecItemCopyMatching(kq, &out);
        printf("item.key.attrs=%d tag=%d type=%d kclass=%d\n", st,
               out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrApplicationTag),
               out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrKeyType),
               out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrKeyClass));
        if (out) { CFRelease(out); out = NULL; }
        printf("item.key.delete=%d\n", (int)SecItemDelete(kq));
        CFRelease(kadd); CFRelease(kq);
    }
    if (epub) CFRelease(epub);
    if (epriv) CFRelease(epriv);
    printf("item.nullcopyresult=%d\n", (int)SecItemCopyMatching(qd, NULL));
    printf("item.nulladd=%d nulldelete=%d emptydelete=%d\n", (int)SecItemAdd(NULL, NULL), (int)SecItemDelete(NULL),
           (int)SecItemDelete(CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks)));
    CFRelease(add); CFRelease(add2); CFRelease(qd); CFRelease(base); CFRelease(d1); CFRelease(d2);
    if (kc) { SecKeychainDelete(kc); CFRelease(kc); }
}

static SecCertificateRef cert_from(const unsigned char *b, unsigned int n) {
    CFDataRef d = CFDataCreate(NULL, b, n);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}
static void section_cert(void) {
    SecCertificateRef leaf = cert_from(b16cert_leaf, b16cert_leaf_len);
    printf("cert.leaf=%d\n", leaf != NULL);
    if (!leaf) return;
    CFStringRef sum = SecCertificateCopySubjectSummary(leaf);
    printf("cert.summary=%s\n", S(sum));
    if (sum) CFRelease(sum);
    CFStringRef cn = NULL;
    int st = (int)SecCertificateCopyCommonName(leaf, &cn);
    printf("cert.cn=%d cn=%s\n", st, S(cn));
    if (cn) CFRelease(cn);
    CFDataRef data = SecCertificateCopyData(leaf);
    int eq = data && CFDataGetLength(data) == (CFIndex)b16cert_leaf_len && memcmp(CFDataGetBytePtr(data), b16cert_leaf, b16cert_leaf_len) == 0;
    printf("cert.data.len=%ld equal=%d\n", data ? (long)CFDataGetLength(data) : -1L, eq);
    if (data) CFRelease(data);
    CFDataRef ser = SecCertificateCopySerialNumberData(leaf, NULL);
    printf("cert.serial.len=%ld\n", ser ? (long)CFDataGetLength(ser) : -1L);
    if (ser) CFRelease(ser);
    CFDataRef iss = SecCertificateCopyNormalizedIssuerSequence(leaf);
    CFDataRef sub = SecCertificateCopyNormalizedSubjectSequence(leaf);
    printf("cert.isslen=%ld sublen=%ld\n", iss ? (long)CFDataGetLength(iss) : -1L, sub ? (long)CFDataGetLength(sub) : -1L);
    if (iss) CFRelease(iss);
    if (sub) CFRelease(sub);
    CFDateRef nb = SecCertificateCopyNotValidBeforeDate(leaf);
    CFDateRef na = SecCertificateCopyNotValidAfterDate(leaf);
    printf("cert.dates=%d%d\n", nb != NULL, na != NULL);
    if (nb) CFRelease(nb);
    if (na) CFRelease(na);
    SecKeyRef pub = SecCertificateCopyKey(leaf);
    printf("cert.pubkey=%d iskey=%d\n", pub != NULL, pub && CFGetTypeID(pub) == SecKeyGetTypeID());
    if (pub) CFRelease(pub);
    CFArrayRef emails = NULL;
    st = (int)SecCertificateCopyEmailAddresses(leaf, &emails);
    printf("cert.emails=%d count=%ld\n", st, emails ? (long)CFArrayGetCount(emails) : -1L);
    if (emails) CFRelease(emails);
    printf("cert.nulldata=%d junk=%d empty=%d copydata_null=%d summary_null=%d\n",
           SecCertificateCreateWithData(NULL, NULL) != NULL,
           ({ CFDataRef j = CFDataCreate(NULL, (const UInt8 *)"junkjunk", 8); SecCertificateRef b = SecCertificateCreateWithData(NULL, j); CFRelease(j); int r = b != NULL; if (b) CFRelease(b); r; }),
           ({ CFDataRef j = CFDataCreate(NULL, (const UInt8 *)"", 0); SecCertificateRef b = SecCertificateCreateWithData(NULL, j); CFRelease(j); int r = b != NULL; if (b) CFRelease(b); r; }),
           SecCertificateCopyData(NULL) != NULL, SecCertificateCopySubjectSummary(NULL) != NULL);
    CFRelease(leaf);
}

static void attrs_line(const char *label, SecKeyRef k) {
    CFDictionaryRef d = k ? SecKeyCopyAttributes(k) : NULL;
    printf("key.attrs.%s.null=%d count=%ld\n", label, d == NULL, d ? (long)CFDictionaryGetCount(d) : -1L);
    if (!d) return;
    CFTypeRef type = CFDictionaryGetValue(d, kSecAttrKeyType);
    CFTypeRef cls = CFDictionaryGetValue(d, kSecAttrKeyClass);
    CFTypeRef tok = CFDictionaryGetValue(d, kSecAttrTokenID);
    printf("key.attrs.%s.type_rsa=%d type_ec=%d class_priv=%d class_pub=%d bits=%ld eff=%ld perm=%d\n", label,
           type && CFEqual(type, kSecAttrKeyTypeRSA), type && CFEqual(type, kSecAttrKeyTypeECSECPrimeRandom),
           cls && CFEqual(cls, kSecAttrKeyClassPrivate), cls && CFEqual(cls, kSecAttrKeyClassPublic),
           numget(CFDictionaryGetValue(d, kSecAttrKeySizeInBits)), numget(CFDictionaryGetValue(d, kSecAttrEffectiveKeySize)),
           CFDictionaryContainsKey(d, kSecAttrIsPermanent));
    printf("key.attrs.%s.cans=%d dec=%d derive=%d sign=%d verify=%d token=%s applabel=%d\n", label,
           CFDictionaryContainsKey(d, kSecAttrCanEncrypt), CFDictionaryContainsKey(d, kSecAttrCanDecrypt),
           CFDictionaryContainsKey(d, kSecAttrCanDerive), CFDictionaryContainsKey(d, kSecAttrCanSign),
           CFDictionaryContainsKey(d, kSecAttrCanVerify), tok ? S((CFStringRef)tok) : "(absent)",
           CFDictionaryContainsKey(d, kSecAttrApplicationLabel));
    printf("key.attrs.%s.vals enc=%ld dec=%ld derive=%ld sign=%ld verify=%ld perm=%ld\n", label,
           boolget(CFDictionaryGetValue(d, kSecAttrCanEncrypt)), boolget(CFDictionaryGetValue(d, kSecAttrCanDecrypt)),
           boolget(CFDictionaryGetValue(d, kSecAttrCanDerive)), boolget(CFDictionaryGetValue(d, kSecAttrCanSign)),
           boolget(CFDictionaryGetValue(d, kSecAttrCanVerify)), boolget(CFDictionaryGetValue(d, kSecAttrIsPermanent)));
    CFRelease(d);
}
static void section_key(void) {
    CFErrorRef err = NULL;
    CFDataRef rprivd = CFDataCreate(NULL, b26rsa_priv, b26rsa_priv_len);
    CFDataRef rpubd = CFDataCreate(NULL, b26rsa_pub, b26rsa_pub_len);
    CFDictionaryRef ap = key_attrs(kSecAttrKeyTypeRSA, kSecAttrKeyClassPrivate);
    CFDictionaryRef au = key_attrs(kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic);
    SecKeyRef priv = SecKeyCreateWithData(rprivd, ap, &err);
    printf("key.rsa.importpriv=%d typeid=%d err=%ld\n", priv != NULL, priv && CFGetTypeID(priv) == SecKeyGetTypeID(), err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecKeyRef pubimp = SecKeyCreateWithData(rpubd, au, &err);
    printf("key.rsa.importpub=%d err=%ld\n", pubimp != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecKeyRef pub = priv ? SecKeyCopyPublicKey(priv) : NULL;
    printf("key.rsa.copypub=%d\n", pub != NULL);
    CFDataRef pext = priv ? SecKeyCopyExternalRepresentation(priv, &err) : NULL;
    printf("key.rsa.privext.len=%ld first=%d err=%ld\n", pext ? (long)CFDataGetLength(pext) : -1L, pext && CFDataGetLength(pext) ? CFDataGetBytePtr(pext)[0] : -1, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    CFDataRef uext = pub ? SecKeyCopyExternalRepresentation(pub, &err) : NULL;
    printf("key.rsa.pubext.len=%ld first=%d eqinput=%d\n", uext ? (long)CFDataGetLength(uext) : -1L, uext && CFDataGetLength(uext) ? CFDataGetBytePtr(uext)[0] : -1,
           uext && CFDataGetLength(uext) == (CFIndex)b26rsa_pub_len && memcmp(CFDataGetBytePtr(uext), b26rsa_pub, b26rsa_pub_len) == 0);
    if (err) { CFRelease(err); err = NULL; }
    SecKeyRef priv2 = pext ? SecKeyCreateWithData(pext, ap, &err) : NULL;
    SecKeyRef pub2 = uext ? SecKeyCreateWithData(uext, au, &err) : NULL;
    printf("key.rsa.reimport=%d%d errnonnull=%d\n", priv2 != NULL, pub2 != NULL, err != NULL);
    if (err) { CFRelease(err); err = NULL; }
    printf("key.rsa.signverify=%d impubverify=%d re.verify=%d pubsign=%d\n",
           sign_verify(priv, pubimp, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           sign_verify(priv, pub2, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           sign_verify(priv2, pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           sign_verify(pubimp, pub, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256));
    attrs_line("rsa-priv", priv);
    attrs_line("rsa-pub", pubimp);
    if (priv2) CFRelease(priv2);
    if (pub2) CFRelease(pub2);
    if (pext) CFRelease(pext);
    if (uext) CFRelease(uext);
    if (pub) CFRelease(pub);
    if (pubimp) CFRelease(pubimp);
    if (priv) CFRelease(priv);
    CFDataRef eprivd = CFDataCreate(NULL, b26ec_priv, b26ec_priv_len);
    CFDataRef epubd = CFDataCreate(NULL, b26ec_pub, b26ec_pub_len);
    CFDictionaryRef eap = key_attrs(kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPrivate);
    CFDictionaryRef eau = key_attrs(kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPublic);
    err = NULL;
    SecKeyRef epriv = SecKeyCreateWithData(eprivd, eap, &err);
    printf("key.ec.importpriv=%d err=%ld\n", epriv != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecKeyRef epubimp = SecKeyCreateWithData(epubd, eau, &err);
    printf("key.ec.importpub=%d err=%ld\n", epubimp != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    SecKeyRef epub = epriv ? SecKeyCopyPublicKey(epriv) : NULL;
    CFDataRef epext = epriv ? SecKeyCopyExternalRepresentation(epriv, &err) : NULL;
    CFDataRef euext = epub ? SecKeyCopyExternalRepresentation(epub, &err) : NULL;
    printf("key.ec.privext.len=%ld first=%d pubext.len=%ld first=%d errnonnull=%d\n",
           epext ? (long)CFDataGetLength(epext) : -1L, epext && CFDataGetLength(epext) ? CFDataGetBytePtr(epext)[0] : -1,
           euext ? (long)CFDataGetLength(euext) : -1L, euext && CFDataGetLength(euext) ? CFDataGetBytePtr(euext)[0] : -1, err != NULL);
    if (err) { CFRelease(err); err = NULL; }
    printf("key.ec.ext-eq-priv=%d pub=%d\n",
           epext && CFDataGetLength(epext) == (CFIndex)b26ec_priv_len && memcmp(CFDataGetBytePtr(epext), b26ec_priv, b26ec_priv_len) == 0,
           euext && CFDataGetLength(euext) == (CFIndex)b26ec_pub_len && memcmp(CFDataGetBytePtr(euext), b26ec_pub, b26ec_pub_len) == 0);
    SecKeyRef epriv2 = epext ? SecKeyCreateWithData(epext, eap, &err) : NULL;
    SecKeyRef epub2 = euext ? SecKeyCreateWithData(euext, eau, &err) : NULL;
    if (err) { CFRelease(err); err = NULL; }
    printf("key.ec.reimport=%d%d signverify=%d impubverify=%d pubsign=%d\n", epriv2 != NULL, epub2 != NULL,
           sign_verify(epriv, epubimp, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
           sign_verify(epriv2, epub2, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
           sign_verify(epubimp, epub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256));
    attrs_line("ec-priv", epriv);
    attrs_line("ec-pub", epubimp);
    if (epriv2) CFRelease(epriv2);
    if (epub2) CFRelease(epub2);
    if (epext) CFRelease(epext);
    if (euext) CFRelease(euext);
    if (epub) CFRelease(epub);
    if (epubimp) CFRelease(epubimp);
    if (epriv) CFRelease(epriv);
    CFRelease(eprivd); CFRelease(epubd); CFRelease(eap); CFRelease(eau);
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"junkjunkjunk", 12);
    err = NULL;
    SecKeyRef bad = SecKeyCreateWithData(junk, ap, &err);
    printf("key.junk=%d err=%ld\n", bad != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (bad) CFRelease(bad);
    if (err) CFRelease(err);
    CFRelease(ap); CFRelease(au); CFRelease(rprivd); CFRelease(rpubd); CFRelease(junk);
}

static void pol_line(const char *label, SecPolicyRef p) {
    printf("policy.%s.nonnull=%d typeid=%d\n", label, p != NULL, p && CFGetTypeID(p) == SecPolicyGetTypeID());
    CFDictionaryRef d = p ? SecPolicyCopyProperties(p) : NULL;
    CFStringRef oid = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyOid) : NULL;
    CFStringRef nm = d ? (CFStringRef)CFDictionaryGetValue(d, kSecPolicyName) : NULL;
    CFTypeRef cli = d ? CFDictionaryGetValue(d, kSecPolicyClient) : NULL;
    printf("policy.%s.props=%ld oid=%s name=%s client_present=%d client=%ld revflags=%ld\n", label,
           d ? (long)CFDictionaryGetCount(d) : -1L, S(oid), S(nm), cli != NULL, boolget(cli), numget(d ? CFDictionaryGetValue(d, kSecPolicyRevocationFlags) : NULL));
    if (d) CFRelease(d);
}
static void section_policy(void) {
    SecPolicyRef p;
    p = SecPolicyCreateBasicX509(); pol_line("basic", p); if (p) CFRelease(p);
    p = SecPolicyCreateSSL(true, CFSTR("b16.example.test")); pol_line("ssl", p); if (p) CFRelease(p);
    p = SecPolicyCreateSSL(true, NULL); pol_line("sslnull", p); if (p) CFRelease(p);
    p = SecPolicyCreateSSL(false, CFSTR("b16.example.test")); pol_line("sslclient", p); if (p) CFRelease(p);
    p = SecPolicyCreateRevocation(kSecRevocationOCSPMethod | kSecRevocationCRLMethod); pol_line("revoc", p); if (p) CFRelease(p);
    p = SecPolicyCreateRevocation(0); pol_line("revoc0", p); if (p) CFRelease(p);
    p = SecPolicyCreateWithOID(kSecPolicyAppleSSL); pol_line("withoid-ssl", p); if (p) CFRelease(p);
    p = SecPolicyCreateWithOID(kSecPolicyAppleRevocation); pol_line("withoid-re", p); if (p) CFRelease(p);
    p = SecPolicyCreateWithOID(CFSTR("1.2.3.4")); pol_line("withoid-custom", p); if (p) CFRelease(p);
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(props, kSecPolicyName, CFSTR("b26.example.test"));
    CFDictionarySetValue(props, kSecPolicyClient, kCFBooleanTrue);
    p = SecPolicyCreateWithProperties(kSecPolicyAppleSSL, props); pol_line("withprops-ssl", p); if (p) CFRelease(p);
    CFDictionaryRemoveAllValues(props);
    long fl = (long)(kSecRevocationOCSPMethod | kSecRevocationPreferCRL);
    CFNumberRef fn = CFNumberCreate(NULL, kCFNumberLongType, &fl);
    CFDictionarySetValue(props, kSecPolicyRevocationFlags, fn);
    CFRelease(fn);
    p = SecPolicyCreateWithProperties(kSecPolicyAppleRevocation, props); pol_line("withprops-re", p); if (p) CFRelease(p);
    CFRelease(props);
    p = SecPolicyCreateWithProperties(kSecPolicyAppleX509Basic, NULL); pol_line("withprops-basic", p); if (p) CFRelease(p);
    printf("policy.nullapprops=%d\n", SecPolicyCopyProperties(NULL) != NULL);
}

static void trust_case(const char *label, SecCertificateRef leaf, SecCertificateRef anchor, CFTypeRef policy) {
    SecTrustRef t = NULL;
    int st = (int)SecTrustCreateWithCertificates(leaf, policy, &t);
    int ast = 0, ost = 0;
    if (t && anchor) {
        CFArrayRef aa = CFArrayCreate(NULL, (const void **)&anchor, 1, &kCFTypeArrayCallBacks);
        ast = (int)SecTrustSetAnchorCertificates(t, aa);
        ost = (int)SecTrustSetAnchorCertificatesOnly(t, true);
        CFRelease(aa);
    }
    CFErrorRef err = NULL;
    Boolean ok = t ? SecTrustEvaluateWithError(t, &err) : false;
    SecTrustResultType res = 99;
    int gst = t ? (int)SecTrustGetTrustResult(t, &res) : -9999;
    printf("trust.%s.create=%d anchors=%d only=%d count=%ld ok=%d result=%d gst=%d err=%ld\n", label, st, ast, ost,
           t ? (long)SecTrustGetCertificateCount(t) : -1L, ok ? 1 : 0, (int)res, gst, err ? (long)CFErrorGetCode(err) : 0L);
    SecCertificateRef c0 = t ? SecTrustGetCertificateAtIndex(t, 0) : NULL;
    CFStringRef cm = c0 ? SecCertificateCopySubjectSummary(c0) : NULL;
    printf("trust.%s.leaf=%s\n", label, S(cm));
    if (cm) CFRelease(cm);
    if (err) CFRelease(err);
    if (t) CFRelease(t);
}
static void section_trust(void) {
    SecCertificateRef leaf = cert_from(b26cert_leaf, b26cert_leaf_len);
    SecCertificateRef anchor = cert_from(b26cert_ca, b26cert_ca_len);
    SecCertificateRef wrong = cert_from(b16cert_anchor2, b16cert_anchor2_len);
    if (!leaf || !anchor || !wrong) { printf("trust.certs=%d%d%d\n", leaf != NULL, anchor != NULL, wrong != NULL); return; }
    SecPolicyRef basic = SecPolicyCreateBasicX509();
    trust_case("good", leaf, anchor, basic);
    trust_case("wrong", leaf, wrong, basic);
    trust_case("default", leaf, NULL, basic);
    if (basic) CFRelease(basic);
    SecPolicyRef sslgood = SecPolicyCreateSSL(true, CFSTR("b16.example.test"));
    trust_case("sslgood", leaf, anchor, sslgood);
    if (sslgood) CFRelease(sslgood);
    SecPolicyRef sslbad = SecPolicyCreateSSL(true, CFSTR("other.example.test"));
    trust_case("sslbad", leaf, anchor, sslbad);
    if (sslbad) CFRelease(sslbad);
    SecPolicyRef rev = SecPolicyCreateRevocation(kSecRevocationOCSPMethod | kSecRevocationNetworkAccessDisabled);
    trust_case("revoc", leaf, anchor, rev);
    if (rev) CFRelease(rev);
    CFRelease(leaf); CFRelease(anchor); CFRelease(wrong);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *sec = argc > 1 ? argv[1] : "all";
    char kcpath_buf[512]; sec_test_temp_kc_path(kcpath_buf, sizeof kcpath_buf, "B26"); const char *kcpath = argc > 2 ? argv[2] : kcpath_buf;
    int all = strcmp(sec, "all") == 0;
    if (all || strcmp(sec, "item") == 0) section_item(kcpath);
    if (all || strcmp(sec, "cert") == 0) section_cert();
    if (all || strcmp(sec, "key") == 0) section_key();
    if (all || strcmp(sec, "policy") == 0) section_policy();
    if (all || strcmp(sec, "trust") == 0) section_trust();
    printf("B26-probe done\n");
    return 0;
}
