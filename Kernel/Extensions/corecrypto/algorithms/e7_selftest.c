/*
 * E7 in-kernel known-answer test of the kernel crypto KPI.
 *
 * This is the ravyn-only test hook: it calls the legacy libkern/crypto
 * entry points (which dispatch through g_crypto_funcs to this kext) rather
 * than the algorithm functions directly, so a successful run proves the
 * registration path the kernel actually uses.  Kept in its own file as
 * Kernel/AGENTS.md requires for a ravyn hook.  Vectors are RFC 1321 /
 * FIPS 180-4 / IEEE 1619-2007 / NIST SP 800-38E known answers; no Apple
 * source was read.
 */
#include <sys/systm.h>
#include <libkern/crypto/md5.h>
#include <libkern/crypto/sha1.h>
#include <libkern/crypto/sha2.h>
#include <libkern/crypto/aes.h>
#include <libkern/crypto/aesxts.h>
#include "register_crypto.h"
#include <pexpert/pexpert.h>
#include <string.h>

static void khex(const char *tag, const unsigned char *p, size_t n)
{
    static const char hx[] = "0123456789abcdef";
    char line[256];
    size_t k = 0;
    for (const char *s = tag; *s && k < sizeof(line) - 1; s++) line[k++] = *s;
    if (k < sizeof(line) - 1) line[k++] = '=';
    for (size_t i = 0; i < n && k + 2 < sizeof(line) - 1; i++) {
        line[k++] = hx[p[i] >> 4];
        line[k++] = hx[p[i] & 15];
    }
    line[k] = 0;
    kprintf("E7KERN %s\n", line);
}

/*
 * Fast boot-time IEEE 1619 / NIST SP 800-38E AES-XTS-128 & AES-XTS-256 KAT
 * through libkern's xts_start / xts_encrypt / xts_decrypt / xts_done KPI.
 */
static void e7_selftest_xts(int verbose)
{
    /* IEEE 1619-2007 Annex B Vector 4: AES-XTS-128 (32 bytes = 2 blocks) */
    static const uint8_t k128_1[16] = {
        0x27,0x18,0x28,0x18,0x28,0x45,0x90,0x45,
        0x23,0x53,0x60,0x28,0x74,0x71,0x35,0x26 };
    static const uint8_t k128_2[16] = {
        0x31,0x41,0x59,0x26,0x53,0x58,0x97,0x93,
        0x23,0x84,0x62,0x64,0x33,0x83,0x27,0x95 };
    static const uint8_t iv128[16] = { 0 };
    static const uint8_t pt32[32] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
        0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,
        0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f };
    static const uint8_t exp128[32] = {
        0x27,0xa7,0x47,0x9b,0xef,0xa1,0xd4,0x76,
        0x48,0x9f,0x30,0x8c,0xd4,0xcf,0xa6,0xe2,
        0xa9,0x6e,0x4b,0xbe,0x32,0x08,0xff,0x25,
        0x28,0x7d,0xd3,0x81,0x96,0x16,0xe8,0x9c };

    /* IEEE 1619-2007 Annex B Vector 10: AES-XTS-256 (32 bytes = 2 blocks) */
    static const uint8_t k256_1[32] = {
        0x27,0x18,0x28,0x18,0x28,0x45,0x90,0x45,
        0x23,0x53,0x60,0x28,0x74,0x71,0x35,0x26,
        0x62,0x49,0x77,0x57,0x24,0x70,0x93,0x69,
        0x99,0x59,0x57,0x49,0x66,0x96,0x76,0x27 };
    static const uint8_t k256_2[32] = {
        0x31,0x41,0x59,0x26,0x53,0x58,0x97,0x93,
        0x23,0x84,0x62,0x64,0x33,0x83,0x27,0x95,
        0x02,0x88,0x41,0x97,0x16,0x93,0x99,0x37,
        0x51,0x05,0x82,0x09,0x74,0x94,0x45,0x92 };
    static const uint8_t iv256[16] = {
        0x9a,0x78,0x56,0x34,0x12,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
    static const uint8_t exp256[32] = {
        0x50,0xea,0x7b,0x0e,0x72,0xda,0x79,0x12,
        0x89,0x2b,0xcd,0x0c,0x74,0x96,0xba,0xa4,
        0xb3,0x46,0x52,0x31,0x20,0xaf,0x29,0x9d,
        0xac,0x5b,0x99,0x60,0xae,0xd5,0x21,0xfb };

    extern const struct crypto_functions pdcrypto_internal_functions;
    const struct ccmode_xts *enc = pdcrypto_internal_functions.ccaes_xts_encrypt;
    const struct ccmode_xts *dec = pdcrypto_internal_functions.ccaes_xts_decrypt;
    symmetric_xts xts;
    uint8_t ct[32], back[32];

    if (!enc || !dec || !enc->init || !enc->set_tweak || !enc->xts ||
        !dec->init || !dec->set_tweak || !dec->xts)
        panic("corecrypto: AES-XTS mode pointers incomplete");
    if (enc->size > sizeof(xts.enc) || dec->size > sizeof(xts.dec))
        panic("corecrypto: AES-XTS context exceeds symmetric_xts");

    ccxts_tweak_decl(enc->tweak_size, tw);

    /* AES-XTS-128 KAT + in-place roundtrip */
    if (enc->init(enc, xts.enc, 16, k128_1, k128_2) != 0 ||
        dec->init(dec, xts.dec, 16, k128_1, k128_2) != 0)
        panic("corecrypto: AES-XTS-128 init failed");
    if (enc->set_tweak(xts.enc, tw, iv128) != 0)
        panic("corecrypto: AES-XTS-128 set_tweak failed");
    enc->xts(xts.enc, tw, sizeof(pt32) / 16, pt32, ct);
    if (memcmp(ct, exp128, sizeof(exp128)) != 0)
        panic("corecrypto: AES-XTS-128 KAT ciphertext mismatch");
    if (dec->set_tweak(xts.dec, tw, iv128) != 0)
        panic("corecrypto: AES-XTS-128 dec set_tweak failed");
    dec->xts(xts.dec, tw, sizeof(ct) / 16, ct, back);
    if (memcmp(back, pt32, sizeof(pt32)) != 0)
        panic("corecrypto: AES-XTS-128 KAT decrypt mismatch");
    /* In-place roundtrip (matches vm_swap_encrypt/decrypt usage) */
    memcpy(back, pt32, sizeof(pt32));
    if (enc->set_tweak(xts.enc, tw, iv128) != 0)
        panic("corecrypto: AES-XTS-128 in-place enc set_tweak failed");
    enc->xts(xts.enc, tw, sizeof(back) / 16, back, back);
    if (memcmp(back, exp128, sizeof(exp128)) != 0)
        panic("corecrypto: AES-XTS-128 in-place enc mismatch");
    if (dec->set_tweak(xts.dec, tw, iv128) != 0)
        panic("corecrypto: AES-XTS-128 in-place dec set_tweak failed");
    dec->xts(xts.dec, tw, sizeof(back) / 16, back, back);
    if (memcmp(back, pt32, sizeof(pt32)) != 0)
        panic("corecrypto: AES-XTS-128 in-place roundtrip failed");
    if (verbose) {
        khex("aes128-xts-enc/ieee1619-v4", ct, sizeof(ct));
        khex("aes128-xts-dec/ieee1619-v4", back, sizeof(back));
    }

    /* AES-XTS-256 KAT + in-place roundtrip */
    if (enc->init(enc, xts.enc, 32, k256_1, k256_2) != 0 ||
        dec->init(dec, xts.dec, 32, k256_1, k256_2) != 0)
        panic("corecrypto: AES-XTS-256 init failed");
    if (enc->set_tweak(xts.enc, tw, iv256) != 0)
        panic("corecrypto: AES-XTS-256 set_tweak failed");
    enc->xts(xts.enc, tw, sizeof(pt32) / 16, pt32, ct);
    if (memcmp(ct, exp256, sizeof(exp256)) != 0)
        panic("corecrypto: AES-XTS-256 KAT ciphertext mismatch");
    if (dec->set_tweak(xts.dec, tw, iv256) != 0)
        panic("corecrypto: AES-XTS-256 dec set_tweak failed");
    dec->xts(xts.dec, tw, sizeof(ct) / 16, ct, back);
    if (memcmp(back, pt32, sizeof(pt32)) != 0)
        panic("corecrypto: AES-XTS-256 KAT decrypt mismatch");
    memcpy(back, pt32, sizeof(pt32));
    if (enc->set_tweak(xts.enc, tw, iv256) != 0)
        panic("corecrypto: AES-XTS-256 in-place enc set_tweak failed");
    enc->xts(xts.enc, tw, sizeof(back) / 16, back, back);
    if (memcmp(back, exp256, sizeof(exp256)) != 0)
        panic("corecrypto: AES-XTS-256 in-place enc mismatch");
    if (dec->set_tweak(xts.dec, tw, iv256) != 0)
        panic("corecrypto: AES-XTS-256 in-place dec set_tweak failed");
    dec->xts(xts.dec, tw, sizeof(back) / 16, back, back);
    if (memcmp(back, pt32, sizeof(pt32)) != 0)
        panic("corecrypto: AES-XTS-256 in-place roundtrip failed");
    if (verbose) {
        khex("aes256-xts-enc/ieee1619-v10", ct, sizeof(ct));
        khex("aes256-xts-dec/ieee1619-v10", back, sizeof(back));
    }
    memset(&xts, 0, sizeof(xts));

    kprintf("corecrypto: AES-XTS-128/256 KAT PASS\n");
}

void e7_selftest(void)
{
    int verbose = PE_parse_boot_argn("-e7selftest", NULL, 0);

    /* Always verify AES-XTS-128/256 KAT on boot so encrypted swap is guarded. */
    e7_selftest_xts(verbose);

    /* Ravyn-only debug hook: run full hex dump only when explicitly requested
     * with the -e7selftest boot-arg. */
    if (!verbose)
        return;

    static const unsigned char abc[] = { 'a', 'b', 'c' };
    unsigned char out[64];

    MD5_CTX m;
    MD5Init(&m);
    MD5Update(&m, abc, sizeof(abc));
    MD5Final(out, &m);
    khex("md5/abc", out, 16);

    SHA1_CTX s1;
    SHA1Init(&s1);
    SHA1Update(&s1, abc, sizeof(abc));
    SHA1Final(out, &s1);
    khex("sha1/abc", out, 20);

    SHA256_CTX s256;
    SHA256_Init(&s256);
    SHA256_Update(&s256, abc, sizeof(abc));
    SHA256_Final(out, &s256);
    khex("sha256/abc", out, 32);

    SHA384_CTX s384;
    SHA384_Init(&s384);
    SHA384_Update(&s384, abc, sizeof(abc));
    SHA384_Final(out, &s384);
    khex("sha384/abc", out, 48);

    SHA512_CTX s512;
    SHA512_Init(&s512);
    SHA512_Update(&s512, abc, sizeof(abc));
    SHA512_Final(out, &s512);
    khex("sha512/abc", out, 64);

    /* AES-128 ECB and CBC, through g_crypto_funcs (FIPS 197 / SP 800-38A). */
    static const unsigned char key[16] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f };
    static const unsigned char pt[16] = {
        0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
        0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
    static const unsigned char iv[16] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f };
    aes_encrypt_ctx ec;
    aes_decrypt_ctx dc;
    unsigned char ct[16], back[16];
    aes_encrypt_key128(key, &ec);
    aes_encrypt_cbc(pt, NULL, 1, ct, &ec);
    khex("aes128-ecb-enc/fips197", ct, 16);
    aes_decrypt_key128(key, &dc);
    aes_decrypt_cbc(ct, NULL, 1, back, &dc);
    khex("aes128-ecb-dec/fips197", back, 16);
    aes_encrypt_key128(key, &ec);
    aes_encrypt_cbc(pt, iv, 1, ct, &ec);
    khex("aes128-cbc-enc/sp80038a", ct, 16);
    aes_decrypt_key128(key, &dc);
    aes_decrypt_cbc(ct, iv, 1, back, &dc);
    khex("aes128-cbc-dec/sp80038a", back, 16);

    kprintf("E7KERN-DONE\n");
}
