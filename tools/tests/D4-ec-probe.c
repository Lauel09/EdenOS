/* D4 step 2 probe: EC P-256 import/export, ECDSA verify/sign and ECDH.
 * Sources: SDK Private/CommonCrypto/CommonECCryptor.h, tbd exports, host
 * probe (this program), FIPS 186-5 / SEC 1.  Vectors are host-generated. */
#include <CommonCrypto/CommonCrypto.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "D4-ec-keys.h"
#include "D4-ec-big-keys.h"
typedef struct _CCECCryptor *CCECCryptorRef;
typedef uint32_t CCECKeyType, CCECKeyExternalFormat;
/* SDK: Private/CommonCrypto/CommonECCryptor.h: ccECKeyPrivate=1,
 * kCCImportKeyBinary=0.  Local names avoid colliding with that header. */
enum { d4_ecPrivate = 1, d4_importBinary = 0 };
extern CCCryptorStatus CCECCryptorGeneratePair(size_t, CCECCryptorRef *, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorImportPublicKey(const void *, size_t, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorImportKey(CCECKeyExternalFormat, const void *, size_t, CCECKeyType, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorExportPublicKey(CCECCryptorRef, void *, size_t *);
extern CCCryptorStatus CCECCryptorCreateFromData(size_t, uint8_t *, size_t, uint8_t *, size_t, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorGetKeyComponents(CCECCryptorRef, size_t *, uint8_t *, size_t *, uint8_t *, size_t *, uint8_t *, size_t *);
extern CCECCryptorRef CCECCryptorGetPublicKeyFromPrivateKey(CCECCryptorRef);
extern int CCECGetKeySize(CCECCryptorRef);
extern CCECKeyType CCECGetKeyType(CCECCryptorRef);
extern void CCECCryptorRelease(CCECCryptorRef);
extern CCCryptorStatus CCECCryptorSignHash(CCECCryptorRef, const void *, size_t, void *, size_t *);
extern CCCryptorStatus CCECCryptorVerifyHash(CCECCryptorRef, const void *, size_t, const void *, size_t, uint32_t *);
extern CCCryptorStatus CCECCryptorComputeSharedSecret(CCECCryptorRef, CCECCryptorRef, void *, size_t *);
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static uint32_t st = 0x5eed1234u;
static uint32_t rnd(void) { st ^= st<<13; st ^= st>>17; st ^= st<<5; return st; }

/* P-384 / P-521: host-generated keys, signatures and ECDH secrets.  Every
 * printed value is deterministic so the host and guest outputs can be diffed. */
static void big_curve(int bits,
        const unsigned char *pubA, size_t pubAlen,
        const unsigned char *pubB, size_t pubBlen,
        const unsigned char *privblob, size_t privlen,
        const unsigned char *sig, size_t siglen, uint32_t ecdhknown) {
    unsigned char buf[256], qx[128], qy[128], dd[128], sh[128], sbuf[256];
    size_t n, ksl, qxl, qyl, dl, sl;
    uint32_t valid = 99;
    CCECCryptorRef a = NULL, b = NULL, priv = NULL, cfd = NULL, gp = NULL, gs = NULL;

    printf("IMPORT_A%d %d %d %d\n", bits, CCECCryptorImportPublicKey(pubA, pubAlen, &a),
           a ? CCECGetKeyType(a) : -1, a ? CCECGetKeySize(a) : -1);
    n = sizeof buf;
    printf("EXPORT_A%d %d %zu %08x\n", bits, CCECCryptorExportPublicKey(a, buf, &n),
           n, fnv(buf, n));
    printf("VERIFY_HOST%d %d %u\n", bits,
           CCECCryptorVerifyHash(a, d4_hash, D4_HASH_LEN, sig, siglen, &valid), valid);
    printf("IMPORT_B%d %d %d\n", bits, CCECCryptorImportPublicKey(pubB, pubBlen, &b),
           b ? CCECGetKeySize(b) : -1);
    printf("IMPORT_PRIV%d %d %d %d\n", bits,
           CCECCryptorImportKey(d4_importBinary, privblob, privlen, d4_ecPrivate, &priv),
           priv ? CCECGetKeyType(priv) : -1, priv ? CCECGetKeySize(priv) : -1);

    n = sizeof sh;
    int er = CCECCryptorComputeSharedSecret(priv, b, sh, &n);
    printf("ECDH%d %d %zu %08x %d\n", bits, er, n, fnv(sh, n),
           (er == 0 && fnv(sh, n) == ecdhknown) ? 1 : 0);

    sl = sizeof sbuf;
    int sr = CCECCryptorSignHash(priv, d4_hash, D4_HASH_LEN, sbuf, &sl);
    valid = 99;
    /* DER length varies with the random nonce: print statuses only. */
    printf("SIGN_SELF%d %d %d %u\n", bits, sr,
           CCECCryptorVerifyHash(a, d4_hash, D4_HASH_LEN, sbuf, sl, &valid), valid);

    ksl = 0; qxl = sizeof qx; qyl = sizeof qy; dl = 0;
    int gc = CCECCryptorGetKeyComponents(a, &ksl, qx, &qxl, qy, &qyl, dd, &dl);
    printf("COMPONENTS%d %d %zu %zu %zu %08x %08x\n", bits, gc, ksl, qxl, qyl,
           fnv(qx, qxl), fnv(qy, qyl));
    printf("CREATE_FROM_DATA%d %d %d\n", bits,
           CCECCryptorCreateFromData((size_t)bits, qx, qxl, qy, qyl, &cfd),
           cfd ? CCECGetKeyType(cfd) : -1);

    int gr = CCECCryptorGeneratePair((size_t)bits, &gp, &gs);
    printf("GENPAIR%d %d %d %d %d\n", bits, gr, gp ? CCECGetKeyType(gp) : -1,
           gs ? CCECGetKeyType(gs) : -1, gp ? CCECGetKeySize(gp) : -1);
    if (gp && gs) {
        sl = sizeof sbuf;
        int gsr = CCECCryptorSignHash(gs, d4_hash, D4_HASH_LEN, sbuf, &sl);
        valid = 99;
        int gvr = CCECCryptorVerifyHash(gp, d4_hash, D4_HASH_LEN, sbuf, sl, &valid);
        printf("GEN_SIGNVERIFY%d %d %d %u\n", bits, gsr, gvr, valid);
        /* Raw material for the gate's host-side verifier (Apple CommonCrypto
         * checks a signature made by the guest).  Excluded from the diff. */
        unsigned char epub[256]; size_t en = sizeof epub;
        if (!CCECCryptorExportPublicKey(gp, epub, &en)) {
            printf("XGUESTPUB%d ", bits);
            for (size_t i = 0; i < en; i++) printf("%02x", epub[i]);
            printf("\nXGUESTSIG%d ", bits);
            for (size_t i = 0; i < sl; i++) printf("%02x", sbuf[i]);
            printf("\n");
        }
    }
    CCECCryptorRelease(a); CCECCryptorRelease(b); CCECCryptorRelease(priv);
    CCECCryptorRelease(cfd); CCECCryptorRelease(gp); CCECCryptorRelease(gs);
}

int main(void) {
    setbuf(stdout, NULL);
    unsigned char buf[256];
    size_t n;
    CCECCryptorRef a = NULL, b = NULL;
    printf("IMPORT_A %d %d %d\n", CCECCryptorImportPublicKey(d4_puba, D4_PUBA_LEN, &a),
           a ? CCECGetKeyType(a) : -1, a ? CCECGetKeySize(a) : -1);
    n = sizeof buf;
    int rc = CCECCryptorExportPublicKey(a, buf, &n);
    printf("EXPORT_A %d %zu %08x\n", rc, n, fnv(buf, n));
    uint32_t valid = 99;
    rc = CCECCryptorVerifyHash(a, d4_hash, D4_HASH_LEN, d4_sig, D4_SIG_LEN, &valid);
    printf("VERIFY_HOST %d %u\n", rc, valid);

    /* ECDH: our private key A with peer public key B, both sides compute the
     * same shared point x-coordinate. */
    CCECCryptorRef peer = NULL;
    printf("IMPORT_B %d %d\n", CCECCryptorImportPublicKey(d4_pubb, D4_PUBB_LEN, &peer),
           peer ? CCECGetKeySize(peer) : -1);

    /* Generate a fresh pair; sign a hash and verify it with its public half. */
    CCECCryptorRef pub = NULL, priv = NULL;
    printf("GENPAIR %d %d %d %d\n", CCECCryptorGeneratePair(256, &pub, &priv),
           pub ? CCECGetKeyType(pub) : -1, priv ? CCECGetKeyType(priv) : -1,
           pub ? CCECGetKeySize(pub) : -1);
    n = sizeof buf;
    int sg = CCECCryptorSignHash(priv, d4_hash, D4_HASH_LEN, buf, &n);
    uint32_t v2 = 99;
    int vf = CCECCryptorVerifyHash(pub, d4_hash, D4_HASH_LEN, buf, n, &v2);
    printf("SIGN_SELF %d %d %u\n", sg, vf, v2);
    unsigned char sh1[128], sh2[128];
    size_t s1 = sizeof sh1, s2 = sizeof sh2;
    CCECCryptorRef p2pub = NULL, p2priv = NULL;
    CCECCryptorGeneratePair(256, &p2pub, &p2priv);
    int e1 = CCECCryptorComputeSharedSecret(priv, p2pub, sh1, &s1);
    int e2 = CCECCryptorComputeSharedSecret(p2priv, pub, sh2, &s2);
    printf("ECDH_AGREE %d %d %zu %zu %d\n", e1, e2, s1, s2,
           (e1 == 0 && e2 == 0 && s1 == s2 && !memcmp(sh1, sh2, s1)) ? 1 : 0);
    CCECCryptorRelease(p2pub); CCECCryptorRelease(p2priv);
    CCECCryptorRef derived = CCECCryptorGetPublicKeyFromPrivateKey(priv);
    printf("PUBFROM %d %d\n", derived ? 1 : 0, derived ? CCECGetKeyType(derived) : -1);

    /* GetKeyComponents + CreateFromData round trip */
    size_t ksl = 0, qxl = sizeof buf, qyl = sizeof buf, dl = sizeof buf;
    unsigned char qx[128], qy[128], dd[128];
    qxl = sizeof qx; qyl = sizeof qy; dl = 0;
    printf("COMPONENTS %d %zu %zu %zu %08x %08x %08x\n",
           CCECCryptorGetKeyComponents(a, &ksl, qx, &qxl, qy, &qyl, dd, &dl),
           ksl, qxl, qyl, fnv(qx, qxl), fnv(qy, qyl), fnv(dd, dl));
    CCECCryptorRef cfd = NULL;
    printf("CREATE_FROM_DATA %d %d\n", CCECCryptorCreateFromData(256, qx, qxl, qy, qyl, &cfd),
           cfd ? CCECGetKeyType(cfd) : -1);

    /* P-384 / P-521: host keys, host signatures, openssl ECDH secrets. */
    big_curve(384, d4_pub384a, D4_PUB384A_LEN, d4_pubb384, D4_PUBB384_LEN,
              d4_privbuf384, D4_PRIVBUF384_LEN, d4_sig384, D4_SIG384_LEN,
              D4_ECDH384_KNOWN);
    big_curve(521, d4_pub521a, D4_PUB521A_LEN, d4_pubb521, D4_PUBB521_LEN,
              d4_privbuf521, D4_PRIVBUF521_LEN, d4_sig521, D4_SIG521_LEN,
              D4_ECDH521_KNOWN);

    /* fuzz VerifyHash: 500 corrupted signatures -> deterministic statuses */
    unsigned char bad[64];
    int ok = 0, badc = 0, other = 0;
    for (int t = 0; t < 500; t++) {
        memcpy(bad, d4_sig, 64);
        bad[rnd() % 64] ^= 1;
        uint32_t v = 99;
        rc = CCECCryptorVerifyHash(a, d4_hash, D4_HASH_LEN, bad, 64, &v);
        if (rc == 0 && v == 1) ok++; else if (rc != 0 || v == 0) badc++; else other++;
    }
    printf("VERIFYFUZZ %d %d %d\n", ok, badc, other);

    CCECCryptorRelease(a); CCECCryptorRelease(peer);
    CCECCryptorRelease(pub); CCECCryptorRelease(priv);
    CCECCryptorRelease(derived); CCECCryptorRelease(cfd);
    return 0;
}
