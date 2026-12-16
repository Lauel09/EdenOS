// SPDX-License-Identifier: MPL-2.0
// B52 Security breadth probe: SecArenaPool, the internal SecCms object
// model + certs-only BER round trip + digest context, SecCertificateFindBy*,
// and SecBase64Encode2 flag/return-code behaviour.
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
typedef struct SecCmsEncoderStr *SecCmsEncoderRef;
typedef struct SecCmsDecoderStr *SecCmsDecoderRef;
typedef struct SecCmsDigestContextStr *SecCmsDigestContextRef;
typedef int32_t SECOidTag;
typedef struct { CSSM_OID algorithm; CSSM_DATA parameters; } SECAlgorithmID;
extern OSStatus SecArenaPoolCreate(size_t chunksize, SecArenaPoolRef *outArena);
extern void SecArenaPoolFree(SecArenaPoolRef arena, Boolean zero);
extern SecCmsMessageRef SecCmsMessageCreate(SecArenaPoolRef poolp);
extern void SecCmsMessageDestroy(SecCmsMessageRef cmsg);
extern SecCmsContentInfoRef SecCmsMessageGetContentInfo(SecCmsMessageRef cmsg);
extern CSSM_DATA_PTR SecCmsMessageGetContent(SecCmsMessageRef cmsg);
extern int SecCmsMessageContentLevelCount(SecCmsMessageRef cmsg);
extern SecCmsContentInfoRef SecCmsMessageContentLevel(SecCmsMessageRef cmsg, int n);
extern Boolean SecCmsMessageContainsCertsOrCrls(SecCmsMessageRef cmsg);
extern Boolean SecCmsMessageIsEncrypted(SecCmsMessageRef cmsg);
extern Boolean SecCmsMessageIsSigned(SecCmsMessageRef cmsg);
extern Boolean SecCmsMessageIsContentEmpty(SecCmsMessageRef cmsg, unsigned int minLen);
extern SECOidTag SecCmsContentInfoGetContentTypeTag(SecCmsContentInfoRef cinfo);
extern void *SecCmsContentInfoGetContent(SecCmsContentInfoRef cinfo);
extern OSStatus SecCmsContentInfoSetContentData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached);
extern OSStatus SecCmsContentInfoSetContentSignedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsSignedDataRef sigd);
extern SecCmsSignedDataRef SecCmsSignedDataCreate(SecCmsMessageRef cmsg);
extern SecCmsSignedDataRef SecCmsSignedDataCreateCertsOnly(SecCmsMessageRef cmsg, SecCertificateRef cert, Boolean include_chain);
extern int SecCmsSignedDataSignerInfoCount(SecCmsSignedDataRef sigd);
extern Boolean SecCmsSignedDataHasDigests(SecCmsSignedDataRef sigd);
extern OSStatus SecCmsSignedDataAddCertificate(SecCmsSignedDataRef sigd, SecCertificateRef cert);
extern OSStatus SecCmsEncoderCreate(SecCmsMessageRef cmsg, void *outputfn, void *outputarg, CSSM_DATA_PTR dest, SecArenaPoolRef destpoolp, void *pwfn, void *pwfn_arg, void *encrypt_key_cb, void *encrypt_key_cb_arg, SECAlgorithmID **detached_digestalgs, CSSM_DATA_PTR *detached_digests, SecCmsEncoderRef *outEncoder);
extern OSStatus SecCmsEncoderUpdate(SecCmsEncoderRef encoder, const void *data, CFIndex len);
extern OSStatus SecCmsEncoderFinish(SecCmsEncoderRef encoder);
extern OSStatus SecCmsMessageEncode(SecCmsMessageRef cmsg, const CSSM_DATA *input, SecArenaPoolRef arena, CSSM_DATA_PTR outBer);
extern OSStatus SecCmsDecoderCreate(SecArenaPoolRef arena, void *cb, void *cb_arg, void *pwfn, void *pwfn_arg, void *decrypt_key_cb, void *decrypt_key_cb_arg, SecCmsDecoderRef *outDecoder);
extern OSStatus SecCmsDecoderUpdate(SecCmsDecoderRef decoder, const void *buf, CFIndex len);
extern OSStatus SecCmsDecoderFinish(SecCmsDecoderRef decoder, SecCmsMessageRef *outMessage);
extern SecCmsDigestContextRef SecCmsDigestContextStartMultiple(SECAlgorithmID **digestalgs);
extern void SecCmsDigestContextUpdate(SecCmsDigestContextRef cmsdigcx, const unsigned char *data, size_t len);
extern OSStatus SecCmsDigestContextFinishMultiple(SecCmsDigestContextRef cmsdigcx, SecArenaPoolRef arena, CSSM_DATA_PTR **digestsp);
extern size_t SecBase64Encode2(void const *src, size_t srcSize, char *dest, size_t destLen, unsigned flags, int lineLen, uint32_t *rc);
extern size_t SecBase64Decode2(char const *src, size_t srcLen, void *dest, size_t destSize, unsigned flags, char const **badChar, uint32_t *rc);
extern OSStatus SecCertificateFindByEmail(CFTypeRef keychainOrArray, const char *emailAddress, SecCertificateRef *certificate);
extern OSStatus SecCertificateFindBySubjectKeyID(CFTypeRef keychainOrArray, const CSSM_DATA *subjectKeyID, SecCertificateRef *certificate);
#endif

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static SecCertificateRef make_cert(void) {
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, kB45CertDer, sizeof kB45CertDer);
    SecCertificateRef c = d ? SecCertificateCreateWithData(kCFAllocatorDefault, d) : NULL;
    if (d) CFRelease(d);
    return c;
}

static void b64_checks(void) {
    static const uint8_t in[100] = {
        1,8,15,22,29,36,43,50,57,64,71,78,85,92,99,106,113,120,127,134,
        141,148,155,162,169,176,183,190,197,204,211,218,225,232,239,246,
        253,4,11,18,25,32,39,46,53,60,67,74,81,88,95,102,109,116,123,130,
        137,144,151,158,165,172,179,186,193,200,207,214,221,228,235,242,
        249,0,7,14,21,28,35,42,49,56,63,70,77,84,91,98,105,112,119,126,
        133,140,147,154,161,168,175,182,189
    };
    char out[512];
    uint32_t rc;
    struct { const char *k; unsigned flags; int line; } cases[] = {
        { "b64.enc.plain", 0, 0 }, { "b64.enc.param8", 0, 8 }, { "b64.enc.inf", 1, 8 },
        { "b64.enc.l64", 2, 8 }, { "b64.enc.l76", 3, 8 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        memset(out, 0, sizeof out); rc = 99;
        size_t n = SecBase64Encode2(in, sizeof in, out, sizeof out, cases[i].flags, cases[i].line, &rc);
        printf("%s.len=%zu rc=%u hash=%08x\n", cases[i].k, n, rc, fnv1a(out, n));
    }
    memset(out, 0, sizeof out); rc = 99;
    size_t n = SecBase64Encode2("hello world", 11, out, 8, 0, 0, &rc);
    printf("b64.enc.small.len=%zu rc=%u\n", n, rc);
    rc = 99;
    n = SecBase64Encode2("hello world", 11, NULL, 0, 0, 0, &rc);
    printf("b64.enc.need.len=%zu rc=%u\n", n, rc);
    uint8_t dec[64];
    const char *bad = NULL;
    rc = 99;
    n = SecBase64Decode2("aGVsbG8gd29ybGQ=", 16, dec, sizeof dec, 0, &bad, &rc);
    printf("b64.dec.len=%zu rc=%u bad=%d hash=%08x\n", n, rc, bad != NULL, n ? fnv1a(dec, n) : 0u);
    rc = 99; bad = NULL;
    n = SecBase64Decode2("aGVs*bG8=", 9, dec, sizeof dec, 0x100, &bad, &rc);
    printf("b64.dec.bad.len=%zu rc=%u bad=%d\n", n, rc, bad != NULL);
    rc = 99; bad = NULL;
    n = SecBase64Decode2("aGVs*bG8=", 9, dec, sizeof dec, 0, &bad, &rc);
    printf("b64.dec.skip.len=%zu rc=%u bad=%d\n", n, rc, bad != NULL);
}

static void arena_checks(void) {
    SecArenaPoolRef pool = NULL;
    OSStatus st = SecArenaPoolCreate(64, &pool);
    printf("arena.create=%d pool=%d\n", (int)st, pool != NULL);
    st = SecArenaPoolCreate(64, NULL);
    printf("arena.nullout=%d\n", (int)st);
    if (pool) SecArenaPoolFree(pool, false);
}

static void certfind_checks(void) {
    SecCertificateRef cert = NULL;
    OSStatus st = SecCertificateFindByEmail(NULL, "x@example.com", &cert);
    printf("cert.email.null=%d\n", (int)st);
    CFMutableArrayRef empty = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    cert = NULL;
    st = SecCertificateFindByEmail((CFTypeRef)empty, "x@example.com", &cert);
    printf("cert.email.empty=%d\n", (int)st);
    cert = NULL;
    st = SecCertificateFindBySubjectKeyID((CFTypeRef)empty, NULL, &cert);
    printf("cert.skid.nulldata=%d\n", (int)st);
    CSSM_DATA skid = { 4, (uint8_t *)"abcd" };
    cert = NULL;
    st = SecCertificateFindBySubjectKeyID((CFTypeRef)empty, &skid, &cert);
    printf("cert.skid.empty=%d\n", (int)st);
    CFRelease(empty);
}

static void cms_model_checks(void) {
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    printf("cms.msg=%d ci=%d levels=%d level0=%d tag=%d empty0=%d empty5=%d content=%d\n",
           m != NULL, ci != NULL, SecCmsMessageContentLevelCount(m),
           SecCmsMessageContentLevel(m, 0) == ci, (int)SecCmsContentInfoGetContentTypeTag(ci),
           SecCmsMessageIsContentEmpty(m, 0), SecCmsMessageIsContentEmpty(m, 5),
           SecCmsContentInfoGetContent(ci) != NULL);
    CSSM_DATA data = { 3, (uint8_t *)"abc" };
    OSStatus st = SecCmsContentInfoSetContentData(m, ci, &data, false);
    printf("cms.data st=%d tag=%d empty0=%d empty3=%d levels=%d content=%d\n",
           (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci),
           SecCmsMessageIsContentEmpty(m, 0), SecCmsMessageIsContentEmpty(m, 3),
           SecCmsMessageContentLevelCount(m), SecCmsContentInfoGetContent(ci) != NULL);
    CSSM_DATA_PTR mc = SecCmsMessageGetContent(m);
    printf("cms.msgcontent=%d len=%ld hash=%08x\n", mc != NULL, mc ? (long)mc->Length : -1L,
           mc && mc->Data ? fnv1a(mc->Data, mc->Length) : 0u);
    SecCmsSignedDataRef sd = SecCmsSignedDataCreate(m);
    printf("cms.sd=%d signers=%d digests=%d\n", sd != NULL,
           sd ? SecCmsSignedDataSignerInfoCount(sd) : -1, sd ? SecCmsSignedDataHasDigests(sd) : -1);
    SecCertificateRef cert = make_cert();
    st = SecCmsSignedDataAddCertificate(sd, cert);
    printf("cms.addcert=%d\n", (int)st);
    st = SecCmsContentInfoSetContentSignedData(m, ci, sd);
    printf("cms.attach=%d tag=%d levels=%d level1=%d certs=%d signed=%d enc=%d\n",
           (int)st, (int)SecCmsContentInfoGetContentTypeTag(ci), SecCmsMessageContentLevelCount(m),
           SecCmsMessageContentLevel(m, 1) != NULL, SecCmsMessageContainsCertsOrCrls(m),
           SecCmsMessageIsSigned(m), SecCmsMessageIsEncrypted(m));
    SecArenaPoolRef arena = NULL;
    SecArenaPoolCreate(256, &arena);
    CSSM_DATA dest = { 0, NULL };
    SecCmsEncoderRef enc = NULL;
    st = SecCmsEncoderCreate(m, NULL, NULL, &dest, arena, NULL, NULL, NULL, NULL, NULL, NULL, &enc);
    printf("cms.enc=%d enc=%d\n", (int)st, enc != NULL);
    if (enc) {
        st = SecCmsEncoderUpdate(enc, "xy", 2);
        printf("cms.encupd=%d\n", (int)st);
    }
    CSSM_DATA out = { 0, NULL };
    st = SecCmsMessageEncode(m, &data, arena, &out);
    printf("cms.msgencode=%d\n", (int)st);
    SecArenaPoolFree(arena, false);
    SecCmsMessageDestroy(m);
    if (cert) CFRelease(cert);
}

static void digest_checks(void) {
    static const uint8_t sha1oid[] = { 0x2b,0x0e,0x03,0x02,0x1a };
    static const uint8_t sha256oid[] = { 0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01 };
    struct { const char *k; SECAlgorithmID alg; } cases[2];
    cases[0].k = "digest.sha1";
    cases[0].alg.algorithm.Length = sizeof sha1oid; cases[0].alg.algorithm.Data = (uint8_t *)sha1oid;
    cases[0].alg.parameters.Length = 0; cases[0].alg.parameters.Data = NULL;
    cases[1].k = "digest.sha256";
    cases[1].alg.algorithm.Length = sizeof sha256oid; cases[1].alg.algorithm.Data = (uint8_t *)sha256oid;
    cases[1].alg.parameters.Length = 0; cases[1].alg.parameters.Data = NULL;
    for (int i = 0; i < 2; i++) {
        SECAlgorithmID *algs[2] = { &cases[i].alg, NULL };
        SecCmsDigestContextRef dc = SecCmsDigestContextStartMultiple(algs);
        SecArenaPoolRef arena = NULL;
        SecArenaPoolCreate(256, &arena);
        CSSM_DATA_PTR *digs = NULL;
        OSStatus st = -1;
        if (dc) {
            SecCmsDigestContextUpdate(dc, (const unsigned char *)"abc", 3);
            st = SecCmsDigestContextFinishMultiple(dc, arena, &digs);
        }
        printf("%s.cx=%d fin=%d n=%d len=%ld hash=%08x\n", cases[i].k, dc != NULL, (int)st,
               digs ? 1 : 0, digs && digs[0] ? (long)digs[0]->Length : -1L,
               digs && digs[0] && digs[0]->Data ? fnv1a(digs[0]->Data, digs[0]->Length) : 0u);
        SecArenaPoolFree(arena, false);
    }
}

static void decoder_checks(void) {
    SecArenaPoolRef arena = NULL;
    SecArenaPoolCreate(256, &arena);
    SecCmsDecoderRef dec = NULL;
    OSStatus st = SecCmsDecoderCreate(arena, NULL, NULL, NULL, NULL, NULL, NULL, &dec);
    printf("dec.create=%d dec=%d\n", (int)st, dec != NULL);
    if (dec) {
        st = SecCmsDecoderUpdate(dec, "garbage", 7);
        printf("dec.garbage.upd=%d\n", (int)st);
        SecCmsMessageRef m = NULL;
        st = SecCmsDecoderFinish(dec, &m);
        printf("dec.garbage.fin=%d msg=%d\n", (int)st, m != NULL);
    }
    SecCmsDecoderRef dec2 = NULL;
    st = SecCmsDecoderCreate(arena, NULL, NULL, NULL, NULL, NULL, NULL, &dec2);
    SecCmsMessageRef m2 = NULL;
    st = SecCmsDecoderFinish(dec2, &m2);
    printf("dec.empty.fin=%d msg=%d\n", (int)st, m2 != NULL);
    SecArenaPoolFree(arena, false);
}

static void certs_only_checks(void) {
    SecCertificateRef cert = make_cert();
    SecCmsMessageRef m = SecCmsMessageCreate(NULL);
    SecCmsSignedDataRef sd = SecCmsSignedDataCreateCertsOnly(m, cert, false);
    SecCmsContentInfoRef ci = SecCmsMessageGetContentInfo(m);
    OSStatus st = SecCmsContentInfoSetContentSignedData(m, ci, sd);
    printf("certsonly.sd=%d attach=%d tag=%d levels=%d\n", sd != NULL, (int)st,
           (int)SecCmsContentInfoGetContentTypeTag(ci), SecCmsMessageContentLevelCount(m));
    SecArenaPoolRef arena = NULL;
    SecArenaPoolCreate(256, &arena);
    CSSM_DATA dest = { 0, NULL };
    SecCmsEncoderRef enc = NULL;
    st = SecCmsEncoderCreate(m, NULL, NULL, &dest, arena, NULL, NULL, NULL, NULL, NULL, NULL, &enc);
    printf("certsonly.enc=%d enc=%d\n", (int)st, enc != NULL);
    if (enc) {
        st = SecCmsEncoderFinish(enc);
        printf("certsonly.fin=%d len=%ld hash=%08x\n", (int)st,
               dest.Data ? (long)dest.Length : -1L,
               dest.Data ? fnv1a(dest.Data, dest.Length) : 0u);
    }
    if (dest.Data) {
        SecArenaPoolRef da = NULL;
        SecArenaPoolCreate(256, &da);
        SecCmsDecoderRef dec = NULL;
        SecCmsMessageRef m2 = NULL;
        st = SecCmsDecoderCreate(da, NULL, NULL, NULL, NULL, NULL, NULL, &dec);
        if (dec) {
            st = SecCmsDecoderUpdate(dec, dest.Data, dest.Length);
            OSStatus st2 = SecCmsDecoderFinish(dec, &m2);
            printf("certsonly.dec=%d/%d msg=%d levels=%d tag=%d certs=%d signed=%d\n",
                   (int)st, (int)st2, m2 != NULL, m2 ? SecCmsMessageContentLevelCount(m2) : -1,
                   m2 ? (int)SecCmsContentInfoGetContentTypeTag(SecCmsMessageGetContentInfo(m2)) : -1,
                   m2 ? SecCmsMessageContainsCertsOrCrls(m2) : -1,
                   m2 ? SecCmsMessageIsSigned(m2) : -1);
        }
        if (m2) SecCmsMessageDestroy(m2);
        SecArenaPoolFree(da, false);
    }
    SecArenaPoolFree(arena, false);
    SecCmsMessageDestroy(m);
    if (cert) CFRelease(cert);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    const char *sel = argc > 1 ? argv[1] : "all";
    int all = strcmp(sel, "all") == 0;
    if (all || strcmp(sel, "b64") == 0) b64_checks();
    if (all || strcmp(sel, "arena") == 0) arena_checks();
    if (all || strcmp(sel, "certfind") == 0) certfind_checks();
    if (all || strcmp(sel, "cms") == 0) cms_model_checks();
    if (all || strcmp(sel, "digest") == 0) digest_checks();
    if (all || strcmp(sel, "decoder") == 0) decoder_checks();
    if (all || strcmp(sel, "certsonly") == 0) certs_only_checks();
    return 0;
}
