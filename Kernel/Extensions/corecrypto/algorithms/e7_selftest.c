/*
 * E7 in-kernel known-answer test of the kernel crypto KPI.
 *
 * This is the ravyn-only test hook: it calls the legacy libkern/crypto
 * entry points (which dispatch through g_crypto_funcs to this kext) rather
 * than the algorithm functions directly, so a successful run proves the
 * registration path the kernel actually uses.  Kept in its own file as
 * Kernel/AGENTS.md requires for a ravyn hook.  Vectors are RFC 1321 /
 * FIPS 180-4 "abc" known answers; no Apple source was read.
 */
#include <sys/systm.h>
#include <libkern/crypto/md5.h>
#include <libkern/crypto/sha1.h>
#include <libkern/crypto/sha2.h>
#include <libkern/crypto/aes.h>
#include <pexpert/pexpert.h>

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

void e7_selftest(void)
{
    /* Ravyn-only debug hook: run only when explicitly requested with the
     * -e7selftest boot-arg, so an ordinary boot emits no extra kernel log.
     * Apple: xnu-6153.141.1/pexpert/gen/bootargs.c (argnumcpy max_len==0 is a
     * presence check; a boolean flag must begin with '-'). */
    if (!PE_parse_boot_argn("-e7selftest", NULL, 0))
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
    /* The kernel's own aes_encrypt() is aes_encrypt_cbc(..., NULL, 1, ...);
     * the single-block wrapper is not in the exported KPI set. */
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
