/*
 * D4 sprint-11 item 1 probe: full RSA (private + public) against Apple
 * CommonCrypto.  Sources: SDK Private/CommonCrypto/CommonRSACryptor.h,
 * libcommonCrypto.tbd, host probe (this program), RFC 8017.
 * Fixed keys/ciphertexts in D4-rsa-keys.h were generated on the host Mac with
 * openssl; host-signed data must verify in the guest and guest signatures must
 * be byte-identical to the host's.  All PRNG input for fuzzing is fixed.
 */
#include <CommonCrypto/CommonCrypto.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "D4-rsa-keys.h"

typedef uint32_t CCDigestAlgorithm, CCRSAKeyType, CCAsymmetricPadding;
typedef struct _CCRSACryptor *CCRSACryptorRef;
extern CCCryptorStatus CCRSACryptorImport(const void *, size_t, CCRSACryptorRef *);
extern CCCryptorStatus CCRSACryptorExport(CCRSACryptorRef, void *, size_t *);
extern CCCryptorStatus CCRSACryptorGeneratePair(size_t, uint32_t, CCRSACryptorRef *, CCRSACryptorRef *);
extern CCCryptorStatus CCRSACryptorCreateFromData(CCRSAKeyType, const uint8_t *, size_t,
        const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *, size_t, CCRSACryptorRef *);
extern CCRSACryptorRef CCRSACryptorCreatePublicKeyFromPrivateKey(CCRSACryptorRef);
extern int CCRSAGetKeySize(CCRSACryptorRef);
extern CCRSAKeyType CCRSAGetKeyType(CCRSACryptorRef);
extern void CCRSACryptorRelease(CCRSACryptorRef);
extern CCCryptorStatus CCRSACryptorSign(CCRSACryptorRef, CCAsymmetricPadding,
        const void *, size_t, CCDigestAlgorithm, size_t, void *, size_t *);
extern CCCryptorStatus CCRSACryptorVerify(CCRSACryptorRef, CCAsymmetricPadding,
        const void *, size_t, CCDigestAlgorithm, size_t, const void *, size_t);
extern CCCryptorStatus CCRSACryptorEncrypt(CCRSACryptorRef, CCAsymmetricPadding,
        const void *, size_t, void *, size_t *, const void *, size_t, CCDigestAlgorithm);
extern CCCryptorStatus CCRSACryptorDecrypt(CCRSACryptorRef, CCAsymmetricPadding,
        const void *, size_t, void *, size_t *, const void *, size_t, CCDigestAlgorithm);
extern CCCryptorStatus CCRSACryptorCrypt(CCRSACryptorRef, const void *, size_t, void *, size_t *);
extern CCCryptorStatus CCRSAGetKeyComponents(CCRSACryptorRef, uint8_t *, size_t *,
        uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *);
extern const void *kCCRandomDefault;
extern int CCRandomCopyBytes(const void *, void *, size_t);

static uint32_t st = 0x13579bdfu;
static uint32_t rnd(void) { st ^= st<<13; st ^= st>>17; st ^= st<<5; return st; }
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

int main(void) {
    setbuf(stdout, NULL);
    unsigned char buf[4096];
    size_t n;
    CCRSACryptorRef k = NULL, pub = NULL;

    /* --- private import / components / export --- */
    printf("IMPORT_PRIV %d %d %d\n", CCRSACryptorImport(d4_priv, D4_PRIV_LEN, &k),
           k ? CCRSAGetKeyType(k) : -1, k ? CCRSAGetKeySize(k) : -1);
    unsigned char mod[512], exp[512], pp[512], qq[512];
    size_t ml = sizeof mod, el = sizeof exp, pl = sizeof pp, ql = sizeof qq;
    int gc = CCRSAGetKeyComponents(k, mod, &ml, exp, &el, pp, &pl, qq, &ql);
    printf("COMPS %d %zu %08x %zu %08x %zu %08x %zu %08x\n", gc,
           ml, fnv(mod, ml), el, fnv(exp, el), pl, fnv(pp, pl), ql, fnv(qq, ql));
    n = sizeof buf;
    int ex = CCRSACryptorExport(k, buf, &n);
    printf("EXPORT_PRIV %d %zu %08x\n", ex, n, fnv(buf, n));
    pub = CCRSACryptorCreatePublicKeyFromPrivateKey(k);
    printf("PUBFROM %d %d %d\n", pub ? 1 : 0, CCRSAGetKeyType(pub), CCRSAGetKeySize(pub));
    n = sizeof buf;
    ex = CCRSACryptorExport(pub, buf, &n);
    printf("EXPORT_PUB %d %zu %08x\n", ex, n, fnv(buf, n));

    /* --- signatures: PKCS1v15 is deterministic; PSS uses a random salt --- */
    unsigned char sig[512];
    size_t sl = sizeof sig;
    int sr = CCRSACryptorSign(k, 1001, d4_hash, D4_HASH_LEN, 10, 0, sig, &sl);
    printf("SIGN_PKCS1 %d %zu %08x\n", sr, sl, fnv(sig, sl));
    printf("VERIFY_HOST_PKCS1 %d\n", CCRSACryptorVerify(pub, 1001, d4_hash,
           D4_HASH_LEN, 10, 0, d4_sig, D4_SIG_LEN));
    printf("VERIFY_SELF_PKCS1 %d\n", CCRSACryptorVerify(pub, 1001, d4_hash,
           D4_HASH_LEN, 10, 0, sig, sl));
    sl = sizeof sig;
    printf("SIGN_PSS %d %zu\n", CCRSACryptorSign(k, 1005, d4_hash,
           D4_HASH_LEN, 10, 32, sig, &sl), sl);
    printf("VERIFY_HOST_PSS %d\n", CCRSACryptorVerify(pub, 1005, d4_hash,
           D4_HASH_LEN, 10, 32, d4_sigpss, D4_SIGPSS_LEN));

    /* --- decryption of host ciphertexts (both padding modes) --- */
    n = sizeof buf;
    int dr = CCRSACryptorDecrypt(k, 1001, d4_ctpk, D4_CTPK_LEN, buf, &n, NULL, 0, 10);
    printf("DECRYPT_PKCS1 %d %zu %08x\n", dr, n, fnv(buf, n));
    n = sizeof buf;
    dr = CCRSACryptorDecrypt(k, 1002, d4_ctoa, D4_CTOA_LEN, buf, &n, NULL, 0, 10);
    printf("DECRYPT_OAEP %d %zu %08x\n", dr, n, fnv(buf, n));
    n = sizeof buf;
    printf("ENCRYPT_LONG %d\n", CCRSACryptorEncrypt(pub, 1001, buf, 300, buf, &n, NULL, 0, 10));

    /* --- CreateFromData (e, p, q) and GeneratePair --- */
    CCRSACryptorRef cfd = NULL;
    const uint8_t e65537[3] = { 1, 0, 1 };   /* documented: e, p, q */
    printf("CREATE_PRIV %d %d %d\n", CCRSACryptorCreateFromData(1, NULL, 0,
           e65537, 3, pp, pl, qq, ql, &cfd), cfd ? CCRSAGetKeyType(cfd) : -1,
           cfd ? CCRSAGetKeySize(cfd) : -1);
    if (cfd) {
        size_t sl2 = sizeof sig;
        printf("SIGN_CFD %d %zu %08x\n", CCRSACryptorSign(cfd, 1001, d4_hash,
               D4_HASH_LEN, 10, 0, sig, &sl2), sl2, fnv(sig, sl2));
        CCRSACryptorRelease(cfd);
    }
    CCRSACryptorRef gp = NULL, gs = NULL;
    int gr = CCRSACryptorGeneratePair(1024, 65537, &gp, &gs);
    printf("GENPAIR %d %d %d %d\n", gr, gp ? CCRSAGetKeyType(gp) : -1,
           gs ? CCRSAGetKeyType(gs) : -1, gp ? CCRSAGetKeySize(gp) : -1);
    if (gp && gs) {
        size_t sl3 = sizeof sig;
        int sg = CCRSACryptorSign(gs, 1001, d4_hash, D4_HASH_LEN, 10, 0, sig, &sl3);
        printf("GEN_SIGNVERIFY %d %d\n", sg, CCRSACryptorVerify(gp, 1001, d4_hash,
               D4_HASH_LEN, 10, 0, sig, sl3));
        CCRSACryptorRelease(gp); CCRSACryptorRelease(gs);
    }

    /* --- public-side fuzz: 2000 fixed random representatives --- */
    unsigned char in[256], res[256];
    for (int t = 0; t < 2000; t++) {
        for (int i = 0; i < 256; i++) in[i] = (unsigned char)rnd();
        n = sizeof res;
        int rc = CCRSACryptorCrypt(pub, in, 256, res, &n);
        printf("CRYPTF %d %zu %08x\n", rc, n, fnv(res, n));
    }
    /* private-side fuzz: 500 fixed random hashes, PKCS1v15 signatures are
     * deterministic, so each signature must be byte-identical to the host's. */
    unsigned char hs[32], sg[256];
    for (int t = 0; t < 500; t++) {
        for (int i = 0; i < 32; i++) hs[i] = (unsigned char)rnd();
        size_t sn = sizeof sg;
        int rc = CCRSACryptorSign(k, 1001, hs, 32, 10, 0, sg, &sn);
        printf("SIGNF %d %zu %08x\n", rc, sn, fnv(sg, sn));
    }

    CCRSACryptorRelease(k); CCRSACryptorRelease(pub);
    return 0;
}
