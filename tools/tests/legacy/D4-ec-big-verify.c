/* Host-only verifier: Apple CommonCrypto verifies signatures produced by the
 * ravynOS guest.  The gate feeds it the public key and signature printed by
 * D4-ec-probe.c in the guest.  No Apple source or files are used. */
#include <CommonCrypto/CommonCrypto.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct _CCECCryptor *CCECCryptorRef;
extern CCCryptorStatus CCECCryptorImportPublicKey(const void *, size_t, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorVerifyHash(CCECCryptorRef, const void *, size_t,
        const void *, size_t, uint32_t *);
extern void CCECCryptorRelease(CCECCryptorRef);

static const unsigned char hash[32] = {
    178,107,135,96,36,7,39,173,90,51,53,210,29,58,105,215,
    7,118,104,191,85,35,168,152,66,84,65,17,23,123,165,130
};
static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)l ? (size_t)l : 1);
    if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f);
    if (b) *n = (size_t)l;
    return b;
}
int main(int argc, char **argv) {
    setbuf(stdout, NULL);
    if (argc != 4) return 2;
    size_t np, ns;
    unsigned char *pub = slurp(argv[2], &np), *sig = slurp(argv[3], &ns);
    if (!pub || !sig) { fprintf(stderr, "read failed\n"); return 2; }
    CCECCryptorRef k = NULL;
    int rc = CCECCryptorImportPublicKey(pub, np, &k);
    uint32_t valid = 99;
    int vr = rc ? rc : CCECCryptorVerifyHash(k, hash, sizeof hash, sig, ns, &valid);
    printf("HOSTVERIFY%s %d %u\n", argv[1], vr, valid);
    if (k) CCECCryptorRelease(k);
    free(pub); free(sig);
    return 0;
}
