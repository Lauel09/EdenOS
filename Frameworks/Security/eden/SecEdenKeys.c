#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdio.h>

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
    bool permanent;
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
    free(k->n); free(k->e); free(k->d); free(k->p); free(k->q);
    free(k->ecX); free(k->ecY); free(k->ecPriv);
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

static SecKeyRef key_copy_public_inner(struct __SecKey *src) {
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->permanent = src->permanent;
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
        k->ecX = dupb(src->ecX, src->ecCoordLen);
        k->ecY = dupb(src->ecY, src->ecCoordLen);
        if (!k->ecX || !k->ecY) { CFRelease(k); return NULL; }
        return k;
    }
    CFRelease(k);
    return NULL;
}

SecKeyRef sec_key_create_from_cert(SecCertificateRef cert) {
    if (!cert) return NULL;
    SecKeyRef k = key_new();
    if (!k) return NULL;
    k->permanent = true;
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

SecKeyRef SecKeyCopyPublicKey(SecKeyRef key) {
    if (!is_key_obj(key)) return NULL;
    return key_copy_public_inner((struct __SecKey *)key);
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
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return NULL;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result);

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
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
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
        if (!k) k = parse_pkcs8(data, len);
    }
    if (!k && len > 0 && data[0] == 0x04) {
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
        if (!k) {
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
    if (!k && (ktype && str_has_prefix(ktype, "73")) && (len == 32 || len == 48 || len == 66)) {
        int curve = ec_curve_for_coord(len);
        k = key_new();
        if (k) {
            struct __SecKey *kk = (struct __SecKey *)k;
            kk->kind = 2; kk->keyClass = 1; kk->ecCurve = curve; kk->ecCoordLen = len;
            kk->ecPriv = dupb(data, len);
            kk->ecX = malloc(len); kk->ecY = malloc(len);
            if (!kk->ecPriv || !kk->ecX || !kk->ecY || !sec_ec_pubkey(curve, kk->ecPriv, kk->ecX, kk->ecY)) { CFRelease(k); k = NULL; }
        }
    }
    (void)ktype;
    if (k) ((struct __SecKey *)k)->permanent = true;
    if (!k && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return k;
}

SecKeyRef SecKeyCreateRandomKey(CFDictionaryRef parameters, CFErrorRef *error) {
    if (error) *error = NULL;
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
        if (bits < 512 || bits > 4096) {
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
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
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
    CFDictionarySetValue(d, CFSTR("priv"), kCFBooleanTrue);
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

static int alg_hash_code(CFStringRef alg, int *isECDSA, int *isDigest, int *isPSS) {
    char buf[160];
    if (!alg || CFGetTypeID(alg) != CFStringGetTypeID()) return 0;
    if (!CFStringGetCString(alg, buf, sizeof buf, kCFStringEncodingUTF8)) return 0;
    *isECDSA = strstr(buf, ":ECDSA:") != NULL;
    *isDigest = strstr(buf, ":digest-") != NULL;
    if (strstr(buf, "SHA512")) return SEC_HASH_SHA512;
    if (strstr(buf, "SHA384")) return SEC_HASH_SHA384;
    if (strstr(buf, "SHA256")) return SEC_HASH_SHA256;
    if (strstr(buf, "SHA224")) return HASH_SHA224_CODE;
    if (strstr(buf, "SHA1")) return SEC_HASH_SHA1;
    return 0;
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

CFDataRef SecKeyCreateSignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef dataToSign, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !dataToSign || CFGetTypeID(dataToSign) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    int isEC = 0, isDigest = 0, isPSS = 0;
    int code = alg_hash_code(algorithm, &isEC, &isDigest, &isPSS);
    CFIndex hlen = hash_len_for(code);
    if (!code || !hlen) {
        sec_unimpl_once("SecKeyCreateSignature algorithm");
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    uint8_t hash[64];
    const uint8_t *dptr = CFDataGetBytePtr(dataToSign);
    CFIndex dlen = CFDataGetLength(dataToSign);
    if (isDigest) {
        if (dlen != hlen) {
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
        memcpy(hash, dptr, hlen);
    } else {
        if (!hash_data(code, dptr, dlen, hash)) return NULL;
    }
    if (!isEC) {
        if (k->kind != 1 || !k->d) {
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -25291, NULL);
            return NULL;
        }
        uint8_t *sig = malloc(k->nLen);
        if (!sig) return NULL;
        CFIndex slen = 0;
        int ok = isPSS ? sec_rsa_pss_sign(k->n, k->nLen, k->d, k->dLen, rsa_hash_code_for(code), hash, hlen, sig, &slen)
                       : sec_rsa_pkcs1_sign(k->n, k->nLen, k->d, k->dLen, rsa_hash_code_for(code), hash, hlen, sig, &slen);
        if (!ok) {
            free(sig);
            if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
            return NULL;
        }
        CFDataRef r = CFDataCreate(kCFAllocatorDefault, sig, slen);
        free(sig);
        return r;
    }
    if (k->kind != 2 || !k->ecPriv) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -25291, NULL);
        return NULL;
    }
    uint8_t sigbuf[256];
    CFIndex slen = 0;
    if (!sec_ecdsa_sign(k->ecCurve, k->ecPriv, hash, hlen, sigbuf, &slen, sizeof sigbuf)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_UNIMPL, NULL);
        return NULL;
    }
    return CFDataCreate(kCFAllocatorDefault, sigbuf, slen);
}

Boolean SecKeyVerifySignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef signedData, CFDataRef signature, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !signedData || !signature || CFGetTypeID(signedData) != CFDataGetTypeID() || CFGetTypeID(signature) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return false;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    int isEC = 0, isDigest = 0, isPSS = 0;
    int code = alg_hash_code(algorithm, &isEC, &isDigest, &isPSS);
    CFIndex hlen = hash_len_for(code);
    if (!code || !hlen) {
        sec_unimpl_once("SecKeyVerifySignature algorithm");
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return false;
    }
    uint8_t hash[64];
    const uint8_t *dptr = CFDataGetBytePtr(signedData);
    CFIndex dlen = CFDataGetLength(signedData);
    if (isDigest) {
        if (dlen != hlen) return false;
        memcpy(hash, dptr, hlen);
    } else {
        if (!hash_data(code, dptr, dlen, hash)) return false;
    }
    const uint8_t *sig = CFDataGetBytePtr(signature);
    CFIndex siglen = CFDataGetLength(signature);
    if (!isEC) {
        if (k->kind != 1 || !k->n || !k->e) return false;
        int ok = isPSS ? sec_rsa_pss_verify(k->n, k->nLen, k->e, k->eLen, rsa_hash_code_for(code), hash, hlen, sig, siglen)
                       : sec_rsa_pkcs1_verify(k->n, k->nLen, k->e, k->eLen, rsa_hash_code_for(code), hash, hlen, sig, siglen);
        if (!ok && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67808, NULL);
        return ok ? true : false;
    }
    if (k->kind != 2 || !k->ecX || !k->ecY) return false;
    CFIndex coord = k->ecCoordLen;
    const uint8_t *p = sig, *end = sig + siglen;
    uint8_t r[66], s[66];
    uint8_t *outs[2] = {r, s};
    if (p >= end || *p++ != 0x30) return false;
    if (p >= end) return false;
    uint8_t lb = *p++;
    const uint8_t *seqend = end;
    if (lb & 0x80) {
        int nb = lb & 0x7f;
        if (nb == 0 || nb > 2 || p + nb > end) return false;
        CFIndex sl = 0;
        for (int i = 0; i < nb; i++) sl = (sl << 8) | *p++;
        seqend = sig + 2 + nb + sl;
        if (seqend > end) return false;
    } else {
        seqend = p + lb;
        if (seqend > end) return false;
    }
    for (int i = 0; i < 2; i++) {
        if (p >= seqend || *p++ != 0x02) return false;
        if (p >= seqend) return false;
        uint8_t ilb = *p++;
        CFIndex ilen = 0;
        const uint8_t *iend = NULL;
        if (ilb & 0x80) {
            int nb = ilb & 0x7f;
            if (nb == 0 || nb > 2 || p + nb > seqend) return false;
            for (int j = 0; j < nb; j++) ilen = (ilen << 8) | *p++;
        } else {
            ilen = ilb;
        }
        iend = p + ilen;
        if (iend > seqend) return false;
        while (ilen > 1 && p[0] == 0) { p++; ilen--; }
        if (ilen > coord) return false;
        memset(outs[i], 0, coord);
        memcpy(outs[i] + (coord - ilen), p, ilen);
        p = iend;
    }
    Boolean ok = sec_ecdsa_verify(k->ecCurve, k->ecX, k->ecY, hash, hlen, r, s) ? true : false;
    if (!ok && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67808, NULL);
    return ok;
}

size_t SecKeyGetBlockSize(SecKeyRef key) {
    if (!is_key_obj(key)) return 0;
    struct __SecKey *k = (struct __SecKey *)key;
    if (k->kind == 1) return (size_t)k->nLen;
    if (k->kind == 2) return (size_t)(2 * k->ecCoordLen + 8);
    return 0;
}

static int rsa_enc_kind(CFStringRef alg, int *hashCode) {
    char buf[160];
    *hashCode = 0;
    if (!alg || CFGetTypeID(alg) != CFStringGetTypeID()) return 0;
    if (!CFStringGetCString(alg, buf, sizeof buf, kCFStringEncodingUTF8)) return 0;
    if (strncmp(buf, "algid:encrypt:RSA:", 18) != 0) return 0;
    if (strstr(buf, ":PKCS1")) return 1;
    if (!strstr(buf, ":OAEP")) return 0;
    if (strstr(buf, "SHA512")) *hashCode = SEC_HASH_SHA512;
    else if (strstr(buf, "SHA384")) *hashCode = SEC_HASH_SHA384;
    else if (strstr(buf, "SHA256")) *hashCode = SEC_HASH_SHA256;
    else if (strstr(buf, "SHA224")) *hashCode = HASH_SHA224_CODE;
    else *hashCode = SEC_HASH_SHA1;
    return 2;
}

Boolean SecKeyIsAlgorithmSupported(SecKeyRef key, SecKeyOperationType operation, SecKeyAlgorithm algorithm) {
    if (!is_key_obj(key) || !algorithm || CFGetTypeID(algorithm) != CFStringGetTypeID()) return false;
    struct __SecKey *k = (struct __SecKey *)key;
    int isEC = 0, isDigest = 0, isPSS = 0, eh = 0;
    int code = alg_hash_code(algorithm, &isEC, &isDigest, &isPSS);
    int enc = rsa_enc_kind(algorithm, &eh);
    if (k->kind == 1) {
        switch (operation) {
            case kSecKeyOperationTypeSign: return !isEC && code != 0 && k->d != NULL;
            case kSecKeyOperationTypeVerify: return !isEC && code != 0;
            case kSecKeyOperationTypeEncrypt: return !isEC && enc != 0 && k->keyClass == 0;
            case kSecKeyOperationTypeDecrypt: return !isEC && enc != 0;
            default: return false;
        }
    }
    if (k->kind == 2) {
        if (operation == kSecKeyOperationTypeSign) return k->ecPriv && isEC && code != 0;
        if (operation == kSecKeyOperationTypeVerify) return isEC && code != 0;
        return false;
    }
    return false;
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

CFDataRef SecKeyCreateEncryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef plaintext, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !plaintext || CFGetTypeID(plaintext) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    int hcode = 0;
    int kind = rsa_enc_kind(algorithm, &hcode);
    if (!kind || k->kind != 1 || k->keyClass != 0 || !k->n || !k->e) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    CFIndex klen = k->nLen;
    uint8_t *em = malloc((size_t)klen);
    uint8_t *ct = malloc((size_t)klen);
    CFDataRef r = NULL;
    if (em && ct) {
        const uint8_t *m = CFDataGetBytePtr(plaintext);
        CFIndex mlen = CFDataGetLength(plaintext);
        int ok = kind == 1 ? rsa_pkcs1_enc_pad(m, mlen, em, klen) : rsa_oaep_enc_pad(hcode, m, mlen, em, klen);
        if (ok) ok = sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, em, klen, ct, klen);
        if (ok) r = CFDataCreate(kCFAllocatorDefault, ct, klen);
    }
    free(em); free(ct);
    if (!r && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return r;
}

CFDataRef SecKeyCreateDecryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef ciphertext, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!is_key_obj(key) || !ciphertext || CFGetTypeID(ciphertext) != CFDataGetTypeID()) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    struct __SecKey *k = (struct __SecKey *)key;
    int hcode = 0;
    int kind = rsa_enc_kind(algorithm, &hcode);
    if (!kind || k->kind != 1 || !k->n || (!k->d && !k->e)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    CFIndex klen = k->nLen;
    CFIndex clen = CFDataGetLength(ciphertext);
    if (clen != klen) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    uint8_t *em = malloc((size_t)klen);
    CFDataRef r = NULL;
    if (em) {
        const uint8_t *ct = CFDataGetBytePtr(ciphertext);
        int ok = k->d ? sec_rsa_private_op(k->n, k->nLen, k->d, k->dLen, ct, clen, em, klen)
                      : sec_rsa_public_op(k->n, k->nLen, k->e, k->eLen, ct, clen, em, klen);
        uint8_t *m = NULL;
        CFIndex mlen = 0;
        if (ok) ok = kind == 1 ? rsa_pkcs1_dec_unpad(em, klen, &m, &mlen) : rsa_oaep_dec_unpad(hcode, em, klen, &m, &mlen);
        if (ok) r = CFDataCreate(kCFAllocatorDefault, m, mlen);
    }
    free(em);
    if (!r && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
    return r;
}
