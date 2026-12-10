/*
 * Z7 corecrypto SPI parity probe: HKDF (cchkdf) + AES-GCM mode.
 * The same source is built with the host Apple toolchain and the ravyn cross
 * toolchain; the deterministic Z7CRY lines must match byte for byte.
 * Declarations are copied from Apple's open-source corecrypto headers
 * (Kernel/Extensions/corecrypto/include/corecrypto/{ccdigest,cchkdf,ccaes,
 * ccmode}.h in this tree) so no private SDK headers are needed.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

struct ccdigest_info;
extern const struct ccdigest_info *ccsha256_di(void);
extern int cchkdf(const struct ccdigest_info *di, size_t ikmLen, const void *ikm,
    size_t saltLen, const void *salt, size_t infoLen, const void *info,
    size_t dkLen, void *dk);

struct ccmode_gcm;
extern const struct ccmode_gcm *ccaes_gcm_encrypt_mode(void);
extern const struct ccmode_gcm *ccaes_gcm_decrypt_mode(void);
extern size_t ccgcm_context_size(const struct ccmode_gcm *mode);
extern int ccgcm_init(const struct ccmode_gcm *mode, void *ctx,
    size_t key_nbytes, const void *key);
extern int ccgcm_set_iv(const struct ccmode_gcm *mode, void *ctx,
    size_t iv_nbytes, const void *iv);
extern int ccgcm_aad(const struct ccmode_gcm *mode, void *ctx,
    size_t nbytes, const void *additional_data);
extern int ccgcm_update(const struct ccmode_gcm *mode, void *ctx,
    size_t nbytes, const void *in, void *out);
extern int ccgcm_finalize(const struct ccmode_gcm *mode, void *ctx,
    size_t tag_nbytes, void *tag);
extern int ccgcm_one_shot(const struct ccmode_gcm *mode, size_t key_nbytes,
    const void *key, size_t iv_nbytes, const void *iv, size_t adata_nbytes,
    const void *adata, size_t nbytes, const void *in, void *out,
    size_t tag_nbytes, void *tag);

static void hex(const char *tag, const unsigned char *p, size_t n)
{
    printf("Z7CRY %s=", tag);
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}

int main(void)
{
    /* HKDF-SHA256 RFC 5869 test vector */
    static const unsigned char ikm[22] = {
        0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,
        0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b,0x0b };
    static const unsigned char salt[13] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c };
    static const unsigned char info[10] = {
        0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9 };
    unsigned char okm[42];
    int kr = cchkdf(ccsha256_di(), sizeof(ikm), ikm, sizeof(salt), salt,
                    sizeof(info), info, sizeof(okm), okm);
    printf("Z7CRY hkdf-rc=%d\n", kr);
    hex("hkdf", okm, sizeof(okm));

    /* AES-128-GCM one-shot (NIST test case 3-like, AAD + data) */
    static const unsigned char key[16] = {
        0xfe,0xff,0xe9,0x92,0x86,0x65,0x6d,0xd5,0x92,0xa1,0xa7,0x1a,0x1d,0xba,0x31,0xed };
    static const unsigned char iv[12] = {
        0xca,0xfe,0xba,0xbe,0xfa,0xce,0xdb,0xad,0xde,0xca,0xf8,0x88 };
    static const unsigned char aad[20] = {
        0xf8,0x38,0x10,0xbf,0x12,0x08,0xc3,0x4e,0x99,0x8e,
        0x3b,0x10,0x1e,0xdc,0x20,0x1c,0x31,0x90,0x7e,0x8c };
    static const unsigned char pt[64] = {
        0x73,0x69,0x6e,0x67,0x6c,0x65,0x20,0x6f,0x66,0x20,0x6f,0x6e,0x65,0x20,0x74,0x69,
        0x6d,0x65,0x20,0x70,0x61,0x73,0x73,0x65,0x64,0x20,0x62,0x79,0x20,0x74,0x68,0x65,
        0x20,0x6d,0x61,0x73,0x74,0x65,0x72,0x20,0x6f,0x66,0x20,0x74,0x69,0x6d,0x65,0x20,
        0x61,0x6e,0x64,0x20,0x68,0x65,0x20,0x77,0x68,0x6f,0x20,0x73,0x68,0x61,0x6c,0x6c };
    unsigned char ct[64], tag[16], dec[64], dtag[16];
    const struct ccmode_gcm *enc = ccaes_gcm_encrypt_mode();
    const struct ccmode_gcm *dec_mode = ccaes_gcm_decrypt_mode();
    printf("Z7CRY enc-mode-nonnull=%d dec-mode-nonnull=%d\n", enc != NULL, dec_mode != NULL);
    printf("Z7CRY ctx-size=%zu\n", ccgcm_context_size(enc));
    kr = ccgcm_one_shot(enc, sizeof(key), key, sizeof(iv), iv,
                        sizeof(aad), aad, sizeof(pt), pt, ct, sizeof(tag), tag);
    printf("Z7CRY enc-rc=%d\n", kr);
    hex("ct", ct, 16); hex("tag", tag, sizeof(tag));
    memcpy(dtag, tag, sizeof(tag));
    kr = ccgcm_one_shot(dec_mode, sizeof(key), key, sizeof(iv), iv,
                        sizeof(aad), aad, sizeof(pt), ct, dec, sizeof(dtag), dtag);
    printf("Z7CRY dec-rc=%d dec-match=%d tag-match=%d\n", kr,
           memcmp(dec, pt, sizeof(pt)) == 0, memcmp(dtag, tag, sizeof(tag)) == 0);
    dtag[0] ^= 1;
    kr = ccgcm_one_shot(dec_mode, sizeof(key), key, sizeof(iv), iv,
                        sizeof(aad), aad, sizeof(pt), ct, dec, sizeof(dtag), dtag);
    printf("Z7CRY badtag-rc=%d\n", kr);
    printf("Z7CRY-DONE\n");
    return 0;
}
