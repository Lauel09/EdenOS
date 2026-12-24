/* SPDX-License-Identifier: MPL-2.0 */
/* SecTransform encrypt/decrypt/sign/verify factories and their attributes.
   Host behaviour pinned by tools/tests/B62-probe.c (Docs/compat/B62.md). */
#include "SecEden.h"
#include "Security.h"
#include <CommonCrypto/CommonCryptor.h>
#include <CommonCrypto/CommonDigest.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

const CFStringRef kSecPaddingNoneKey = CFSTR("SecPaddingNoneKey");
const CFStringRef kSecPaddingPKCS1Key = CFSTR("SecPaddingPKCS1Key");
const CFStringRef kSecPaddingPKCS5Key = CFSTR("SecPaddingPKCS5Key");
const CFStringRef kSecPaddingPKCS7Key = CFSTR("SecPaddingPKCS7Key");
const CFStringRef kSecPaddingOAEPKey = CFSTR("OAEPPadding");
const CFStringRef kSecModeNoneKey = CFSTR("SecModeNoneKey");
const CFStringRef kSecModeECBKey = CFSTR("SecModeECBKey");
const CFStringRef kSecModeCBCKey = CFSTR("SecModeCBCKey");
const CFStringRef kSecModeCFBKey = CFSTR("SecModeCFBKey");
const CFStringRef kSecModeOFBKey = CFSTR("SecModeOFBKey");
const CFStringRef kSecEncryptKey = CFSTR("SecEncryptKey");
const CFStringRef kSecPaddingKey = CFSTR("SecPaddingKey");
const CFStringRef kSecIVKey = CFSTR("SecIVKey");
const CFStringRef kSecEncryptionMode = CFSTR("SecEncryptionMode");
const CFStringRef kSecOAEPMessageLengthAttributeName = CFSTR("OAEPMessageLength");
const CFStringRef kSecOAEPEncodingParametersAttributeName = CFSTR("OAEPEncodingParameters");
const CFStringRef kSecOAEPMGF1DigestAlgorithmAttributeName = CFSTR("OAEPMGF1DigestAlgo");
const CFStringRef kSecKeyAttributeName = CFSTR("KEY");
const CFStringRef kSecSignatureAttributeName = CFSTR("Signature");
const CFStringRef kSecInputIsAttributeName = CFSTR("InputIs");
const CFStringRef kSecInputIsPlainText = CFSTR("PlainText");
const CFStringRef kSecInputIsDigest = CFSTR("Digest");
const CFStringRef kSecInputIsRaw = CFSTR("Raw");

/* CSSM codes from <Security/cssmerr.h>, as returned by the host transforms. */
#define CSSMERR_CSP_INVALID_ATTR_PADDING (-2147415748)
#define CSSMERR_CSP_INPUT_LENGTH_ERROR (-2147415807)
#define CSSMERR_CSP_INVALID_ATTR_MODE (-2147415698)
#define CSSMERR_CSP_INVALID_DATA (-2147415994)

#define OUT_ATTR CFSTR("B62Output")

enum { HASH_NONE = 0, HASH_MD5, HASH_SHA1, HASH_SHA224, HASH_SHA256, HASH_SHA384, HASH_SHA512 };

static CFErrorRef xf_err(CFIndex code) {
    return CFErrorCreate(kCFAllocatorDefault, kSecTransformErrorDomain, code, NULL);
}
static CFErrorRef os_err(CFIndex code) {
    return CFErrorCreate(kCFAllocatorDefault, CFSTR("NSOSStatusErrorDomain"), code, NULL);
}
static CFTypeRef attr_any(SecTransformImplementationRef ref, CFStringRef name) {
    return SecTransformCustomGetAttribute(ref, kSecTransformMetaAttributeValue, name);
}
static CFDataRef attr_data(SecTransformImplementationRef ref, CFStringRef name) {
    CFTypeRef v = attr_any(ref, name);
    return v && CFGetTypeID(v) == CFDataGetTypeID() ? (CFDataRef)v : NULL;
}
static CFStringRef attr_str(SecTransformImplementationRef ref, CFStringRef name) {
    CFTypeRef v = attr_any(ref, name);
    return v && CFGetTypeID(v) == CFStringGetTypeID() ? (CFStringRef)v : NULL;
}
static void store_out(SecTransformImplementationRef ref, CFTypeRef v) {
    SecTransformCustomSetAttribute(ref, kSecTransformMetaAttributeValue, OUT_ATTR, v);
}
static CFTypeRef take_out(SecTransformImplementationRef ref) {
    CFTypeRef v = SecTransformCustomGetAttribute(ref, kSecTransformMetaAttributeValue, OUT_ATTR);
    return v ? CFRetain(v) : NULL;
}

static int sel_hash(CFStringRef dtype, CFIndex dlen) {
    if (!dtype) return HASH_SHA1;
    if (CFEqual(dtype, kSecDigestMD5)) return HASH_MD5;
    if (CFEqual(dtype, kSecDigestSHA1)) return HASH_SHA1;
    if (CFEqual(dtype, kSecDigestSHA2)) {
        switch (dlen) {
        case 224: return HASH_SHA224;
        case 256: return HASH_SHA256;
        case 384: return HASH_SHA384;
        case 0: case 512: return HASH_SHA512;
        default: return HASH_NONE;
        }
    }
    return HASH_NONE;
}
static CFIndex hash_len(int h) {
    switch (h) {
    case HASH_MD5: return CC_MD5_DIGEST_LENGTH;
    case HASH_SHA1: return CC_SHA1_DIGEST_LENGTH;
    case HASH_SHA224: return CC_SHA224_DIGEST_LENGTH;
    case HASH_SHA256: return CC_SHA256_DIGEST_LENGTH;
    case HASH_SHA384: return CC_SHA384_DIGEST_LENGTH;
    case HASH_SHA512: return CC_SHA512_DIGEST_LENGTH;
    default: return 0;
    }
}
static void do_hash(int h, const void *p, size_t n, uint8_t *out) {
    switch (h) {
    case HASH_MD5: CC_MD5(p, (CC_LONG)n, out); break;
    case HASH_SHA1: CC_SHA1(p, (CC_LONG)n, out); break;
    case HASH_SHA224: CC_SHA224(p, (CC_LONG)n, out); break;
    case HASH_SHA256: CC_SHA256(p, (CC_LONG)n, out); break;
    case HASH_SHA384: CC_SHA384(p, (CC_LONG)n, out); break;
    case HASH_SHA512: CC_SHA512(p, (CC_LONG)n, out); break;
    default: break;
    }
}
static const uint8_t *digest_algid(int h, CFIndex *len) {
    static const uint8_t md5[] = {0x30,0x0c,0x06,0x08,0x2a,0x86,0x48,0x86,0xf7,0x0d,0x02,0x05,0x05,0x00};
    static const uint8_t sha1[] = {0x30,0x09,0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a,0x05,0x00};
    static const uint8_t sha224[] = {0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x04,0x05,0x00};
    static const uint8_t sha256[] = {0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00};
    static const uint8_t sha384[] = {0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00};
    static const uint8_t sha512[] = {0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03,0x05,0x00};
    switch (h) {
    case HASH_MD5: *len = (CFIndex)sizeof md5; return md5;
    case HASH_SHA1: *len = (CFIndex)sizeof sha1; return sha1;
    case HASH_SHA224: *len = (CFIndex)sizeof sha224; return sha224;
    case HASH_SHA256: *len = (CFIndex)sizeof sha256; return sha256;
    case HASH_SHA384: *len = (CFIndex)sizeof sha384; return sha384;
    case HASH_SHA512: *len = (CFIndex)sizeof sha512; return sha512;
    default: *len = 0; return NULL;
    }
}
static CFDataRef make_tbs(SecTransformImplementationRef ref, CFDataRef in, int *hash_out, CFDataRef *digest_out) {
    CFStringRef inputIs = attr_str(ref, kSecInputIsAttributeName);
    Boolean raw = inputIs && CFEqual(inputIs, kSecInputIsRaw);
    if (hash_out) *hash_out = HASH_NONE;
    if (raw) {
        CFDataRef c = CFDataCreateCopy(kCFAllocatorDefault, in);
        if (digest_out) *digest_out = c ? (CFDataRef)CFRetain(c) : NULL;
        return c;
    }
    CFIndex dlen = 0;
    CFNumberRef ln = (CFNumberRef)attr_any(ref, kSecDigestLengthAttribute);
    if (ln && CFGetTypeID(ln) == CFNumberGetTypeID()) CFNumberGetValue(ln, kCFNumberCFIndexType, &dlen);
    int h = sel_hash(attr_str(ref, kSecDigestTypeAttribute), dlen);
    if (h == HASH_NONE) return NULL;
    if (hash_out) *hash_out = h;
    uint8_t digest[CC_SHA512_DIGEST_LENGTH];
    const uint8_t *hbytes = CFDataGetBytePtr(in);
    CFIndex hlen = CFDataGetLength(in);
    if (!(inputIs && CFEqual(inputIs, kSecInputIsDigest))) {
        do_hash(h, hbytes, (size_t)hlen, digest);
        hbytes = digest;
        hlen = hash_len(h);
    }
    if (hlen > 120) return NULL;
    CFIndex alen = 0;
    const uint8_t *algid = digest_algid(h, &alen);
    if (!algid) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!out) return NULL;
    uint8_t hdr[2] = {0x30, (uint8_t)(alen + 2 + hlen)};
    CFDataAppendBytes(out, hdr, 2);
    CFDataAppendBytes(out, algid, alen);
    uint8_t oct[2] = {0x04, (uint8_t)hlen};
    CFDataAppendBytes(out, oct, 2);
    CFDataAppendBytes(out, hbytes, hlen);
    if (digest_out) *digest_out = CFDataCreate(kCFAllocatorDefault, hbytes, hlen);
    return out;
}

/* ---------------- encrypt / decrypt ---------------- */

static CFDataRef aes_crypt(Boolean encrypt, const uint8_t *key, size_t klen, Boolean ecb, Boolean pad,
                           const uint8_t *iv, CFDataRef in, CFIndex *err) {
    size_t inlen = (size_t)CFDataGetLength(in);
    size_t cap = inlen + 16;
    uint8_t *out = malloc(cap ? cap : 1);
    if (!out) return NULL;
    uint32_t opts = (ecb ? kCCOptionECBMode : 0) | (encrypt && pad ? kCCOptionPKCS7Padding : 0);
    size_t moved = 0;
    int rc = CCCrypt(encrypt ? kCCEncrypt : kCCDecrypt, kCCAlgorithmAES, opts, key, klen,
                     ecb ? NULL : iv, CFDataGetBytePtr(in), inlen, out, cap, &moved);
    if (rc != 0) { free(out); *err = CSSMERR_CSP_INVALID_DATA; return NULL; }
    size_t n = moved;
    if (!encrypt && pad) {
        if (n == 0 || out[n - 1] == 0 || out[n - 1] > 16 || (size_t)out[n - 1] > n) { free(out); *err = CSSMERR_CSP_INVALID_DATA; return NULL; }
        uint8_t p = out[n - 1];
        for (size_t i = 0; i < p; i++) if (out[n - 1 - i] != p) { free(out); *err = CSSMERR_CSP_INVALID_DATA; return NULL; }
        n -= p;
    }
    CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)n);
    free(out);
    return r;
}

static CFErrorRef crypt_run(SecTransformImplementationRef ref, Boolean encrypt) {
    SecKeyRef key = (SecKeyRef)attr_any(ref, kSecEncryptKey);
    CFDataRef in = attr_data(ref, kSecTransformInputAttributeName);
    if (!key) return xf_err(3);
    if (!in) return xf_err(14);
    const uint8_t *sym = NULL;
    size_t slen = SecKeyGetSymmetricKeyData(key, &sym);
    CFStringRef pad = attr_str(ref, kSecPaddingKey);
    if (slen) {
        CFStringRef mode = attr_str(ref, kSecEncryptionMode);
        Boolean ecb = mode && CFEqual(mode, kSecModeECBKey);
        if (mode && !ecb && !CFEqual(mode, kSecModeCBCKey)) return os_err(CSSMERR_CSP_INVALID_ATTR_MODE);
        Boolean usePad = !pad || CFEqual(pad, kSecPaddingPKCS7Key) || CFEqual(pad, kSecPaddingPKCS5Key);
        uint8_t iv[16] = {0};
        CFDataRef ivd = attr_data(ref, kSecIVKey);
        if (ivd) {
            if (CFDataGetLength(ivd) != 16) return os_err(CSSMERR_CSP_INVALID_ATTR_MODE);
            memcpy(iv, CFDataGetBytePtr(ivd), 16);
        }
        CFIndex err = 0;
        CFDataRef out = aes_crypt(encrypt, sym, slen, ecb, usePad, iv, in, &err);
        if (!out) return os_err(err);
        store_out(ref, out);
        CFRelease(out);
        return NULL;
    }
    if (encrypt) {
        if (pad && CFEqual(pad, kSecPaddingNoneKey)) return os_err(CSSMERR_CSP_INPUT_LENGTH_ERROR);
        if (pad && !CFEqual(pad, kSecPaddingOAEPKey)) return os_err(CSSMERR_CSP_INVALID_ATTR_PADDING);
        CFErrorRef e = NULL;
        CFDataRef out = SecKeyCreateEncryptedData(key, kSecKeyAlgorithmRSAEncryptionOAEPSHA1, in, &e);
        if (!out) {
            Boolean badClass = e && CFErrorGetCode(e) == -50;
            if (e) CFRelease(e);
            if (!badClass) return os_err(CSSMERR_CSP_INVALID_DATA);
            CFDictionaryRef ka = SecKeyCopyAttributes(key);
            CFTypeRef kt = ka ? CFDictionaryGetValue(ka, kSecAttrKeyType) : NULL;
            bool isEC = kt && CFGetTypeID(kt) == CFStringGetTypeID() && CFEqual(kt, kSecAttrKeyTypeEC);
            if (ka) CFRelease(ka);
            return isEC ? os_err(-2147415759) : xf_err(2);
        }
        store_out(ref, out);
        CFRelease(out);
        return NULL;
    }
    if (pad && CFEqual(pad, kSecPaddingPKCS1Key)) return os_err(CSSMERR_CSP_INVALID_ATTR_PADDING);
    CFErrorRef e = NULL;
    CFDataRef out = SecKeyCreateDecryptedData(key, kSecKeyAlgorithmRSAEncryptionOAEPSHA1, in, &e);
    if (!out) return e ? e : xf_err(2);
    store_out(ref, out);
    CFRelease(out);
    return NULL;
}

static SecTransformInstanceBlock crypt_factory(Boolean encrypt, SecTransformImplementationRef ref) {
    SecTransformInstanceBlock inst = ^{
        SecTransformSetTransformAction(ref, kSecTransformActionCanExecute, ^CFTypeRef(void) {
            return (CFTypeRef)crypt_run(ref, encrypt);
        });
        SecTransformSetDataAction(ref, kSecTransformActionProcessData, ^CFTypeRef(CFTypeRef v) {
            (void)v;
            return take_out(ref);
        });
        return (CFErrorRef)NULL;
    };
    return (SecTransformInstanceBlock)_Block_copy((const void *)inst);
}
static SecTransformInstanceBlock enc_factory(CFStringRef name, SecTransformRef t, SecTransformImplementationRef ref) {
    (void)name; (void)t;
    return crypt_factory(true, ref);
}
static SecTransformInstanceBlock dec_factory(CFStringRef name, SecTransformRef t, SecTransformImplementationRef ref) {
    (void)name; (void)t;
    return crypt_factory(false, ref);
}

static pthread_once_t encOnce = PTHREAD_ONCE_INIT, decOnce = PTHREAD_ONCE_INIT;
static void enc_register(void) { SecTransformRegister(CFSTR("Encrypt Transform"), enc_factory, NULL); }
static void dec_register(void) { SecTransformRegister(CFSTR("Decrypt Transform"), dec_factory, NULL); }

SecTransformRef SecEncryptTransformCreate(SecKeyRef keyRef, CFErrorRef *error) {
    if (error) *error = NULL;
    pthread_once(&encOnce, enc_register);
    SecTransformRef t = SecTransformCreate(CFSTR("Encrypt Transform"), error);
    if (t && keyRef) SecTransformSetAttribute(t, kSecEncryptKey, keyRef, NULL);
    return t;
}
SecTransformRef SecDecryptTransformCreate(SecKeyRef keyRef, CFErrorRef *error) {
    if (error) *error = NULL;
    pthread_once(&decOnce, dec_register);
    SecTransformRef t = SecTransformCreate(CFSTR("Decrypt Transform"), error);
    if (t && keyRef) SecTransformSetAttribute(t, kSecEncryptKey, keyRef, NULL);
    return t;
}
CFTypeID SecEncryptTransformGetTypeID(void) { return SecTransformGetTypeID(); }
CFTypeID SecDecryptTransformGetTypeID(void) { return SecTransformGetTypeID(); }

/* ---------------- sign / verify ---------------- */

static CFErrorRef sign_run(SecTransformImplementationRef ref, Boolean verify) {
    SecKeyRef key = (SecKeyRef)attr_any(ref, kSecKeyAttributeName);
    CFDataRef in = attr_data(ref, kSecTransformInputAttributeName);
    if (!key) return xf_err(14);
    if (!in) return xf_err(14);
    int h = HASH_NONE;
    CFDataRef digest = NULL;
    CFDataRef tbs = make_tbs(ref, in, &h, &digest);
    if (!tbs) return xf_err(6);
    CFErrorRef e = NULL;
    if (!verify) {
        CFDataRef sig = SecKeyCreateSignature(key, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw, tbs, &e);
        CFRelease(tbs);
        if (digest) CFRelease(digest);
        if (!sig) {
            /* The transform runs through CSSM on the host: a key that
             * cannot sign surfaces 0x80010912, not SecKey's -50 (B102
             * golden, EC public key). */
            if (e && (long)CFErrorGetCode(e) == -50) { CFRelease(e); return os_err(-2147415790); }
            return e ? e : xf_err(2);
        }
        store_out(ref, sig);
        CFRelease(sig);
        return NULL;
    }
    CFDataRef sig = attr_data(ref, kSecSignatureAttributeName);
    if (!sig) { CFRelease(tbs); if (digest) CFRelease(digest); return xf_err(14); }
    Boolean ok = false;
    if (digest && (h == HASH_SHA1 || h == HASH_SHA224 || h == HASH_SHA256 || h == HASH_SHA384 || h == HASH_SHA512)) {
        CFStringRef alg = h == HASH_SHA1 ? kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1 :
                          h == HASH_SHA224 ? kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224 :
                          h == HASH_SHA256 ? kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256 :
                          h == HASH_SHA384 ? kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384 :
                          kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512;
        ok = SecKeyVerifySignature(key, alg, digest, sig, &e);
    }
    if (e) { CFRelease(e); e = NULL; }
    if (digest) CFRelease(digest);
    CFRelease(tbs);
    store_out(ref, ok ? kCFBooleanTrue : kCFBooleanFalse);
    return NULL;
}
static SecTransformInstanceBlock sign_factory(CFStringRef name, SecTransformRef t, SecTransformImplementationRef ref) {
    (void)name; (void)t;
    SecTransformInstanceBlock inst = ^{
        SecTransformSetTransformAction(ref, kSecTransformActionCanExecute, ^CFTypeRef(void) {
            return (CFTypeRef)sign_run(ref, false);
        });
        SecTransformSetDataAction(ref, kSecTransformActionProcessData, ^CFTypeRef(CFTypeRef value) {
            (void)value;
            return take_out(ref);
        });
        return (CFErrorRef)NULL;
    };
    return (SecTransformInstanceBlock)_Block_copy((const void *)inst);
}
static SecTransformInstanceBlock verify_factory(CFStringRef name, SecTransformRef t, SecTransformImplementationRef ref) {
    (void)name; (void)t;
    SecTransformInstanceBlock inst = ^{
        SecTransformSetTransformAction(ref, kSecTransformActionCanExecute, ^CFTypeRef(void) {
            return (CFTypeRef)sign_run(ref, true);
        });
        SecTransformSetDataAction(ref, kSecTransformActionProcessData, ^CFTypeRef(CFTypeRef value) {
            (void)value;
            return take_out(ref);
        });
        return (CFErrorRef)NULL;
    };
    return (SecTransformInstanceBlock)_Block_copy((const void *)inst);
}
static pthread_once_t signOnce = PTHREAD_ONCE_INIT, verifyOnce = PTHREAD_ONCE_INIT;
static void sign_register(void) { SecTransformRegister(CFSTR("Sign Transform"), sign_factory, NULL); }
static void verify_register(void) { SecTransformRegister(CFSTR("Verify Transform"), verify_factory, NULL); }

SecTransformRef SecSignTransformCreate(SecKeyRef key, CFErrorRef *error) {
    if (error) *error = NULL;
    pthread_once(&signOnce, sign_register);
    SecTransformRef t = SecTransformCreate(CFSTR("Sign Transform"), error);
    if (t && key) SecTransformSetAttribute(t, kSecKeyAttributeName, key, NULL);
    return t;
}
SecTransformRef SecVerifyTransformCreate(SecKeyRef key, CFDataRef signature, CFErrorRef *error) {
    if (error) *error = NULL;
    pthread_once(&verifyOnce, verify_register);
    SecTransformRef t = SecTransformCreate(CFSTR("Verify Transform"), error);
    if (t && key) SecTransformSetAttribute(t, kSecKeyAttributeName, key, NULL);
    if (t && signature) SecTransformSetAttribute(t, kSecSignatureAttributeName, signature, NULL);
    return t;
}
