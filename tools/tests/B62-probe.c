// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include "B57-certs.h"
#if !defined(EDEN_BUILD)
#include <Security/SecEncryptTransform.h>
#include <Security/SecSignVerifyTransform.h>
#endif

static const char *domtok(CFErrorRef e) {
    CFStringRef d = CFErrorGetDomain(e);
    if (!d) return "none";
    if (d == kSecTransformErrorDomain || CFEqual(d, kSecTransformErrorDomain)) return "xf";
    if (CFEqual(d, CFSTR("NSOSStatusErrorDomain"))) return "os";
    return "other";
}
static void perr(const char *tag, CFErrorRef e) {
    if (!e) { printf("%s err=none\n", tag); return; }
    printf("%s err=%s:%ld\n", tag, domtok(e), (long)CFErrorGetCode(e));
}
static void hexall(const char *tag, CFDataRef d) {
    if (!d) { printf("%s null\n", tag); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    printf("%s len=%ld ", tag, (long)CFDataGetLength(d));
    for (CFIndex i = 0; i < CFDataGetLength(d); i++) printf("%02x", p[i]);
    printf("\n");
}
static void pstr(const char *tag, CFStringRef s) {
    char b[128] = "(null)";
    if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s='%s'\n", tag, b);
}
static CFDataRef dbytes(int n) { UInt8 b[64]; for (int i = 0; i < n && i < 64; i++) b[i] = (UInt8)(i + 1); return CFDataCreate(kCFAllocatorDefault, b, n); }
static CFDataRef dmk(const char *s) { return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)s, (CFIndex)strlen(s)); }
static SecKeyRef rsapriv(void) {
    CFDataRef kd = CFDataCreate(kCFAllocatorDefault, kB57PkKey1Der, sizeof kB57PkKey1Der);
    CFMutableDictionaryRef a = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(a, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    CFDictionarySetValue(a, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    SecKeyRef k = SecKeyCreateWithData(kd, a, NULL);
    CFRelease(kd); CFRelease(a);
    return k;
}
static SecKeyRef aeskey(void) {
    CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef sd = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)"salt1234", 8);
    CFDictionarySetValue(p, kSecAttrSalt, sd); CFRelease(sd);
    int rounds = 1, bits = 128;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &rounds); CFDictionarySetValue(p, kSecAttrRounds, n); CFRelease(n);
    n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits); CFDictionarySetValue(p, kSecAttrKeySizeInBits, n); CFRelease(n);
    CFStringRef pw = CFStringCreateWithCString(kCFAllocatorDefault, "pw123", kCFStringEncodingUTF8);
    SecKeyRef dk = SecKeyDeriveFromPassword(pw, p, NULL);
    CFRelease(pw); CFRelease(p);
    return dk;
}
static SecKeyRef aesgen(void) {
    CFMutableDictionaryRef p = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(p, kSecAttrKeyType, kSecAttrKeyTypeAES);
    int bits = 128;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bits);
    CFDictionarySetValue(p, kSecAttrKeySizeInBits, n); CFRelease(n);
    SecKeyRef k = SecKeyGenerateSymmetric(p, NULL);
    CFRelease(p);
    return k;
}

static SecTransformRef mkenc(Boolean enc, SecKeyRef key) {
    CFErrorRef e = NULL;
    SecTransformRef t = enc ? SecEncryptTransformCreate(key, &e) : SecDecryptTransformCreate(key, &e);
    printf("%s create=%d ", enc ? "enc" : "dec", t != NULL);
    perr("", e);
    if (e) CFRelease(e);
    return t;
}
static CFDataRef run(SecTransformRef t, CFDataRef in, CFErrorRef *e) {
    if (in) SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef o = SecTransformExecute(t, e);
    if (o && CFGetTypeID(o) != CFDataGetTypeID()) { CFRelease(o); o = NULL; }
    return (CFDataRef)o;
}
static void enc_case(const char *tag, Boolean enc, SecKeyRef key, CFStringRef k1, CFTypeRef v1, CFStringRef k2, CFTypeRef v2, CFStringRef k3, CFTypeRef v3, CFDataRef in) {
    SecTransformRef t = mkenc(enc, key);
    if (!t) return;
    CFErrorRef e = NULL;
    if (k1) { SecTransformSetAttribute(t, k1, v1, &e); if (e) { perr("  set1", e); CFRelease(e); e = NULL; } }
    if (k2) { SecTransformSetAttribute(t, k2, v2, &e); if (e) { perr("  set2", e); CFRelease(e); e = NULL; } }
    if (k3) { SecTransformSetAttribute(t, k3, v3, &e); if (e) { perr("  set3", e); CFRelease(e); e = NULL; } }
    CFDataRef o = run(t, in, &e);
    printf("%s exec=%d ", tag, o != NULL);
    perr("", e);
    if (o) hexall("  out", o);
    if (o) CFRelease(o);
    if (e) CFRelease(e);
    CFRelease(t);
}
static void sign_case(const char *tag, SecKeyRef key, CFStringRef dtype, int dlen, CFStringRef inputIs, CFDataRef in, int setattrs) {
    CFErrorRef e = NULL;
    SecTransformRef t = SecSignTransformCreate(key, &e);
    printf("%s create=%d ", tag, t != NULL);
    perr("", e);
    if (e) { CFRelease(e); e = NULL; }
    if (!t) return;
    if (setattrs && dtype) { SecTransformSetAttribute(t, kSecDigestTypeAttribute, dtype, &e); if (e) { CFRelease(e); e = NULL; } }
    if (setattrs && dlen >= 0) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &dlen); SecTransformSetAttribute(t, kSecDigestLengthAttribute, n, &e); CFRelease(n); if (e) { CFRelease(e); e = NULL; } }
    if (setattrs && inputIs) { SecTransformSetAttribute(t, kSecInputIsAttributeName, inputIs, &e); if (e) { CFRelease(e); e = NULL; } }
    CFDataRef o = run(t, in, &e);
    printf("%s exec=%d ", tag, o != NULL);
    perr("", e);
    if (o) hexall("  sig", o);
    if (o) CFRelease(o);
    if (e) CFRelease(e);
    CFRelease(t);
}
static void verify_case(const char *tag, SecKeyRef key, CFDataRef sig, CFStringRef dtype, int dlen, CFStringRef inputIs, CFDataRef in) {
    CFErrorRef e = NULL;
    SecTransformRef t = SecVerifyTransformCreate(key, sig, &e);
    printf("%s create=%d ", tag, t != NULL);
    perr("", e);
    if (e) { CFRelease(e); e = NULL; }
    if (!t) return;
    if (dtype) SecTransformSetAttribute(t, kSecDigestTypeAttribute, dtype, NULL);
    if (dlen >= 0) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &dlen); SecTransformSetAttribute(t, kSecDigestLengthAttribute, n, NULL); CFRelease(n); }
    if (inputIs) SecTransformSetAttribute(t, kSecInputIsAttributeName, inputIs, NULL);
    if (in) SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, NULL);
    CFTypeRef o = SecTransformExecute(t, &e);
    printf("%s exec=%d ", tag, o != NULL);
    perr("", e);
    if (o && CFGetTypeID(o) == CFBooleanGetTypeID()) printf("  bool=%d\n", CFBooleanGetValue((CFBooleanRef)o));
    if (o) CFRelease(o);
    if (e) CFRelease(e);
    CFRelease(t);
}
static void const_checks(void) {
    pstr("c.padnone", kSecPaddingNoneKey);
    pstr("c.padpkcs1", kSecPaddingPKCS1Key);
    pstr("c.padpkcs5", kSecPaddingPKCS5Key);
    pstr("c.padpkcs7", kSecPaddingPKCS7Key);
    pstr("c.padoaep", kSecPaddingOAEPKey);
    pstr("c.modenone", kSecModeNoneKey);
    pstr("c.modeecb", kSecModeECBKey);
    pstr("c.modecbc", kSecModeCBCKey);
    pstr("c.modecfb", kSecModeCFBKey);
    pstr("c.modeofb", kSecModeOFBKey);
    pstr("c.encryptkey", kSecEncryptKey);
    pstr("c.padding", kSecPaddingKey);
    pstr("c.iv", kSecIVKey);
    pstr("c.mode", kSecEncryptionMode);
    pstr("c.oaepmsglen", kSecOAEPMessageLengthAttributeName);
    pstr("c.oaepencparams", kSecOAEPEncodingParametersAttributeName);
    pstr("c.oaepmgf", kSecOAEPMGF1DigestAlgorithmAttributeName);
    pstr("c.keyattr", kSecKeyAttributeName);
    pstr("c.sigattr", kSecSignatureAttributeName);
    pstr("c.inputis", kSecInputIsAttributeName);
    pstr("c.inputplain", kSecInputIsPlainText);
    pstr("c.inputdigest", kSecInputIsDigest);
    pstr("c.inputraw", kSecInputIsRaw);
}
static void aes_checks(void) {
    SecKeyRef aes = aeskey();
    printf("aeskey=%d\n", aes != NULL);
    if (!aes) return;
    CFDataRef d16 = dbytes(16), d5 = dmk("hello");
    const UInt8 ivb[16] = {15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0};
    CFDataRef iv = CFDataCreate(kCFAllocatorDefault, ivb, 16);
    enc_case("aes.ecb.none", 1, aes, kSecEncryptionMode, kSecModeECBKey, kSecPaddingKey, kSecPaddingNoneKey, NULL, NULL, d16);
    enc_case("aes.ecb.p7", 1, aes, kSecEncryptionMode, kSecModeECBKey, kSecPaddingKey, kSecPaddingPKCS7Key, NULL, NULL, d5);
    enc_case("aes.cbc.p7.iv", 1, aes, kSecEncryptionMode, kSecModeCBCKey, kSecPaddingKey, kSecPaddingPKCS7Key, kSecIVKey, iv, d16);
    enc_case("aes.def", 1, aes, NULL, NULL, NULL, NULL, NULL, NULL, d5);
    CFDataRef ct = NULL;
    { SecTransformRef t = mkenc(1, aes); CFErrorRef e = NULL;
      if (t) { SecTransformSetAttribute(t, kSecEncryptionMode, kSecModeECBKey, NULL); SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingNoneKey, NULL); ct = run(t, d16, &e); if (e) CFRelease(e); CFRelease(t); } }
    if (ct) {
        enc_case("aes.dec.none", 0, aes, kSecEncryptionMode, kSecModeECBKey, kSecPaddingKey, kSecPaddingNoneKey, NULL, NULL, ct);
        enc_case("aes.dec.p7.bad", 0, aes, kSecEncryptionMode, kSecModeECBKey, kSecPaddingKey, kSecPaddingPKCS7Key, NULL, NULL, ct);
        CFRelease(ct);
    }
    CFDataRef ct7 = NULL;
    { SecTransformRef t = mkenc(1, aes); CFErrorRef e = NULL;
      if (t) { SecTransformSetAttribute(t, kSecEncryptionMode, kSecModeECBKey, NULL); SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingPKCS7Key, NULL); ct7 = run(t, d5, &e); if (e) CFRelease(e); CFRelease(t); } }
    if (ct7) { enc_case("aes.dec.p7", 0, aes, kSecEncryptionMode, kSecModeECBKey, kSecPaddingKey, kSecPaddingPKCS7Key, NULL, NULL, ct7); CFRelease(ct7); }
    SecKeyRef g = aesgen();
    printf("aesgen=%d\n", g != NULL);
    if (g) {
        CFDataRef cg = NULL;
        { SecTransformRef t = mkenc(1, g); CFErrorRef e = NULL;
          if (t) { SecTransformSetAttribute(t, kSecEncryptionMode, kSecModeECBKey, NULL); SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingNoneKey, NULL); cg = run(t, d16, &e); if (e) CFRelease(e); CFRelease(t); } }
        printf("aes.gen.ct.len=%ld\n", cg ? (long)CFDataGetLength(cg) : -1L);
        if (cg) {
            SecTransformRef t = mkenc(0, g); CFErrorRef e = NULL; CFDataRef pt = NULL;
            if (t) { SecTransformSetAttribute(t, kSecEncryptionMode, kSecModeECBKey, NULL); SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingNoneKey, NULL); pt = run(t, cg, &e); if (e) CFRelease(e); CFRelease(t); }
            printf("aes.gen.rt same=%d\n", pt ? CFEqual(pt, d16) : 0);
            if (pt) CFRelease(pt);
            CFRelease(cg);
        }
        CFRelease(g);
    }
    CFRelease(iv); CFRelease(d16); CFRelease(d5); CFRelease(aes);
}
static void rsa_checks(void) {
    SecKeyRef rsa = rsapriv();
    SecKeyRef pub = rsa ? SecKeyCopyPublicKey(rsa) : NULL;
    printf("rsa=%d pub=%d\n", rsa != NULL, pub != NULL);
    if (!rsa || !pub) return;
    CFDataRef d5 = dmk("hello"), d16 = dbytes(16);
    { SecTransformRef t = mkenc(1, pub); CFErrorRef e = NULL;
      if (t) { SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingOAEPKey, NULL); CFDataRef o = run(t, d5, &e);
               printf("rsa.oaep exec=%d ctlen=%ld ", o != NULL, o ? (long)CFDataGetLength(o) : -1L); perr("", e);
               if (o) CFRelease(o); if (e) CFRelease(e); CFRelease(t); } }
    CFDataRef ct = NULL;
    { SecTransformRef t = mkenc(1, pub); CFErrorRef e = NULL;
      if (t) { SecTransformSetAttribute(t, kSecPaddingKey, kSecPaddingOAEPKey, NULL); ct = run(t, d5, &e); if (e) CFRelease(e); CFRelease(t); } }
    if (ct) { enc_case("rsa.oaep.rt", 0, rsa, kSecPaddingKey, kSecPaddingOAEPKey, NULL, NULL, NULL, NULL, ct); CFRelease(ct); }
    enc_case("rsa.pkcs1", 1, pub, kSecPaddingKey, kSecPaddingPKCS1Key, NULL, NULL, NULL, NULL, d5);
    enc_case("rsa.none", 1, pub, kSecPaddingKey, kSecPaddingNoneKey, NULL, NULL, NULL, NULL, d16);
    enc_case("rsa.privkey", 1, rsa, kSecPaddingKey, kSecPaddingOAEPKey, NULL, NULL, NULL, NULL, d5);
    enc_case("rsa.dec.garbage", 0, rsa, kSecPaddingKey, kSecPaddingPKCS1Key, NULL, NULL, NULL, NULL, d16);
    enc_case("enc.nullkey", 1, NULL, NULL, NULL, NULL, NULL, NULL, NULL, d5);
    enc_case("dec.nullkey", 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, d5);
    CFRelease(d5); CFRelease(d16); CFRelease(rsa); CFRelease(pub);
}
static void sign_checks(void) {
    SecKeyRef rsa = rsapriv();
    SecKeyRef pub = rsa ? SecKeyCopyPublicKey(rsa) : NULL;
    printf("rsa=%d pub=%d\n", rsa != NULL, pub != NULL);
    if (!rsa) return;
    CFDataRef d5 = dmk("hello"), d16 = dbytes(16), d32 = dbytes(32);
    sign_case("sign.digest256", rsa, kSecDigestSHA2, 256, kSecInputIsDigest, d32, 1);
    sign_case("sign.digest1", rsa, kSecDigestSHA1, 0, kSecInputIsDigest, d32, 1);
    sign_case("sign.msg256", rsa, kSecDigestSHA2, 256, kSecInputIsPlainText, d5, 1);
    sign_case("sign.msg1", rsa, kSecDigestSHA1, 0, kSecInputIsPlainText, d5, 1);
    sign_case("sign.raw", rsa, NULL, -1, kSecInputIsRaw, d16, 1);
    sign_case("sign.def", rsa, NULL, -1, NULL, d16, 0);
    sign_case("sign.nullkey", NULL, NULL, -1, NULL, d5, 0);
    if (pub) {
        CFErrorRef e = NULL; SecTransformRef s = SecSignTransformCreate(rsa, &e); if (e) CFRelease(e); CFDataRef sig = NULL;
        if (s) { SecTransformSetAttribute(s, kSecDigestTypeAttribute, kSecDigestSHA2, NULL); CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &(int){256}); SecTransformSetAttribute(s, kSecDigestLengthAttribute, n, NULL); CFRelease(n);
                  SecTransformSetAttribute(s, kSecInputIsAttributeName, kSecInputIsDigest, NULL); SecTransformSetAttribute(s, kSecTransformInputAttributeName, d32, NULL);
                  CFTypeRef o = SecTransformExecute(s, NULL); if (o) { sig = CFRetain(o); CFRelease(o); } CFRelease(s); }
        if (sig) {
            verify_case("verify.ok", pub, sig, kSecDigestSHA2, 256, kSecInputIsDigest, d32);
            verify_case("verify.bad", pub, sig, kSecDigestSHA2, 256, kSecInputIsDigest, d16);
            verify_case("verify.garbage", pub, d32, kSecDigestSHA2, 256, kSecInputIsDigest, d32);
            CFRelease(sig);
        }
        verify_case("verify.nullkey", NULL, NULL, NULL, -1, NULL, d5);
        CFRelease(pub);
    }
    CFRelease(d5); CFRelease(d16); CFRelease(d32); CFRelease(rsa);
}
int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = !strcmp(sel, "all");
    if (all || !strcmp(sel, "consts")) const_checks();
    if (all || !strcmp(sel, "aes")) aes_checks();
    if (all || !strcmp(sel, "rsa")) rsa_checks();
    if (all || !strcmp(sel, "sign")) sign_checks();
    return 0;
}
