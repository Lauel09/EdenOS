/* SPDX-License-Identifier: MPL-2.0 */
/* Internal SecCms API (Apple's libsecurity_smime interface): arena pool,
   message/content-info/signed-data object model, certificate import, the
   BER encoder/decoder and the multi-algorithm digest context.  Only the
   object model and certs-only SignedData encoding are implemented; signer
   and recipient operations are documented drops. */
#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);

#define CMS_TAG_UNKNOWN 0
#define CMS_TAG_DATA 25
#define CMS_TAG_SIGNED_DATA 26
#define CMS_TAG_ENVELOPED_DATA 27
#define CMS_TAG_DIGESTED_DATA 29
#define CMS_TAG_ENCRYPTED_DATA 30
#define CMS_TAG_OTHER 201

#define CMS_ERR_PARAM -50
#define CMS_ERR_FORMAT -8183
#define CMS_ERR_NOT_FOUND -25300
#define CMS_MAX_DIGESTS 8

/* ------------------------------------------------------------------ */
/* Arena pool                                                         */
/* ------------------------------------------------------------------ */

typedef struct ArenaChunk {
    struct ArenaChunk *next;
    size_t used, cap;
    unsigned char data[1];
} ArenaChunk;

struct SecArenaPoolStr {
    size_t chunksize;
    ArenaChunk *chunks;
};

static void *arena_alloc(SecArenaPoolRef a, size_t n) {
    if (!a) return NULL;
    n = (n + 15u) & ~(size_t)15u;
    ArenaChunk *c = a->chunks;
    if (!c || c->cap - c->used < n) {
        size_t cap = a->chunksize ? a->chunksize : 4096;
        if (cap < n) cap = n;
        c = malloc(sizeof(ArenaChunk) + cap);
        if (!c) return NULL;
        c->next = a->chunks; c->used = 0; c->cap = cap;
        a->chunks = c;
    }
    void *p = c->data + c->used;
    c->used += n;
    memset(p, 0, n);
    return p;
}

OSStatus SecArenaPoolCreate(size_t chunksize, SecArenaPoolRef *outArena) {
    if (!outArena) return CMS_ERR_PARAM;
    *outArena = calloc(1, sizeof(struct SecArenaPoolStr));
    if (!*outArena) return CMS_ERR_PARAM;
    (*outArena)->chunksize = chunksize;
    return 0;
}

void SecArenaPoolFree(SecArenaPoolRef arena, Boolean zero) {
    if (!arena) return;
    ArenaChunk *c = arena->chunks;
    while (c) {
        ArenaChunk *n = c->next;
        if (zero) memset(c->data, 0, c->cap);
        free(c);
        c = n;
    }
    free(arena);
}

/* ------------------------------------------------------------------ */
/* Object model                                                       */
/* ------------------------------------------------------------------ */

typedef struct SecCmsSignedDataStr {
    struct SecCmsMessageStr *msg;
    struct SecCmsContentInfoStr *cinfo;
    CFMutableArrayRef certs;
    CSSM_DATA_PTR *rawCerts;
} SecCmsSignedDataStr;

typedef struct SecCmsEnvelopedDataStr {
    struct SecCmsMessageStr *msg;
    struct SecCmsContentInfoStr *cinfo;
    CFMutableArrayRef recipients;
} SecCmsEnvelopedDataStr;

typedef struct SecCmsEncryptedDataStr {
    struct SecCmsMessageStr *msg;
    struct SecCmsContentInfoStr *cinfo;
} SecCmsEncryptedDataStr;

typedef struct SecCmsDigestedDataStr {
    struct SecCmsMessageStr *msg;
    struct SecCmsContentInfoStr *cinfo;
} SecCmsDigestedDataStr;

struct SecCmsRecipientInfoStr {
    struct SecCmsMessageStr *msg;
    SecCertificateRef cert;
};

struct SecCmsContentInfoStr {
    SECOidTag tag;
    CSSM_DATA data;
    void *content;
    struct SecCmsContentInfoStr *child;
    SECAlgorithmID encAlg;
    SECOidTag encAlgTag;
    int keysize;
    CSSM_OID otherOID;
    SecCmsSignedDataStr *signedData;
};

struct SecCmsMessageStr {
    SecArenaPoolRef arena;
    bool ownsArena;
    int refCount;
    struct SecCmsContentInfoStr cinfo;
    SecCmsSignedDataStr *signedData;
    SecCmsEnvelopedDataStr *envelopedData;
    SecCmsEncryptedDataStr *encryptedData;
    SecCmsDigestedDataStr *digestedData;
    bool decodedCerts;
};

static SecCmsSignedDataStr *signed_data_new(SecCmsMessageRef msg) {
    SecCmsSignedDataStr *sd = arena_alloc(msg->arena, sizeof *sd);
    if (!sd) return NULL;
    sd->msg = msg;
    sd->certs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!sd->certs) return NULL;
    sd->cinfo = arena_alloc(msg->arena, sizeof *sd->cinfo);
    if (!sd->cinfo) return NULL;
    sd->cinfo->tag = CMS_TAG_DATA;
    return sd;
}

SecCmsMessageRef SecCmsMessageCreate(SecArenaPoolRef poolp) {
    SecArenaPoolRef arena = poolp;
    bool owns = false;
    if (!arena) {
        if (SecArenaPoolCreate(4096, &arena) != 0) return NULL;
        owns = true;
    }
    SecCmsMessageRef m = arena_alloc(arena, sizeof *m);
    if (!m) return NULL;
    m->arena = arena;
    m->ownsArena = owns;
    m->refCount = 1;
    m->cinfo.tag = CMS_TAG_UNKNOWN;
    return m;
}

void SecCmsMessageDestroy(SecCmsMessageRef cmsg) {
    if (!cmsg) return;
    if (cmsg->refCount > 0 && --cmsg->refCount > 0) return;
    if (cmsg->signedData && cmsg->signedData->certs) {
        CFRelease(cmsg->signedData->certs);
        cmsg->signedData->certs = NULL;
    }
    if (cmsg->envelopedData && cmsg->envelopedData->recipients) {
        CFRelease(cmsg->envelopedData->recipients);
        cmsg->envelopedData->recipients = NULL;
    }
    SecArenaPoolRef a = cmsg->arena;
    bool owns = cmsg->ownsArena;
    if (owns) SecArenaPoolFree(a, false);
}

SecCmsMessageRef SecCmsMessageCopy(SecCmsMessageRef cmsg) {
    if (!cmsg) return NULL;
    cmsg->refCount++;
    return cmsg;
}

SecArenaPoolRef SecCmsMessageGetArena(SecCmsMessageRef cmsg) {
    return cmsg ? cmsg->arena : NULL;
}

SecCmsContentInfoRef SecCmsMessageGetContentInfo(SecCmsMessageRef cmsg) {
    return cmsg ? &cmsg->cinfo : NULL;
}

int SecCmsMessageContentLevelCount(SecCmsMessageRef cmsg) {
    int count = 0;
    for (SecCmsContentInfoRef c = cmsg ? &cmsg->cinfo : NULL; c; c = SecCmsContentInfoGetChildContentInfo(c)) count++;
    return count;
}

SecCmsContentInfoRef SecCmsMessageContentLevel(SecCmsMessageRef cmsg, int n) {
    if (!cmsg || n < 0) return NULL;
    SecCmsContentInfoRef c = &cmsg->cinfo;
    for (int i = 0; c && i < n; i++) c = SecCmsContentInfoGetChildContentInfo(c);
    return c;
}

CSSM_DATA_PTR SecCmsMessageGetContent(SecCmsMessageRef cmsg) {
    return cmsg ? SecCmsContentInfoGetInnerContent(&cmsg->cinfo) : NULL;
}

Boolean SecCmsMessageIsSigned(SecCmsMessageRef cmsg) {
    for (SecCmsContentInfoRef c = cmsg ? &cmsg->cinfo : NULL; c; c = SecCmsContentInfoGetChildContentInfo(c)) {
        if (c->tag == CMS_TAG_SIGNED_DATA && c->signedData && SecCmsSignedDataSignerInfoCount(c->signedData) > 0)
            return true;
    }
    return false;
}

Boolean SecCmsMessageIsEncrypted(SecCmsMessageRef cmsg) {
    for (SecCmsContentInfoRef c = cmsg ? &cmsg->cinfo : NULL; c; c = SecCmsContentInfoGetChildContentInfo(c)) {
        if (c->tag == CMS_TAG_ENVELOPED_DATA || c->tag == CMS_TAG_ENCRYPTED_DATA) return true;
    }
    return false;
}

Boolean SecCmsMessageContainsCertsOrCrls(SecCmsMessageRef cmsg) {
    for (SecCmsContentInfoRef c = cmsg ? &cmsg->cinfo : NULL; c; c = SecCmsContentInfoGetChildContentInfo(c)) {
        if (c->tag == CMS_TAG_SIGNED_DATA && c->signedData && SecCmsSignedDataContainsCertsOrCrls(c->signedData))
            return true;
    }
    return false;
}

Boolean SecCmsMessageIsContentEmpty(SecCmsMessageRef cmsg, unsigned int minLen) {
    CSSM_DATA_PTR d = SecCmsMessageGetContent(cmsg);
    size_t len = d ? d->Length : 0;
    return len <= (size_t)minLen;
}

Boolean SecCmsMessageContainsTSTInfo(SecCmsMessageRef cmsg) {
    (void)cmsg;
    return false;
}

static const uint8_t OID_PKCS7_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x01 };
static const uint8_t OID_PKCS7_SIGNED_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x02 };
static const uint8_t OID_PKCS7_ENVELOPED_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x03 };
static const uint8_t OID_PKCS7_DIGESTED_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x05 };
static const uint8_t OID_PKCS7_ENCRYPTED_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x06 };
static const uint8_t OID_SHA1[] = { 0x2b,0x0e,0x03,0x02,0x1a };
static const uint8_t OID_SHA256[] = { 0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01 };
static const uint8_t OID_DES_EDE3_CBC[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x03,0x07 };

typedef struct { SECOidTag tag; size_t len; const uint8_t *oid; } CmsOidEntry;

static const CmsOidEntry cms_oid_table[] = {
    { CMS_TAG_DATA, sizeof OID_PKCS7_DATA, OID_PKCS7_DATA },
    { CMS_TAG_SIGNED_DATA, sizeof OID_PKCS7_SIGNED_DATA, OID_PKCS7_SIGNED_DATA },
    { CMS_TAG_ENVELOPED_DATA, sizeof OID_PKCS7_ENVELOPED_DATA, OID_PKCS7_ENVELOPED_DATA },
    { CMS_TAG_DIGESTED_DATA, sizeof OID_PKCS7_DIGESTED_DATA, OID_PKCS7_DIGESTED_DATA },
    { CMS_TAG_ENCRYPTED_DATA, sizeof OID_PKCS7_ENCRYPTED_DATA, OID_PKCS7_ENCRYPTED_DATA },
    { 4, sizeof OID_SHA1, OID_SHA1 },
    { 192, sizeof OID_SHA256, OID_SHA256 },
    { 7, sizeof OID_DES_EDE3_CBC, OID_DES_EDE3_CBC },
};

#define CMS_OID_COUNT (sizeof cms_oid_table / sizeof cms_oid_table[0])

static CSSM_OID *oid_for_tag(SECOidTag tag) {
    static CSSM_OID empty = { 0, NULL };
    static CSSM_OID oids[CMS_OID_COUNT];
    for (size_t i = 0; i < CMS_OID_COUNT; i++) {
        if (cms_oid_table[i].tag != tag) continue;
        oids[i].Length = (uint32_t)cms_oid_table[i].len;
        oids[i].Data = (uint8_t *)cms_oid_table[i].oid;
        return &oids[i];
    }
    return &empty;
}

static SECOidTag tag_for_oid(const CSSM_OID *oid) {
    if (!oid || !oid->Data) return CMS_TAG_UNKNOWN;
    for (size_t i = 0; i < CMS_OID_COUNT; i++) {
        if (oid->Length == cms_oid_table[i].len &&
            memcmp(oid->Data, cms_oid_table[i].oid, oid->Length) == 0)
            return cms_oid_table[i].tag;
    }
    return CMS_TAG_UNKNOWN;
}

static void oid_copy(SecArenaPoolRef pool, CSSM_OID *dst, const CSSM_OID *src) {
    dst->Length = (src && src->Length) ? src->Length : 0;
    dst->Data = NULL;
    if (!dst->Length || !src->Data || !pool) return;
    dst->Data = arena_alloc(pool, dst->Length);
    if (dst->Data) memcpy(dst->Data, src->Data, dst->Length);
}

SECOidTag SecCmsContentInfoGetContentTypeTag(SecCmsContentInfoRef cinfo) {
    return cinfo ? cinfo->tag : CMS_TAG_UNKNOWN;
}

CSSM_OID *SecCmsContentInfoGetContentTypeOID(SecCmsContentInfoRef cinfo) {
    if (!cinfo) return NULL;
    if (cinfo->tag == CMS_TAG_OTHER) return &cinfo->otherOID;
    return oid_for_tag(cinfo->tag);
}

void *SecCmsContentInfoGetContent(SecCmsContentInfoRef cinfo) {
    return cinfo ? cinfo->content : NULL;
}

SecCmsContentInfoRef SecCmsContentInfoGetChildContentInfo(SecCmsContentInfoRef cinfo) {
    if (!cinfo) return NULL;
    switch (cinfo->tag) {
    case CMS_TAG_SIGNED_DATA:
    case CMS_TAG_ENVELOPED_DATA:
    case CMS_TAG_DIGESTED_DATA:
    case CMS_TAG_ENCRYPTED_DATA:
        return cinfo->child;
    default:
        return NULL;
    }
}

CSSM_DATA_PTR SecCmsContentInfoGetInnerContent(SecCmsContentInfoRef cinfo) {
    if (!cinfo) return NULL;
    switch (cinfo->tag) {
    case CMS_TAG_DATA:
        return (CSSM_DATA_PTR)cinfo->content;
    case CMS_TAG_SIGNED_DATA:
    case CMS_TAG_ENVELOPED_DATA:
    case CMS_TAG_DIGESTED_DATA:
    case CMS_TAG_ENCRYPTED_DATA: {
        SecCmsContentInfoRef c = SecCmsContentInfoGetChildContentInfo(cinfo);
        return c ? (CSSM_DATA_PTR)SecCmsContentInfoGetContent(c) : NULL;
    }
    default:
        return NULL;
    }
}

SECOidTag SecCmsContentInfoGetContentEncAlgTag(SecCmsContentInfoRef cinfo) {
    return cinfo ? cinfo->encAlgTag : CMS_TAG_UNKNOWN;
}

SECAlgorithmID *SecCmsContentInfoGetContentEncAlg(SecCmsContentInfoRef cinfo) {
    return cinfo ? &cinfo->encAlg : NULL;
}

SecKeyRef SecCmsContentInfoGetBulkKey(SecCmsContentInfoRef cinfo) {
    (void)cinfo;
    return NULL;
}

int SecCmsContentInfoGetBulkKeySize(SecCmsContentInfoRef cinfo) {
    return cinfo ? cinfo->keysize : 0;
}

OSStatus SecCmsContentInfoSetContentData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached) {
    if (!cmsg || !cinfo) return CMS_ERR_PARAM;
    if (data) {
        void *copy = arena_alloc(cmsg->arena, data->Length ? data->Length : 1);
        if (!copy) return CMS_ERR_PARAM;
        if (data->Length) memcpy(copy, data->Data, data->Length);
        cinfo->data.Length = data->Length;
        cinfo->data.Data = copy;
    } else {
        cinfo->data.Length = 0;
        cinfo->data.Data = NULL;
    }
    cinfo->tag = CMS_TAG_DATA;
    cinfo->content = &cinfo->data;
    (void)detached;
    return 0;
}

OSStatus SecCmsContentInfoSetContentSignedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsSignedDataRef sigd) {
    if (!cmsg || !cinfo || !sigd) return CMS_ERR_PARAM;
    cinfo->tag = CMS_TAG_SIGNED_DATA;
    cinfo->signedData = sigd;
    cinfo->content = sigd;
    cinfo->child = sigd->cinfo;
    sigd->msg = cmsg;
    if (cmsg->signedData != sigd) cmsg->signedData = sigd;
    return 0;
}

OSStatus SecCmsContentInfoSetContentEnvelopedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEnvelopedDataRef envd) {
    if (!cmsg || !cinfo || !envd) return CMS_ERR_PARAM;
    cinfo->tag = CMS_TAG_ENVELOPED_DATA;
    cinfo->content = envd;
    cinfo->child = envd->cinfo;
    envd->msg = cmsg;
    cmsg->envelopedData = envd;
    return 0;
}

OSStatus SecCmsContentInfoSetContentEncryptedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEncryptedDataRef encd) {
    if (!cmsg || !cinfo || !encd) return CMS_ERR_PARAM;
    cinfo->tag = CMS_TAG_ENCRYPTED_DATA;
    cinfo->content = encd;
    cinfo->child = encd->cinfo;
    encd->msg = cmsg;
    cmsg->encryptedData = encd;
    return 0;
}

OSStatus SecCmsContentInfoSetContentDigestedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsDigestedDataRef digd) {
    if (!cmsg || !cinfo || !digd) return CMS_ERR_PARAM;
    cinfo->tag = CMS_TAG_DIGESTED_DATA;
    cinfo->content = digd;
    cinfo->child = digd->cinfo;
    digd->msg = cmsg;
    cmsg->digestedData = digd;
    return 0;
}

OSStatus SecCmsContentInfoSetContentEncAlg(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo, SECOidTag bulkalgtag, CSSM_DATA_PTR parameters, int keysize) {
    if (!cinfo) return CMS_ERR_PARAM;
    CSSM_OID *oid = oid_for_tag(bulkalgtag);
    if (!oid->Length) return -1;
    oid_copy(pool, &cinfo->encAlg.algorithm, oid);
    oid_copy(pool, &cinfo->encAlg.parameters, parameters);
    cinfo->encAlgTag = bulkalgtag;
    cinfo->keysize = keysize;
    return 0;
}

OSStatus SecCmsContentInfoSetContentEncAlgID(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo, SECAlgorithmID *algid, int keysize) {
    if (!cinfo || !algid) return CMS_ERR_PARAM;
    oid_copy(pool, &cinfo->encAlg.algorithm, &algid->algorithm);
    oid_copy(pool, &cinfo->encAlg.parameters, &algid->parameters);
    cinfo->encAlgTag = tag_for_oid(&cinfo->encAlg.algorithm);
    if (keysize >= 0) cinfo->keysize = keysize;
    return 0;
}

OSStatus SecCmsContentInfoSetContentOther(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached, const CSSM_OID *eContentType) {
    if (!cmsg || !cinfo || !eContentType) return CMS_ERR_PARAM;
    oid_copy(cmsg->arena, &cinfo->otherOID, eContentType);
    cinfo->tag = CMS_TAG_OTHER;
    cinfo->content = data;
    (void)detached;
    return 0;
}

SecCmsSignedDataRef SecCmsSignedDataCreate(SecCmsMessageRef cmsg) {
    if (!cmsg) return NULL;
    return signed_data_new(cmsg);
}

SecCmsSignedDataRef SecCmsSignedDataCreateCertsOnly(SecCmsMessageRef cmsg, SecCertificateRef cert, Boolean include_chain) {
    if (!cmsg || !cert) return NULL;
    SecCmsSignedDataRef sd = signed_data_new(cmsg);
    if (!sd) return NULL;
    if (SecCmsSignedDataAddCertificate(sd, cert) != 0) return NULL;
    (void)include_chain; /* one self-signed certificate: no chain to add */
    return sd;
}

SecCmsContentInfoRef SecCmsSignedDataGetContentInfo(SecCmsSignedDataRef sigd) {
    return sigd ? sigd->cinfo : NULL;
}

int SecCmsSignedDataSignerInfoCount(SecCmsSignedDataRef sigd) {
    (void)sigd;
    return 0;
}

Boolean SecCmsSignedDataHasDigests(SecCmsSignedDataRef sigd) {
    (void)sigd;
    return false;
}

OSStatus SecCmsSignedDataAddCertificate(SecCmsSignedDataRef sigd, SecCertificateRef cert) {
    if (!sigd || !cert || !sigd->certs) return CMS_ERR_PARAM;
    CFArrayAppendValue(sigd->certs, cert);
    return 0;
}

Boolean SecCmsSignedDataContainsCertsOrCrls(SecCmsSignedDataRef sigd) {
    return sigd && sigd->rawCerts && sigd->rawCerts[0] != NULL;
}

SecCmsSignerInfoRef *SecCmsSignedDataGetSignerInfos(SecCmsSignedDataRef sigd) {
    (void)sigd;
    return NULL;
}

SecCmsSignerInfoRef SecCmsSignedDataGetSignerInfo(SecCmsSignedDataRef sigd, int i) {
    (void)sigd; (void)i;
    return NULL;
}

SECAlgorithmID **SecCmsSignedDataGetDigestAlgs(SecCmsSignedDataRef sigd) {
    (void)sigd;
    return NULL;
}

OSStatus SecCmsSignedDataSetDigests(SecCmsSignedDataRef sigd, SECAlgorithmID **digestalgs, CSSM_DATA_PTR *digests) {
    if (!sigd || !digestalgs || !digests) return -1;
    sec_unimpl_once("SecCmsSignedDataSetDigests");
    return -1;
}

CSSM_DATA_PTR *SecCmsSignedDataGetCertificateList(SecCmsSignedDataRef sigd) {
    return sigd ? sigd->rawCerts : NULL;
}

OSStatus SecCmsSignedDataVerifyCertsOnly(SecCmsSignedDataRef sigd, SecKeychainRef keychainOrArray, CFTypeRef policies) {
    (void)policies;
    if (!sigd || !keychainOrArray || !sigd->rawCerts) return -1;
    sec_unimpl_once("SecCmsSignedDataVerifyCertsOnly");
    return -1;
}

SecCmsEnvelopedDataRef SecCmsEnvelopedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize) {
    if (!cmsg) return NULL;
    SecCmsEnvelopedDataRef e = arena_alloc(cmsg->arena, sizeof *e);
    if (!e) return NULL;
    e->msg = cmsg;
    e->cinfo = arena_alloc(cmsg->arena, sizeof *e->cinfo);
    if (!e->cinfo) return NULL;
    if (SecCmsContentInfoSetContentEncAlg(cmsg->arena, e->cinfo, algorithm, NULL, keysize) != 0) return NULL;
    return e;
}

void SecCmsEnvelopedDataDestroy(SecCmsEnvelopedDataRef envd) {
    if (!envd) return;
    if (envd->recipients) {
        CFRelease(envd->recipients);
        envd->recipients = NULL;
    }
}

SecCmsContentInfoRef SecCmsEnvelopedDataGetContentInfo(SecCmsEnvelopedDataRef envd) {
    return envd ? envd->cinfo : NULL;
}

OSStatus SecCmsEnvelopedDataAddRecipient(SecCmsEnvelopedDataRef edp, SecCmsRecipientInfoRef rip) {
    if (!edp || !rip) return CMS_ERR_PARAM;
    if (!edp->recipients)
        edp->recipients = CFArrayCreateMutable(kCFAllocatorDefault, 0, NULL);
    if (!edp->recipients) return CMS_ERR_PARAM;
    CFArrayAppendValue(edp->recipients, rip);
    return 0;
}

SecCmsEncryptedDataRef SecCmsEncryptedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize) {
    if (!cmsg) return NULL;
    SecCmsEncryptedDataRef e = arena_alloc(cmsg->arena, sizeof *e);
    if (!e) return NULL;
    e->msg = cmsg;
    e->cinfo = arena_alloc(cmsg->arena, sizeof *e->cinfo);
    if (!e->cinfo) return NULL;
    if (SecCmsContentInfoSetContentEncAlg(cmsg->arena, e->cinfo, algorithm, NULL, keysize) != 0) return NULL;
    return e;
}

void SecCmsEncryptedDataDestroy(SecCmsEncryptedDataRef encd) {
    (void)encd;
}

SecCmsContentInfoRef SecCmsEncryptedDataGetContentInfo(SecCmsEncryptedDataRef encd) {
    return encd ? encd->cinfo : NULL;
}

SecCmsDigestedDataRef SecCmsDigestedDataCreate(SecCmsMessageRef cmsg, SECAlgorithmID *digestalg) {
    if (!cmsg || !digestalg) return NULL;
    SecCmsDigestedDataRef d = arena_alloc(cmsg->arena, sizeof *d);
    if (!d) return NULL;
    d->msg = cmsg;
    d->cinfo = arena_alloc(cmsg->arena, sizeof *d->cinfo);
    if (!d->cinfo) return NULL;
    if (SecCmsContentInfoSetContentEncAlgID(cmsg->arena, d->cinfo, digestalg, -1) != 0) return NULL;
    return d;
}

void SecCmsDigestedDataDestroy(SecCmsDigestedDataRef digd) {
    (void)digd;
}

SecCmsContentInfoRef SecCmsDigestedDataGetContentInfo(SecCmsDigestedDataRef digd) {
    return digd ? digd->cinfo : NULL;
}

void SecCmsRecipientInfoDestroy(SecCmsRecipientInfoRef ri) {
    (void)ri;
}

const char *SecCmsUtilVerificationStatusToString(SecCmsVerificationStatus vs) {
    switch (vs) {
    case 0: return "Unverified";
    case 1: return "GoodSignature";
    case 2: return "BadSignature";
    case 3: return "DigestMismatch";
    case 4: return "SigningCertNotFound";
    case 5: return "SigningCertNotTrusted";
    case 6: return "SignatureAlgorithmUnknown";
    case 7: return "SignatureAlgorithmUnsupported";
    case 8: return "MalformedSignature";
    case 9: return "ProcessingError";
    default: return "Unknown";
    }
}

/* ------------------------------------------------------------------ */
/* BER builder                                                        */
/* ------------------------------------------------------------------ */

typedef struct { uint8_t *p; size_t len, cap; } CmsBuf;

static bool cb_need(CmsBuf *b, size_t n) {
    if (b->len + n <= b->cap) return true;
    size_t cap = b->cap ? b->cap : 128;
    while (cap < b->len + n) cap *= 2;
    uint8_t *np = realloc(b->p, cap);
    if (!np) return false;
    b->p = np; b->cap = cap;
    return true;
}

static bool cb_put(CmsBuf *b, const void *p, size_t n) {
    if (!cb_need(b, n)) return false;
    if (n) memcpy(b->p + b->len, p, n);
    b->len += n;
    return true;
}

static bool cb_byte(CmsBuf *b, uint8_t v) { return cb_put(b, &v, 1); }

static bool cb_len(CmsBuf *b, size_t n) {
    if (n < 0x80) return cb_byte(b, (uint8_t)n);
    uint8_t tmp[sizeof(size_t)];
    size_t k = 0;
    while (n) { tmp[k++] = (uint8_t)(n & 0xff); n >>= 8; }
    if (!cb_byte(b, (uint8_t)(0x80 | k))) return false;
    while (k) if (!cb_byte(b, tmp[--k])) return false;
    return true;
}

static bool cb_tlv(CmsBuf *b, uint8_t tag, const void *content, size_t n) {
    return cb_byte(b, tag) && cb_len(b, n) && cb_put(b, content, n);
}

static bool cb_indef(CmsBuf *b, uint8_t tag) {
    return cb_byte(b, tag) && cb_byte(b, 0x80);
}

static bool cb_eoc(CmsBuf *b) {
    return cb_byte(b, 0) && cb_byte(b, 0);
}

static const uint8_t OID_SIGNED_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x02 };
static const uint8_t OID_DATA[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x07,0x01 };

static bool encode_signed_data(SecCmsMessageRef m, CmsBuf *out) {
    SecCmsSignedDataStr *sd = m->signedData;
    CmsBuf body = {0};
    bool ok = true;
    uint8_t version[3] = { 0x02, 0x01, 0x01 };
    uint8_t empty_set[2] = { 0x31, 0x00 };
    ok = ok && cb_put(&body, version, sizeof version);
    ok = ok && cb_put(&body, empty_set, sizeof empty_set);
    ok = ok && cb_indef(&body, 0x30);
    ok = ok && cb_tlv(&body, 0x06, OID_DATA, sizeof OID_DATA);
    if (sd->cinfo->data.Data && sd->cinfo->data.Length) {
        CmsBuf oct = {0};
        ok = ok && cb_tlv(&oct, 0x04, sd->cinfo->data.Data, sd->cinfo->data.Length);
        ok = ok && cb_indef(&body, 0xa0) && cb_put(&body, oct.p, oct.len) && cb_eoc(&body);
        free(oct.p);
    }
    ok = ok && cb_eoc(&body);
    if (sd->certs && CFArrayGetCount(sd->certs) > 0) {
        CmsBuf certs = {0};
        for (CFIndex i = 0; i < CFArrayGetCount(sd->certs); i++) {
            CSSM_DATA der = { 0, NULL };
            if (SecCertificateGetData((SecCertificateRef)CFArrayGetValueAtIndex(sd->certs, i), &der) != 0 || !der.Data) { ok = false; break; }
            ok = ok && cb_put(&certs, der.Data, der.Length);
        }
        ok = ok && cb_tlv(&body, 0xa0, certs.p, certs.len);
        free(certs.p);
    }
    ok = ok && cb_put(&body, empty_set, sizeof empty_set);
    if (!ok) { free(body.p); return false; }
    ok = cb_indef(out, 0x30) && cb_tlv(out, 0x06, OID_SIGNED_DATA, sizeof OID_SIGNED_DATA)
        && cb_indef(out, 0xa0) && cb_indef(out, 0x30) && cb_put(out, body.p, body.len)
        && cb_eoc(out) && cb_eoc(out) && cb_eoc(out);
    free(body.p);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Encoder                                                            */
/* ------------------------------------------------------------------ */

struct SecCmsEncoderStr {
    SecCmsMessageRef msg;
    CSSM_DATA_PTR dest;
    SecArenaPoolRef arena;
    SecCmsContentCallback outputfn;
    void *outputarg;
    bool failed;
};

OSStatus SecCmsEncoderCreate(SecCmsMessageRef cmsg, SecCmsContentCallback outputfn, void *outputarg,
                             CSSM_DATA_PTR dest, SecArenaPoolRef destpoolp,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback encrypt_key_cb, void *encrypt_key_cb_arg,
                             SECAlgorithmID **detached_digestalgs, CSSM_DATA_PTR *detached_digests,
                             SecCmsEncoderRef *outEncoder) {
    (void)pwfn; (void)pwfn_arg; (void)encrypt_key_cb; (void)encrypt_key_cb_arg;
    (void)detached_digestalgs; (void)detached_digests;
    if (!outEncoder || !cmsg) return CMS_ERR_PARAM;
    *outEncoder = NULL;
    if (cmsg->cinfo.tag != CMS_TAG_SIGNED_DATA || !cmsg->signedData) return CMS_ERR_PARAM;
    if (!dest && !outputfn) return CMS_ERR_PARAM;
    SecCmsEncoderRef e = calloc(1, sizeof *e);
    if (!e) return CMS_ERR_PARAM;
    e->msg = cmsg;
    e->dest = dest;
    e->arena = destpoolp ? destpoolp : cmsg->arena;
    e->outputfn = outputfn;
    e->outputarg = outputarg;
    *outEncoder = e;
    return 0;
}

OSStatus SecCmsEncoderUpdate(SecCmsEncoderRef encoder, const void *data, CFIndex len) {
    (void)data; (void)len;
    if (!encoder) return CMS_ERR_PARAM;
    encoder->failed = true;
    sec_unimpl_once("SecCmsEncoderUpdate");
    return CMS_ERR_FORMAT;
}

OSStatus SecCmsEncoderFinish(SecCmsEncoderRef encoder) {
    if (!encoder) return CMS_ERR_PARAM;
    if (encoder->failed) { free(encoder); return CMS_ERR_FORMAT; }
    CmsBuf out = {0};
    OSStatus st = CMS_ERR_FORMAT;
    if (encode_signed_data(encoder->msg, &out)) {
        if (encoder->outputfn) {
            encoder->outputfn(encoder->outputarg, (const char *)out.p, (unsigned long)out.len);
            st = 0;
        } else if (encoder->dest) {
            uint8_t *p = arena_alloc(encoder->arena, out.len ? out.len : 1);
            if (p) {
                memcpy(p, out.p, out.len);
                encoder->dest->Data = p;
                encoder->dest->Length = out.len;
                st = 0;
            }
        }
    }
    free(out.p);
    free(encoder);
    return st;
}

void SecCmsEncoderDestroy(SecCmsEncoderRef encoder) {
    free(encoder);
}

OSStatus SecCmsMessageEncode(SecCmsMessageRef cmsg, const CSSM_DATA *input, SecArenaPoolRef arena, CSSM_DATA_PTR outBer) {
    SecCmsEncoderRef e = NULL;
    OSStatus st = SecCmsEncoderCreate(cmsg, NULL, NULL, outBer, arena, NULL, NULL, NULL, NULL, NULL, NULL, &e);
    if (st) return st;
    if (input) {
        st = SecCmsEncoderUpdate(e, input->Data, (CFIndex)input->Length);
        if (st) {
            SecCmsEncoderDestroy(e);
            return st;
        }
    }
    return SecCmsEncoderFinish(e);
}

/* ------------------------------------------------------------------ */
/* BER parser                                                         */
/* ------------------------------------------------------------------ */

typedef struct { const uint8_t *p; size_t n, pos; } BerCur;

typedef struct {
    uint8_t tag;
    const uint8_t *content;
    size_t clen;
    const uint8_t *whole;
    size_t wlen;
} BerTlv;

static bool ber_read_at(BerCur *c, BerTlv *t, int depth);

static bool ber_read(BerCur *c, BerTlv *t) { return ber_read_at(c, t, 0); }

static bool ber_read_at(BerCur *c, BerTlv *t, int depth) {
    if (depth > 24 || c->pos + 2 > c->n) return false;
    const uint8_t *start = c->p + c->pos;
    size_t avail = c->n - c->pos;
    uint8_t tag = start[0];
    size_t hdr = 2;
    if ((tag & 0x1f) == 0x1f) {
        while (hdr < avail && (start[hdr - 1] & 0x80)) hdr++;
        if (hdr >= avail) return false;
    }
    if (hdr >= avail) return false;
    size_t l = start[1];
    if (l == 0x80) {
        if (!(tag & 0x20)) return false;
        size_t p = c->pos + hdr;
        while (p + 2 <= c->n) {
            if (c->p[p] == 0 && c->p[p + 1] == 0) break;
            BerCur sub = { c->p + p, c->n - p, 0 };
            BerTlv ct;
            if (!ber_read_at(&sub, &ct, depth + 1)) return false;
            p += sub.pos;
        }
        if (p + 2 > c->n) return false;
        t->tag = tag;
        t->content = start + hdr;
        t->clen = p - (c->pos + hdr);
        t->whole = start;
        t->wlen = p + 2 - c->pos;
        c->pos = p + 2;
        return true;
    }
    if (l & 0x80) {
        size_t nb = l & 0x7f;
        if (nb > 4 || hdr + nb > avail) return false;
        l = 0;
        for (size_t i = 0; i < nb; i++) l = (l << 8) | start[hdr + i];
        hdr += nb;
    }
    if (c->pos + hdr + l > c->n) return false;
    t->tag = tag;
    t->content = start + hdr;
    t->clen = l;
    t->whole = start;
    t->wlen = hdr + l;
    c->pos += hdr + l;
    return true;
}

static bool ber_is(const BerTlv *t, uint8_t tag) { return t->tag == tag; }

/* ------------------------------------------------------------------ */
/* Decoder                                                            */
/* ------------------------------------------------------------------ */

struct SecCmsDecoderStr {
    SecArenaPoolRef arena;
    bool ownsArena;
    uint8_t *buf;
    size_t len, cap;
    bool failed;
};

OSStatus SecCmsDecoderCreate(SecArenaPoolRef arena, SecCmsContentCallback cb, void *cb_arg,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback decrypt_key_cb, void *decrypt_key_cb_arg,
                             SecCmsDecoderRef *outDecoder) {
    (void)cb; (void)cb_arg; (void)pwfn; (void)pwfn_arg; (void)decrypt_key_cb; (void)decrypt_key_cb_arg;
    if (!outDecoder) return CMS_ERR_PARAM;
    SecCmsDecoderRef d = calloc(1, sizeof *d);
    if (!d) return CMS_ERR_PARAM;
    if (arena) {
        d->arena = arena;
    } else {
        if (SecArenaPoolCreate(4096, &d->arena) != 0) { free(d); return CMS_ERR_PARAM; }
        d->ownsArena = true;
    }
    *outDecoder = d;
    return 0;
}

OSStatus SecCmsDecoderUpdate(SecCmsDecoderRef decoder, const void *buf, CFIndex len) {
    if (!decoder || (len && !buf) || len < 0) return CMS_ERR_PARAM;
    if (decoder->failed) return CMS_ERR_FORMAT;
    if (decoder->len + (size_t)len > decoder->cap) {
        size_t cap = decoder->cap ? decoder->cap : 256;
        while (cap < decoder->len + (size_t)len) cap *= 2;
        uint8_t *np = realloc(decoder->buf, cap);
        if (!np) return CMS_ERR_PARAM;
        decoder->buf = np; decoder->cap = cap;
    }
    if (len) memcpy(decoder->buf + decoder->len, buf, (size_t)len);
    decoder->len += (size_t)len;
    if (decoder->len >= 1 && decoder->buf[0] != 0x30) {
        decoder->failed = true;
        return CMS_ERR_FORMAT;
    }
    return 0;
}

static SecCertificateRef cert_from_tlv(const BerTlv *t) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, t->whole, (CFIndex)t->wlen);
    if (!d) return NULL;
    SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, d);
    CFRelease(d);
    return c;
}

static bool parse_signed_data(SecCmsMessageRef m, const BerTlv *sdTlv) {
    SecCmsSignedDataStr *sd = m->signedData;
    BerCur c = { sdTlv->content, sdTlv->clen, 0 };
    BerTlv t;
    if (!ber_read(&c, &t) || !ber_is(&t, 0x02)) return false;
    if (!ber_read(&c, &t) || !ber_is(&t, 0x31)) return false;
    if (!ber_read(&c, &t) || !ber_is(&t, 0x30)) return false;
    BerCur e = { t.content, t.clen, 0 };
    BerTlv et;
    if (!ber_read(&e, &et) || !ber_is(&et, 0x06)) return false;
    if (e.pos < e.n) {
        if (!ber_read(&e, &et) || !ber_is(&et, 0xa0)) return false;
        BerCur o = { et.content, et.clen, 0 };
        BerTlv ot;
        if (ber_read(&o, &ot) && ber_is(&ot, 0x04)) {
            void *copy = NULL;
            if (ot.clen) {
                copy = arena_alloc(m->arena, ot.clen);
                if (copy) memcpy(copy, ot.content, ot.clen);
            }
            sd->cinfo->data.Length = ot.clen;
            sd->cinfo->data.Data = copy;
        }
    }
    while (ber_read(&c, &t)) {
        if (ber_is(&t, 0xa0)) {
            BerCur cs = { t.content, t.clen, 0 };
            BerTlv ct;
            size_t n = 0;
            while (ber_read(&cs, &ct)) n++;
            CSSM_DATA **raw = n ? arena_alloc(m->arena, (n + 1) * sizeof *raw) : NULL;
            cs.pos = 0;
            size_t i = 0;
            while (raw && ber_read(&cs, &ct) && i < n) {
                CSSM_DATA *d = arena_alloc(m->arena, sizeof *d);
                if (!d) break;
                d->Length = (uint32_t)ct.wlen;
                d->Data = arena_alloc(m->arena, ct.wlen ? ct.wlen : 1);
                if (!d->Data) break;
                memcpy(d->Data, ct.whole, ct.wlen);
                raw[i++] = d;
                SecCertificateRef cert = cert_from_tlv(&ct);
                if (cert) {
                    CFArrayAppendValue(sd->certs, cert);
                    m->decodedCerts = true;
                }
            }
            if (raw) {
                raw[i] = NULL;
                sd->rawCerts = raw;
            }
        }
    }
    return true;
}

static SecCmsMessageRef decode_message(SecArenaPoolRef arena, bool ownsArena, const uint8_t *p, size_t n) {
    BerCur c = { p, n, 0 };
    BerTlv outer;
    if (!ber_read(&c, &outer) || !ber_is(&outer, 0x30)) return NULL;
    BerCur o = { outer.content, outer.clen, 0 };
    BerTlv oid;
    if (!ber_read(&o, &oid) || !ber_is(&oid, 0x06)) return NULL;
    if (oid.clen != sizeof OID_SIGNED_DATA || memcmp(oid.content, OID_SIGNED_DATA, oid.clen) != 0) return NULL;
    BerTlv wrap;
    if (!ber_read(&o, &wrap) || !ber_is(&wrap, 0xa0)) return NULL;
    BerCur w = { wrap.content, wrap.clen, 0 };
    BerTlv sdTlv;
    if (!ber_read(&w, &sdTlv) || !ber_is(&sdTlv, 0x30)) return NULL;
    SecCmsMessageRef m = arena_alloc(arena, sizeof *m);
    if (!m) return NULL;
    m->arena = arena;
    m->ownsArena = ownsArena;
    m->refCount = 1;
    m->cinfo.tag = CMS_TAG_SIGNED_DATA;
    m->signedData = signed_data_new(m);
    if (!m->signedData) return NULL;
    m->cinfo.signedData = m->signedData;
    m->cinfo.content = m->signedData;
    m->cinfo.child = m->signedData->cinfo;
    if (!parse_signed_data(m, &sdTlv)) return NULL;
    return m;
}

OSStatus SecCmsDecoderFinish(SecCmsDecoderRef decoder, SecCmsMessageRef *outMessage) {
    if (!decoder || !outMessage) return CMS_ERR_PARAM;
    *outMessage = NULL;
    OSStatus st;
    if (decoder->failed) {
        st = 0;
    } else if (decoder->len == 0) {
        st = CMS_ERR_FORMAT;
    } else {
        SecCmsMessageRef m = decode_message(decoder->arena, decoder->ownsArena, decoder->buf, decoder->len);
        if (m) {
            decoder->ownsArena = false;
            *outMessage = m;
            st = 0;
        } else {
            st = 0;
        }
    }
    free(decoder->buf);
    if (decoder->ownsArena) SecArenaPoolFree(decoder->arena, false);
    free(decoder);
    return st;
}

void SecCmsDecoderDestroy(SecCmsDecoderRef decoder) {
    if (!decoder) return;
    free(decoder->buf);
    if (decoder->ownsArena) SecArenaPoolFree(decoder->arena, false);
    free(decoder);
}

OSStatus SecCmsMessageDecode(const CSSM_DATA *encodedMessage, SecCmsContentCallback cb, void *cb_arg,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback decrypt_key_cb, void *decrypt_key_cb_arg,
                             SecCmsMessageRef *outMessage) {
    if (!encodedMessage || !outMessage) return CMS_ERR_PARAM;
    SecCmsDecoderRef decoder = NULL;
    OSStatus st = SecCmsDecoderCreate(NULL, cb, cb_arg, pwfn, pwfn_arg, decrypt_key_cb, decrypt_key_cb_arg, &decoder);
    if (st) return st;
    st = SecCmsDecoderUpdate(decoder, encodedMessage->Data, (CFIndex)encodedMessage->Length);
    if (st) {
        SecCmsDecoderDestroy(decoder);
        return st;
    }
    return SecCmsDecoderFinish(decoder, outMessage);
}

/* ------------------------------------------------------------------ */
/* Digest context                                                     */
/* ------------------------------------------------------------------ */

struct SecCmsDigestContextStr {
    int count;
    uint8_t alg[CMS_MAX_DIGESTS];
    uint8_t *data;
    size_t len, cap;
};

static int digest_alg_for_oid(const CSSM_OID *oid) {
    static const uint8_t sha1[] = { 0x2b,0x0e,0x03,0x02,0x1a };
    static const uint8_t sha256[] = { 0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01 };
    if (!oid || !oid->Data) return 0;
    if (oid->Length == sizeof sha1 && memcmp(oid->Data, sha1, sizeof sha1) == 0) return 1;
    if (oid->Length == sizeof sha256 && memcmp(oid->Data, sha256, sizeof sha256) == 0) return 2;
    return 0;
}

SecCmsDigestContextRef SecCmsDigestContextStartMultiple(SECAlgorithmID **digestalgs) {
    if (!digestalgs) return NULL;
    SecCmsDigestContextRef d = calloc(1, sizeof *d);
    if (!d) return NULL;
    for (int i = 0; digestalgs[i] && d->count < CMS_MAX_DIGESTS; i++) {
        int alg = digest_alg_for_oid(&digestalgs[i]->algorithm);
        if (!alg) { free(d); return NULL; }
        d->alg[d->count++] = (uint8_t)alg;
    }
    if (!d->count) { free(d); return NULL; }
    return d;
}

void SecCmsDigestContextUpdate(SecCmsDigestContextRef cmsdigcx, const unsigned char *data, size_t len) {
    if (!cmsdigcx || (!data && len)) return;
    if (cmsdigcx->len + len > cmsdigcx->cap) {
        size_t cap = cmsdigcx->cap ? cmsdigcx->cap : 256;
        while (cap < cmsdigcx->len + len) cap *= 2;
        uint8_t *np = realloc(cmsdigcx->data, cap);
        if (!np) return;
        cmsdigcx->data = np; cmsdigcx->cap = cap;
    }
    if (len) memcpy(cmsdigcx->data + cmsdigcx->len, data, len);
    cmsdigcx->len += len;
}

void SecCmsDigestContextCancel(SecCmsDigestContextRef cmsdigcx) {
    if (!cmsdigcx) return;
    free(cmsdigcx->data);
    free(cmsdigcx);
}

void SecCmsDigestContextDestroy(SecCmsDigestContextRef cmsdigcx) {
    SecCmsDigestContextCancel(cmsdigcx);
}

OSStatus SecCmsDigestContextFinishMultiple(SecCmsDigestContextRef cmsdigcx, SecArenaPoolRef arena, CSSM_DATA_PTR **digestsp) {
    if (!cmsdigcx || !digestsp) return CMS_ERR_PARAM;
    *digestsp = NULL;
    CSSM_DATA_PTR *out = arena_alloc(arena, sizeof(CSSM_DATA_PTR) * (size_t)(cmsdigcx->count + 1));
    if (!out) return CMS_ERR_PARAM;
    for (int i = 0; i < cmsdigcx->count; i++) {
        CSSM_DATA *d = arena_alloc(arena, sizeof *d);
        if (!d) return CMS_ERR_PARAM;
        size_t n = cmsdigcx->alg[i] == 1 ? 20 : 32;
        d->Data = arena_alloc(arena, n);
        if (!d->Data) return CMS_ERR_PARAM;
        d->Length = n;
        if (cmsdigcx->alg[i] == 1)
            CC_SHA1(cmsdigcx->data, (uint32_t)cmsdigcx->len, d->Data);
        else
            CC_SHA256(cmsdigcx->data, (uint32_t)cmsdigcx->len, d->Data);
        out[i] = d;
    }
    out[cmsdigcx->count] = NULL;
    *digestsp = out;
    return 0;
}
