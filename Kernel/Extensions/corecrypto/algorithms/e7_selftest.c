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

    kprintf("E7KERN-DONE\n");
}
