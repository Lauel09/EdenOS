/* SPDX-License-Identifier: MPL-2.0 */
/* B16 differential probe: Security.framework breadth (random, keychain items,
   keys, certificates, trust, code signing).  Runs unchanged on the macOS host
   and in the guest; output is deterministic and compared line by line. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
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

static const char *URLName(CFURLRef url) {
    if (!url) return "(null)";
    CFStringRef s = CFURLCopyLastPathComponent(url);
    const char *r = S(s);
    static char nb[512];
    snprintf(nb, sizeof nb, "%s", r);
    if (s) CFRelease(s);
    return nb;
}

static int64_t num(CFNumberRef n) {
    int64_t v = 0;
    if (!n) return 0;
    CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    return v;
}

static const char *selfPath(void) {
    static char path[4096];
    uint32_t sz = sizeof path;
    if (_NSGetExecutablePath(path, &sz) != 0) return NULL;
    return path;
}

static CFURLRef selfURL(void) {
    const char *p = selfPath();
    if (!p) return NULL;
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)p, (CFIndex)strlen(p), false);
}

static void section_random(void) {
    uint8_t buf[32];
    memset(buf, 0, sizeof buf);
    int st = SecRandomCopyBytes(kSecRandomDefault, 16, buf);
    int nonzero = 0;
    for (int i = 0; i < 16; i++) if (buf[i]) nonzero = 1;
    printf("random.16=%d nonzero=%d\n", st, nonzero);
    printf("random.zero=%d\n", SecRandomCopyBytes(kSecRandomDefault, 0, buf));
    printf("random.null=%d\n", SecRandomCopyBytes(kSecRandomDefault, 8, NULL));
    printf("random.badref=%d\n", SecRandomCopyBytes((SecRandomRef)(void *)0xdead, 8, buf));
}

static CFDictionaryRef dict2(CFStringRef k1, CFTypeRef v1, CFStringRef k2, CFTypeRef v2) {
    const void *ks[2] = { k1, k2 };
    const void *vs[2] = { v1, v2 };
    return CFDictionaryCreate(NULL, ks, vs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void section_items(void) {
    CFStringRef svc = CFSTR("B16-secprobe-svc");
    CFStringRef acct = CFSTR("B16-secprobe-acct");
    CFDataRef d1 = CFDataCreate(NULL, (const UInt8 *)"secret1", 7);
    CFDataRef d2 = CFDataCreate(NULL, (const UInt8 *)"secret2", 7);
    char kcpath[512]; SecKeychainRef kc = NULL;
    sec_test_create_temp_keychain(kcpath, sizeof kcpath, "B16", "b16test", &kc);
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
    CFDictionaryRef q = dict2(kSecClass, kSecClassGenericPassword, kSecAttrService, svc);
    CFMutableDictionaryRef qd = CFDictionaryCreateMutableCopy(NULL, 0, q);
    CFDictionarySetValue(qd, kSecAttrAccount, acct);
    if (ksl) CFDictionarySetValue(qd, kSecMatchSearchList, ksl);
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    CFTypeRef out = NULL;
    int st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.data=%d data=%s\n", st,
           out && CFGetTypeID(out) == CFDataGetTypeID() ? S(CFStringCreateWithBytes(NULL, CFDataGetBytePtr((CFDataRef)out), CFDataGetLength((CFDataRef)out), kCFStringEncodingUTF8, false)) : "(none)");
    if (out) { CFRelease(out); out = NULL; }
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanFalse);
    CFDictionarySetValue(qd, kSecReturnAttributes, kCFBooleanTrue);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.attrs=%d has_service=%d has_account=%d\n", st,
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrService),
           out && CFDictionaryContainsKey((CFDictionaryRef)out, kSecAttrAccount));
    if (out) { CFRelease(out); out = NULL; }
    const void *ukeys[1] = { kSecValueData };
    const void *uvals[1] = { d2 };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, ukeys, uvals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("item.update=%d\n", (int)SecItemUpdate(base, attrs));
    CFDictionarySetValue(qd, kSecReturnAttributes, kCFBooleanFalse);
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanTrue);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.data2=%d data=%s\n", st,
           out && CFGetTypeID(out) == CFDataGetTypeID() ? S(CFStringCreateWithBytes(NULL, CFDataGetBytePtr((CFDataRef)out), CFDataGetLength((CFDataRef)out), kCFStringEncodingUTF8, false)) : "(none)");
    if (out) { CFRelease(out); out = NULL; }
    printf("item.add.dup=%d\n", (int)SecItemAdd(add, NULL));
    CFDictionarySetValue(qd, kSecReturnData, kCFBooleanFalse);
    CFDictionarySetValue(qd, kSecMatchLimit, kSecMatchLimitAll);
    st = (int)SecItemCopyMatching(qd, &out);
    printf("item.copy.all=%d count=%ld\n", st, out && CFGetTypeID(out) == CFArrayGetTypeID() ? (long)CFArrayGetCount((CFArrayRef)out) : -1L);
    if (out) { CFRelease(out); out = NULL; }
    printf("item.delete=%d\n", (int)SecItemDelete(base));
    printf("item.delete2=%d\n", (int)SecItemDelete(base));
    CFRelease(add); CFRelease(attrs); CFRelease(d1); CFRelease(d2);
    CFRelease(base); CFRelease(q); CFRelease(qd); if (ksl) CFRelease(ksl); sec_test_cleanup_temp_keychain(&kc, kcpath);
}

static void key_case(const char *label, CFStringRef type, int bits, CFStringRef alg, int isEC) {
    const void *ks[3] = { kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent };
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    const void *vs[3] = { type, nb, kCFBooleanFalse };
    CFDictionaryRef params = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFErrorRef err = NULL;
    SecKeyRef priv = SecKeyCreateRandomKey(params, &err);
    printf("key.%s.gen=%d priv=%d err=%ld\n", label, priv ? 0 : (int)(err ? CFErrorGetCode(err) : -1), priv != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (!priv) { CFRelease(params); CFRelease(nb); return; }
    printf("key.%s.typeid=%d\n", label, CFGetTypeID(priv) == SecKeyGetTypeID());
    SecKeyRef pub = SecKeyCopyPublicKey(priv);
    printf("key.%s.pub=%d\n", label, pub != NULL);
    CFDataRef msg = CFDataCreate(NULL, (const UInt8 *)"B16 message to sign", 19);
    CFDataRef sig = SecKeyCreateSignature(priv, alg, msg, &err);
    printf("key.%s.sign=%d sig=%d err=%ld\n", label, sig ? 0 : (int)(err ? CFErrorGetCode(err) : -1), sig != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (sig) {
        long sl = (long)CFDataGetLength(sig);
        if (isEC) printf("key.%s.siglen.ok=%d\n", label, sl >= 68 && sl <= 72);
        else printf("key.%s.siglen=%ld\n", label, sl);
        if (pub) {
            printf("key.%s.verify=%d\n", label, SecKeyVerifySignature(pub, alg, msg, sig, &err) ? 1 : 0);
            if (err) { printf("key.%s.verifyerr=%ld\n", label, (long)CFErrorGetCode(err)); CFRelease(err); err = NULL; }
            CFDataRef bad = CFDataCreate(NULL, (const UInt8 *)"B16 other message!!!!", 20);
            printf("key.%s.verify.bad=%d\n", label, SecKeyVerifySignature(pub, alg, bad, sig, &err) ? 1 : 0);
            if (err) { printf("key.%s.baderr=%ld\n", label, (long)CFErrorGetCode(err)); CFRelease(err); err = NULL; }
            CFRelease(bad);
        }
        CFRelease(sig);
    }
    CFRelease(msg);
    if (pub) CFRelease(pub);
    CFRelease(priv);
    CFRelease(params);
    CFRelease(nb);
}

static void enc_dec(const char *label, SecKeyRef priv, SecKeyRef pub, CFStringRef alg, CFDataRef pt) {
    CFErrorRef err = NULL;
    CFDataRef ct = pub ? SecKeyCreateEncryptedData(pub, alg, pt, &err) : NULL;
    printf("kop.%s.enc=%d ct=%d err=%ld\n", label, ct ? 0 : (int)(err ? CFErrorGetCode(err) : -1), ct != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (!ct) return;
    CFDataRef rt = SecKeyCreateDecryptedData(priv, alg, ct, &err);
    printf("kop.%s.dec=%d same=%d err=%ld\n", label, rt ? 0 : (int)(err ? CFErrorGetCode(err) : -1), rt && CFEqual(rt, pt), err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (rt) CFRelease(rt);
    CFRelease(ct);
}

static void key_ops(void) {
    int bits = 2048;
    CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bits);
    const void *ks[3] = { kSecAttrKeyType, kSecAttrKeySizeInBits, kSecAttrIsPermanent };
    const void *vs[3] = { kSecAttrKeyTypeRSA, nb, kCFBooleanFalse };
    CFDictionaryRef params = CFDictionaryCreate(NULL, ks, vs, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFErrorRef err = NULL;
    SecKeyRef priv = SecKeyCreateRandomKey(params, &err);
    printf("kop.gen=%d\n", priv != NULL);
    if (err) { CFRelease(err); err = NULL; }
    if (!priv) { CFRelease(params); CFRelease(nb); return; }
    SecKeyRef pub = SecKeyCopyPublicKey(priv);
    printf("kop.block=%zu pub=%zu\n", SecKeyGetBlockSize(priv), pub ? SecKeyGetBlockSize(pub) : 0);
    printf("kop.algs=%d%d%d%d%d%d\n",
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256));
    printf("kop.algs.pub=%d%d%d%d\n",
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1));
    printf("kop.matrix.priv=%d%d%d%d%d%d%d%d\n",
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
           SecKeyIsAlgorithmSupported(priv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmECDSASignatureMessageX962SHA256));
    printf("kop.matrix.pub=%d%d%d%d%d%d%d%d\n",
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeSign, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeVerify, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeEncrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionOAEPSHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
           SecKeyIsAlgorithmSupported(pub, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmECDSASignatureMessageX962SHA256));
    {
        int ebits = 256;
        CFNumberRef enb = CFNumberCreate(NULL, kCFNumberIntType, &ebits);
        const void *eks[2] = { kSecAttrKeyType, kSecAttrKeySizeInBits };
        const void *evs[2] = { kSecAttrKeyTypeECSECPrimeRandom, enb };
        CFDictionaryRef eparams = CFDictionaryCreate(NULL, eks, evs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFErrorRef eerr = NULL;
        SecKeyRef epriv = SecKeyCreateRandomKey(eparams, &eerr);
        printf("kop.ec.gen=%d block=%zu\n", epriv != NULL, epriv ? SecKeyGetBlockSize(epriv) : 0);
        if (eerr) { CFRelease(eerr); eerr = NULL; }
        if (epriv) {
            printf("kop.ec.algs=%d%d\n",
                   SecKeyIsAlgorithmSupported(epriv, kSecKeyOperationTypeSign, kSecKeyAlgorithmECDSASignatureMessageX962SHA256),
                   SecKeyIsAlgorithmSupported(epriv, kSecKeyOperationTypeDecrypt, kSecKeyAlgorithmRSAEncryptionPKCS1));
            CFDataRef ept = CFDataCreate(NULL, (const UInt8 *)"x", 1);
            CFErrorRef eenc = NULL;
            CFDataRef ect = SecKeyCreateEncryptedData(epriv, kSecKeyAlgorithmRSAEncryptionPKCS1, ept, &eenc);
            printf("kop.ec.enc=%d err=%ld\n", ect != NULL, eenc ? (long)CFErrorGetCode(eenc) : 0L);
            if (eenc) CFRelease(eenc);
            if (ect) CFRelease(ect);
            CFRelease(ept);
            CFRelease(epriv);
        }
        CFRelease(eparams); CFRelease(enb);
    }
    CFDataRef pt = CFDataCreate(NULL, (const UInt8 *)"B16 secret", 10);
    enc_dec("pkcs1", priv, pub, kSecKeyAlgorithmRSAEncryptionPKCS1, pt);
    enc_dec("oaep", priv, pub, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, pt);
    enc_dec("badalg", priv, pub, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, pt);
    CFDataRef ct = SecKeyCreateEncryptedData(pub, kSecKeyAlgorithmRSAEncryptionPKCS1, pt, NULL);
    if (ct) {
        CFErrorRef derr = NULL;
        CFDataRef bad = SecKeyCreateDecryptedData(priv, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, ct, &derr);
        printf("kop.mismatch.dec=%d err=%ld\n", bad != NULL, derr ? (long)CFErrorGetCode(derr) : 0L);
        if (derr) { CFRelease(derr); derr = NULL; }
        if (bad) CFRelease(bad);
        CFDataRef trunc = CFDataCreate(NULL, CFDataGetBytePtr(ct), CFDataGetLength(ct) - 1);
        bad = SecKeyCreateDecryptedData(priv, kSecKeyAlgorithmRSAEncryptionPKCS1, trunc, &derr);
        printf("kop.trunc.dec=%d err=%ld\n", bad != NULL, derr ? (long)CFErrorGetCode(derr) : 0L);
        if (derr) { CFRelease(derr); derr = NULL; }
        if (bad) CFRelease(bad);
        CFRelease(trunc);
        CFRelease(ct);
    }
    CFDataRef msg = CFDataCreate(NULL, (const UInt8 *)"B16 import message", 17);
    CFDataRef sig = SecKeyCreateSignature(priv, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, &err);
    if (err) { CFRelease(err); err = NULL; }
    CFDataRef ext = pub ? SecKeyCopyExternalRepresentation(pub, &err) : NULL;
    printf("kop.ext=%d len=%ld err=%ld\n", ext != NULL, ext ? (long)CFDataGetLength(ext) : -1L, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (ext) {
        const void *aks[2] = { kSecAttrKeyType, kSecAttrKeyClass };
        const void *avs[2] = { kSecAttrKeyTypeRSA, kSecAttrKeyClassPublic };
        CFDictionaryRef attrs = CFDictionaryCreate(NULL, aks, avs, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        SecKeyRef imp = SecKeyCreateWithData(ext, attrs, &err);
        printf("kop.imp=%d err=%ld\n", imp != NULL, err ? (long)CFErrorGetCode(err) : 0L);
        if (err) { CFRelease(err); err = NULL; }
        if (imp && sig) printf("kop.imp.verify=%d\n", SecKeyVerifySignature(imp, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, msg, sig, NULL) ? 1 : 0);
        if (imp) CFRelease(imp);
        CFRelease(attrs);
        CFRelease(ext);
    }
    if (sig) CFRelease(sig);
    CFRelease(msg);
    CFRelease(pt);
    if (pub) CFRelease(pub);
    CFRelease(priv);
    CFRelease(params);
    CFRelease(nb);
}

static void section_keys(void) {
    key_case("rsa.pss", kSecAttrKeyTypeRSA, 2048, kSecKeyAlgorithmRSASignatureMessagePSSSHA256, 0);
    key_case("rsa.pkcs1", kSecAttrKeyTypeRSA, 2048, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, 0);
    key_case("ec.p256", kSecAttrKeyTypeECSECPrimeRandom, 256, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, 1);
    key_ops();
}

static SecCertificateRef cert_from(const unsigned char *b, unsigned int n) {
    CFDataRef d = CFDataCreate(NULL, b, n);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}

static void section_certs(void) {
    SecCertificateRef anchor = cert_from(b16cert_anchor, b16cert_anchor_len);
    SecCertificateRef leaf = cert_from(b16cert_leaf, b16cert_leaf_len);
    printf("cert.anchor=%d cert.leaf=%d\n", anchor != NULL, leaf != NULL);
    if (!leaf) return;
    CFDataRef d = SecCertificateCopyData(leaf);
    printf("cert.data.len=%ld roundtrip=%d\n", d ? (long)CFDataGetLength(d) : -1L,
           d && CFDataGetLength(d) == (CFIndex)b16cert_leaf_len && memcmp(CFDataGetBytePtr(d), b16cert_leaf, b16cert_leaf_len) == 0);
    if (d) CFRelease(d);
    CFStringRef sum = SecCertificateCopySubjectSummary(leaf);
    printf("cert.summary=%s\n", S(sum));
    if (sum) CFRelease(sum);
    CFStringRef cn = NULL;
    int st = (int)SecCertificateCopyCommonName(leaf, &cn);
    printf("cert.cn=%d %s\n", st, S(cn));
    if (cn) CFRelease(cn);
    CFErrorRef cerr = NULL;
    CFDataRef ser = SecCertificateCopySerialNumberData(leaf, &cerr);
    printf("cert.serial=%d len=%ld err=%ld\n", ser != NULL, ser ? (long)CFDataGetLength(ser) : -1L, cerr ? (long)CFErrorGetCode(cerr) : 0L);
    if (cerr) { CFRelease(cerr); cerr = NULL; }
    if (ser) CFRelease(ser);
    CFDateRef nvb = SecCertificateCopyNotValidBeforeDate(leaf);
    CFDateRef nva = SecCertificateCopyNotValidAfterDate(leaf);
    printf("cert.validity=%d%d\n", nvb != NULL, nva != NULL);
    if (nvb) CFRelease(nvb);
    if (nva) CFRelease(nva);
    CFArrayRef emails = NULL;
    int est = (int)SecCertificateCopyEmailAddresses(leaf, &emails);
    printf("cert.emails=%d count=%ld\n", est, emails ? (long)CFArrayGetCount(emails) : -1L);
    if (emails) CFRelease(emails);
    const void *vk[1] = { kSecOIDCommonName };
    CFArrayRef vkeys = CFArrayCreate(NULL, vk, 1, &kCFTypeArrayCallBacks);
    CFDictionaryRef vals = SecCertificateCopyValues(leaf, vkeys, &cerr);
    CFDictionaryRef cnd = vals ? (CFDictionaryRef)CFDictionaryGetValue(vals, kSecOIDCommonName) : NULL;
    CFTypeRef cnv = cnd ? CFDictionaryGetValue(cnd, kSecPropertyKeyValue) : NULL;
    CFStringRef cnv1 = NULL;
    if (cnv && CFGetTypeID(cnv) == CFStringGetTypeID()) cnv1 = (CFStringRef)cnv;
    else if (cnv && CFGetTypeID(cnv) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)cnv) > 0) {
        CFTypeRef e0 = CFArrayGetValueAtIndex((CFArrayRef)cnv, 0);
        if (e0 && CFGetTypeID(e0) == CFStringGetTypeID()) cnv1 = (CFStringRef)e0;
    }
    printf("cert.values=%d count=%ld cn=%s err=%ld\n", vals != NULL, vals ? (long)CFDictionaryGetCount(vals) : -1L, S(cnv1), cerr ? (long)CFErrorGetCode(cerr) : 0L);
    if (cerr) CFRelease(cerr);
    if (vals) CFRelease(vals);
    CFRelease(vkeys);
    uint8_t junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CFDataRef jd = CFDataCreate(NULL, junk, 8);
    SecCertificateRef bad = SecCertificateCreateWithData(NULL, jd);
    printf("cert.bad=%d\n", bad != NULL);
    if (bad) CFRelease(bad);
    CFRelease(jd);
    if (anchor) CFRelease(anchor);
    CFRelease(leaf);
}

static void props(CFArrayRef a) {
    if (!a) { printf("props=(null)\n"); return; }
    printf("props.count=%ld\n", (long)CFArrayGetCount(a));
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(a, i);
        CFStringRef title = (CFStringRef)CFDictionaryGetValue(d, CFSTR("title"));
        CFStringRef error = (CFStringRef)CFDictionaryGetValue(d, CFSTR("error"));
        printf("props.%ld.title=%s error=%s\n", (long)i, S(title), S(error));
    }
}

static void trust_result(CFDictionaryRef r) {
    if (!r) { printf("tresult=(null)\n"); return; }
    CFNumberRef v = (CFNumberRef)CFDictionaryGetValue(r, CFSTR("TrustResultValue"));
    CFArrayRef details = (CFArrayRef)CFDictionaryGetValue(r, CFSTR("TrustResultDetails"));
    printf("tresult.value=%lld details=%ld\n", (long long)num(v), details ? (long)CFArrayGetCount(details) : -1L);
}

static void trust_case(const char *label, SecCertificateRef leaf, SecCertificateRef anchor, bool set_anchors, bool only) {
    SecTrustRef t = NULL;
    int st = (int)SecTrustCreateWithCertificates(leaf, NULL, &t);
    printf("trust.%s.create=%d\n", label, st);
    if (st || !t) return;
    if (set_anchors) {
        CFArrayRef aa = CFArrayCreate(NULL, (const void **)&anchor, 1, &kCFTypeArrayCallBacks);
        printf("trust.%s.anchors=%d\n", label, (int)SecTrustSetAnchorCertificates(t, aa));
        printf("trust.%s.only=%d\n", label, (int)SecTrustSetAnchorCertificatesOnly(t, only));
        CFRelease(aa);
    }
    printf("trust.%s.count=%ld\n", label, (long)SecTrustGetCertificateCount(t));
    SecTrustResultType res = 99;
    int est = (int)SecTrustEvaluate(t, &res);
    printf("trust.%s.eval=%d result=%d\n", label, est, (int)res);
    SecTrustResultType res2 = 99;
    int gst = (int)SecTrustGetTrustResult(t, &res2);
    printf("trust.%s.getresult=%d result=%d\n", label, gst, (int)res2);
    CFErrorRef err = NULL;
    Boolean ok = SecTrustEvaluateWithError(t, &err);
    printf("trust.%s.ok=%d err=%ld\n", label, ok ? 1 : 0, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    props(SecTrustCopyProperties(t));
    trust_result(SecTrustCopyResult(t));
    CFRelease(t);
}

static void section_trust(void) {
    SecCertificateRef anchor = cert_from(b16cert_anchor, b16cert_anchor_len);
    SecCertificateRef anchor2 = cert_from(b16cert_anchor2, b16cert_anchor2_len);
    SecCertificateRef leaf = cert_from(b16cert_leaf, b16cert_leaf_len);
    if (!anchor || !anchor2 || !leaf) { printf("trust.certs=%d\n", 0); return; }
    trust_case("good", leaf, anchor, true, true);
    trust_case("wronganchor", leaf, anchor2, true, true);
    trust_case("noanchor", leaf, NULL, false, false);
    CFRelease(anchor); CFRelease(anchor2); CFRelease(leaf);
}

static void info_summary(CFDictionaryRef info) {
    if (!info) { printf("info=(null)\n"); return; }
    CFStringRef ident = (CFStringRef)CFDictionaryGetValue(info, kSecCodeInfoIdentifier);
    CFStringRef fmt = (CFStringRef)CFDictionaryGetValue(info, kSecCodeInfoFormat);
    CFNumberRef flags = (CFNumberRef)CFDictionaryGetValue(info, kSecCodeInfoFlags);
    CFNumberRef alg = (CFNumberRef)CFDictionaryGetValue(info, kSecCodeInfoDigestAlgorithm);
    CFStringRef src = (CFStringRef)CFDictionaryGetValue(info, kSecCodeInfoSource);
    CFStringRef team = (CFStringRef)CFDictionaryGetValue(info, kSecCodeInfoTeamIdentifier);
    CFArrayRef cdh = (CFArrayRef)CFDictionaryGetValue(info, kSecCodeInfoCdHashes);
    CFDataRef uniq = (CFDataRef)CFDictionaryGetValue(info, kSecCodeInfoUnique);
    CFDataRef ent = (CFDataRef)CFDictionaryGetValue(info, kSecCodeInfoEntitlements);
    CFURLRef main = (CFURLRef)CFDictionaryGetValue(info, kSecCodeInfoMainExecutable);
    printf("info.identifier=%s\n", S(ident));
    printf("info.format=%s\n", S(fmt));
    printf("info.flags=%lld\n", (long long)num(flags));
    printf("info.alg=%lld\n", (long long)num(alg));
    printf("info.source=%s\n", S(src));
    printf("info.team=%s\n", S(team));
    printf("info.cdhashes=%ld\n", cdh ? (long)CFArrayGetCount(cdh) : -1L);
    printf("info.unique.len=%ld\n", uniq ? (long)CFDataGetLength(uniq) : -1L);
    printf("info.entitlements=%ld\n", ent ? (long)CFDataGetLength(ent) : -1L);
    printf("info.main=%s\n", URLName(main));
}

static void section_code(void) {
    printf("code.typeids=%d%d%d\n", SecCodeGetTypeID() != 0, SecStaticCodeGetTypeID() != 0, SecRequirementGetTypeID() != 0);
    SecCodeRef self = NULL;
    int st = (int)SecCodeCopySelf(0, &self);
    printf("code.self=%d\n", st);
    if (!st && self) {
        printf("code.self.valid=%d\n", (int)SecCodeCheckValidity(self, 0, NULL));
        SecStaticCodeRef sc = NULL;
        printf("code.static=%d\n", (int)SecCodeCopyStaticCode(self, 0, &sc));
        if (!st && sc) {
            CFURLRef u = NULL;
            int pst = (int)SecCodeCopyPath(sc, 0, &u);
            printf("code.path=%d %s\n", pst, URLName(u));
            if (u) CFRelease(u);
            printf("code.static.valid=%d\n", (int)SecStaticCodeCheckValidity(sc, 0, NULL));
            CFDictionaryRef info = NULL;
            printf("code.info=%d\n", (int)SecCodeCopySigningInformation(sc, kSecCSSigningInformation, &info));
            info_summary(info);
            if (info) CFRelease(info);
            SecRequirementRef dr = NULL;
            st = (int)SecCodeCopyDesignatedRequirement(sc, 0, &dr);
            printf("code.dr=%d\n", st);
            if (!st && dr) {
                CFStringRef s = NULL;
                printf("code.dr.string=%d %s\n", (int)SecRequirementCopyString(dr, 0, &s), S(s));
                if (s) CFRelease(s);
                CFRelease(dr);
            }
            SecRequirementRef req = NULL;
            st = (int)SecRequirementCreateWithString(CFSTR("identifier \"B16-secprobe\""), 0, &req);
            printf("code.req.ident=%d match=%d\n", st, (!st && req) ? (int)SecStaticCodeCheckValidity(sc, 0, req) : -1);
            if (req) { CFRelease(req); req = NULL; }
            st = (int)SecRequirementCreateWithString(CFSTR("identifier \"not-B16\""), 0, &req);
            printf("code.req.other=%d match=%d\n", st, (!st && req) ? (int)SecStaticCodeCheckValidity(sc, 0, req) : -1);
            if (req) { CFRelease(req); req = NULL; }
            CFRelease(sc);
        }
        CFRelease(self);
    }
    const void *ks[1] = { kSecGuestAttributePid };
    pid_t pid = getpid();
    CFNumberRef pn = CFNumberCreate(NULL, kCFNumberIntType, &pid);
    const void *vs[1] = { pn };
    CFDictionaryRef ga = CFDictionaryCreate(NULL, ks, vs, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    SecCodeRef guest = NULL;
    st = (int)SecCodeCopyGuestWithAttributes(NULL, ga, 0, &guest);
    printf("code.guest.pid=%d\n", st);
    if (!st && guest) {
        SecStaticCodeRef gs = NULL;
        printf("code.guest.static=%d\n", (int)SecCodeCopyStaticCode(guest, 0, &gs));
        if (gs) {
            CFURLRef u = NULL;
            int gpst = (int)SecCodeCopyPath(gs, 0, &u);
            printf("code.guest.path=%d %s\n", gpst, URLName(u));
            if (u) CFRelease(u);
            CFRelease(gs);
        }
        CFRelease(guest);
    }
    CFRelease(ga); CFRelease(pn);
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s/B16-not-macho", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    int fd = open(tmp, O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd >= 0) { if (write(fd, "not a mach-o\n", 13) < 0) {} close(fd); }
    CFURLRef tu = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)tmp, (CFIndex)strlen(tmp), false);
    SecStaticCodeRef ts = NULL;
    st = (int)SecStaticCodeCreateWithPath(tu, 0, &ts);
    printf("code.text.create=%d\n", st);
    if (!st && ts) {
        printf("code.text.valid=%d\n", (int)SecStaticCodeCheckValidity(ts, 0, NULL));
        CFRelease(ts);
    }
    printf("code.missing=%d\n", (int)SecStaticCodeCreateWithPath(CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent/B16"), kCFURLPOSIXPathStyle, false), 0, &ts));
    CFRelease(tu); unlink(tmp);
}

int main(void) { sec_test_disable_ui();
    printf("B16-secprobe start\n");
    section_random();
    section_items();
    section_keys();
    section_certs();
    section_trust();
    section_code();
    printf("B16-secprobe done\n");
    return 0;
}
