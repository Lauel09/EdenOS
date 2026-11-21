/* X4-ccprobe.c - host-vs-guest CommonCrypto digest parity probe.
 *
 * Compiled and run on the host (Apple libSystem) and in the ravynOS guest
 * (libSystem.B re-exporting our libcommonCrypto.dylib).  Output must match
 * byte for byte.  Uses only Apple's public <CommonCrypto/CommonDigest.h>.
 *
 * Apple: MacOSX.sdk/usr/include/CommonCrypto/CommonDigest.h
 */
#include <stdio.h>
#include <string.h>
#include <CommonCrypto/CommonDigest.h>

static void put(const char *name, const unsigned char *d, int n) {
    int i; printf("%s=", name);
    for (i = 0; i < n; i++) printf("%02x", d[i]);
    printf("\n");
}

static void run(const char *tag, const unsigned char *data, CC_LONG len) {
    unsigned char d[64]; char name[80];
#define ONE(alg, ALG) do { \
        snprintf(name, sizeof name, "%s/%s", (alg), tag); \
        if (CC_##ALG(data, len, d)) put(name, d, CC_##ALG##_DIGEST_LENGTH); \
    } while (0)
    ONE("MD5",   MD5);
    ONE("SHA1",  SHA1);
    ONE("SHA224", SHA224);
    ONE("SHA256", SHA256);
    ONE("SHA384", SHA384);
    ONE("SHA512", SHA512);
#undef ONE
}

int main(void) {
    static unsigned char big[1048576];
    int i;
    run("0", (const unsigned char *)"", 0);
    run("3", (const unsigned char *)"abc", 3);
    for (i = 0; i < (int)sizeof big; i++) big[i] = (unsigned char)(i * 31 + 7);
    run("1m", big, (CC_LONG)sizeof big);
    return 0;
}
