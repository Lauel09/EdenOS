/*
 * D3 sprint-10 item 3 probe: RSA public-key import, PKCS1v15/PSS verify and
 * raw public crypt.  Sources: SDK Private/CommonCrypto/CommonRSACryptor.h;
 * tbd export names; host probe (this program, Apple libcommonCrypto);
 * RFC 8017 (PKCS#1 v2.2).  Vectors in D3-rsa-keys.h were generated on the
 * host Mac with openssl; host-signed messages must verify in the guest.
 */
#include <CommonCrypto/CommonCrypto.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "D3-rsa-keys.h"

typedef uint32_t CCDigestAlgorithm;
typedef struct _CCRSACryptor *CCRSACryptorRef;
typedef uint32_t CCRSAKeyType, CCAsymmetricPadding;
extern CCCryptorStatus CCRSACryptorImport(const void *, size_t, CCRSACryptorRef *);
extern int CCRSAGetKeySize(CCRSACryptorRef);
extern CCRSAKeyType CCRSAGetKeyType(CCRSACryptorRef);
extern void CCRSACryptorRelease(CCRSACryptorRef);
extern CCCryptorStatus CCRSACryptorVerify(CCRSACryptorRef, CCAsymmetricPadding,
        const void *, size_t, CCDigestAlgorithm, size_t, const void *, size_t);
extern CCCryptorStatus CCRSACryptorCrypt(CCRSACryptorRef, const void *, size_t,
        void *, size_t *);

static uint32_t st = 0x13579bdfu;
static uint32_t rnd(void) { st ^= st<<13; st ^= st>>17; st ^= st<<5; return st; }
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

int main(void) {
    setbuf(stdout, NULL);
    CCRSACryptorRef k = NULL;
    printf("IMPORT_SPKI %d %d %u\n", CCRSACryptorImport(d3_spki, D3_SPKI_LEN, &k),
           CCRSAGetKeySize(k), CCRSAGetKeyType(k));
    printf("VPKCS1 %d\n", CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN, 10,
                                            0, d3_sig_pkcs1, D3_SIG_PKCS1_LEN));
    printf("VPSS %d\n", CCRSACryptorVerify(k, 1005, d3_hash, D3_HASH_LEN, 10,
                                          32, d3_sig_pss, D3_SIG_PSS_LEN));
    unsigned char bad[256];
    memcpy(bad, d3_sig_pkcs1, 256); bad[100] ^= 1;
    printf("VERIFYERR %d %d %d %d %d %d %d\n",
           CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN, 10, 0, bad, 256),
           CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN, 10, 0,
                              d3_sig_pkcs1, 255),
           CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN, 10, 0,
                              d3_sig_pkcs1, 257),
           CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN - 1, 10, 0,
                              d3_sig_pkcs1, 256),
           CCRSACryptorVerify(k, 1001, d3_hash, D3_HASH_LEN, 99, 0,
                              d3_sig_pkcs1, 256),
           CCRSACryptorVerify(k, 1002, d3_hash, D3_HASH_LEN, 10, 0,
                              d3_sig_pkcs1, 256),
           CCRSACryptorVerify(k, 1005, d3_hash, D3_HASH_LEN, 10, 16,
                              d3_sig_pss, 256));
    unsigned char out[300];
    size_t ol = sizeof out;
    printf("CRYPTERR %d %d %d\n",
           CCRSACryptorCrypt(k, d3_hash, 32, out, &ol),
           CCRSACryptorCrypt(k, d3_spki, D3_SPKI_LEN, out, &ol),
           CCRSACryptorCrypt(k, d3_hash, D3_HASH_LEN, out, &(size_t){8}));
    CCRSACryptorRelease(k);

    k = NULL;
    printf("IMPORT_PKCS1 %d %d %u\n",
           CCRSACryptorImport(d3_pkcs1, D3_PKCS1_LEN, &k),
           CCRSAGetKeySize(k), CCRSAGetKeyType(k));
    printf("VPKCS1_PKCS1KEY %d\n", CCRSACryptorVerify(k, 1001, d3_hash,
           D3_HASH_LEN, 10, 0, d3_sig_pkcs1, D3_SIG_PKCS1_LEN));
    CCRSACryptorRelease(k);

    unsigned char junk[] = {1, 2, 3};
    k = NULL;
    printf("IMPORT_JUNK %d\n", CCRSACryptorImport(junk, 3, &k));
    printf("NULLS %d %u\n", CCRSAGetKeySize(NULL), CCRSAGetKeyType(NULL));

    /* Raw public-op fuzz: 20 random 256-byte representatives. */
    k = NULL;
    CCRSACryptorImport(d3_spki, D3_SPKI_LEN, &k);
    unsigned char in[256], res[256];
    for (int t = 0; t < 20; t++) {
        for (int i = 0; i < 256; i++) in[i] = (unsigned char)rnd();
        size_t n = sizeof res;
        int rc = CCRSACryptorCrypt(k, in, 256, res, &n);
        printf("CRYPTF %d %zu %08x\n", rc, n, fnv(res, n));
    }
    CCRSACryptorRelease(k);
    return 0;
}
