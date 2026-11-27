/* Host-only generator for D4 EC P-384 / P-521 vectors.  Ground truth is
 * Apple's CommonCrypto on this Mac (host probe); no Apple source or files are
 * used.  Emits a C header on stdout; run via D4-ec-big-mkkeys.sh. */
#include <CommonCrypto/CommonCrypto.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t CCECKeyType, CCECKeyExternalFormat;
typedef struct _CCECCryptor *CCECCryptorRef;
extern CCCryptorStatus CCECCryptorGeneratePair(size_t, CCECCryptorRef *, CCECCryptorRef *);
extern CCCryptorStatus CCECCryptorExportPublicKey(CCECCryptorRef, void *, size_t *);
extern CCCryptorStatus CCECCryptorExportKey(CCECKeyExternalFormat, void *, size_t *, CCECKeyType, CCECCryptorRef);
extern CCCryptorStatus CCECCryptorSignHash(CCECCryptorRef, const void *, size_t, void *, size_t *);
extern CCCryptorStatus CCECCryptorComputeSharedSecret(CCECCryptorRef, CCECCryptorRef, void *, size_t *);
extern void CCECCryptorRelease(CCECCryptorRef);

/* Same digest as the committed D4-ec-keys.h P-256 vector. */
static const unsigned char hash[32] = {
    178,107,135,96,36,7,39,173,90,51,53,210,29,58,105,215,
    7,118,104,191,85,35,168,152,66,84,65,17,23,123,165,130
};
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void emit(const char *name, const unsigned char *p, size_t n) {
    printf("static const unsigned char %s[]={", name);
    for (size_t i = 0; i < n; i++) printf("%s%u", i ? "," : "", p[i]);
    printf("};\n#define ");
    for (const char *q = name; *q; q++) putchar(*q >= 'a' && *q <= 'z' ? *q - 32 : *q);
    printf("_LEN %zu\n", n);
}

int main(void) {
    setbuf(stdout, NULL);
    printf("/* EC P-384 / P-521 vectors produced by Apple CommonCrypto on the host\n"
           " * Mac (host probe). No Apple files or source. Regenerate with\n"
           " * tools/tests/D4-ec-big-mkkeys.sh. */\n");
    size_t sizes[] = { 384, 521 };
    for (int i = 0; i < 2; i++) {
        size_t bits = sizes[i];
        char n1[64], n2[64], n3[64], n4[64], n5[64];
        snprintf(n1, sizeof n1, "d4_pub%zua", bits);
        snprintf(n2, sizeof n2, "d4_pubb%zu", bits);
        snprintf(n3, sizeof n3, "d4_privbuf%zu", bits);
        snprintf(n4, sizeof n4, "d4_sig%zu", bits);
        snprintf(n5, sizeof n5, "D4_ECDH%zu_KNOWN", bits);

        CCECCryptorRef pa = NULL, sa = NULL, pb = NULL, sb = NULL;
        if (CCECCryptorGeneratePair(bits, &pa, &sa) ||
            CCECCryptorGeneratePair(bits, &pb, &sb)) {
            fprintf(stderr, "GeneratePair(%zu) failed\n", bits); return 1;
        }
        unsigned char puba[256], priva[256], pubb[256], sig[256], shared[256];
        size_t na = sizeof puba, np = sizeof priva, nb = sizeof pubb;
        size_t ns = sizeof sig, nsh = sizeof shared;
        if (CCECCryptorExportPublicKey(pa, puba, &na) ||
            CCECCryptorExportKey(0, priva, &np, 1, sa) ||
            CCECCryptorExportPublicKey(pb, pubb, &nb) ||
            CCECCryptorSignHash(sa, hash, sizeof hash, sig, &ns) ||
            CCECCryptorComputeSharedSecret(sa, pb, shared, &nsh)) {
            fprintf(stderr, "export/sign/ecdh(%zu) failed\n", bits); return 1;
        }
        printf("\n/* P-%zu */\n", bits);
        emit(n1, puba, na);
        emit(n2, pubb, nb);
        emit(n3, priva, np);
        emit(n4, sig, ns);
        printf("#define %s 0x%08x\n", n5, fnv(shared, nsh));
        CCECCryptorRelease(pa); CCECCryptorRelease(sa);
        CCECCryptorRelease(pb); CCECCryptorRelease(sb);
    }
    return 0;
}
