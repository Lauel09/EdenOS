#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdio.h>
#include <Block.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA224(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);

#define ERR_PARAM -50
#define ERR_UNIMPL -4
#define ERR_NOT_FOUND -25300
#define KEY_MAGIC 0x5ec00011u
#define ID_MAGIC 0x5ec00012u
#define HASH_SHA224_CODE 10

struct __SecKey {
    SecRuntimeBase base;
    uint32_t magic;
    int kind;
    int keyClass;
    uint8_t *n;
    CFIndex nLen;
    uint8_t *e;
    CFIndex eLen;
    uint8_t *d;
    CFIndex dLen;
    uint8_t *p;
    CFIndex pLen;
    uint8_t *q;
    CFIndex qLen;
    int ecCurve;
    uint8_t *ecX;
    uint8_t *ecY;
    CFIndex ecCoordLen;
    uint8_t *ecPriv;
    uint8_t *edPub;
    uint8_t *edPriv;
    CFIndex edLen;
    uint8_t *symKey;
    CFIndex symLen;
    int symBits;
    int symAlg;
    bool symFromData;
    bool permanent;
    bool fromCert;
    bool ecGenerated;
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
    if (k->d && k->dLen > 0) OPENSSL_cleanse(k->d, (size_t)k->dLen);
    if (k->ecPriv && k->ecCoordLen > 0) OPENSSL_cleanse(k->ecPriv, (size_t)k->ecCoordLen);
    if (k->edPriv && k->edLen > 0) OPENSSL_cleanse(k->edPriv, (size_t)k->edLen);
    if (k->symKey && k->symLen > 0) OPENSSL_cleanse(k->symKey, (size_t)k->symLen);
    free(k->n); free(k->e); free(k->d); free(k->p); free(k->q);
    free(k->ecX); free(k->ecY); free(k->ecPriv);
    free(k->edPub); free(k->edPriv); free(k->symKey);
}

static Boolean key_equal(CFTypeRef a, CFTypeRef b) {
    if (a == b) return true;
    struct __SecKey *x = (struct __SecKey *)a, *y = (struct __SecKey *)b;
    if (x->kind != y->kind || x->keyClass != y->keyClass) return false;
    if (x->kind == 1) {
        if (x->nLen != y->nLen || x->eLen != y->eLen || x->dLen != y->dLen) return false;
        if (x->nLen && memcmp(x->n, y->n, (size_t)x->nLen)) return false;
        if (x->eLen && memcmp(x->e, y->e, (size_t)x->eLen)) return false;
        if (x->dLen && memcmp(x->d, y->d, (size_t)x->dLen)) return false;
        return true;
    }
    if (x->kind == 2) {
        if (x->ecCurve != y->ecCurve || x->ecCoordLen != y->ecCoordLen) return false;
        if (x->ecCoordLen && (memcmp(x->ecX, y->ecX, (size_t)x->ecCoordLen) || memcmp(x->ecY, y->ecY, (size_t)x->ecCoordLen))) return false;
        if ((x->ecPriv == NULL) != (y->ecPriv == NULL)) return false;
        if (x->ecPriv && memcmp(x->ecPriv, y->ecPriv, (size_t)x->ecCoordLen)) return false;
        return true;
    }
    if (x->kind == 3) {
        if (x->symLen != y->symLen || x->symAlg != y->symAlg) return false;
        return !x->symLen || memcmp(x->symKey, y->symKey, (size_t)x->symLen) == 0;
    }
    if (x->kind == 4 || x->kind == 5) {
        if (x->edLen != y->edLen) return false;
        if (x->edLen && x->edPub && y->edPub && memcmp(x->edPub, y->edPub, (size_t)x->edLen)) return false;
        if ((x->edPriv == NULL) != (y->edPriv == NULL)) return false;
        if (x->edPriv && memcmp(x->edPriv, y->edPriv, (size_t)x->edLen)) return false;
        return true;
    }
    return false;
}

static CFHashCode key_hash(CFTypeRef cf) {
    struct __SecKey *k = (struct __SecKey *)cf;
    CFHashCode h = (CFHashCode)(k->kind * 131 + k->keyClass);
    const uint8_t *p = NULL; CFIndex n = 0;
    if (k->kind == 1) { p = k->n; n = k->nLen; }
    else if (k->kind == 2) { p = k->ecX; n = k->ecCoordLen; }
    else if (k->kind == 3) { p = k->symKey; n = k->symLen; }
    else if (k->kind == 4 || k->kind == 5) { p = k->edPub; n = k->edLen; }
    for (CFIndex i = 0; p && i < n; i++) h = h * 131 + p[i];
    return h;
}

static void identity_finalize(CFTypeRef cf) {
    struct __SecIdentity *id = (struct __SecIdentity *)cf;
    if (id->cert) CFRelease(id->cert);
    if (id->key) CFRelease(id->key);
}

static void register_types(void) {
    static const SecRuntimeClass keyClass = {0, "SecKey", NULL, NULL, key_finalize, key_equal, key_hash, NULL, NULL, NULL, NULL, 0};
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

static SecKeyRef key_copy_public_inner(struct __SecKey *src) {
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->permanent = src->permanent;
    k->fromCert = src->fromCert;
    if (src->kind == 1 && src->n && src->e) {
        k->kind = 1;
        k->n = dupb(src->n, src->nLen); k->nLen = src->nLen;
        k->e = dupb(src->e, src->eLen); k->eLen = src->eLen;
        if (!k->n || !k->e) { CFRelease(k); return NULL; }
        return k;
    }
    if (src->kind == 2 && src->ecCurve && src->ecX && src->ecY) {
        k->kind = 2;
        k->ecCurve = src->ecCurve;
        k->ecCoordLen = src->ecCoordLen;
        k->ecGenerated = src->ecGenerated;
        k->ecX = dupb(src->ecX, src->ecCoordLen);
        k->ecY = dupb(src->ecY, src->ecCoordLen);
        if (!k->ecX || !k->ecY) { CFRelease(k); return NULL; }
        return k;
    }
    if ((src->kind == 4 || src->kind == 5) && src->edPub && src->edLen == 32) {
        k->kind = src->kind;
        k->keyClass = 0;
        k->edLen = 32;
        k->edPub = dupb(src->edPub, 32);
        if (!k->edPub) { CFRelease(k); return NULL; }
        return k;
    }
    CFRelease(k);
    return NULL;
}

SecKeyRef sec_key_create_from_cert(SecCertificateRef cert) {
    if (!cert) return NULL;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->fromCert = true;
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

SecKeyRef SecCertificateCopyPublicKey_ios(SecCertificateRef cert) {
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
    if (!trust) return NULL;
    SecCertificateRef leaf = SecTrustGetCertificateAtIndex(trust, 0);
    return leaf ? sec_key_create_from_cert(leaf) : NULL;
}

SecKeyRef SecKeyCopyPublicKey(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    /* Apple returns the same object when the key already is public. */
    if ((k->kind == 1 && !k->d) || (k->kind == 2 && !k->ecPriv) ||
        ((k->kind == 4 || k->kind == 5) && !k->edPriv)) return (SecKeyRef)CFRetain(key);
    return key_copy_public_inner(k);
}

CFIndex SecKeyGetAlgorithmId(SecKeyRef key) {
    if (!is_key_obj(key)) return 0;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind == 1) return 1;
    if (k->kind == 2) return 3;
    return 0;
}

size_t SecKeyGetSize(SecKeyRef key, uint32_t whichSize) {
    size_t result = SecKeyGetBlockSize(key);
    if (whichSize == 0 || whichSize == 10) whichSize = 10;
    if (SecKeyGetAlgorithmId(key) == 3) {
        switch (whichSize) {
            case 2: result = 0; break;
            case 1: result = (result >= 66 ? 9 : 8) + 2 * result; break;
            case 10: if (result >= 66) return 521; break;
        }
    }
    if (whichSize == 10) result *= 8;
    return result;
}

SecKeyRef SecKeyCreatePublicFromPrivate(SecKeyRef privateKey) {
    return SecKeyCopyPublicKey(privateKey);
}

SecKeyRef SecKeyCreateDuplicate(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *src = (struct __SecKey *)key;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    struct __SecKey *dst = (struct __SecKey *)k;
    dst->kind = src->kind;
    dst->keyClass = src->keyClass;
    dst->permanent = src->permanent;
    dst->ecCurve = src->ecCurve;
    dst->ecCoordLen = src->ecCoordLen;
    dst->ecGenerated = src->ecGenerated;
    if (src->n) { dst->n = dupb(src->n, src->nLen); dst->nLen = src->nLen; }
    if (src->e) { dst->e = dupb(src->e, src->eLen); dst->eLen = src->eLen; }
    if (src->d) { dst->d = dupb(src->d, src->dLen); dst->dLen = src->dLen; }
    if (src->p) { dst->p = dupb(src->p, src->pLen); dst->pLen = src->pLen; }
    if (src->q) { dst->q = dupb(src->q, src->qLen); dst->qLen = src->qLen; }
    if (src->ecX) { dst->ecX = dupb(src->ecX, src->ecCoordLen); }
    if (src->ecY) { dst->ecY = dupb(src->ecY, src->ecCoordLen); }
    if (src->ecPriv) { dst->ecPriv = dupb(src->ecPriv, src->ecCoordLen); }
    dst->edLen = src->edLen;
    if (src->edPub) { dst->edPub = dupb(src->edPub, src->edLen); }
    if (src->edPriv) { dst->edPriv = dupb(src->edPriv, src->edLen); }
    return k;
}

void *SecKeyCopyPrivateKey(void *a1) { (void)a1; sec_unimpl_once("SecKeyCopyPrivateKey"); return NULL; }

static CFIndex der_len_size(CFIndex len) {
    if (len < 128) return 1;
    if (len < 256) return 2;
    if (len < 65536) return 3;
    return 4;
}
static void der_write_len(uint8_t *buf, CFIndex *pos, CFIndex len) {
    if (len < 128) {
        buf[(*pos)++] = (uint8_t)len;
    } else if (len < 256) {
        buf[(*pos)++] = 0x81; buf[(*pos)++] = (uint8_t)len;
    } else if (len < 65536) {
        buf[(*pos)++] = 0x82; buf[(*pos)++] = (uint8_t)(len >> 8); buf[(*pos)++] = (uint8_t)len;
    } else {
        buf[(*pos)++] = 0x83; buf[(*pos)++] = (uint8_t)(len >> 16); buf[(*pos)++] = (uint8_t)(len >> 8); buf[(*pos)++] = (uint8_t)len;
    }
}
static CFIndex der_int_body_len(const uint8_t *b, CFIndex len) {
    CFIndex r = len + ((len > 0 && (b[0] & 0x80)) ? 1 : 0);
    return r;
}
static void der_write_int(uint8_t *buf, CFIndex *pos, const uint8_t *b, CFIndex len) {
    buf[(*pos)++] = 0x02;
    der_write_len(buf, pos, der_int_body_len(b, len));
    if (len > 0 && (b[0] & 0x80)) buf[(*pos)++] = 0x00;
    if (len > 0) { memcpy(buf + *pos, b, len); *pos += len; }
}
static void der_write_int_u32(uint8_t *buf, CFIndex *pos, uint32_t v) {
    uint8_t tmp[4];
    int n = 0;
    uint32_t x = v;
    do { tmp[3 - n++] = (uint8_t)x; x >>= 8; } while (x);
    der_write_int(buf, pos, tmp + (4 - n), n);
}

CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind == 1 && k->keyClass == 1 && k->d) {
        static const uint8_t zero1[] = {0};
        uint8_t dp[512], dq[512], qinv[512];
        const uint8_t *dpp = zero1, *dqp = zero1, *qiv = zero1;
        CFIndex dplen = 1, dqlen = 1, qivlen = 1;
        uint8_t dpbuf[512], dqbuf[512], qibuf[512];
        if (k->p && k->q && k->pLen <= 512 && k->qLen <= 512) {
            sec_rsa_crt(k->p, k->pLen, k->q, k->qLen, k->d, k->dLen, dpbuf, dqbuf, qibuf);
            dpp = dpbuf; dqp = dqbuf; qiv = qibuf;
            dplen = k->pLen; dqlen = k->qLen; qivlen = k->pLen;
        }
        (void)dp; (void)dq; (void)qinv;
        CFIndex content = 0;
        content += der_len_size(1) + 1 + 1;
        content += der_len_size(der_int_body_len(k->n, k->nLen)) + 1 + der_int_body_len(k->n, k->nLen);
        content += der_len_size(der_int_body_len(k->e, k->eLen)) + 1 + der_int_body_len(k->e, k->eLen);
        content += der_len_size(der_int_body_len(k->d, k->dLen)) + 1 + der_int_body_len(k->d, k->dLen);
        const uint8_t *pp = k->p ? k->p : zero1; CFIndex plen2 = k->p ? k->pLen : 1;
        const uint8_t *qq = k->q ? k->q : zero1; CFIndex qlen2 = k->q ? k->qLen : 1;
        content += der_len_size(der_int_body_len(pp, plen2)) + 1 + der_int_body_len(pp, plen2);
        content += der_len_size(der_int_body_len(qq, qlen2)) + 1 + der_int_body_len(qq, qlen2);
        content += der_len_size(der_int_body_len(dpp, dplen)) + 1 + der_int_body_len(dpp, dplen);
        content += der_len_size(der_int_body_len(dqp, dqlen)) + 1 + der_int_body_len(dqp, dqlen);
        content += der_len_size(der_int_body_len(qiv, qivlen)) + 1 + der_int_body_len(qiv, qivlen);
        CFIndex total = content + 1 + der_len_size(content);
        uint8_t *buf = malloc(total);
        if (!buf) return NULL;
        CFIndex pos = 0;
        buf[pos++] = 0x30;
        der_write_len(buf, &pos, content);
        der_write_int_u32(buf, &pos, 0);
        der_write_int(buf, &pos, k->n, k->nLen);
        der_write_int(buf, &pos, k->e, k->eLen);
        der_write_int(buf, &pos, k->d, k->dLen);
        der_write_int(buf, &pos, pp, plen2);
        der_write_int(buf, &pos, qq, qlen2);
        der_write_int(buf, &pos, dpp, dplen);
        der_write_int(buf, &pos, dqp, dqlen);
        der_write_int(buf, &pos, qiv, qivlen);
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, pos);
        free(buf);
        return d;
    }
    if (k->kind == 1) {
        CFIndex nbytes = k->nLen + ((k->nLen && k->n[0] & 0x80) ? 1 : 0);
        CFIndex ebytes = k->eLen + ((k->eLen && k->e[0] & 0x80) ? 1 : 0);
        CFIndex content = (1 + der_len_size(nbytes)) + nbytes + (1 + der_len_size(ebytes)) + ebytes;
        CFIndex total = content + 1 + der_len_size(content);
        uint8_t *buf = malloc(total);
        if (!buf) return NULL;
        CFIndex pos = 0;
        buf[pos++] = 0x30;
        der_write_len(buf, &pos, content);
        buf[pos++] = 0x02;
        der_write_len(buf, &pos, nbytes);
        if (nbytes > k->nLen) buf[pos++] = 0x00;
        memcpy(buf + pos, k->n, k->nLen); pos += k->nLen;
        buf[pos++] = 0x02;
        der_write_len(buf, &pos, ebytes);
        if (ebytes > k->eLen) buf[pos++] = 0x00;
        memcpy(buf + pos, k->e, k->eLen); pos += k->eLen;
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, pos);
        free(buf);
        return d;
    }
    if (k->kind == 2) {
        CFIndex extra = (k->keyClass == 1 && k->ecPriv) ? k->ecCoordLen : 0;
        CFIndex total = 1 + 2 * k->ecCoordLen + extra;
        uint8_t *buf = malloc(total);
        if (!buf) return NULL;
        buf[0] = 0x04;
        memcpy(buf + 1, k->ecX, k->ecCoordLen);
        memcpy(buf + 1 + k->ecCoordLen, k->ecY, k->ecCoordLen);
        if (extra) memcpy(buf + 1 + 2 * k->ecCoordLen, k->ecPriv, k->ecCoordLen);
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, total);
        free(buf);
        return d;
    }
    if (k->kind == 4 || k->kind == 5) {
        if (k->keyClass == 1 && k->edPriv && k->edLen == 32) {
            return CFDataCreate(kCFAllocatorDefault, k->edPriv, 32);
        }
        if (k->edPub && k->edLen == 32) {
            return CFDataCreate(kCFAllocatorDefault, k->edPub, 32);
        }
    }
    if (k->kind == 3) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67747, NULL);
        return NULL;
    }
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return NULL;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result);

static bool key_matches_cert(SecKeyRef key, SecCertificateRef cert);
static CFMutableArrayRef key_registry(void) {
    static CFMutableArrayRef reg = NULL;
    if (!reg) reg = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    return reg;
}

static void key_registry_add(SecKeyRef key) {
    CFMutableArrayRef reg = key_registry();
    if (reg && key) CFArrayAppendValue(reg, key);
}

bool sec_key_registry_find_matching(SecCertificateRef cert, SecKeyRef *outKey) {
    if (!cert || !outKey) return false;
    *outKey = NULL;
    CFMutableArrayRef reg = key_registry();
    if (!reg) return false;
    for (CFIndex i = 0; i < CFArrayGetCount(reg); i++) {
        SecKeyRef k = (SecKeyRef)CFArrayGetValueAtIndex(reg, i);
        if (k && key_matches_cert(k, cert)) { *outKey = (SecKeyRef)CFRetain(k); return true; }
    }
    return false;
}

static SecIdentityRef identity_new(SecCertificateRef cert, SecKeyRef key) {
    ensure_types();
    SecIdentityRef id = (SecIdentityRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, identityTypeID, sizeof(struct __SecIdentity) - sizeof(SecRuntimeBase), NULL);
    if (!id) return NULL;
    id->magic = ID_MAGIC;
    id->cert = cert ? (SecCertificateRef)CFRetain(cert) : NULL;
    id->key = key ? (SecKeyRef)CFRetain(key) : NULL;
    return id;
}

static bool key_matches_cert(SecKeyRef key, SecCertificateRef cert) {
    if (!key || !cert || !is_key_obj(key)) return false;
    SecKeyRef pub = SecKeyCopyPublicKey(key);
    SecKeyRef cpub = SecCertificateCopyPublicKey(cert);
    CFErrorRef e1 = NULL, e2 = NULL;
    CFDataRef d1 = pub ? SecKeyCopyExternalRepresentation(pub, &e1) : NULL;
    CFDataRef d2 = cpub ? SecKeyCopyExternalRepresentation(cpub, &e2) : NULL;
    bool eq = d1 && d2 && CFDataGetLength(d1) == CFDataGetLength(d2) && CFDataGetLength(d1) > 0 &&
              memcmp(CFDataGetBytePtr(d1), CFDataGetBytePtr(d2), CFDataGetLength(d1)) == 0;
    if (d1) CFRelease(d1);
    if (d2) CFRelease(d2);
    if (pub) CFRelease(pub);
    if (cpub) CFRelease(cpub);
    if (e1) CFRelease(e1);
    if (e2) CFRelease(e2);
    return eq;
}

SecIdentityRef SecIdentityCreate(CFAllocatorRef allocator, SecCertificateRef certificate, SecKeyRef privateKey) {
    (void)allocator;
    if (!certificate || !privateKey) return NULL;
    if (!key_matches_cert(privateKey, certificate)) return NULL;
    return identity_new(certificate, privateKey);
}

OSStatus SecIdentityCreateWithCertificate(CFTypeRef keychainOrArray, SecCertificateRef cert, SecIdentityRef *identity) {
    if (!identity) return ERR_PARAM;
    *identity = NULL;
    if (!cert) return -25304;
    (void)keychainOrArray;
    {
        SecKeyRef regKey = NULL;
        if (sec_key_registry_find_matching(cert, &regKey)) {
            SecIdentityRef id = identity_new(cert, regKey);
            CFRelease(regKey);
            if (!id) return ERR_PARAM;
            *identity = id;
            return 0;
        }
    }
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!q) return ERR_PARAM;
    CFDictionarySetValue(q, kSecClass, kSecClassKey);
    CFDictionarySetValue(q, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll);
    CFTypeRef result = NULL;
    OSStatus st = SecItemCopyMatching(q, &result);
    CFRelease(q);
    if (st != 0 || !result) return ERR_NOT_FOUND;
    SecKeyRef found = NULL;
    if (CFGetTypeID(result) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)result);
        for (CFIndex i = 0; i < n && !found; i++) {
            CFTypeRef item = CFArrayGetValueAtIndex((CFArrayRef)result, i);
            if (item && is_key_obj(item) && key_matches_cert((SecKeyRef)item, cert)) found = (SecKeyRef)CFRetain(item);
        }
    } else if (is_key_obj(result) && key_matches_cert((SecKeyRef)result, cert)) {
        found = (SecKeyRef)CFRetain(result);
    }
    CFRelease(result);
    if (!found) return ERR_NOT_FOUND;
    SecIdentityRef id = identity_new(cert, found);
    CFRelease(found);
    if (!id) return ERR_PARAM;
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

CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef alloc, SecCertificateRef cert, CFErrorRef *error) {
    (void)alloc;
    if (error) *error = NULL;
    if (!cert) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -25304, NULL);
        return NULL;
    }
    return SecCertificateCopySubjectSummary(cert);
}

CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef alloc, SecCertificateRef cert, CFErrorRef *error) {
    return SecCertificateCopyLongDescription(alloc, cert, error);
}

static bool der_read_len(const uint8_t **pp, const uint8_t *end, CFIndex *len) {
    const uint8_t *p = *pp;
    if (p >= end) return false;
    uint8_t b = *p++;
    if (b < 0x80) { *len = b; *pp = p; return true; }
    int n = b & 0x7f;
    if (n == 0 || n > 3 || p + n > end) return false;
    CFIndex v = 0;
    for (int i = 0; i < n; i++) v = (v << 8) | *p++;
    *len = v; *pp = p; return true;
}
static bool der_read_tlv(const uint8_t **pp, const uint8_t *end, int tag, const uint8_t **content, CFIndex *clen, const uint8_t **whole) {
    const uint8_t *p = *pp;
    const uint8_t *start = p;
    if (p >= end || *p++ != (uint8_t)tag) return false;
    CFIndex len = 0;
    if (!der_read_len(&p, end, &len) || p + len > end) return false;
    *content = p; *clen = len;
    if (whole) *whole = start;
    *pp = p + len;
    return true;
}
static void strip_lead0(const uint8_t **p, CFIndex *len) {
    while (*len > 1 && (*p)[0] == 0) { (*p)++; (*len)--; }
}

static SecKeyRef parse_rsa_public_der(const uint8_t *data, CFIndex len) {
    const uint8_t *p = data, *end = data + len, *ct;
    CFIndex cl;
    if (!der_read_tlv(&p, end, 0x30, &ct, &cl, NULL)) return NULL;
    const uint8_t *q = ct, *qend = ct + cl, *nb, *eb;
    CFIndex nbl, ebl;
    if (!der_read_tlv(&q, qend, 0x02, &nb, &nbl, NULL)) return NULL;
    if (!der_read_tlv(&q, qend, 0x02, &eb, &ebl, NULL)) return NULL;
    if (q != qend) return NULL;
    strip_lead0(&nb, &nbl); strip_lead0(&eb, &ebl);
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->kind = 1;
    k->n = dupb(nb, nbl); k->nLen = nbl;
    k->e = dupb(eb, ebl); k->eLen = ebl;
    if (!k->n || !k->e) { CFRelease(k); return NULL; }
    return k;
}

static SecKeyRef parse_spki_rsa_public(const uint8_t *data, CFIndex len) {
    const uint8_t *p = data, *end = data + len, *ct;
    CFIndex cl;
    if (!der_read_tlv(&p, end, 0x30, &ct, &cl, NULL)) return NULL;
    const uint8_t *q = ct, *qend = ct + cl, *algc;
    CFIndex algl;
    if (!der_read_tlv(&q, qend, 0x30, &algc, &algl, NULL)) return NULL;
    const uint8_t *bs;
    CFIndex bsl;
    if (!der_read_tlv(&q, qend, 0x03, &bs, &bsl, NULL)) return NULL;
    if (q != qend || bsl < 2 || bs[0] != 0x00) return NULL;
    return parse_rsa_public_der(bs + 1, bsl - 1);
}

static SecKeyRef parse_rsa_private_der(const uint8_t *data, CFIndex len) {
    const uint8_t *p = data, *end = data + len, *ct;
    CFIndex cl;
    if (!der_read_tlv(&p, end, 0x30, &ct, &cl, NULL)) return NULL;
    const uint8_t *ints[9];
    CFIndex intlens[9];
    int nints = 0;
    const uint8_t *q = ct, *qend = ct + cl;
    while (q < qend && nints < 9) {
        const uint8_t *cb; CFIndex cbl;
        if (!der_read_tlv(&q, qend, 0x02, &cb, &cbl, NULL)) break;
        strip_lead0(&cb, &cbl);
        ints[nints] = cb; intlens[nints] = cbl; nints++;
    }
    if (nints < 4) return NULL;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->kind = 1; k->keyClass = 1;
    k->n = dupb(ints[1], intlens[1]); k->nLen = intlens[1];
    k->e = dupb(ints[2], intlens[2]); k->eLen = intlens[2];
    k->d = dupb(ints[3], intlens[3]); k->dLen = intlens[3];
    if (nints > 4) { k->p = dupb(ints[4], intlens[4]); k->pLen = intlens[4]; }
    if (nints > 5) { k->q = dupb(ints[5], intlens[5]); k->qLen = intlens[5]; }
    if (!k->n || !k->e || !k->d) { CFRelease(k); return NULL; }
    return k;
}

static SecKeyRef parse_pkcs8(const uint8_t *data, CFIndex len) {
    const uint8_t *p = data, *end = data + len, *ct;
    CFIndex cl;
    if (!der_read_tlv(&p, end, 0x30, &ct, &cl, NULL)) return NULL;
    const uint8_t *q = ct, *qend = ct + cl, *ib;
    CFIndex ibl;
    if (!der_read_tlv(&q, qend, 0x02, &ib, &ibl, NULL)) return NULL;
    const uint8_t *algc; CFIndex algl;
    if (!der_read_tlv(&q, qend, 0x30, &algc, &algl, NULL)) return NULL;
    const uint8_t *oct; CFIndex octl;
    if (!der_read_tlv(&q, qend, 0x04, &oct, &octl, NULL)) return NULL;
    const uint8_t *aq = algc, *aqend = algc + algl, *aoid; CFIndex aoidl;
    if (!der_read_tlv(&aq, aqend, 0x06, &aoid, &aoidl, NULL)) return NULL;
    static const uint8_t OID_RSA_ENC[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
    static const uint8_t OID_EC_PUB[] = {0x2a,0x86,0x48,0xce,0x3d,0x02,0x01};
    if (aoidl == (CFIndex)sizeof OID_RSA_ENC && memcmp(aoid, OID_RSA_ENC, aoidl) == 0) {
        return parse_rsa_private_der(oct, octl);
    }
    if (aoidl == (CFIndex)sizeof OID_EC_PUB && memcmp(aoid, OID_EC_PUB, aoidl) == 0) {
        const uint8_t *coid = NULL; CFIndex coidl = 0;
        const uint8_t *tmp = aq, *t2; CFIndex tl2;
        if (der_read_tlv(&tmp, aqend, 0x06, &coid, &coidl, NULL)) { (void)t2; (void)tl2; }
        int curve = coid ? sec_ec_curve_from_oid(coid, coidl) : 0;
        const uint8_t *sp = oct, *send = oct + octl, *sc; CFIndex scl;
        if (!der_read_tlv(&sp, send, 0x30, &sc, &scl, NULL)) return NULL;
        const uint8_t *sq = sc, *sqend = sc + scl, *vb; CFIndex vbl;
        if (!der_read_tlv(&sq, sqend, 0x02, &vb, &vbl, NULL)) return NULL;
        if (!der_read_tlv(&sq, sqend, 0x04, &vb, &vbl, NULL)) return NULL;
        if (!curve) {
            if (vbl == 32) curve = SEC_EC_P256;
            else if (vbl == 48) curve = SEC_EC_P384;
            else if (vbl == 66) curve = SEC_EC_P521;
            else return NULL;
        }
        SecKeyRef k = key_new();
        if (!k) return NULL;
        k->kind = 2; k->keyClass = 1; k->ecCurve = curve;
        k->ecCoordLen = sec_ec_coord_len(curve);
        k->ecPriv = dupb(vb, vbl);
        k->ecX = malloc(k->ecCoordLen); k->ecY = malloc(k->ecCoordLen);
        if (!k->ecPriv || !k->ecX || !k->ecY || !sec_ec_pubkey(curve, k->ecPriv, k->ecX, k->ecY)) { CFRelease(k); return NULL; }
        return k;
    }
    return NULL;
}

static int ec_curve_for_coord(CFIndex coord) {
    if (coord == 32) return SEC_EC_P256;
    if (coord == 48) return SEC_EC_P384;
    if (coord == 66) return SEC_EC_P521;
    return 0;
}

static CFStringRef dict_get_string(CFDictionaryRef d, CFStringRef key) {
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) return NULL;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) return (CFStringRef)v;
    return NULL;
}
static bool str_has_prefix(CFStringRef s, const char *pfx) {
    if (!s) return false;
    char buf[128];
    if (!CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
    return strncmp(buf, pfx, strlen(pfx)) == 0;
}
static long dict_get_long(CFDictionaryRef d, CFStringRef key, long def) {
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID()) return def;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long x = def; CFNumberGetValue(v, kCFNumberLongLongType, &x); return (long)x; }
    return def;
}

SecKeyRef SecKeyCreateWithData(CFDataRef keyData, CFDictionaryRef attributes, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!keyData || CFGetTypeID(keyData) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    const uint8_t *data = CFDataGetBytePtr(keyData);
    CFIndex len = CFDataGetLength(keyData);
    CFStringRef ktype = dict_get_string(attributes, kSecAttrKeyType);
    CFStringRef kclass = dict_get_string(attributes, kSecAttrKeyClass);
    if (kclass && CFEqual(kclass, kSecAttrKeyClassSymmetric)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_UNIMPL, NULL);
        return NULL;
    }
    bool wantPriv = kclass && str_has_prefix(kclass, "1");
    SecKeyRef k = NULL;
    if (len > 0 && data[0] == 0x30) {
        k = parse_rsa_private_der(data, len);
        if (k && !wantPriv && k->keyClass == 1) {
            struct __SecKey *kk = (struct __SecKey *)k;
            free(kk->d); kk->d = NULL; kk->dLen = 0;
            free(kk->p); kk->p = NULL; kk->pLen = 0;
            free(kk->q); kk->q = NULL; kk->qLen = 0;
            kk->keyClass = 0;
        }
        if (!k) k = parse_rsa_public_der(data, len);
        if (!k) k = parse_spki_rsa_public(data, len);
        if (!k) k = parse_pkcs8(data, len);
    }
    if (!k && !(ktype && str_has_prefix(ktype, "42")) && len > 0 && data[0] == 0x04) {
        static const CFIndex coords[3] = {32, 48, 66};
        if (wantPriv) {
            for (int ci = 0; ci < 3 && !k; ci++) {
                CFIndex c = coords[ci];
                if (len != 1 + 3 * c) continue;
                int curve = ec_curve_for_coord(c);
                if (!curve) continue;
                k = key_new();
                if (k) {
                    struct __SecKey *kk = (struct __SecKey *)k;
                    kk->kind = 2; kk->keyClass = 1; kk->ecCurve = curve; kk->ecCoordLen = c;
                    kk->ecX = dupb(data + 1, c);
                    kk->ecY = dupb(data + 1 + c, c);
                    kk->ecPriv = dupb(data + 1 + 2 * c, c);
                    if (!kk->ecX || !kk->ecY || !kk->ecPriv) { CFRelease(k); k = NULL; }
                }
            }
        }
        if (!k && !wantPriv) {
            for (int ci = 0; ci < 3 && !k; ci++) {
                CFIndex c = coords[ci];
                if (len != 1 + 2 * c) continue;
                int curve = ec_curve_for_coord(c);
                if (!curve) continue;
                k = key_new();
                if (k) {
                    struct __SecKey *kk = (struct __SecKey *)k;
                    kk->kind = 2; kk->ecCurve = curve; kk->ecCoordLen = c;
                    kk->ecX = dupb(data + 1, c);
                    kk->ecY = dupb(data + 1 + c, c);
                    if (!kk->ecX || !kk->ecY) { CFRelease(k); k = NULL; }
                }
            }
        }
    }
    if (!k && len == 32 && ktype && (CFEqual(ktype, kSecAttrKeyTypeEd25519) || CFEqual(ktype, kSecAttrKeyTypeX25519))) {
        int nid = CFEqual(ktype, kSecAttrKeyTypeEd25519) ? EVP_PKEY_ED25519 : EVP_PKEY_X25519;
        int kind = (nid == EVP_PKEY_ED25519) ? 4 : 5;
        EVP_PKEY *pkey = wantPriv
            ? EVP_PKEY_new_raw_private_key(nid, NULL, data, 32)
            : EVP_PKEY_new_raw_public_key(nid, NULL, data, 32);
        if (pkey) {
            uint8_t pub[32];
            size_t publen = sizeof(pub);
            if (EVP_PKEY_get_raw_public_key(pkey, pub, &publen) == 1 && publen == 32) {
                k = key_new();
                if (k) {
                    struct __SecKey *kk = (struct __SecKey *)k;
                    kk->kind = kind;
                    kk->keyClass = wantPriv ? 1 : 0;
                    kk->edLen = 32;
                    kk->edPub = dupb(pub, 32);
                    if (wantPriv) kk->edPriv = dupb(data, 32);
                    if (!kk->edPub || (wantPriv && !kk->edPriv)) { CFRelease(k); k = NULL; }
                }
            }
            EVP_PKEY_free(pkey);
        }
    }
    if (k) {
        /* The declared key type and class must describe the parsed key:
           the host rejects an EC key asked for as RSA (and vice versa) and
           a public point asked for as private. */
        struct __SecKey *kk = (struct __SecKey *)k;
        bool typeMismatch =
            (ktype && str_has_prefix(ktype, "42") && kk->kind != 1) ||
            (ktype && str_has_prefix(ktype, "73") && kk->kind != 2) ||
            (ktype && CFEqual(ktype, kSecAttrKeyTypeEd25519) && kk->kind != 4) ||
            (ktype && CFEqual(ktype, kSecAttrKeyTypeX25519) && kk->kind != 5);
        if (typeMismatch || (wantPriv && kk->keyClass != 1)) { CFRelease(k); k = NULL; }
    }
    if (k) { ((struct __SecKey *)k)->permanent = true; key_registry_add(k); }
    if (!k && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return k;
}

SecKeyRef SecKeyCreateRandomKey(CFDictionaryRef parameters, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!parameters) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, 4, NULL);
        return NULL;
    }
    CFStringRef ktype = dict_get_string(parameters, kSecAttrKeyType);
    if (dict_get_string(parameters, kSecAttrTokenID)) {
        sec_unimpl_once("SecKeyCreateRandomKey secure-enclave token");
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -25291, NULL);
        return NULL;
    }
    long bits = dict_get_long(parameters, kSecAttrKeySizeInBits, 0);
    bool perm = false;
    {
        CFTypeRef pv = parameters ? CFDictionaryGetValue(parameters, kSecAttrIsPermanent) : NULL;
        if (pv && CFGetTypeID(pv) == CFBooleanGetTypeID() && CFBooleanGetValue(pv)) perm = true;
    }
    if (ktype && str_has_prefix(ktype, "42")) {
        if (bits == 0) bits = 2048;
        if (bits < 1024 || bits > 4096) {
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
        SecKeyRef k = key_new();
        if (!k) return NULL;
        struct __SecKey *kk = (struct __SecKey *)k;
        kk->kind = 1; kk->keyClass = 1; kk->permanent = perm;
        kk->n = malloc(bits / 8); kk->e = malloc(16); kk->d = malloc(bits / 8);
        kk->p = malloc(bits / 16 + 16); kk->q = malloc(bits / 16 + 16);
        if (!kk->n || !kk->e || !kk->d || !kk->p || !kk->q) { CFRelease(k); return NULL; }
        if (!sec_rsa_gen_key((int)bits, kk->n, &kk->nLen, kk->e, &kk->eLen, kk->d, &kk->dLen, kk->p, &kk->pLen, kk->q, &kk->qLen, bits / 8)) {
            CFRelease(k);
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_UNIMPL, NULL);
            return NULL;
        }
        return k;
    }
    if (ktype && str_has_prefix(ktype, "73")) {
        if (bits == 0) bits = 256;
        int curve = bits == 256 ? SEC_EC_P256 : bits == 384 ? SEC_EC_P384 : bits == 521 ? SEC_EC_P521 : 0;
        if (!curve) {
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
        SecKeyRef k = key_new();
        if (!k) return NULL;
        struct __SecKey *kk = (struct __SecKey *)k;
        kk->kind = 2; kk->keyClass = 1; kk->permanent = perm; kk->ecCurve = curve;
        kk->ecGenerated = true;
        kk->ecCoordLen = sec_ec_coord_len(curve);
        kk->ecPriv = malloc(kk->ecCoordLen);
        kk->ecX = malloc(kk->ecCoordLen); kk->ecY = malloc(kk->ecCoordLen);
        if (!kk->ecPriv || !kk->ecX || !kk->ecY || !sec_ec_random_scalar(curve, kk->ecPriv) || !sec_ec_pubkey(curve, kk->ecPriv, kk->ecX, kk->ecY)) {
            CFRelease(k);
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
        return k;
    }
    if (ktype && (CFEqual(ktype, kSecAttrKeyTypeEd25519) || CFEqual(ktype, kSecAttrKeyTypeX25519))) {
        int nid = CFEqual(ktype, kSecAttrKeyTypeEd25519) ? EVP_PKEY_ED25519 : EVP_PKEY_X25519;
        int kind = (nid == EVP_PKEY_ED25519) ? 4 : 5;
        EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(nid, NULL);
        EVP_PKEY *pkey = NULL;
        if (pctx && EVP_PKEY_keygen_init(pctx) == 1 && EVP_PKEY_keygen(pctx, &pkey) == 1 && pkey) {
            uint8_t pub[32], priv[32];
            size_t publen = sizeof(pub), privlen = sizeof(priv);
            if (EVP_PKEY_get_raw_public_key(pkey, pub, &publen) == 1 && publen == 32 &&
                EVP_PKEY_get_raw_private_key(pkey, priv, &privlen) == 1 && privlen == 32) {
                SecKeyRef k = key_new();
                if (k) {
                    struct __SecKey *kk = (struct __SecKey *)k;
                    kk->kind = kind;
                    kk->keyClass = 1;
                    kk->permanent = perm;
                    kk->edLen = 32;
                    kk->edPub = dupb(pub, 32);
                    kk->edPriv = dupb(priv, 32);
                    OPENSSL_cleanse(priv, sizeof(priv));
                    EVP_PKEY_free(pkey);
                    EVP_PKEY_CTX_free(pctx);
                    if (!kk->edPub || !kk->edPriv) { CFRelease(k); return NULL; }
                    return k;
                }
            }
            OPENSSL_cleanse(priv, sizeof(priv));
        }
        EVP_PKEY_free(pkey);
        EVP_PKEY_CTX_free(pctx);
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ktype ? ERR_UNIMPL : ERR_PARAM, NULL);
    return NULL;
}

CFDictionaryRef SecKeyCopyAttributes(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    CFDictionarySetValue(d, kSecClass, kSecClassKey);
    long bits = 0;
    if (k->kind == 1) {
        bits = (long)k->nLen * 8;
        CFDictionarySetValue(d, kSecAttrKeyType, kSecAttrKeyTypeRSA);
    } else if (k->kind == 2) {
        bits = k->ecCurve == SEC_EC_P256 ? 256 : k->ecCurve == SEC_EC_P384 ? 384 : 521;
        CFDictionarySetValue(d, kSecAttrKeyType, kSecAttrKeyTypeEC);
    } else if (k->kind == 4 || k->kind == 5) {
        bits = 256;
        CFDictionarySetValue(d, kSecAttrKeyType, k->kind == 4 ? kSecAttrKeyTypeEd25519 : kSecAttrKeyTypeX25519);
    } else if (k->kind == 3) {
        CFDictionarySetValue(d, kSecClass, kSecClassKey);
        CFNumberRef sbn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &(long){(long)k->symBits});
        if (sbn) { CFDictionarySetValue(d, kSecAttrKeySizeInBits, sbn); CFDictionarySetValue(d, kSecAttrEffectiveKeySize, sbn); CFRelease(sbn); }
        CFBooleanRef can = k->symFromData ? kCFBooleanFalse : kCFBooleanTrue;
        CFDictionarySetValue(d, kSecAttrIsPermanent, kCFBooleanFalse);
        CFDictionarySetValue(d, kSecAttrIsExtractable, kCFBooleanTrue);
        CFDictionarySetValue(d, kSecAttrIsSensitive, kCFBooleanFalse);
        CFDictionarySetValue(d, kSecAttrCanEncrypt, can);
        CFDictionarySetValue(d, kSecAttrCanDecrypt, can);
        CFDictionarySetValue(d, kSecAttrCanDerive, kCFBooleanFalse);
        CFDictionarySetValue(d, kSecAttrCanSign, can);
        CFDictionarySetValue(d, kSecAttrCanVerify, can);
        CFDictionarySetValue(d, kSecAttrCanWrap, can);
        CFDictionarySetValue(d, kSecAttrCanUnwrap, can);
        CFDictionarySetValue(d, CFSTR("asen"), kCFBooleanFalse);
        CFDictionarySetValue(d, CFSTR("modi"), kCFBooleanFalse);
        CFDictionarySetValue(d, CFSTR("next"), kCFBooleanFalse);
        CFDictionarySetValue(d, CFSTR("snrc"), kCFBooleanFalse);
        CFDictionarySetValue(d, CFSTR("priv"), kCFBooleanFalse);
        CFDictionarySetValue(d, CFSTR("vyrc"), kCFBooleanFalse);
        return d;
    } else {
        CFRelease(d);
        return NULL;
    }
    bool priv = k->keyClass == 1;
    CFDictionarySetValue(d, kSecAttrKeyClass, priv ? kSecAttrKeyClassPrivate : kSecAttrKeyClassPublic);
    CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &bits);
    if (bn) { CFDictionarySetValue(d, kSecAttrKeySizeInBits, bn); CFDictionarySetValue(d, kSecAttrEffectiveKeySize, bn); CFRelease(bn); }
    CFDictionarySetValue(d, kSecAttrIsPermanent, k->permanent ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(d, kSecAttrIsExtractable, kCFBooleanTrue);
    CFDictionarySetValue(d, kSecAttrIsSensitive, kCFBooleanFalse);
    CFDictionarySetValue(d, kSecAttrCanEncrypt, priv ? kCFBooleanFalse : kCFBooleanTrue);
    CFDictionarySetValue(d, kSecAttrCanDecrypt, (k->kind == 1 || priv) ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(d, kSecAttrCanDerive, (k->kind == 2 && priv) ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(d, kSecAttrCanSign, priv ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(d, kSecAttrCanVerify, priv ? kCFBooleanFalse : kCFBooleanTrue);
    CFDictionarySetValue(d, kSecAttrCanWrap, priv ? kCFBooleanFalse : kCFBooleanTrue);
    CFDictionarySetValue(d, kSecAttrCanUnwrap, priv ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(d, CFSTR("asen"), kCFBooleanFalse);
    CFDictionarySetValue(d, CFSTR("modi"), kCFBooleanTrue);
    CFDictionarySetValue(d, CFSTR("next"), kCFBooleanFalse);
    CFDictionarySetValue(d, CFSTR("snrc"), kCFBooleanFalse);
    /* The host reports kSecAttrIsPrivate true for every asymmetric key it
       hands out, public ones included (imported or certificate-backed). */
    CFDictionarySetValue(d, CFSTR("priv"), kCFBooleanTrue);
    if (k->fromCert) {
        CFDictionarySetValue(d, kSecAttrIsPermanent, kCFBooleanTrue);
        CFDictionarySetValue(d, CFSTR("priv"), kCFBooleanTrue);
    }
    CFDictionarySetValue(d, CFSTR("vyrc"), kCFBooleanFalse);
    CFDataRef ext = SecKeyCopyExternalRepresentation(key, NULL);
    if (ext) {
        CFDictionarySetValue(d, kSecValueData, ext);
        int saved = k->keyClass;
        k->keyClass = 0;
        CFDataRef pext = SecKeyCopyExternalRepresentation(key, NULL);
        k->keyClass = saved;
        if (pext) {
            uint8_t hash[20];
            if (CC_SHA1(CFDataGetBytePtr(pext), (uint32_t)CFDataGetLength(pext), hash)) {
                CFDataRef lbl = CFDataCreate(kCFAllocatorDefault, hash, 20);
                if (lbl) { CFDictionarySetValue(d, kSecAttrApplicationLabel, lbl); CFRelease(lbl); }
            }
            CFRelease(pext);
        }
        CFRelease(ext);
    }
    return d;
}

typedef struct {
    int valid;
    int isEC;       /* ECDSA family */
    int isEd25519;  /* Ed25519 / EdDSA */
    int isX25519;   /* X25519 key exchange */
    int isECIES;
    int isECDH;
    int isEnc;      /* encryption family */
    int raw;        /* RSA raw (sign or encrypt) */
    int digestRaw;  /* DigestPKCS1v15Raw: input is full DigestInfo */
    int isDigest;
    int isPSS;
    int rfc4754;    /* raw r||s signature format */
    int noHash;     /* digest given directly, no hash named (ECDSA DigestX962/RFC4754) */
    int variableIV; /* ECIES AESGCM-KDFIV vs legacy AESGCM */
    int hash;       /* SEC_HASH_* or HASH_SHA224_CODE, 0 = none/raw */
} AlgInfo;
static int hash_from_name(const char *buf) {
    if (strstr(buf, "SHA512")) return SEC_HASH_SHA512;
    if (strstr(buf, "SHA384")) return SEC_HASH_SHA384;
    if (strstr(buf, "SHA256")) return SEC_HASH_SHA256;
    if (strstr(buf, "SHA224")) return HASH_SHA224_CODE;
    if (strstr(buf, "SHA1")) return SEC_HASH_SHA1;
    return 0;
}
static AlgInfo parse_alg(CFStringRef alg) {
    AlgInfo a; memset(&a, 0, sizeof a);
    char buf[256];
    if (!alg || CFGetTypeID(alg) != CFStringGetTypeID()) return a;
    if (!CFStringGetCString(alg, buf, sizeof buf, kCFStringEncodingUTF8)) return a;
    a.hash = hash_from_name(buf);
    a.isEC = strstr(buf, ":ECDSA:") != NULL;
    a.isEd25519 = strstr(buf, ":Ed25519") != NULL || strstr(buf, ":EdDSA") != NULL;
    a.isX25519 = strstr(buf, ":X25519") != NULL;
    a.isECIES = strstr(buf, ":ECIES:") != NULL;
    a.isECDH = strstr(buf, ":keyexchange:") != NULL;
    a.isEnc = strstr(buf, ":encrypt:") != NULL;
    a.isDigest = strstr(buf, ":digest-") != NULL;
    a.isPSS = strstr(buf, ":PSS:") != NULL || strstr(buf, "digest-PSS:") != NULL;
    a.rfc4754 = strstr(buf, "RFC4754") != NULL;
    a.variableIV = strstr(buf, "AESGCM-KDFIV") != NULL;
    if (!a.isEC && !a.isEd25519 && !a.isX25519 && !a.isECIES && !a.isECDH && !a.isEnc && strstr(buf, ":sign:RSA:") == NULL) return a;
    if (strstr(buf, ":raw") != NULL && !a.isDigest) a.raw = 1;
    if (strcmp(buf, "algid:sign:RSA:digest-PKCS1v15") == 0) a.digestRaw = 1;
    if (a.isEC && a.isDigest && !a.hash) a.noHash = 1;
    if (a.isEC && strcmp(buf, "algid:sign:ECDSA:RFC4754") == 0) { a.isDigest = 1; a.noHash = 1; }
    a.valid = 1;
    if (a.isEd25519 || a.isX25519) { /* Ed25519 / X25519: ok */ }
    else if (a.raw && !a.hash && !a.isDigest && !a.isEC) { /* raw RSA: ok */ }
    else if (!a.hash && !a.noHash && !a.raw && !a.digestRaw && !a.isEnc && !a.isECDH) a.valid = 0;
    return a;
}
static int alg_hash_code(CFStringRef alg, int *isECDSA, int *isDigest, int *isPSS) {
    AlgInfo a = parse_alg(alg);
    *isECDSA = a.isEC;
    *isDigest = a.isDigest;
    *isPSS = a.isPSS;
    return a.valid ? a.hash : 0;
}
static CFIndex hash_len_for(int code) {
    switch (code) {
        case SEC_HASH_SHA1: return 20;
        case HASH_SHA224_CODE: return 28;
        case SEC_HASH_SHA256: return 32;
        case SEC_HASH_SHA384: return 48;
        case SEC_HASH_SHA512: return 64;
        default: return 0;
    }
}
static int hash_data(int code, const uint8_t *data, CFIndex len, uint8_t *out) {
    switch (code) {
        case SEC_HASH_SHA1: CC_SHA1(data, (uint32_t)len, out); return 1;
        case HASH_SHA224_CODE: CC_SHA224(data, (uint32_t)len, out); return 1;
        case SEC_HASH_SHA256: CC_SHA256(data, (uint32_t)len, out); return 1;
        case SEC_HASH_SHA384: CC_SHA384(data, (uint32_t)len, out); return 1;
        case SEC_HASH_SHA512: CC_SHA512(data, (uint32_t)len, out); return 1;
        default: return 0;
    }
}
static int rsa_hash_code_for(int code) { return code; }

static const uint8_t *di_prefix(int code, CFIndex *len) {
    static const uint8_t pSHA1[] = {0x30,0x21,0x30,0x09,0x06,0x05,0x2b,0x0e,0x03,0x02,0x1a,0x05,0x00,0x04,0x10};
    static const uint8_t pSHA224[] = {0x30,0x2d,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x04,0x05,0x00,0x04,0x1c};
    static const uint8_t pSHA256[] = {0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
    static const uint8_t pSHA384[] = {0x30,0x41,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02,0x05,0x00,0x04,0x30};
    static const uint8_t pSHA512[] = {0x30,0x51,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03,0x05,0x00,0x04,0x40};
    switch (code) {
        case SEC_HASH_SHA1: *len = sizeof pSHA1; return pSHA1;
        case HASH_SHA224_CODE: *len = sizeof pSHA224; return pSHA224;
        case SEC_HASH_SHA256: *len = sizeof pSHA256; return pSHA256;
        case SEC_HASH_SHA384: *len = sizeof pSHA384; return pSHA384;
        case SEC_HASH_SHA512: *len = sizeof pSHA512; return pSHA512;
        default: *len = 0; return NULL;
    }
}
static int rsa_sign_t(struct __SecKey *k, const uint8_t *t, CFIndex tlen, uint8_t *sig) {
    CFIndex kk = k->nLen;
    if (kk <= 0 || kk > 1024 || tlen > kk - 11) return 0;
    uint8_t em[1024];
    em[0] = 0x00; em[1] = 0x01;
    CFIndex pslen = kk - tlen - 3;
    memset(em + 2, 0xff, (size_t)pslen);
    em[2 + pslen] = 0x00;
    memcpy(em + 3 + pslen, t, (size_t)tlen);
    return sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, em, kk, sig, kk);
}
static int rsa_verify_t(struct __SecKey *k, const uint8_t *t, CFIndex tlen, const uint8_t *sig, CFIndex siglen) {
    CFIndex kk = k->nLen;
    if (kk <= 0 || kk > 1024 || siglen != kk || tlen > kk - 11) return 0;
    uint8_t em[1024];
    if (!sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, sig, siglen, em, kk)) return 0;
    uint8_t exp[1024];
    exp[0] = 0x00; exp[1] = 0x01;
    CFIndex pslen = kk - tlen - 3;
    memset(exp + 2, 0xff, (size_t)pslen);
    exp[2 + pslen] = 0x00;
    memcpy(exp + 3 + pslen, t, (size_t)tlen);
    return memcmp(em, exp, (size_t)kk) == 0;
}
static int ecdsa_der_to_raw(const uint8_t *sig, CFIndex siglen, CFIndex coord, uint8_t *out) {
    const uint8_t *p = sig, *end = sig + siglen;
    if (p >= end || *p++ != 0x30) return 0;
    if (p >= end) return 0;
    uint8_t lb = *p++;
    const uint8_t *seqend = NULL;
    if (lb & 0x80) {
        int nb = lb & 0x7f;
        if (nb == 0 || nb > 2 || p + nb > end) return 0;
        CFIndex sl = 0;
        for (int i = 0; i < nb; i++) sl = (sl << 8) | *p++;
        seqend = sig + 2 + nb + sl;
        if (seqend > end) return 0;
    } else {
        seqend = p + lb;
        if (seqend > end) return 0;
    }
    for (int i = 0; i < 2; i++) {
        if (p >= seqend || *p++ != 0x02) return 0;
        if (p >= seqend) return 0;
        uint8_t ilb = *p++;
        CFIndex ilen = 0;
        if (ilb & 0x80) {
            int nb = ilb & 0x7f;
            if (nb == 0 || nb > 2 || p + nb > seqend) return 0;
            for (int j = 0; j < nb; j++) ilen = (ilen << 8) | *p++;
        } else ilen = ilb;
        const uint8_t *iend = p + ilen;
        if (iend > seqend) return 0;
        while (ilen > 1 && p[0] == 0) { p++; ilen--; }
        if (ilen > coord) return 0;
        memset(out + i * coord, 0, (size_t)coord);
        memcpy(out + i * coord + (coord - ilen), p, (size_t)ilen);
        p = iend;
    }
    return 1;
}
static void set_err(CFErrorRef *error, long code) {
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, code, NULL);
}

CFDataRef SecKeyCreateSignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef dataToSign, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !dataToSign || CFGetTypeID(dataToSign) != CFDataGetTypeID()) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    AlgInfo a = parse_alg(algorithm);
    if (!a.valid || a.isECIES || a.isECDH || a.isEnc) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    const uint8_t *dptr = CFDataGetBytePtr(dataToSign);
    CFIndex dlen = CFDataGetLength(dataToSign);
    if (a.isEd25519) {
        if (k->kind != 4 || !k->edPriv || k->edLen != 32) { set_err(error, ERR_PARAM); return NULL; }
        EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, k->edPriv, 32);
        EVP_MD_CTX *mctx = pkey ? EVP_MD_CTX_new() : NULL;
        uint8_t sig[64];
        size_t slen = sizeof(sig);
        int ok = (mctx && EVP_DigestSignInit(mctx, NULL, NULL, NULL, pkey) == 1 &&
                  EVP_DigestSign(mctx, sig, &slen, dptr, (size_t)dlen) == 1);
        EVP_MD_CTX_free(mctx);
        EVP_PKEY_free(pkey);
        if (!ok) { set_err(error, ERR_PARAM); return NULL; }
        return CFDataCreate(kCFAllocatorDefault, sig, (CFIndex)slen);
    }
    if (!a.isEC) {
        if (k->kind != 1 || !k->d || !k->n) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t *sig = malloc((size_t)(k->nLen ? k->nLen : 1));
        if (!sig) return NULL;
        int ok = 0;
        if (a.raw) {
            if (dlen <= k->nLen) {
                uint8_t em[1024];
                if (k->nLen <= 1024) {
                    memset(em, 0, (size_t)k->nLen);
                    memcpy(em + (k->nLen - dlen), dptr, (size_t)dlen);
                    ok = sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, em, k->nLen, sig, k->nLen);
                }
            }
        } else if (a.digestRaw) {
            ok = rsa_sign_t(k, dptr, dlen, sig);
        } else if (a.isPSS) {
            CFIndex hlen = hash_len_for(a.hash);
            uint8_t hash[64];
            if (hlen && hlen <= 64) {
                memset(hash, 0, sizeof hash);
                if (a.isDigest) memcpy(hash, dptr, (size_t)(dlen < hlen ? dlen : hlen));
                else if (!hash_data(a.hash, dptr, dlen, hash)) { free(sig); return NULL; }
                CFIndex slen = 0;
                ok = sec_rsa_pss_sign(k->n, k->nLen, k->d, k->dLen, a.hash, hash, hlen, sig, &slen);
            }
        } else {
            uint8_t tbuf[1024];
            CFIndex dilen = 0;
            const uint8_t *di = di_prefix(a.hash, &dilen);
            if (di && dilen + dlen <= sizeof tbuf) {
                memcpy(tbuf, di, (size_t)dilen);
                if (a.isDigest) {
                    memcpy(tbuf + dilen, dptr, (size_t)dlen);
                    ok = rsa_sign_t(k, tbuf, dilen + dlen, sig);
                } else {
                    uint8_t hash[64];
                    if (hash_data(a.hash, dptr, dlen, hash) && dilen + hash_len_for(a.hash) <= sizeof tbuf) {
                        memcpy(tbuf + dilen, hash, (size_t)hash_len_for(a.hash));
                        ok = rsa_sign_t(k, tbuf, dilen + hash_len_for(a.hash), sig);
                    }
                }
            }
        }
        if (!ok) { free(sig); set_err(error, ERR_PARAM); return NULL; }
        CFDataRef r = CFDataCreate(kCFAllocatorDefault, sig, k->nLen);
        free(sig);
        return r;
    }
    if (k->kind != 2 || !k->ecPriv) { set_err(error, ERR_PARAM); return NULL; }
    uint8_t hash[64];
    CFIndex hlen = 0;
    if (a.noHash) {
        hlen = dlen < 64 ? dlen : 64;
        if (hlen > 0) memcpy(hash, dptr, (size_t)hlen);
    } else if (a.isDigest) {
        hlen = hash_len_for(a.hash);
        if (!hlen || dlen != hlen) { set_err(error, ERR_PARAM); return NULL; }
        memcpy(hash, dptr, (size_t)hlen);
    } else {
        hlen = hash_len_for(a.hash);
        if (!hlen || !hash_data(a.hash, dptr, dlen, hash)) { set_err(error, ERR_PARAM); return NULL; }
    }
    uint8_t sigbuf[256];
    CFIndex slen = 0;
    if (!sec_ecdsa_sign(k->ecCurve, k->ecPriv, hash, hlen, sigbuf, &slen, (CFIndex)sizeof sigbuf)) {
        set_err(error, ERR_UNIMPL);
        return NULL;
    }
    if (a.rfc4754) {
        uint8_t raw[132];
        CFIndex coord = k->ecCoordLen;
        if (coord <= 66 && ecdsa_der_to_raw(sigbuf, slen, coord, raw))
            return CFDataCreate(kCFAllocatorDefault, raw, 2 * coord);
        set_err(error, ERR_UNIMPL);
        return NULL;
    }
    return CFDataCreate(kCFAllocatorDefault, sigbuf, slen);
}

Boolean SecKeyVerifySignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef signedData, CFDataRef signature, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !signedData || !signature || CFGetTypeID(signedData) != CFDataGetTypeID() || CFGetTypeID(signature) != CFDataGetTypeID()) {
        set_err(error, ERR_PARAM);
        return false;
    }
    AlgInfo a = parse_alg(algorithm);
    if (!a.valid || a.isECIES || a.isECDH || a.isEnc) { set_err(error, ERR_PARAM); return false; }
    struct __SecKey *k = (struct __SecKey *)key;
    const uint8_t *dptr = CFDataGetBytePtr(signedData);
    CFIndex dlen = CFDataGetLength(signedData);
    const uint8_t *sig = CFDataGetBytePtr(signature);
    CFIndex siglen = CFDataGetLength(signature);
    if (a.isEd25519) {
        if (k->kind != 4 || !k->edPub || k->edLen != 32) { set_err(error, ERR_PARAM); return false; }
        EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, k->edPub, 32);
        EVP_MD_CTX *mctx = pkey ? EVP_MD_CTX_new() : NULL;
        int ok = (mctx && EVP_DigestVerifyInit(mctx, NULL, NULL, NULL, pkey) == 1 &&
                  EVP_DigestVerify(mctx, sig, (size_t)siglen, dptr, (size_t)dlen) == 1);
        EVP_MD_CTX_free(mctx);
        EVP_PKEY_free(pkey);
        if (!ok) set_err(error, -67808);
        return ok ? true : false;
    }
    if (!a.isEC) {
        if (k->kind != 1 || !k->n || !k->e) { set_err(error, ERR_PARAM); return false; }
        int ok = 0;
        if (a.raw) {
            if (siglen == k->nLen && k->nLen <= 1024) {
                uint8_t em[1024];
                if (sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, sig, siglen, em, k->nLen)) {
                    CFIndex i = 0;
                    while (i < k->nLen && em[i] == 0) i++;
                    if (k->nLen - i == dlen && (dlen == 0 || memcmp(em + i, dptr, (size_t)dlen) == 0)) ok = 1;
                }
            }
        } else if (a.digestRaw) {
            ok = rsa_verify_t(k, dptr, dlen, sig, siglen);
        } else if (a.isPSS) {
            CFIndex hlen = hash_len_for(a.hash);
            if (a.isDigest) {
                if (dlen == hlen && hlen)
                    ok = sec_rsa_pss_verify(k->n, k->nLen, k->e, k->eLen, a.hash, dptr, hlen, sig, siglen);
            } else if (hlen) {
                uint8_t hash[64];
                if (hash_data(a.hash, dptr, dlen, hash))
                    ok = sec_rsa_pss_verify(k->n, k->nLen, k->e, k->eLen, a.hash, hash, hlen, sig, siglen);
            }
        } else {
            uint8_t tbuf[1024];
            CFIndex dilen = 0;
            const uint8_t *di = di_prefix(a.hash, &dilen);
            if (di && dilen + dlen <= sizeof tbuf) {
                memcpy(tbuf, di, (size_t)dilen);
                if (a.isDigest) {
                    memcpy(tbuf + dilen, dptr, (size_t)dlen);
                    ok = rsa_verify_t(k, tbuf, dilen + dlen, sig, siglen);
                } else if (hash_data(a.hash, dptr, dlen, tbuf + dilen)) {
                    ok = rsa_verify_t(k, tbuf, dilen + hash_len_for(a.hash), sig, siglen);
                }
            }
        }
        if (!ok) set_err(error, -67808);
        return ok ? true : false;
    }
    if (k->kind != 2 || !k->ecX || !k->ecY) { set_err(error, ERR_PARAM); return false; }
    uint8_t hash[64];
    CFIndex hlen = 0;
    if (a.noHash) {
        hlen = dlen < 64 ? dlen : 64;
        if (hlen > 0) memcpy(hash, dptr, (size_t)hlen);
    } else if (a.isDigest) {
        hlen = hash_len_for(a.hash);
        if (!hlen || dlen != hlen) { set_err(error, -67808); return false; }
        memcpy(hash, dptr, (size_t)hlen);
    } else {
        hlen = hash_len_for(a.hash);
        if (!hlen || !hash_data(a.hash, dptr, dlen, hash)) return false;
    }
    uint8_t r[66], s[66];
    if (a.rfc4754) {
        if (siglen != 2 * k->ecCoordLen) { set_err(error, -67808); return false; }
        memcpy(r, sig, (size_t)k->ecCoordLen);
        memcpy(s, sig + k->ecCoordLen, (size_t)k->ecCoordLen);
    } else {
        uint8_t both[132];
        if (k->ecCoordLen > 66 || !ecdsa_der_to_raw(sig, siglen, k->ecCoordLen, both)) { set_err(error, -67808); return false; }
        memcpy(r, both, (size_t)k->ecCoordLen);
        memcpy(s, both + k->ecCoordLen, (size_t)k->ecCoordLen);
    }
    Boolean ok = sec_ecdsa_verify(k->ecCurve, k->ecX, k->ecY, hash, hlen, r, s) ? true : false;
    if (!ok) set_err(error, -67808);
    return ok;
}

size_t SecKeyGetBlockSize(SecKeyRef key) {
    if (!is_key_obj(key)) return 0;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind == 1) return (size_t)k->nLen;
    if (k->kind == 2) return (size_t)k->ecCoordLen;
    if (k->kind == 4 || k->kind == 5) return (size_t)k->edLen;
    if (k->kind == 3) return (k->symAlg == 1 || k->symAlg == 2) ? 8 : 16;
    return 0;
}

size_t SecKeyGetSymmetricKeyData(SecKeyRef key, const uint8_t **bytes) {
    if (!is_key_obj(key)) return 0;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind != 3 || !k->symKey || !k->symLen) return 0;
    if (bytes) *bytes = k->symKey;
    return (size_t)k->symLen;
}

static int rsa_enc_kind(CFStringRef alg, int *hashCode) {
    char buf[256];
    *hashCode = 0;
    if (!alg || CFGetTypeID(alg) != CFStringGetTypeID()) return 0;
    if (!CFStringGetCString(alg, buf, sizeof buf, kCFStringEncodingUTF8)) return 0;
    if (strncmp(buf, "algid:encrypt:RSA:", 18) != 0) return 0;
    if (strstr(buf, ":PKCS1")) return 1;
    if (strcmp(buf, "algid:encrypt:RSA:raw") == 0) return 3;
    if (!strstr(buf, ":OAEP")) return 0;
    if (strstr(buf, "SHA512")) *hashCode = SEC_HASH_SHA512;
    else if (strstr(buf, "SHA384")) *hashCode = SEC_HASH_SHA384;
    else if (strstr(buf, "SHA256")) *hashCode = SEC_HASH_SHA256;
    else if (strstr(buf, "SHA224")) *hashCode = HASH_SHA224_CODE;
    else *hashCode = SEC_HASH_SHA1;
    if (strstr(buf, ":AESGCM")) return 4;
    return 2;
}

Boolean SecKeyIsAlgorithmSupported(SecKeyRef key, SecKeyOperationType operation, SecKeyAlgorithm algorithm) {
    if (!is_key_obj(key) || !algorithm || CFGetTypeID(algorithm) != CFStringGetTypeID()) return false;
    struct __SecKey *k = (struct __SecKey *)key;
    AlgInfo a = parse_alg(algorithm);
    if (!a.valid) return false;
    int rsaSig = !a.isEC && !a.isEnc && !a.isECIES && !a.isECDH;
    int ecSig = a.isEC && !a.isEnc && !a.isECIES && !a.isECDH;
    int rsaEnc = a.isEnc && !a.isECIES;
    if (k->kind == 1) {
        switch (operation) {
            case kSecKeyOperationTypeSign: return rsaSig && k->d != NULL;
            case kSecKeyOperationTypeVerify: return rsaSig;
            case kSecKeyOperationTypeEncrypt: return rsaEnc && k->keyClass == 0;
            case kSecKeyOperationTypeDecrypt: return rsaEnc;
            default: return false;
        }
    }
    if (k->kind == 2) {
        switch (operation) {
            case kSecKeyOperationTypeSign: return ecSig && k->ecPriv != NULL;
            case kSecKeyOperationTypeVerify: return ecSig && k->ecPriv == NULL;
            case kSecKeyOperationTypeEncrypt: return a.isECIES && k->keyClass == 0;
            case kSecKeyOperationTypeDecrypt: return a.isECIES && k->ecPriv != NULL;
            case kSecKeyOperationTypeKeyExchange: return a.isECDH && !a.isX25519 && k->ecPriv != NULL;
            default: return false;
        }
    }
    if (k->kind == 4) {
        switch (operation) {
            case kSecKeyOperationTypeSign: return a.isEd25519 && k->edPriv != NULL;
            case kSecKeyOperationTypeVerify: return a.isEd25519 && k->edPub != NULL;
            default: return false;
        }
    }
    if (k->kind == 5) {
        return operation == kSecKeyOperationTypeKeyExchange && a.isX25519 && k->edPriv != NULL;
    }
    return false;
}

static int x963_kdf(int code, const uint8_t *z, CFIndex zlen, const uint8_t *si, CFIndex silen, uint8_t *out, CFIndex outlen) {
    CFIndex hlen = hash_len_for(code);
    if (!hlen || outlen <= 0) return 0;
    uint8_t *buf = malloc((size_t)zlen + 4 + (size_t)silen);
    if (!buf) return 0;
    memcpy(buf, z, (size_t)zlen);
    if (silen > 0) memcpy(buf + zlen + 4, si, (size_t)silen);
    CFIndex done = 0;
    for (uint32_t c = 1; done < outlen; c++) {
        buf[zlen] = (uint8_t)(c >> 24); buf[zlen + 1] = (uint8_t)(c >> 16);
        buf[zlen + 2] = (uint8_t)(c >> 8); buf[zlen + 3] = (uint8_t)c;
        uint8_t h[64];
        if (!hash_data(code, buf, zlen + 4 + silen, h)) { free(buf); return 0; }
        CFIndex n = outlen - done < hlen ? outlen - done : hlen;
        memcpy(out + done, h, (size_t)n);
        done += n;
    }
    free(buf);
    return 1;
}

CFDataRef SecKeyCopyKeyExchangeResult(SecKeyRef privateKey, SecKeyAlgorithm algorithm, SecKeyRef publicKey, CFDictionaryRef parameters, CFErrorRef *error) {
    if (error) *error = NULL;
    AlgInfo a = parse_alg(algorithm);
    if (!a.valid || !a.isECDH || !is_key_obj(privateKey) || !is_key_obj(publicKey)) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *priv = (struct __SecKey *)privateKey;
    struct __SecKey *peer = (struct __SecKey *)publicKey;
    if (a.isX25519 || priv->kind == 5) {
        if (priv->kind != 5 || !priv->edPriv || peer->kind != 5 || !peer->edPub) {
            set_err(error, ERR_PARAM);
            return NULL;
        }
        EVP_PKEY *kp = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, priv->edPriv, 32);
        EVP_PKEY *pp = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, peer->edPub, 32);
        EVP_PKEY_CTX *dctx = kp ? EVP_PKEY_CTX_new(kp, NULL) : NULL;
        uint8_t secret[32];
        size_t slen = sizeof(secret);
        int ok = (dctx && pp && EVP_PKEY_derive_init(dctx) == 1 &&
                  EVP_PKEY_derive_set_peer(dctx, pp) == 1 &&
                  EVP_PKEY_derive(dctx, secret, &slen) == 1 && slen == 32);
        EVP_PKEY_CTX_free(dctx);
        EVP_PKEY_free(pp);
        EVP_PKEY_free(kp);
        if (!ok) { set_err(error, ERR_PARAM); return NULL; }
        CFDataRef r = CFDataCreate(kCFAllocatorDefault, secret, 32);
        OPENSSL_cleanse(secret, sizeof(secret));
        return r;
    }
    if (priv->kind != 2 || !priv->ecPriv || peer->kind != 2 || !peer->ecX || !peer->ecY || peer->ecCurve != priv->ecCurve) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    uint8_t z[66];
    if (!sec_ecdh(priv->ecCurve, priv->ecPriv, peer->ecX, peer->ecY, z)) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    if (!a.hash) return CFDataCreate(kCFAllocatorDefault, z, priv->ecCoordLen);
    if (!parameters || CFGetTypeID(parameters) != CFDictionaryGetTypeID()) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    CFTypeRef rv = CFDictionaryGetValue(parameters, kSecKeyKeyExchangeParameterRequestedSize);
    if (!rv || CFGetTypeID(rv) != CFNumberGetTypeID()) { set_err(error, ERR_PARAM); return NULL; }
    long long reqll = 0;
    CFNumberGetValue(rv, kCFNumberLongLongType, &reqll);
    if (reqll <= 0 || reqll > 1048576) { set_err(error, ERR_PARAM); return NULL; }
    const uint8_t *si = NULL;
    CFIndex silen = 0;
    CFTypeRef sv = CFDictionaryGetValue(parameters, kSecKeyKeyExchangeParameterSharedInfo);
    if (sv && CFGetTypeID(sv) == CFDataGetTypeID()) { si = CFDataGetBytePtr(sv); silen = CFDataGetLength(sv); }
    uint8_t *out = malloc((size_t)reqll);
    if (!out) return NULL;
    if (!x963_kdf(a.hash, z, priv->ecCoordLen, si, silen, out, (CFIndex)reqll)) {
        free(out); set_err(error, ERR_PARAM); return NULL;
    }
    CFDataRef r = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)reqll);
    free(out);
    return r;
}

static int gcm_crypt(int encrypt, const uint8_t *key, size_t klen, const uint8_t *nonce, size_t nlen,
                     const uint8_t *in, size_t len, uint8_t *out, uint8_t *tag) {
    const EVP_CIPHER *cipher = (klen == 16) ? EVP_aes_128_gcm() :
                               (klen == 24) ? EVP_aes_192_gcm() :
                               (klen == 32) ? EVP_aes_256_gcm() : NULL;
    if (!cipher) return 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return 0;
    int ok = 0, outl = 0, finl = 0;
    if (encrypt) {
        if (EVP_EncryptInit_ex(ctx, cipher, NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, (int)nlen, NULL) == 1 &&
            EVP_EncryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            (len == 0 || EVP_EncryptUpdate(ctx, out, &outl, in, (int)len) == 1) &&
            EVP_EncryptFinal_ex(ctx, out + outl, &finl) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1) {
            ok = 1;
        }
    } else {
        if (EVP_DecryptInit_ex(ctx, cipher, NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, (int)nlen, NULL) == 1 &&
            EVP_DecryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            (len == 0 || EVP_DecryptUpdate(ctx, out, &outl, in, (int)len) == 1) &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1 &&
            EVP_DecryptFinal_ex(ctx, out + outl, &finl) == 1) {
            ok = 1;
        }
    }
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

static int mgf1(int code, const uint8_t *seed, CFIndex seedLen, uint8_t *out, CFIndex outLen) {
    uint8_t h[64], cnt[4];
    CFIndex hlen = hash_len_for(code);
    if (!hlen || seedLen < 0 || outLen < 0) return 0;
    uint8_t *buf = malloc((size_t)seedLen + 4);
    if (!buf) return 0;
    memcpy(buf, seed, (size_t)seedLen);
    CFIndex done = 0;
    for (uint32_t i = 0; done < outLen; i++) {
        cnt[0] = (uint8_t)(i >> 24); cnt[1] = (uint8_t)(i >> 16); cnt[2] = (uint8_t)(i >> 8); cnt[3] = (uint8_t)i;
        memcpy(buf + seedLen, cnt, 4);
        if (!hash_data(code, buf, seedLen + 4, h)) { free(buf); return 0; }
        CFIndex n = outLen - done < hlen ? outLen - done : hlen;
        memcpy(out + done, h, (size_t)n);
        done += n;
    }
    free(buf);
    return 1;
}

static int mgf1_xor(int code, const uint8_t *seed, CFIndex seedLen, uint8_t *data, CFIndex dataLen) {
    uint8_t h[64], cnt[4];
    CFIndex hlen = hash_len_for(code);
    if (!hlen || seedLen < 0 || dataLen < 0) return 0;
    uint8_t *buf = malloc((size_t)seedLen + 4);
    if (!buf) return 0;
    memcpy(buf, seed, (size_t)seedLen);
    CFIndex done = 0;
    for (uint32_t i = 0; done < dataLen; i++) {
        cnt[0] = (uint8_t)(i >> 24); cnt[1] = (uint8_t)(i >> 16); cnt[2] = (uint8_t)(i >> 8); cnt[3] = (uint8_t)i;
        memcpy(buf + seedLen, cnt, 4);
        if (!hash_data(code, buf, seedLen + 4, h)) { free(buf); return 0; }
        CFIndex n = dataLen - done < hlen ? dataLen - done : hlen;
        for (CFIndex j = 0; j < n; j++) data[done + j] ^= h[j];
        done += n;
    }
    free(buf);
    return 1;
}

static int rsa_pkcs1_enc_pad(const uint8_t *msg, CFIndex mlen, uint8_t *em, CFIndex k) {
    if (k < 11 || mlen > k - 11) return 0;
    em[0] = 0x00; em[1] = 0x02;
    CFIndex pslen = k - mlen - 3;
    if (SecRandomCopyBytes(NULL, (size_t)pslen, em + 2) != 0) return 0;
    for (CFIndex i = 0; i < pslen; i++) {
        while (em[2 + i] == 0) if (SecRandomCopyBytes(NULL, 1, em + 2 + i) != 0) return 0;
    }
    em[2 + pslen] = 0x00;
    memcpy(em + 3 + pslen, msg, (size_t)mlen);
    return 1;
}

static int rsa_oaep_enc_pad(int code, const uint8_t *msg, CFIndex mlen, uint8_t *em, CFIndex k) {
    CFIndex hlen = hash_len_for(code);
    if (!hlen || k < 2 * hlen + 2 || mlen > k - 2 * hlen - 2) return 0;
    uint8_t lhash[64], seed[64], seedMask[64];
    if (!hash_data(code, (const uint8_t *)"", 0, lhash)) return 0;
    uint8_t *db = em + 1 + hlen;
    CFIndex dblen = k - hlen - 1;
    memcpy(db, lhash, (size_t)hlen);
    CFIndex pslen = k - mlen - 2 * hlen - 2;
    memset(db + hlen, 0, (size_t)pslen);
    db[hlen + pslen] = 0x01;
    memcpy(db + hlen + pslen + 1, msg, (size_t)mlen);
    if (SecRandomCopyBytes(NULL, (size_t)hlen, seed) != 0) return 0;
    if (!mgf1_xor(code, seed, hlen, db, dblen)) return 0;
    if (!mgf1(code, db, dblen, seedMask, hlen)) return 0;
    for (CFIndex i = 0; i < hlen; i++) em[1 + i] = seed[i] ^ seedMask[i];
    em[0] = 0x00;
    return 1;
}

static int rsa_pkcs1_dec_unpad(uint8_t *em, CFIndex k, uint8_t **msg, CFIndex *mlen) {
    if (k < 11 || em[0] != 0x00 || em[1] != 0x02) return 0;
    CFIndex i = 2;
    while (i < k && em[i] != 0x00) i++;
    if (i < 10 || i >= k) return 0;
    *msg = em + i + 1;
    *mlen = k - i - 1;
    return 1;
}

static int rsa_oaep_dec_unpad(int code, uint8_t *em, CFIndex k, uint8_t **msg, CFIndex *mlen) {
    CFIndex hlen = hash_len_for(code);
    if (!hlen || k < 2 * hlen + 2 || em[0] != 0x00) return 0;
    uint8_t lhash[64], seed[64];
    if (!hash_data(code, (const uint8_t *)"", 0, lhash)) return 0;
    uint8_t *db = em + 1 + hlen;
    CFIndex dblen = k - hlen - 1;
    if (!mgf1(code, db, dblen, seed, hlen)) return 0;
    for (CFIndex i = 0; i < hlen; i++) seed[i] ^= em[1 + i];
    if (!mgf1_xor(code, seed, hlen, db, dblen)) return 0;
    if (memcmp(db, lhash, (size_t)hlen) != 0) return 0;
    CFIndex i = hlen;
    while (i < dblen && db[i] == 0) i++;
    if (i >= dblen || db[i] != 0x01) return 0;
    *msg = db + i + 1;
    *mlen = dblen - i - 1;
    return 1;
}

static CFDataRef ecies_encrypt(struct __SecKey *k, AlgInfo *a, CFDataRef plaintext) {
    if (k->kind != 2 || k->keyClass != 0 || !k->ecX || !k->ecY || !a->hash) return NULL;
    CFIndex coord = k->ecCoordLen;
    if (coord <= 0 || coord > 66) return NULL;
    uint8_t ephPriv[66], ephX[66], ephY[66], z[66];
    if (!sec_ec_random_scalar(k->ecCurve, ephPriv)) return NULL;
    if (!sec_ec_pubkey(k->ecCurve, ephPriv, ephX, ephY)) return NULL;
    if (!sec_ecdh(k->ecCurve, ephPriv, k->ecX, k->ecY, z)) return NULL;
    uint8_t ephExt[133];
    CFIndex ephLen = 1 + 2 * coord;
    ephExt[0] = 0x04;
    memcpy(ephExt + 1, ephX, (size_t)coord);
    memcpy(ephExt + 1 + coord, ephY, (size_t)coord);
    uint8_t stream[32];
    if (!x963_kdf(a->hash, z, coord, ephExt, ephLen, stream, 32)) return NULL;
    const uint8_t *key = stream;
    uint8_t ivzero[16] = {0};
    const uint8_t *iv = a->variableIV ? stream + 16 : ivzero;
    CFIndex mlen = CFDataGetLength(plaintext);
    uint8_t *out = malloc((size_t)ephLen + (size_t)mlen + 16);
    if (!out) return NULL;
    memcpy(out, ephExt, (size_t)ephLen);
    uint8_t tag[16];
    int ok = gcm_crypt(1, key, 16, iv, 16, CFDataGetBytePtr(plaintext), (size_t)mlen, out + ephLen, tag);
    if (ok) memcpy(out + ephLen + mlen, tag, 16);
    CFDataRef r = ok ? CFDataCreate(kCFAllocatorDefault, out, ephLen + mlen + 16) : NULL;
    free(out);
    return r;
}

static CFDataRef ecies_decrypt(struct __SecKey *k, AlgInfo *a, CFDataRef ciphertext) {
    if (k->kind != 2 || !k->ecPriv || !a->hash) return NULL;
    CFIndex coord = k->ecCoordLen;
    if (coord <= 0 || coord > 66) return NULL;
    CFIndex ephLen = 1 + 2 * coord;
    CFIndex clen = CFDataGetLength(ciphertext);
    if (clen < ephLen + 16) return NULL;
    const uint8_t *cb = CFDataGetBytePtr(ciphertext);
    if (cb[0] != 0x04) return NULL;
    uint8_t z[66];
    if (!sec_ecdh(k->ecCurve, k->ecPriv, cb + 1, cb + 1 + coord, z)) return NULL;
    uint8_t stream[32];
    if (!x963_kdf(a->hash, z, coord, cb, ephLen, stream, 32)) return NULL;
    uint8_t ivzero[16] = {0};
    const uint8_t *iv = a->variableIV ? stream + 16 : ivzero;
    CFIndex mlen = clen - ephLen - 16;
    uint8_t *out = malloc((size_t)(mlen ? mlen : 1));
    if (!out) return NULL;
    uint8_t tag[16];
    memcpy(tag, cb + ephLen + mlen, 16);
    int ok = gcm_crypt(0, stream, 16, iv, 16, cb + ephLen, (size_t)mlen, out, tag);
    CFDataRef r = ok ? CFDataCreate(kCFAllocatorDefault, out, mlen) : NULL;
    free(out);
    return r;
}

CFDataRef SecKeyCreateEncryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef plaintext, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !plaintext || CFGetTypeID(plaintext) != CFDataGetTypeID()) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    AlgInfo a = parse_alg(algorithm);
    if (a.valid && a.isECIES) {
        CFDataRef r = ecies_encrypt(k, &a, plaintext);
        if (!r) set_err(error, ERR_PARAM);
        return r;
    }
    int hcode = 0;
    int kind = rsa_enc_kind(algorithm, &hcode);
    if (!kind || k->kind != 1 || k->keyClass != 0 || !k->n || !k->e) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    CFIndex klen = k->nLen;
    const uint8_t *m = CFDataGetBytePtr(plaintext);
    CFIndex mlen = CFDataGetLength(plaintext);
    if (kind == 3) {
        if (mlen > klen || klen > 1024) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t em[1024], ct[1024];
        memset(em, 0, (size_t)klen);
        memcpy(em + (klen - mlen), m, (size_t)mlen);
        if (!sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, em, klen, ct, klen)) { set_err(error, ERR_PARAM); return NULL; }
        return CFDataCreate(kCFAllocatorDefault, ct, klen);
    }
    if (kind == 4) {
        uint8_t aeskey[16];
        if (SecRandomCopyBytes(NULL, 16, aeskey) != 0) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t *em = malloc((size_t)klen);
        uint8_t *wrapped = malloc((size_t)klen);
        uint8_t *out = malloc((size_t)klen + (size_t)mlen + 16);
        CFDataRef r = NULL;
        if (em && wrapped && out) {
            int ok = rsa_oaep_enc_pad(hcode, aeskey, 16, em, klen) &&
                     sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, em, klen, wrapped, klen);
            uint8_t ivzero[12] = {0};
            uint8_t tag[16];
            if (ok) ok = gcm_crypt(1, aeskey, 16, ivzero, 12, m, (size_t)mlen, out + klen, tag);
            if (ok) {
                memcpy(out, wrapped, (size_t)klen);
                memcpy(out + klen + mlen, tag, 16);
                r = CFDataCreate(kCFAllocatorDefault, out, klen + mlen + 16);
            }
        }
        free(em); free(wrapped); free(out);
        if (!r) set_err(error, ERR_PARAM);
        return r;
    }
    uint8_t *em = malloc((size_t)klen);
    uint8_t *ct = malloc((size_t)klen);
    CFDataRef r = NULL;
    if (em && ct) {
        int ok = kind == 1 ? rsa_pkcs1_enc_pad(m, mlen, em, klen) : rsa_oaep_enc_pad(hcode, m, mlen, em, klen);
        if (ok) ok = sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, em, klen, ct, klen);
        if (ok) r = CFDataCreate(kCFAllocatorDefault, ct, klen);
    }
    free(em); free(ct);
    if (!r) set_err(error, ERR_PARAM);
    return r;
}

CFDataRef SecKeyCreateDecryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef ciphertext, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !ciphertext || CFGetTypeID(ciphertext) != CFDataGetTypeID()) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    AlgInfo a = parse_alg(algorithm);
    if (a.valid && a.isECIES) {
        CFDataRef r = ecies_decrypt(k, &a, ciphertext);
        if (!r) set_err(error, ERR_PARAM);
        return r;
    }
    int hcode = 0;
    int kind = rsa_enc_kind(algorithm, &hcode);
    if (!kind || k->kind != 1 || !k->n || (!k->d && !k->e)) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    CFIndex klen = k->nLen;
    CFIndex clen = CFDataGetLength(ciphertext);
    const uint8_t *ct = CFDataGetBytePtr(ciphertext);
    if (kind == 3) {
        if (clen != klen || klen > 1024) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t em[1024];
        int ok = k->d ? sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, ct, clen, em, klen)
                      : sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, ct, clen, em, klen);
        if (!ok) { set_err(error, ERR_PARAM); return NULL; }
        return CFDataCreate(kCFAllocatorDefault, em, klen);
    }
    if (kind == 4) {
        if (clen < klen + 16 || klen > 1024) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t em[1024];
        int ok = k->d ? sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, ct, klen, em, klen)
                      : sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, ct, klen, em, klen);
        if (!ok) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t *mm = NULL;
        CFIndex mlen = 0;
        if (!rsa_oaep_dec_unpad(hcode, em, klen, &mm, &mlen) || mlen != 16) { set_err(error, ERR_PARAM); return NULL; }
        uint8_t aeskey[16];
        memcpy(aeskey, mm, 16);
        CFIndex bodylen = clen - klen - 16;
        uint8_t *out = malloc((size_t)(bodylen ? bodylen : 1));
        if (!out) return NULL;
        uint8_t ivzero[12] = {0};
        uint8_t tag[16];
        memcpy(tag, ct + clen - 16, 16);
        ok = gcm_crypt(0, aeskey, 16, ivzero, 12, ct + klen, (size_t)bodylen, out, tag);
        CFDataRef r = ok ? CFDataCreate(kCFAllocatorDefault, out, bodylen) : NULL;
        free(out);
        if (!r) set_err(error, ERR_PARAM);
        return r;
    }
    if (clen != klen) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    uint8_t *em = malloc((size_t)klen);
    CFDataRef r = NULL;
    if (em) {
        int ok = k->d ? sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, ct, clen, em, klen)
                      : sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, ct, clen, em, klen);
        uint8_t *mm = NULL;
        CFIndex mlen = 0;
        if (ok) ok = kind == 1 ? rsa_pkcs1_dec_unpad(em, klen, &mm, &mlen) : rsa_oaep_dec_unpad(hcode, em, klen, &mm, &mlen);
        if (ok) r = CFDataCreate(kCFAllocatorDefault, mm, mlen);
    }
    free(em);
    if (!r) set_err(error, ERR_PARAM);
    return r;
}

/* B35: SecKey accessors, attribute dictionary and legacy raw operations. */

static CFDataRef key_copy_public_rep(SecKeyRef key) {
    SecKeyRef pub = SecKeyCopyPublicKey(key);
    if (!pub) return NULL;
    CFDataRef d = SecKeyCopyExternalRepresentation(pub, NULL);
    CFRelease(pub);
    return d;
}

CFDataRef SecKeyCopyModulus(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->keyClass != 0 || k->kind != 1 || !k->n) return NULL;
    return CFDataCreate(kCFAllocatorDefault, k->n, k->nLen);
}

CFDataRef SecKeyCopyExponent(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->keyClass != 0 || k->kind != 1 || !k->e) return NULL;
    return CFDataCreate(kCFAllocatorDefault, k->e, k->eLen);
}

OSStatus SecKeyCopyPublicBytes(SecKeyRef key, CFDataRef *serializedPublic) {
    if (!serializedPublic) return ERR_PARAM;
    *serializedPublic = NULL;
    if (!is_key_obj(key)) return ERR_PARAM;
    CFDataRef d = key_copy_public_rep(key);
    if (!d) return ERR_PARAM;
    *serializedPublic = d;
    return 0;
}

static const uint8_t OID_EC_CURVE_P256[] = {0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07};
static const uint8_t OID_EC_CURVE_P384[] = {0x2b,0x81,0x04,0x00,0x22};
static const uint8_t OID_EC_CURVE_P521[] = {0x2b,0x81,0x04,0x00,0x23};

CFDataRef SecKeyCopySubjectPublicKeyInfo(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    CFDataRef pk = key_copy_public_rep(key);
    if (!pk) return NULL;
    const uint8_t *oid = NULL, *curve = NULL;
    CFIndex oidlen = 0, curvelen = 0;
    if (k->kind == 1) {
        static const uint8_t o[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
        oid = o; oidlen = sizeof o;
    } else if (k->kind == 2) {
        static const uint8_t o[] = {0x2a,0x86,0x48,0xce,0x3d,0x02,0x01};
        oid = o; oidlen = sizeof o;
        if (k->ecCurve == SEC_EC_P256) { curve = OID_EC_CURVE_P256; curvelen = sizeof OID_EC_CURVE_P256; }
        else if (k->ecCurve == SEC_EC_P384) { curve = OID_EC_CURVE_P384; curvelen = sizeof OID_EC_CURVE_P384; }
        else if (k->ecCurve == SEC_EC_P521) { curve = OID_EC_CURVE_P521; curvelen = sizeof OID_EC_CURVE_P521; }
    }
    if (!oid) { CFRelease(pk); return NULL; }
    CFIndex pklen = CFDataGetLength(pk);
    CFIndex algbody = (1 + der_len_size(oidlen)) + oidlen + (k->kind == 1 ? 2 : 0) +
                      (curve ? (1 + der_len_size(curvelen)) + curvelen : 0);
    /* algorithm identifier for RSA carries a NULL parameter */
    CFIndex algcontent = algbody;
    CFIndex bitcontent = 1 + pklen;
    CFIndex seqcontent = (1 + der_len_size(algcontent)) + algcontent + (1 + der_len_size(bitcontent)) + bitcontent;
    CFIndex total = 1 + der_len_size(seqcontent) + seqcontent;
    uint8_t *buf = malloc((size_t)total);
    if (!buf) { CFRelease(pk); return NULL; }
    CFIndex pos = 0;
    buf[pos++] = 0x30;
    der_write_len(buf, &pos, seqcontent);
    buf[pos++] = 0x30;
    der_write_len(buf, &pos, algcontent);
    buf[pos++] = 0x06;
    der_write_len(buf, &pos, oidlen);
    memcpy(buf + pos, oid, (size_t)oidlen); pos += oidlen;
    if (k->kind == 1) { buf[pos++] = 0x05; buf[pos++] = 0x00; }
    if (curve) {
        buf[pos++] = 0x06;
        der_write_len(buf, &pos, curvelen);
        memcpy(buf + pos, curve, (size_t)curvelen); pos += curvelen;
    }
    buf[pos++] = 0x03;
    der_write_len(buf, &pos, bitcontent);
    buf[pos++] = 0x00;
    memcpy(buf + pos, CFDataGetBytePtr(pk), (size_t)pklen); pos += pklen;
    CFDataRef r = CFDataCreate(kCFAllocatorDefault, buf, pos);
    free(buf);
    CFRelease(pk);
    return r;
}

CFDataRef SecKeyCopyPublicKeyHash(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    CFDataRef pk = key_copy_public_rep(key);
    if (!pk) return NULL;
    uint8_t h[20];
    CC_SHA1(CFDataGetBytePtr(pk), (uint32_t)CFDataGetLength(pk), h);
    CFRelease(pk);
    return CFDataCreate(kCFAllocatorDefault, h, sizeof h);
}

OSStatus SecKeyCopyPersistentRef(SecKeyRef key, CFDataRef *persistentRef) {
    if (!persistentRef) return ERR_PARAM;
    *persistentRef = NULL;
    if (!is_key_obj(key)) return ERR_PARAM;
    CFDataRef ext = SecKeyCopyExternalRepresentation(key, NULL);
    uint8_t buf[36];
    memcpy(buf, "EDKP", 4);
    if (ext) {
        unsigned int dlen = 0;
        EVP_Digest(CFDataGetBytePtr(ext), (size_t)CFDataGetLength(ext), buf + 4, &dlen, EVP_sha256(), NULL);
        CFRelease(ext);
    } else {
        struct __SecKey *k = (struct __SecKey *)key;
        if (k->kind == 3 && k->symKey && k->symLen > 0) {
            unsigned int dlen = 0;
            EVP_Digest(k->symKey, (size_t)k->symLen, buf + 4, &dlen, EVP_sha256(), NULL);
        } else {
            uintptr_t ptr = (uintptr_t)key;
            unsigned int dlen = 0;
            EVP_Digest(&ptr, sizeof(ptr), buf + 4, &dlen, EVP_sha256(), NULL);
        }
    }
    *persistentRef = CFDataCreate(kCFAllocatorDefault, buf, sizeof(buf));
    return *persistentRef ? 0 : ERR_PARAM;
}

static void ad_set(CFMutableDictionaryRef d, const char *name, CFTypeRef v) {
    if (!v) return;
    CFStringRef ks = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    if (ks) { CFDictionarySetValue(d, ks, v); CFRelease(ks); }
}
static void ad_set_bool(CFMutableDictionaryRef d, const char *name, bool v) {
    ad_set(d, name, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static void ad_set_int(CFMutableDictionaryRef d, const char *name, CFIndex v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberCFIndexType, &v);
    if (n) { ad_set(d, name, n); CFRelease(n); }
}
static void ad_set_str(CFMutableDictionaryRef d, const char *name, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { ad_set(d, name, s); CFRelease(s); }
}

CFDictionaryRef SecKeyCopyAttributeDictionary(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    struct __SecKey *k = (struct __SecKey *)key;
    bool priv = k->keyClass == 1;
    bool rsa = k->kind == 1;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    CFIndex bits = rsa ? k->nLen * 8 : k->ecCoordLen * 8;
    CFDataRef pub = key_copy_public_rep(key);
    CFDataRef self = SecKeyCopyExternalRepresentation(key, NULL);
    CFDataRef klbl = NULL;
    if (pub) {
        uint8_t h[20];
        CC_SHA1(CFDataGetBytePtr(pub), (uint32_t)CFDataGetLength(pub), h);
        klbl = CFDataCreate(kCFAllocatorDefault, h, sizeof h);
    }
    ad_set_str(d, "class", "keys");
    ad_set_str(d, "kcls", priv ? "1" : "0");
    ad_set_str(d, "type", rsa ? "42" : "73");
    ad_set_int(d, "bsiz", bits);
    ad_set_int(d, "esiz", bits);
    ad_set(d, "klbl", klbl);
    ad_set(d, "v_Data", self);
    ad_set_bool(d, "perm", true);
    ad_set_bool(d, "snrc", false);
    ad_set_bool(d, "asen", false);
    ad_set_bool(d, "next", false);
    ad_set_bool(d, "sens", false);
    ad_set_bool(d, "vyrc", false);
    ad_set_bool(d, "modi", true);
    ad_set_bool(d, "extr", true);
    ad_set_bool(d, "priv", true);
    if (rsa) {
        if (priv) {
            ad_set_bool(d, "decr", true); ad_set_bool(d, "encr", false); ad_set_bool(d, "wrap", false);
            ad_set_bool(d, "sign", true); ad_set_bool(d, "vrfy", false); ad_set_bool(d, "unwp", true);
            ad_set_bool(d, "drve", false);
        } else {
            ad_set_bool(d, "decr", true); ad_set_bool(d, "encr", true); ad_set_bool(d, "wrap", true);
            ad_set_bool(d, "sign", false); ad_set_bool(d, "vrfy", true); ad_set_bool(d, "unwp", false);
            ad_set_bool(d, "drve", false);
        }
    } else {
        if (priv) {
            ad_set_bool(d, "decr", true); ad_set_bool(d, "encr", false); ad_set_bool(d, "wrap", false);
            ad_set_bool(d, "sign", true); ad_set_bool(d, "vrfy", false); ad_set_bool(d, "unwp", true);
            ad_set_bool(d, "drve", true);
        } else {
            ad_set_bool(d, "decr", false); ad_set_bool(d, "encr", true); ad_set_bool(d, "wrap", true);
            ad_set_bool(d, "sign", false); ad_set_bool(d, "vrfy", true); ad_set_bool(d, "unwp", false);
            ad_set_bool(d, "drve", false);
        }
    }
    if (klbl) CFRelease(klbl);
    if (self) CFRelease(self);
    if (pub) CFRelease(pub);
    return d;
}

static int raw_padding_hash(SecPadding padding) {
    switch (padding) {
        case kSecPaddingPKCS1SHA1: return SEC_HASH_SHA1;
        case kSecPaddingPKCS1SHA224: return HASH_SHA224_CODE;
        case kSecPaddingPKCS1SHA256: return SEC_HASH_SHA256;
        case kSecPaddingPKCS1SHA384: return SEC_HASH_SHA384;
        case kSecPaddingPKCS1SHA512: return SEC_HASH_SHA512;
        default: return 0;
    }
}

OSStatus SecKeyRawSign(SecKeyRef key, SecPadding padding, const uint8_t *dataToSign, size_t dataToSignLen, uint8_t *sig, size_t *sigLen) {
    if (!is_key_obj(key) || !dataToSign || !sig || !sigLen) return ERR_PARAM;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind != 1 || !k->n || !k->d || k->nLen > 1024) return ERR_PARAM;
    CFIndex kk = k->nLen;
    if (*sigLen < (size_t)kk) return ERR_PARAM;
    int ok = 0;
    if (padding == kSecPaddingNone) {
        if (dataToSignLen <= (size_t)kk) {
            uint8_t em[1024];
            memset(em, 0, (size_t)kk);
            memcpy(em + (kk - dataToSignLen), dataToSign, dataToSignLen);
            ok = sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, em, kk, sig, kk);
        }
    } else if (padding == kSecPaddingPKCS1) {
        ok = rsa_sign_t(k, dataToSign, (CFIndex)dataToSignLen, sig);
    } else {
        int h = raw_padding_hash(padding);
        CFIndex dl = 0;
        const uint8_t *di = h ? di_prefix(h, &dl) : NULL;
        if (di && dl + (CFIndex)dataToSignLen <= 1024) {
            uint8_t t[1024];
            memcpy(t, di, (size_t)dl);
            memcpy(t + dl, dataToSign, dataToSignLen);
            ok = rsa_sign_t(k, t, dl + (CFIndex)dataToSignLen, sig);
        }
    }
    if (!ok) return -9809;
    *sigLen = (size_t)kk;
    return 0;
}

OSStatus SecKeyRawVerify(SecKeyRef key, SecPadding padding, const uint8_t *signedData, size_t signedDataLen, const uint8_t *sig, size_t sigLen) {
    if (!is_key_obj(key) || !signedData || !sig) return ERR_PARAM;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind != 1 || !k->n || !k->e || k->nLen > 1024) return ERR_PARAM;
    if (sigLen != (size_t)k->nLen) return -9809;
    int ok = 0;
    if (padding == kSecPaddingNone) {
        uint8_t em[1024];
        if (sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, sig, (CFIndex)sigLen, em, k->nLen)) {
            CFIndex i = 0;
            while (i < k->nLen && em[i] == 0) i++;
            if ((size_t)(k->nLen - i) == signedDataLen && (signedDataLen == 0 || !memcmp(em + i, signedData, signedDataLen))) ok = 1;
        }
    } else if (padding == kSecPaddingPKCS1) {
        ok = rsa_verify_t(k, signedData, (CFIndex)signedDataLen, sig, (CFIndex)sigLen);
    } else {
        int h = raw_padding_hash(padding);
        CFIndex dl = 0;
        const uint8_t *di = h ? di_prefix(h, &dl) : NULL;
        if (di && dl + (CFIndex)signedDataLen <= 1024) {
            uint8_t t[1024];
            memcpy(t, di, (size_t)dl);
            memcpy(t + dl, signedData, signedDataLen);
            ok = rsa_verify_t(k, t, dl + (CFIndex)signedDataLen, sig, (CFIndex)sigLen);
        }
    }
    return ok ? 0 : -9809;
}

static SecKeyAlgorithm legacy_enc_alg(SecPadding padding) {
    if (padding == kSecPaddingPKCS1) return kSecKeyAlgorithmRSAEncryptionPKCS1;
    if (padding == kSecPaddingOAEP) return kSecKeyAlgorithmRSAEncryptionOAEPSHA1;
    if (padding == kSecPaddingNone) return kSecKeyAlgorithmRSAEncryptionRaw;
    return NULL;
}

OSStatus SecKeyEncrypt(SecKeyRef key, SecPadding padding, const uint8_t *plainText, size_t plainTextLen, uint8_t *cipherText, size_t *cipherTextLen) {
    if (!is_key_obj(key) || !plainText || !cipherText || !cipherTextLen) return ERR_PARAM;
    SecKeyAlgorithm alg = legacy_enc_alg(padding);
    if (!alg) return ERR_PARAM;
    CFDataRef in = CFDataCreate(kCFAllocatorDefault, plainText, (CFIndex)plainTextLen);
    if (!in) return ERR_PARAM;
    CFErrorRef err = NULL;
    CFDataRef out = SecKeyCreateEncryptedData(key, alg, in, &err);
    CFRelease(in);
    OSStatus st = out ? 0 : (err ? (OSStatus)CFErrorGetCode(err) : ERR_PARAM);
    if (err) CFRelease(err);
    if (!out) return st;
    CFIndex n = CFDataGetLength(out);
    if (*cipherTextLen < (size_t)n) { CFRelease(out); return ERR_PARAM; }
    memcpy(cipherText, CFDataGetBytePtr(out), (size_t)n);
    *cipherTextLen = (size_t)n;
    CFRelease(out);
    return 0;
}

OSStatus SecKeyDecrypt(SecKeyRef key, SecPadding padding, const uint8_t *cipherText, size_t cipherTextLen, uint8_t *plainText, size_t *plainTextLen) {
    if (!is_key_obj(key) || !cipherText || !plainText || !plainTextLen) return ERR_PARAM;
    SecKeyAlgorithm alg = legacy_enc_alg(padding);
    if (!alg) return ERR_PARAM;
    CFDataRef in = CFDataCreate(kCFAllocatorDefault, cipherText, (CFIndex)cipherTextLen);
    if (!in) return ERR_PARAM;
    CFErrorRef err = NULL;
    CFDataRef out = SecKeyCreateDecryptedData(key, alg, in, &err);
    CFRelease(in);
    OSStatus st = out ? 0 : (err ? (OSStatus)CFErrorGetCode(err) : ERR_PARAM);
    if (err) CFRelease(err);
    if (!out) return st;
    CFIndex n = CFDataGetLength(out);
    if (*plainTextLen < (size_t)n) { CFRelease(out); return ERR_PARAM; }
    memcpy(plainText, CFDataGetBytePtr(out), (size_t)n);
    *plainTextLen = (size_t)n;
    CFRelease(out);
    return 0;
}

OSStatus SecKeyGeneratePair(CFDictionaryRef parameters, SecKeyRef *publicKey, SecKeyRef *privateKey) {
    if (publicKey) *publicKey = NULL;
    if (privateKey) *privateKey = NULL;
    CFErrorRef err = NULL;
    SecKeyRef priv = SecKeyCreateRandomKey(parameters, &err);
    if (!priv) {
        if (err) CFRelease(err);
        return ERR_PARAM;
    }
    SecKeyRef pub = SecKeyCopyPublicKey(priv);
    if (privateKey) *privateKey = priv; else CFRelease(priv);
    if (publicKey) *publicKey = pub; else if (pub) CFRelease(pub);
    return 0;
}

void SecKeyGeneratePairAsync(CFDictionaryRef parameters, dispatch_queue_t deliveryQueue, SecKeyGeneratePairBlock result) {
    CFDictionaryRef paramsCopy = parameters ? CFDictionaryCreateCopy(kCFAllocatorDefault, parameters) : NULL;
    SecKeyGeneratePairBlock blockCopy = result ? Block_copy(result) : NULL;
    dispatch_queue_t target = deliveryQueue ? deliveryQueue : dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
    dispatch_async(target, ^{
        SecKeyRef pub = NULL, priv = NULL;
        CFErrorRef err = NULL;
        OSStatus st = SecKeyGeneratePair(paramsCopy, &pub, &priv);
        if (st) err = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, st, NULL);
        if (blockCopy) {
            blockCopy(pub, priv, err);
            Block_release(blockCopy);
        }
        if (err) CFRelease(err);
        if (pub) CFRelease(pub);
        if (priv) CFRelease(priv);
        if (paramsCopy) CFRelease(paramsCopy);
    });
}

static bool param_cfstring_eq(CFDictionaryRef params, CFStringRef key, CFStringRef value) {
    CFStringRef v = params ? (CFStringRef)CFDictionaryGetValue(params, key) : NULL;
    return v && CFGetTypeID(v) == CFStringGetTypeID() && CFEqual(v, value);
}

static SecKeyRef sym_key_new(const uint8_t *bytes, CFIndex len, bool fromData, int alg) {
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->kind = 3;
    k->symKey = dupb(bytes, len);
    if (!k->symKey && len > 0) { CFRelease(k); return NULL; }
    k->symLen = len;
    k->symBits = (int)(len * 8);
    k->symAlg = alg;
    k->symFromData = fromData;
    return k;
}

SecKeyRef SecKeyGenerateSymmetric(CFDictionaryRef parameters, CFErrorRef *error) {
    if (!parameters) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    /* Host defaults an unknown key-type string to AES (B102 golden:
     * bogus type with 128 bits yields an AES-128 key); known asymmetric
     * key types are still rejected. */
    bool isKnownAsym = param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeRSA) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeECSECPrimeRandom) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeEC) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeECDSA) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeDSA);
    bool isAES = !isKnownAsym && !param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeDES) && !param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyType3DES);
    bool isDES = param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeDES) || param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyType3DES);
    if (!isAES && !isDES) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67737, NULL);
        return NULL;
    }
    long bits = 128;
    CFNumberRef bn = (CFNumberRef)CFDictionaryGetValue(parameters, kSecAttrKeySizeInBits);
    if (bn && CFGetTypeID(bn) == CFNumberGetTypeID()) CFNumberGetValue(bn, kCFNumberLongType, &bits);
    if (!isAES || (bits != 128 && bits != 192 && bits != 256)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67735, NULL);
        return NULL;
    }
    uint8_t buf[32];
    arc4random_buf(buf, (size_t)(bits / 8));
    return sym_key_new(buf, bits / 8, false, isDES ? (param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyType3DES) ? 2 : 1) : 0);
}

SecKeyRef SecKeyCreateFromData(CFDictionaryRef parameters, CFDataRef keyData, CFErrorRef *error) {
    if (!parameters || !keyData) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    bool isSym = !CFDictionaryGetValue(parameters, kSecAttrKeyType) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeAES) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeDES) ||
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyType3DES);
    if (!isSym) {
        /* Host accepts an RSA public key in SPKI form here (B102 golden:
         * round-trips, block size = modulus size); EC public data in the
         * same external form is rejected, as are other inputs. */
        bool wantPub = !CFDictionaryGetValue(parameters, kSecAttrKeyClass) ||
            param_cfstring_eq(parameters, kSecAttrKeyClass, kSecAttrKeyClassPublic);
        if (wantPub && param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeRSA)) {
            SecKeyRef kk = parse_spki_rsa_public(CFDataGetBytePtr(keyData), CFDataGetLength(keyData));
            if (!kk) kk = parse_rsa_public_der(CFDataGetBytePtr(keyData), CFDataGetLength(keyData));
            if (kk) return kk;
        }
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -2147415792, NULL);
        return NULL;
    }
    return sym_key_new(CFDataGetBytePtr(keyData), CFDataGetLength(keyData), true,
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyType3DES) ? 2 :
        param_cfstring_eq(parameters, kSecAttrKeyType, kSecAttrKeyTypeDES) ? 1 : 0);
}

typedef struct { uint32_t ver; uint32_t guid[4]; uint32_t blobType, format, algId, keyClass, bits, attr, usage; uint8_t start[8], end[8]; uint32_t wrapAlg, wrapMode, reserved; } eden_cssm_key_header;
typedef struct { eden_cssm_key_header hdr; CSSM_DATA data; } eden_cssm_key;
_Static_assert(sizeof(eden_cssm_key_header) == 76, "cssm key header size");
_Static_assert(sizeof(eden_cssm_key) == 96, "cssm key size");

OSStatus SecKeyGetCSPHandle(SecKeyRef key, CSSM_CSP_HANDLE *cspHandle) {
    if (!key) return -25304;
    if (!is_key_obj(key)) return -25304;
    if (!cspHandle) return 4;
    *cspHandle = 1;
    return 0;
}

OSStatus SecKeyGetCSSMKey(SecKeyRef key, const void **cssmKey) {
    if (!key) return -25304;
    if (!is_key_obj(key)) return -25304;
    if (!cssmKey) return 4;
    struct __SecKey *k = (struct __SecKey *)key;
    eden_cssm_key *ck = calloc(1, sizeof(*ck));
    if (!ck) return ERR_PARAM;
    ck->hdr.ver = 2;
    if (k->kind == 1) {
        ck->hdr.algId = 42;
        ck->hdr.keyClass = k->keyClass == 1 ? 1 : 0;
        ck->hdr.bits = (uint32_t)k->nLen * 8;
        ck->hdr.blobType = k->keyClass == 1 ? 2 : 0;
        ck->hdr.format = k->keyClass == 1 ? 0 : 1;
        ck->hdr.attr = k->keyClass == 1 ? 56 : 36;
        ck->hdr.usage = 0x80000000u;
        if (k->keyClass != 1) {
            CFDataRef ext = SecKeyCopyExternalRepresentation(key, NULL);
            if (ext) {
                ck->data.Length = (size_t)CFDataGetLength(ext);
                ck->data.Data = dupb(CFDataGetBytePtr(ext), CFDataGetLength(ext));
                CFRelease(ext);
            }
        }
    } else if (k->kind == 2) {
        ck->hdr.keyClass = k->keyClass == 1 ? 1 : 0;
        ck->hdr.bits = (uint32_t)k->ecCoordLen * 8;
        ck->hdr.blobType = k->keyClass == 1 ? 2 : 0;
        ck->hdr.attr = k->keyClass == 1 ? 56 : 36;
        ck->hdr.usage = 0x80000000u;
    } else if (k->kind == 3) {
        ck->hdr.algId = 2147483649u;
        ck->hdr.keyClass = 2;
        ck->hdr.bits = (uint32_t)k->symBits;
        ck->hdr.blobType = 2;
        ck->hdr.attr = 32;
        ck->hdr.usage = 207;
    } else {
        free(ck);
        return -25304;
    }
    if (!ck->data.Data) {
        ck->data.Length = 8;
        ck->data.Data = dupb((const uint8_t *)"\0\0\0\0\0\0\0\0", 8);
    }
    *cssmKey = ck;
    return 0;
}

SecKeyRef SecKeyDeriveFromPassword(CFStringRef password, CFDictionaryRef parameters, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!password || !parameters) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    CFTypeRef saltv = CFDictionaryGetValue(parameters, kSecAttrSalt);
    if (!saltv || CFGetTypeID(saltv) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67771, NULL);
        return NULL;
    }
    long bits = 128;
    CFNumberRef bn = (CFNumberRef)CFDictionaryGetValue(parameters, kSecAttrKeySizeInBits);
    if (bn && CFGetTypeID(bn) == CFNumberGetTypeID()) CFNumberGetValue(bn, kCFNumberLongType, &bits);
    long nbytes = bits / 8;
    if (bits < 8 || nbytes < 1 || nbytes > 1048576) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67671, NULL);
        return NULL;
    }
    long rounds = 10000;
    CFNumberRef rn = (CFNumberRef)CFDictionaryGetValue(parameters, kSecAttrRounds);
    if (rn && CFGetTypeID(rn) == CFNumberGetTypeID()) {
        long rv = 0;
        CFNumberGetValue(rn, kCFNumberLongType, &rv);
        if (rv > 0) rounds = rv;
    }
    const EVP_MD *md = EVP_sha256();
    CFTypeRef prf = CFDictionaryGetValue(parameters, kSecAttrPRF);
    if (prf && CFGetTypeID(prf) == CFStringGetTypeID()) {
        if (CFEqual(prf, kSecAttrPRFHmacAlgSHA1)) md = EVP_sha1();
        else if (CFEqual(prf, kSecAttrPRFHmacAlgSHA224)) md = EVP_sha224();
        else if (CFEqual(prf, kSecAttrPRFHmacAlgSHA256)) md = EVP_sha256();
        else if (CFEqual(prf, kSecAttrPRFHmacAlgSHA384)) md = EVP_sha384();
        else if (CFEqual(prf, kSecAttrPRFHmacAlgSHA512)) md = EVP_sha512();
        else {
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
    }
    CFIndex pwlen = CFStringGetLength(password);
    CFIndex bufsz = CFStringGetMaximumSizeForEncoding(pwlen, kCFStringEncodingUTF8) + 1;
    char *pw = malloc((size_t)(bufsz > 0 ? bufsz : 1));
    if (!pw) return NULL;
    if (!CFStringGetCString(password, pw, bufsz, kCFStringEncodingUTF8)) { free(pw); return NULL; }
    uint8_t *derived = malloc((size_t)nbytes);
    if (!derived) { OPENSSL_cleanse(pw, strlen(pw)); free(pw); return NULL; }
    int ok = PKCS5_PBKDF2_HMAC(pw, (int)strlen(pw),
                               CFDataGetBytePtr(saltv), (int)CFDataGetLength(saltv),
                               (int)rounds, md, (int)nbytes, derived);
    OPENSSL_cleanse(pw, strlen(pw));
    free(pw);
    if (ok != 1) {
        OPENSSL_cleanse(derived, (size_t)nbytes);
        free(derived);
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67671, NULL);
        return NULL;
    }
    SecKeyRef k = sym_key_new(derived, nbytes, false, 0);
    OPENSSL_cleanse(derived, (size_t)nbytes);
    free(derived);
    return k;
}

static const EVP_CIPHER *aes_wrap_cipher_for_len(CFIndex klen) {
    if (klen == 16) return EVP_aes_128_wrap();
    if (klen == 24) return EVP_aes_192_wrap();
    if (klen == 32) return EVP_aes_256_wrap();
    return NULL;
}

CFDataRef SecKeyWrapSymmetric(SecKeyRef keyToWrap, SecKeyRef wrappingKey, CFDictionaryRef parameters, CFErrorRef *error) {
    (void)parameters;
    if (error) *error = NULL;
    if (!is_key_obj(keyToWrap) || !is_key_obj(wrappingKey)) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *kt = (struct __SecKey *)keyToWrap;
    struct __SecKey *kw = (struct __SecKey *)wrappingKey;
    if (kt->kind != 3 || !kt->symKey || kt->symLen < 16 || (kt->symLen % 8) != 0 ||
        kw->kind != 3 || !kw->symKey) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    const EVP_CIPHER *cipher = aes_wrap_cipher_for_len(kw->symLen);
    if (!cipher) { set_err(error, ERR_PARAM); return NULL; }
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    uint8_t *out = malloc((size_t)kt->symLen + 16);
    CFDataRef res = NULL;
    int outl = 0, finl = 0;
    if (ctx && out) {
        EVP_CIPHER_CTX_set_flags(ctx, EVP_CIPHER_CTX_FLAG_WRAP_ALLOW);
        if (EVP_EncryptInit_ex(ctx, cipher, NULL, kw->symKey, NULL) == 1 &&
            EVP_EncryptUpdate(ctx, out, &outl, kt->symKey, (int)kt->symLen) == 1 &&
            EVP_EncryptFinal_ex(ctx, out + outl, &finl) == 1) {
            res = CFDataCreate(kCFAllocatorDefault, out, (CFIndex)(outl + finl));
        }
    }
    EVP_CIPHER_CTX_free(ctx);
    free(out);
    if (!res) set_err(error, -67808);
    return res;
}

SecKeyRef SecKeyUnwrapSymmetric(CFDataRef *keyToUnwrap, SecKeyRef unwrappingKey, CFDictionaryRef parameters, CFErrorRef *error) {
    (void)parameters;
    if (error) *error = NULL;
    if (!keyToUnwrap || !*keyToUnwrap || CFGetTypeID(*keyToUnwrap) != CFDataGetTypeID() || !is_key_obj(unwrappingKey)) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    struct __SecKey *kw = (struct __SecKey *)unwrappingKey;
    CFIndex clen = CFDataGetLength(*keyToUnwrap);
    if (kw->kind != 3 || !kw->symKey || clen < 24 || (clen % 8) != 0) {
        set_err(error, ERR_PARAM);
        return NULL;
    }
    const EVP_CIPHER *cipher = aes_wrap_cipher_for_len(kw->symLen);
    if (!cipher) { set_err(error, ERR_PARAM); return NULL; }
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    uint8_t *out = malloc((size_t)clen);
    SecKeyRef res = NULL;
    int outl = 0, finl = 0;
    if (ctx && out) {
        EVP_CIPHER_CTX_set_flags(ctx, EVP_CIPHER_CTX_FLAG_WRAP_ALLOW);
        if (EVP_DecryptInit_ex(ctx, cipher, NULL, kw->symKey, NULL) == 1 &&
            EVP_DecryptUpdate(ctx, out, &outl, CFDataGetBytePtr(*keyToUnwrap), (int)clen) == 1 &&
            EVP_DecryptFinal_ex(ctx, out + outl, &finl) == 1) {
            res = sym_key_new(out, (CFIndex)(outl + finl), false, 0);
        }
    }
    if (out) { OPENSSL_cleanse(out, (size_t)clen); free(out); }
    EVP_CIPHER_CTX_free(ctx);
    if (!res) set_err(error, -67808);
    return res;
}

OSStatus SecKeyCreatePair(SecKeychainRef keychainRef, CSSM_ALGORITHMS algorithm, uint32_t keySizeInBits, CSSM_CC_HANDLE contextHandle, CSSM_KEYUSE publicKeyUsage, uint32_t publicKeyAttr, CSSM_KEYUSE privateKeyUsage, uint32_t privateKeyAttr, SecAccessRef initialAccess, SecKeyRef *publicKey, SecKeyRef *privateKey) {
    (void)keychainRef; (void)publicKeyUsage; (void)publicKeyAttr; (void)privateKeyUsage; (void)privateKeyAttr; (void)initialAccess; (void)publicKey; (void)privateKey;
    if (contextHandle != 0) return -67680;
    if (keySizeInBits == 0) return -67762;
    if (algorithm != 42) return -67747;
    sec_unimpl_once("SecKeyCreatePair");
    return -67738;
}

/* B55: SecIdentity preferences (in-process store, mirroring host per-app URI scope). */
static CFMutableDictionaryRef identity_pref_store(bool legacy) {
    static CFMutableDictionaryRef preferredStore = NULL;
    static CFMutableDictionaryRef legacyStore = NULL;
    if (legacy) {
        if (!legacyStore) legacyStore = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        return legacyStore;
    }
    if (!preferredStore) preferredStore = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return preferredStore;
}

static OSStatus identity_pref_set(bool legacy, SecIdentityRef identity, CFStringRef name, uint32_t keyUsage, CFArrayRef keyUsageArray) {
    (void)keyUsageArray;
    if (!name) return ERR_PARAM;
    CFStringRef key = name;
    CFStringRef ownedKey = NULL;
    if (legacy) {
        ownedKey = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("%@#%u"), name, (unsigned)keyUsage);
        key = ownedKey;
    }
    CFMutableDictionaryRef store = key ? identity_pref_store(legacy) : NULL;
    OSStatus st = 0;
    if (!store) st = ERR_PARAM;
    else if (!identity) CFDictionaryRemoveValue(store, key);
    else CFDictionarySetValue(store, key, identity);
    if (ownedKey) CFRelease(ownedKey);
    return st;
}

SecIdentityRef sec_identity_preferred_lookup(CFStringRef name) {
    if (!name) return NULL;
    CFMutableDictionaryRef store = identity_pref_store(false);
    CFTypeRef v = store ? CFDictionaryGetValue(store, name) : NULL;
    return v ? (SecIdentityRef)CFRetain(v) : NULL;
}

OSStatus SecIdentityCopyPreference(CFStringRef name, uint32_t keyUsage, CFArrayRef validIssuers, SecIdentityRef *identity) {
    (void)validIssuers;
    if (!identity) return ERR_NOT_FOUND;
    if (!name) return ERR_NOT_FOUND;
    CFStringRef key = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("%@#%u"), name, (unsigned)keyUsage);
    CFMutableDictionaryRef store = identity_pref_store(true);
    CFTypeRef v = key && store ? CFDictionaryGetValue(store, key) : NULL;
    if (key) CFRelease(key);
    if (!v) return ERR_NOT_FOUND;
    *identity = (SecIdentityRef)CFRetain(v);
    return 0;
}

OSStatus SecIdentitySetPreference(SecIdentityRef identity, CFStringRef name, uint32_t keyUsage) {
    return identity_pref_set(true, identity, name, keyUsage, NULL);
}

OSStatus SecIdentitySetPreferred(SecIdentityRef identity, CFStringRef name, CFArrayRef keyUsage) {
    return identity_pref_set(false, identity, name, 0, keyUsage);
}

OSStatus SecIdentityCopySystemIdentity(CFStringRef domain, SecIdentityRef *idRef, CFStringRef *actualDomain) {
    (void)domain;
    if (idRef) *idRef = NULL;
    if (actualDomain) *actualDomain = NULL;
    return ERR_NOT_FOUND;
}

OSStatus SecIdentitySetSystemIdentity(CFStringRef domain, SecIdentityRef identity) {
    (void)domain; (void)identity;
    sec_unimpl_once("SecIdentitySetSystemIdentity");
    return ERR_UNIMPL;
}

static SecKeyRef parse_ec_public_point(const uint8_t *p, CFIndex len) {
    if (!p || len < 3 || p[0] != 0x04) return NULL;
    CFIndex coord = (len - 1) / 2;
    int curve = coord == 32 ? SEC_EC_P256 : coord == 48 ? SEC_EC_P384 : coord == 66 ? SEC_EC_P521 : 0;
    if (!curve || 1 + 2 * coord != len) return NULL;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->kind = 2;
    k->ecCurve = curve;
    k->ecCoordLen = coord;
    k->ecX = dupb(p + 1, coord);
    k->ecY = dupb(p + 1 + coord, coord);
    if (!k->ecX || !k->ecY) { CFRelease(k); return NULL; }
    return k;
}

SecKeyRef SecKeyCreateFromPublicBytes(CFAllocatorRef allocator, CFIndex algorithmID, const uint8_t *keyData, CFIndex keyDataLength) {
    (void)allocator;
    if (!keyData || keyDataLength <= 0) return NULL;
    if (algorithmID == 1) return parse_rsa_public_der(keyData, keyDataLength);
    if (algorithmID == 3) return parse_ec_public_point(keyData, keyDataLength);
    return NULL;
}

SecKeyRef SecKeyCreateFromPublicData(CFAllocatorRef allocator, CFIndex algorithmID, CFDataRef serialized) {
    if (!serialized) return NULL;
    return SecKeyCreateFromPublicBytes(allocator, algorithmID, CFDataGetBytePtr(serialized), CFDataGetLength(serialized));
}

SecKeyRef SecKeyCreateFromSubjectPublicKeyInfoData(CFAllocatorRef allocator, CFDataRef subjectPublicKeyInfoData) {
    if (!subjectPublicKeyInfoData) return NULL;
    const uint8_t *data = CFDataGetBytePtr(subjectPublicKeyInfoData);
    CFIndex len = CFDataGetLength(subjectPublicKeyInfoData);
    const uint8_t *p = data, *end = data + len;
    const uint8_t *seq, *wh; CFIndex seqLen, wl;
    if (!der_read_tlv(&p, end, 0x30, &seq, &seqLen, &wh)) return NULL;
    const uint8_t *q = seq, *qend = seq + seqLen;
    const uint8_t *alg, *algWh; CFIndex algLen, algWl;
    if (!der_read_tlv(&q, qend, 0x30, &alg, &algLen, &algWh)) return NULL;
    const uint8_t *bs, *bsWh; CFIndex bsLen, bsWl;
    if (!der_read_tlv(&q, qend, 0x03, &bs, &bsLen, &bsWh) || bsLen < 1) return NULL;
    const uint8_t *a = alg, *aend = alg + algLen;
    const uint8_t *oid, *oidWh; CFIndex oidLen, oidWl;
    if (!der_read_tlv(&a, aend, 0x06, &oid, &oidLen, &oidWh)) return NULL;
    static const uint8_t rsaOid[] = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
    static const uint8_t ecOid[] = {0x2a,0x86,0x48,0xce,0x3d,0x02,0x01};
    if (oidLen == (CFIndex)sizeof rsaOid && memcmp(oid, rsaOid, sizeof rsaOid) == 0)
        return parse_spki_rsa_public(data, len);
    if (oidLen == (CFIndex)sizeof ecOid && memcmp(oid, ecOid, sizeof ecOid) == 0)
        return parse_ec_public_point(bs + 1, bsLen - 1);
    (void)allocator;
    return NULL;
}
