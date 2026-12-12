#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <pthread.h>

#define ERR_PARAM -50
#define ERR_UNIMPL -4
#define ERR_NOT_FOUND -25300
#define KEY_MAGIC 0x5ec00011u
#define ID_MAGIC 0x5ec00012u

struct __SecKey {
    SecRuntimeBase base;
    uint32_t magic;
    int kind;
    uint8_t *n;
    CFIndex nLen;
    uint8_t *e;
    CFIndex eLen;
    int ecCurve;
    uint8_t *ecX;
    uint8_t *ecY;
    CFIndex ecCoordLen;
};

struct __SecIdentity {
    SecRuntimeBase base;
    uint32_t magic;
    SecCertificateRef cert;
    SecKeyRef key;
};

static CFTypeID keyTypeID = 0, identityTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;

static uint8_t *dupb(const uint8_t *p, CFIndex n) {
    uint8_t *r = malloc(n ? n : 1);
    if (r && n) memcpy(r, p, n);
    return r;
}

static void key_finalize(CFTypeRef cf) {
    struct __SecKey *k = (struct __SecKey *)cf;
    free(k->n); free(k->e); free(k->ecX); free(k->ecY);
}

static void identity_finalize(CFTypeRef cf) {
    struct __SecIdentity *id = (struct __SecIdentity *)cf;
    if (id->cert) CFRelease(id->cert);
    if (id->key) CFRelease(id->key);
}

static void register_types(void) {
    static const SecRuntimeClass keyClass = {0, "SecKey", NULL, NULL, key_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass idClass = {0, "SecIdentity", NULL, NULL, identity_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    keyTypeID = _CFRuntimeRegisterClass(&keyClass);
    identityTypeID = _CFRuntimeRegisterClass(&idClass);
}

static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecKeyGetTypeID(void) { ensure_types(); return keyTypeID; }
CFTypeID SecIdentityGetTypeID(void) { ensure_types(); return identityTypeID; }

static bool is_key_obj(CFTypeRef o) {
    if (!o) return false;
    if (((struct __SecKey *)o)->magic == KEY_MAGIC) return true;
    return CFGetTypeID(o) == SecKeyGetTypeID();
}

static SecKeyRef key_new(void) {
    ensure_types();
    SecKeyRef k = (SecKeyRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, keyTypeID, sizeof(struct __SecKey) - sizeof(SecRuntimeBase), NULL);
    if (k) k->magic = KEY_MAGIC;
    return k;
}

SecKeyRef sec_key_create_from_cert(SecCertificateRef cert) {
    if (!cert) return NULL;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    if (cert->spkiType == 1 && cert->rsaN && cert->rsaE) {
        k->kind = 1;
        k->n = dupb(cert->rsaN, cert->rsaNLen); k->nLen = cert->rsaNLen;
        k->e = dupb(cert->rsaE, cert->rsaELen); k->eLen = cert->rsaELen;
        if (!k->n || !k->e) { CFRelease(k); return NULL; }
        return k;
    }
    if (cert->spkiType == 2 && cert->ecCurve && cert->ecX && cert->ecY) {
        k->kind = 2;
        k->ecCurve = cert->ecCurve;
        k->ecCoordLen = cert->ecCoordLen;
        k->ecX = dupb(cert->ecX, cert->ecCoordLen);
        k->ecY = dupb(cert->ecY, cert->ecCoordLen);
        if (!k->ecX || !k->ecY) { CFRelease(k); return NULL; }
        return k;
    }
    CFRelease(k);
    return NULL;
}

SecKeyRef SecCertificateCopyKey(SecCertificateRef cert) {
    return sec_key_create_from_cert(cert);
}

SecKeyRef SecCertificateCopyPublicKey(SecCertificateRef cert) {
    return sec_key_create_from_cert(cert);
}

OSStatus SecCertificateCopyPublicKeyLegacy(SecCertificateRef cert, SecKeyRef *key) __asm__("_SecCertificateCopyPublicKey$LEGACYMAC");
OSStatus SecCertificateCopyPublicKeyLegacy(SecCertificateRef cert, SecKeyRef *key) {
    if (!key) return ERR_PARAM;
    *key = sec_key_create_from_cert(cert);
    return *key ? 0 : ERR_PARAM;
}

SecKeyRef SecTrustCopyPublicKey(SecTrustRef trust) {
    if (!trust) return NULL;
    SecCertificateRef leaf = SecTrustGetCertificateAtIndex(trust, 0);
    return leaf ? sec_key_create_from_cert(leaf) : NULL;
}

SecKeyRef SecTrustCopyKey(SecTrustRef trust) {
    return SecTrustCopyPublicKey(trust);
}

static void der_len(uint8_t *buf, CFIndex *pos, CFIndex len) {
    if (len < 128) {
        buf[(*pos)++] = (uint8_t)len;
    } else if (len < 256) {
        buf[(*pos)++] = 0x81; buf[(*pos)++] = (uint8_t)len;
    } else {
        buf[(*pos)++] = 0x82; buf[(*pos)++] = (uint8_t)(len >> 8); buf[(*pos)++] = (uint8_t)len;
    }
}

CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind == 1) {
        CFIndex nbytes = k->nLen + ((k->nLen && k->n[0] & 0x80) ? 1 : 0);
        CFIndex ebytes = k->eLen + ((k->eLen && k->e[0] & 0x80) ? 1 : 0);
        CFIndex content = (2 + 3) + nbytes + (2 + 3) + ebytes;
        CFIndex total = content + 4;
        uint8_t *buf = malloc(total);
        if (!buf) return NULL;
        CFIndex pos = 0;
        buf[pos++] = 0x30;
        der_len(buf, &pos, content);
        buf[pos++] = 0x02;
        der_len(buf, &pos, nbytes);
        if (nbytes > k->nLen) buf[pos++] = 0x00;
        memcpy(buf + pos, k->n, k->nLen); pos += k->nLen;
        buf[pos++] = 0x02;
        der_len(buf, &pos, ebytes);
        if (ebytes > k->eLen) buf[pos++] = 0x00;
        memcpy(buf + pos, k->e, k->eLen); pos += k->eLen;
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, pos);
        free(buf);
        return d;
    }
    if (k->kind == 2) {
        CFIndex total = 1 + 2 * k->ecCoordLen;
        uint8_t *buf = malloc(total);
        if (!buf) return NULL;
        buf[0] = 0x04;
        memcpy(buf + 1, k->ecX, k->ecCoordLen);
        memcpy(buf + 1 + k->ecCoordLen, k->ecY, k->ecCoordLen);
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, total);
        free(buf);
        return d;
    }
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return NULL;
}

OSStatus SecIdentityCreateWithCertificate(CFTypeRef keychainOrArray, SecCertificateRef cert, SecIdentityRef *identity) {
    (void)keychainOrArray;
    if (!cert || !identity) return ERR_PARAM;
    ensure_types();
    SecIdentityRef id = (SecIdentityRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, identityTypeID, sizeof(struct __SecIdentity) - sizeof(SecRuntimeBase), NULL);
    if (!id) return ERR_PARAM;
    id->magic = ID_MAGIC;
    id->cert = (SecCertificateRef)CFRetain(cert);
    id->key = NULL;
    *identity = id;
    return 0;
}

OSStatus SecIdentityCopyCertificate(SecIdentityRef identity, SecCertificateRef *cert) {
    if (!identity || !cert) return ERR_PARAM;
    if (((struct __SecIdentity *)identity)->magic != ID_MAGIC && CFGetTypeID(identity) != SecIdentityGetTypeID()) return ERR_PARAM;
    struct __SecIdentity *id = (struct __SecIdentity *)identity;
    if (!id->cert) { *cert = NULL; return ERR_NOT_FOUND; }
    *cert = (SecCertificateRef)CFRetain(id->cert);
    return 0;
}

OSStatus SecIdentityCopyPrivateKey(SecIdentityRef identity, SecKeyRef *key) {
    if (!identity || !key) return ERR_PARAM;
    struct __SecIdentity *id = (struct __SecIdentity *)identity;
    if (id->key) { *key = (SecKeyRef)CFRetain(id->key); return 0; }
    *key = NULL;
    return ERR_NOT_FOUND;
}

SecCertificateRef sec_identity_cert(SecIdentityRef identity) {
    if (!identity) return NULL;
    struct __SecIdentity *id = (struct __SecIdentity *)identity;
    return id->magic == ID_MAGIC ? id->cert : NULL;
}

static CFMutableArrayRef keychainStore = NULL;

static CFStringRef dict_string(CFDictionaryRef d, CFStringRef key) {
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) return NULL;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) return (CFStringRef)v;
    return NULL;
}

static bool str_eq(CFStringRef a, CFStringRef b) {
    if (!a || !b) return a == b;
    return CFStringCompare(a, b, 0) == kCFCompareEqualTo;
}

OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result) {
    if (!attributes) return ERR_PARAM;
    if (!keychainStore) keychainStore = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!keychainStore) return ERR_PARAM;
    CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, attributes);
    if (!copy) return ERR_PARAM;
    CFArrayAppendValue(keychainStore, copy);
    CFRelease(copy);
    if (result) *result = (CFTypeRef)CFRetain(copy);
    return 0;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result) {
    if (!query || !result) return ERR_PARAM;
    *result = NULL;
    if (keychainStore) {
        CFIndex n = CFArrayGetCount(keychainStore);
        CFStringRef qclass = dict_string(query, kSecClass);
        CFStringRef qlabel = dict_string(query, kSecAttrLabel);
        for (CFIndex i = 0; i < n; i++) {
            CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(keychainStore, i);
            if (qclass && !str_eq(dict_string(item, kSecClass), qclass)) continue;
            if (qlabel && !str_eq(dict_string(item, kSecAttrLabel), qlabel)) continue;
            if (CFDictionaryGetValue(query, kSecReturnRef)) {
                CFTypeRef v = CFDictionaryGetValue(item, kSecValueRef);
                *result = v ? (CFTypeRef)CFRetain(v) : (CFTypeRef)CFRetain(item);
                return 0;
            }
            if (CFDictionaryGetValue(query, kSecReturnAttributes)) {
                *result = (CFTypeRef)CFDictionaryCreateCopy(kCFAllocatorDefault, item);
                return 0;
            }
            *result = (CFTypeRef)CFRetain(item);
            return 0;
        }
    }
    return ERR_NOT_FOUND;
}

OSStatus SecItemDelete(CFDictionaryRef query) {
    if (!query) return ERR_PARAM;
    if (!keychainStore) return ERR_NOT_FOUND;
    CFStringRef qlabel = dict_string(query, kSecAttrLabel);
    CFIndex n = CFArrayGetCount(keychainStore);
    for (CFIndex i = n - 1; i >= 0; i--) {
        CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(keychainStore, i);
        if (!qlabel || str_eq(dict_string(item, kSecAttrLabel), qlabel)) {
            CFArrayRemoveValueAtIndex(keychainStore, i);
            return 0;
        }
    }
    return ERR_NOT_FOUND;
}

OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef changes) {
    if (!query || !changes) return ERR_PARAM;
    sec_unimpl_once("SecItemUpdate in-memory store");
    return ERR_UNIMPL;
}

OSStatus SecItemImport(CFDataRef data, SecExternalFormat inputFormat, SecItemImportExportKeyParameters *keyParams, CFTypeRef *outItems) {
    (void)data; (void)inputFormat; (void)keyParams; (void)outItems;
    sec_unimpl_once("SecItemImport PKCS12");
    return ERR_UNIMPL;
}

OSStatus SecItemExport(CFTypeRef query, CFDataRef *data, void *a3, void *a4) {
    (void)query; (void)data; (void)a3; (void)a4;
    sec_unimpl_once("SecItemExport");
    return ERR_UNIMPL;
}

CFStringRef SecCertificateCopyLongDescription(SecCertificateRef cert) {
    if (!cert) return NULL;
    return SecCertificateCopySubjectSummary(cert);
}
