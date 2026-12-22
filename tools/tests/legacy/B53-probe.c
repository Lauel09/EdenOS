// SPDX-License-Identifier: MPL-2.0
// B53 Security breadth probe: SecCms content-info accessors and setters,
// enveloped/encrypted/digested object model,
// verification status strings, message copy and one-shot decode.
// One key=value line per check; deterministic.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "B45-cert.h"

#if !defined(EDEN_BUILD)
typedef void *SecArenaPoolRef;
typedef struct SecCmsMessageStr *SecCmsMessageRef;
typedef struct SecCmsContentInfoStr *SecCmsContentInfoRef;
typedef struct SecCmsSignedDataStr *SecCmsSignedDataRef;
typedef struct SecCmsSignerInfoStr *SecCmsSignerInfoRef;
typedef struct SecCmsEnvelopedDataStr *SecCmsEnvelopedDataRef;
typedef struct SecCmsEncryptedDataStr *SecCmsEncryptedDataRef;
typedef struct SecCmsDigestedDataStr *SecCmsDigestedDataRef;
typedef struct SecCmsRecipientInfoStr *SecCmsRecipientInfoRef;
typedef struct SecCmsEncoderStr *SecCmsEncoderRef;
typedef struct SecCmsDecoderStr *SecCmsDecoderRef;
typedef int32_t SECOidTag;
typedef int SecCmsVerificationStatus;
typedef SecKeyRef SecSymmetricKeyRef;
typedef struct { CSSM_OID algorithm; CSSM_DATA parameters; } SECAlgorithmID;
typedef void (*SecCmsContentCallback)(void *arg, const char *buf, size_t len);
typedef void (*PK11PasswordFunc)(void);
typedef SecKeyRef (*SecCmsGetDecryptKeyCallback)(void *arg, SECAlgorithmID *algid);
extern OSStatus SecArenaPoolCreate(size_t chunksize, SecArenaPoolRef *outArena);
extern void SecArenaPoolFree(SecArenaPoolRef arena, Boolean zero);
extern SecCmsMessageRef SecCmsMessageCreate(SecArenaPoolRef poolp);
extern void SecCmsMessageDestroy(SecCmsMessageRef cmsg);
extern SecCmsMessageRef SecCmsMessageCopy(SecCmsMessageRef cmsg);
extern SecArenaPoolRef SecCmsMessageGetArena(SecCmsMessageRef cmsg);
extern SecCmsContentInfoRef SecCmsMessageGetContentInfo(SecCmsMessageRef cmsg);
extern OSStatus SecCmsMessageEncode(SecCmsMessageRef cmsg, const CSSM_DATA *input, SecArenaPoolRef arena, CSSM_DATA_PTR outBer);
extern int SecCmsMessageContentLevelCount(SecCmsMessageRef cmsg);
extern SecCmsContentInfoRef SecCmsMessageContentLevel(SecCmsMessageRef cmsg, int n);
extern Boolean SecCmsMessageContainsCertsOrCrls(SecCmsMessageRef cmsg);
extern Boolean SecCmsMessageIsEncrypted(SecCmsMessageRef cmsg);
extern Boolean SecCmsMessageIsSigned(SecCmsMessageRef cmsg);
extern OSStatus SecCmsMessageDecode(const CSSM_DATA *encodedMessage, SecCmsContentCallback cb, void *cb_arg, PK11PasswordFunc pwfn, void *pwfn_arg, SecCmsGetDecryptKeyCallback decrypt_key_cb, void *decrypt_key_cb_arg, SecCmsMessageRef *outMessage);
extern SecCmsContentInfoRef SecCmsContentInfoGetChildContentInfo(SecCmsContentInfoRef cinfo);
extern void *SecCmsContentInfoGetContent(SecCmsContentInfoRef cinfo);
extern CSSM_DATA_PTR SecCmsContentInfoGetInnerContent(SecCmsContentInfoRef cinfo);
extern SECOidTag SecCmsContentInfoGetContentTypeTag(SecCmsContentInfoRef cinfo);
extern CSSM_OID *SecCmsContentInfoGetContentTypeOID(SecCmsContentInfoRef cinfo);
extern SECOidTag SecCmsContentInfoGetContentEncAlgTag(SecCmsContentInfoRef cinfo);
extern SECAlgorithmID *SecCmsContentInfoGetContentEncAlg(SecCmsContentInfoRef cinfo);
extern OSStatus SecCmsContentInfoSetContentData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached);
extern OSStatus SecCmsContentInfoSetContentEncAlg(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo, SECOidTag bulkalgtag, CSSM_DATA_PTR parameters, int keysize);
extern OSStatus SecCmsContentInfoSetContentEncAlgID(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo, SECAlgorithmID *algid, int keysize);
extern void SecCmsContentInfoSetBulkKey(SecCmsContentInfoRef cinfo, SecSymmetricKeyRef bulkkey);
extern SecSymmetricKeyRef SecCmsContentInfoGetBulkKey(SecCmsContentInfoRef cinfo);
extern int SecCmsContentInfoGetBulkKeySize(SecCmsContentInfoRef cinfo);
extern OSStatus SecCmsContentInfoSetContentOther(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached, const CSSM_OID *eContentType);
extern OSStatus SecCmsContentInfoSetContentEnvelopedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEnvelopedDataRef envd);
extern OSStatus SecCmsContentInfoSetContentEncryptedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEncryptedDataRef encd);
extern OSStatus SecCmsContentInfoSetContentDigestedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsDigestedDataRef digd);
extern OSStatus SecCmsContentInfoSetContentSignedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsSignedDataRef sigd);
extern SecCmsSignedDataRef SecCmsSignedDataCreate(SecCmsMessageRef cmsg);
extern SecCmsContentInfoRef SecCmsSignedDataGetContentInfo(SecCmsSignedDataRef sigd);
extern SecCmsSignedDataRef SecCmsSignedDataCreateCertsOnly(SecCmsMessageRef cmsg, SecCertificateRef cert, Boolean include_chain);
extern void SecCmsSignedDataDestroy(SecCmsSignedDataRef sigd);
extern SecCmsSignerInfoRef *SecCmsSignedDataGetSignerInfos(SecCmsSignedDataRef sigd);
extern SecCmsSignerInfoRef SecCmsSignedDataGetSignerInfo(SecCmsSignedDataRef sigd, int i);
extern SECAlgorithmID **SecCmsSignedDataGetDigestAlgs(SecCmsSignedDataRef sigd);
extern Boolean SecCmsSignedDataHasDigests(SecCmsSignedDataRef sigd);
extern OSStatus SecCmsSignedDataSetDigests(SecCmsSignedDataRef sigd, SECAlgorithmID **digestalgs, CSSM_DATA_PTR *digests);
extern CSSM_DATA_PTR *SecCmsSignedDataGetCertificateList(SecCmsSignedDataRef sigd);
extern OSStatus SecCmsSignedDataAddCertificate(SecCmsSignedDataRef sigd, SecCertificateRef cert);
extern OSStatus SecCmsSignedDataVerifyCertsOnly(SecCmsSignedDataRef sigd, SecKeychainRef keychainOrArray, CFTypeRef policies);
extern SecCmsEnvelopedDataRef SecCmsEnvelopedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize);
extern void SecCmsEnvelopedDataDestroy(SecCmsEnvelopedDataRef edp);
extern SecCmsContentInfoRef SecCmsEnvelopedDataGetContentInfo(SecCmsEnvelopedDataRef envd);
extern OSStatus SecCmsEnvelopedDataAddRecipient(SecCmsEnvelopedDataRef edp, SecCmsRecipientInfoRef rip);
extern SecCmsEncryptedDataRef SecCmsEncryptedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize);
extern void SecCmsEncryptedDataDestroy(SecCmsEncryptedDataRef encd);
extern SecCmsContentInfoRef SecCmsEncryptedDataGetContentInfo(SecCmsEncryptedDataRef encd);
extern SecCmsDigestedDataRef SecCmsDigestedDataCreate(SecCmsMessageRef cmsg, SECAlgorithmID *digestalg);
extern void SecCmsDigestedDataDestroy(SecCmsDigestedDataRef digd);
extern SecCmsContentInfoRef SecCmsDigestedDataGetContentInfo(SecCmsDigestedDataRef digd);
extern SecCmsRecipientInfoRef SecCmsRecipientInfoCreate(SecCmsMessageRef cmsg, SecCertificateRef cert);
extern SecCmsRecipientInfoRef SecCmsRecipientInfoCreateWithSubjKeyIDFromCert(SecCmsMessageRef cmsg, SecCertificateRef cert);
extern void SecCmsRecipientInfoDestroy(SecCmsRecipientInfoRef ri);
extern const char *SecCmsUtilVerificationStatusToString(SecCmsVerificationStatus vs);
extern OSStatus SecCmsEncoderCreate(SecCmsMessageRef cmsg, SecCmsContentCallback outputfn, void *outputarg, CSSM_DATA_PTR dest, SecArenaPoolRef destpoolp, PK11PasswordFunc pwfn, void *pwfn_arg, SecCmsGetDecryptKeyCallback encrypt_key_cb, void *encrypt_key_cb_arg, SECAlgorithmID **detached_digestalgs, CSSM_DATA_PTR *detached_digests, SecCmsEncoderRef *outEncoder);
extern OSStatus SecCmsEncoderFinish(SecCmsEncoderRef encoder);
extern void SecCmsEncoderDestroy(SecCmsEncoderRef encoder);
#endif

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static long oid_len(const CSSM_OID *o) { return o ? (long)o->Length : -1L; }
static uint32_t oid_hash(const CSSM_OID *o) { return o && o->Data ? fnv1a(o->Data, o->Length) : 0u; }
static long data_len(const CSSM_DATA *d) { return d ? (long)d->Length : -1L; }
static uint32_t data_hash(const CSSM_DATA *d) { return d && d->Data ? fnv1a(d->Data, d->Length) : 0u; }

static SecCertificateRef make_cert(void) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, kB45CertDer, sizeof kB45CertDer);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}

static void ci_checks(void) {
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    SecArenaPoolRef pool = SecCmsMessageGetArena(m);
    CSSM_OID *oid = SecCmsContentInfoGetContentTypeOID(ci);
    CSSM_DATA_PTR inner = SecCmsContentInfoGetInnerContent(ci);
    SECAlgorithmID *ea = SecCmsContentInfoGetContentEncAlg(ci);
    printf("ci.fresh tag=%d oid=%ld/%08x child=%d inner=%d encalg=%d enctag=%d bksz=%d bk=%d\n",
           (int)SecCmsContentInfoGetContentTypeTag(ci), oid_len(oid), oid_hash(oid),
           SecCmsContentInfoGetChildContentInfo(ci) != NULL, inner != NULL,
           ea != NULL, (int)SecCmsContentInfoGetContentEncAlgTag(ci),
           SecCmsContentInfoGetBulkKeySize(ci), SecCmsContentInfoGetBulkKey(ci) != NULL);
    CSSM_DATA d = { 3, (uint8_t *)"abc" };
    OSStatus st = SecCmsContentInfoSetContentData(m, ci, &d, false);
    oid = SecCmsContentInfoGetContentTypeOID(ci);
    inner = SecCmsContentInfoGetInnerContent(ci);
    printf("ci.data st=%d tag=%d oid=%ld/%08x child=%d inner=%ld/%08x content=%d\n",
           (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci), oid_len(oid), oid_hash(oid),
           SecCmsContentInfoGetChildContentInfo(ci) != NULL,
           data_len(inner), data_hash(inner), SecCmsContentInfoGetContent(ci) != NULL);
    CSSM_DATA iv = { 8, (uint8_t *)"\x01\x02\x03\x04\x05\x06\x07\x08" };
    st = SecCmsContentInfoSetContentEncAlg(pool, ci, 7, &iv, 192);
    ea = SecCmsContentInfoGetContentEncAlg(ci);
    printf("ci.encalg st=%d tag=%d bksz=%d alg=%ld/%08x par=%ld/%08x\n",
           (int)st, (int)SecCmsContentInfoGetContentEncAlgTag(ci),
           SecCmsContentInfoGetBulkKeySize(ci),
           ea ? data_len(&ea->algorithm) : -1L, ea ? data_hash(&ea->algorithm) : 0u,
           ea ? data_len(&ea->parameters) : -1L, ea ? data_hash(&ea->parameters) : 0u);
    static const uint8_t des3[] = { 0x2a,0x86,0x48,0x86,0xf7,0x0d,0x03,0x07 };
    SECAlgorithmID alg = { { 8, (uint8_t *)des3 }, { 0, NULL } };
    st = SecCmsContentInfoSetContentEncAlgID(pool, ci, &alg, 128);
    ea = SecCmsContentInfoGetContentEncAlg(ci);
    printf("ci.encalgid st=%d tag=%d bksz=%d alg=%ld/%08x par=%ld\n",
           (int)st, (int)SecCmsContentInfoGetContentEncAlgTag(ci),
           SecCmsContentInfoGetBulkKeySize(ci),
           ea ? data_len(&ea->algorithm) : -1L, ea ? data_hash(&ea->algorithm) : 0u,
           ea ? data_len(&ea->parameters) : -1L);
    static uint8_t other_oid[] = { 0x2a, 0x03, 0x04 };
    CSSM_OID o = { 3, other_oid };
    CSSM_DATA od = { 2, (uint8_t *)"xy" };
    st = SecCmsContentInfoSetContentOther(m, ci, &od, false, &o);
    oid = SecCmsContentInfoGetContentTypeOID(ci);
    printf("ci.other st=%d tag=%d oid=%ld/%08x content=%d\n",
           (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci), oid_len(oid), oid_hash(oid),
           SecCmsContentInfoGetContent(ci) != NULL);
    SecCmsMessageDestroy(m);
}

static void signed_checks(void) {
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsSignedDataRef sd = SecCmsSignedDataCreate(m);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    OSStatus st = SecCmsContentInfoSetContentSignedData(m, ci, sd);
    SecCmsSignerInfoRef *sis = SecCmsSignedDataGetSignerInfos(sd);
    printf("sd.attach st=%d si=%d info0=%d algs=%d digest=%d\n", (int)st, sis != NULL,
           sis ? SecCmsSignedDataGetSignerInfo(sd, 0) != NULL : 0,
           SecCmsSignedDataGetDigestAlgs(sd) != NULL, SecCmsSignedDataHasDigests(sd));
    st = SecCmsSignedDataSetDigests(sd, NULL, NULL);
    printf("sd.setdigests=%d\n", (int)st);
    CSSM_OID *soid = SecCmsContentInfoGetContentTypeOID(ci);
    CSSM_DATA sddata = { 3, (uint8_t *)"abc" };
    SecCmsContentInfoSetContentData(m, SecCmsSignedDataGetContentInfo(sd), &sddata, false);
    CSSM_DATA_PTR sinner = SecCmsContentInfoGetInnerContent(ci);
    printf("sd.oid=%ld/%08x inner=%ld/%08x\n", oid_len(soid), oid_hash(soid),
           data_len(sinner), data_hash(sinner));
    SecCertificateRef cert = make_cert();
    st = SecCmsSignedDataAddCertificate(sd, cert);
    CSSM_DATA_PTR *cl = SecCmsSignedDataGetCertificateList(sd);
    printf("sd.addcert=%d certlist=%d\n", (int)st, cl != NULL);
    st = SecCmsSignedDataVerifyCertsOnly(sd, NULL, NULL);
    printf("sd.verify.nullkeychain=%d\n", (int)st);
    SecCmsMessageRef m2 = SecCmsMessageCopy(m);
    printf("msg.copy same=%d levels=%d arena=%d\n", m2 == m,
           m2 ? SecCmsMessageContentLevelCount(m2) : -1,
           m2 ? SecCmsMessageGetArena(m2) == SecCmsMessageGetArena(m) : 0);
    if (m2) SecCmsMessageDestroy(m2);
    if (cert) CFRelease(cert);
    SecCmsMessageDestroy(m);
}

static void type_checks(void) {
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    SecCmsEnvelopedDataRef envd = SecCmsEnvelopedDataCreate(m, 7, 192);
    SecCmsContentInfoRef eci = envd ? SecCmsEnvelopedDataGetContentInfo(envd) : NULL;
    OSStatus st = envd ? SecCmsContentInfoSetContentEnvelopedData(m, ci, envd) : -1;
    printf("env.create=%d ci=%d attach=%d tag=%d levels=%d enc=%d signed=%d child=%d\n",
           envd != NULL, eci != NULL, (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci),
           SecCmsMessageContentLevelCount(m), SecCmsMessageIsEncrypted(m), SecCmsMessageIsSigned(m),
           SecCmsContentInfoGetChildContentInfo(ci) != NULL);
    SecCmsEncryptedDataRef encd = SecCmsEncryptedDataCreate(m, 7, 192);
    SecCmsContentInfoRef xci = encd ? SecCmsEncryptedDataGetContentInfo(encd) : NULL;
    st = encd ? SecCmsContentInfoSetContentEncryptedData(m, ci, encd) : -1;
    printf("enc.create=%d ci=%d attach=%d tag=%d levels=%d enc=%d\n",
           encd != NULL, xci != NULL, (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci),
           SecCmsMessageContentLevelCount(m), SecCmsMessageIsEncrypted(m));
    SECAlgorithmID sha1 = { { 5, (uint8_t *)"\x2b\x0e\x03\x02\x1a" }, { 0, NULL } };
    SecCmsDigestedDataRef digd = SecCmsDigestedDataCreate(m, &sha1);
    SecCmsContentInfoRef dci = digd ? SecCmsDigestedDataGetContentInfo(digd) : NULL;
    st = digd ? SecCmsContentInfoSetContentDigestedData(m, ci, digd) : -1;
    printf("dig.create=%d ci=%d attach=%d tag=%d levels=%d\n",
           digd != NULL, dci != NULL, (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci),
           SecCmsMessageContentLevelCount(m));
    if (digd) SecCmsDigestedDataDestroy(digd);
    if (encd) SecCmsEncryptedDataDestroy(encd);
    if (envd) SecCmsEnvelopedDataDestroy(envd);
    SecCmsMessageDestroy(m);
}

static void vs_checks(void) {
    static const int vals[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 99 };
    for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++) {
        const char *s = SecCmsUtilVerificationStatusToString(vals[i]);
        printf("vs.%d=%s\n", vals[i], s ? s : "(null)");
    }
}

static void decode_checks(void) {
    SecCertificateRef cert = make_cert();
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsSignedDataRef sd = SecCmsSignedDataCreateCertsOnly(m, cert, false);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    SecCmsContentInfoSetContentSignedData(m, ci, sd);
    SecArenaPoolRef arena = NULL;
    SecArenaPoolCreate(256, &arena);
    CSSM_DATA dest = { 0, NULL };
    SecCmsEncoderRef enc = NULL;
    OSStatus st = SecCmsEncoderCreate(m, NULL, NULL, &dest, arena, NULL, NULL, NULL, NULL, NULL, NULL, &enc);
    if (enc) st = SecCmsEncoderFinish(enc);
    printf("dec.enc st=%d len=%ld\n", (int)st, (long)dest.Length);
    CSSM_DATA out2 = { 0, NULL };
    OSStatus st2 = SecCmsMessageEncode(m, NULL, arena, &out2);
    printf("msg.encode.certsonly st=%d len=%ld hash=%08x\n", (int)st2, dest.Data ? (long)out2.Length : -1L,
           out2.Data ? fnv1a(out2.Data, out2.Length) : 0u);
    SecCmsMessageRef m2 = NULL;
    st = SecCmsMessageDecode(&dest, NULL, NULL, NULL, NULL, NULL, NULL, &m2);
    printf("dec.msg st=%d msg=%d levels=%d tag=%d certs=%d signed=%d\n", (int)st, m2 != NULL,
           m2 ? SecCmsMessageContentLevelCount(m2) : -1,
           m2 ? (int)SecCmsContentInfoGetContentTypeTag(SecCmsMessageGetContentInfo(m2)) : -1,
           m2 ? SecCmsMessageContainsCertsOrCrls(m2) : -1,
           m2 ? SecCmsMessageIsSigned(m2) : -1);
    if (m2) {
        SecCmsContentInfoRef mci = SecCmsMessageGetContentInfo(m2);
        SecCmsContentInfoRef child = SecCmsContentInfoGetChildContentInfo(mci);
        printf("dec.child=%d\n", child != NULL);
        SecCmsMessageDestroy(m2);
    }
    CSSM_DATA junk = { 7, (uint8_t *)"garbage" };
    m2 = NULL;
    st = SecCmsMessageDecode(&junk, NULL, NULL, NULL, NULL, NULL, NULL, &m2);
    printf("dec.junk st=%d msg=%d\n", (int)st, m2 != NULL);
    if (m2) SecCmsMessageDestroy(m2);
    SecArenaPoolFree(arena, false);
    SecCmsMessageDestroy(m);
    if (cert) CFRelease(cert);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = strcmp(sel, "all") == 0;
    if (all || strcmp(sel, "ci") == 0) ci_checks();
    if (all || strcmp(sel, "signed") == 0) signed_checks();
    if (all || strcmp(sel, "types") == 0) type_checks();
    if (all || strcmp(sel, "vs") == 0) vs_checks();
    if (all || strcmp(sel, "decode") == 0) decode_checks();
    return 0;
}
