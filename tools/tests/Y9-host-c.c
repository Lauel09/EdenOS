/*
 * Y9-host-c.c -- host-built C CLI for the M5 "real Mac programs" gate.
 *
 * Built on the macOS host with Apple's own SDK and toolchain for x86_64:
 *   clang -arch x86_64 -isysroot $SDK -mmacos-version-min=10.15 ...
 * and copied into the ravynOS guest UNCHANGED.  Nothing here is built with
 * the ravyn SDK.  The program deliberately exercises the C primitives that
 * an unmodified Mac command-line tool depends on: printf, malloc, file I/O,
 * getenv and time.  Every line it prints is prefixed "Y9C:" so a serial
 * gate can extract exactly the program output.
 *
 * The output is deterministic given Y9_MARK=<value> in the environment; the
 * gate sets that variable identically for the host and guest runs.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *kTmp = "/private/tmp/y9c-io";

int main(void)
{
    char *p;
    FILE *f;
    char buf[32];
    const char *v;
    time_t t;

    printf("Y9C:hello=%d\n", 6 * 7);

    p = (char *)malloc(64);
    if (p == NULL) {
        printf("Y9C:malloc=fail\n");
        return 1;
    }
    snprintf(p, 64, "alloc-%d", 2 * 9);
    printf("Y9C:malloc=%s\n", p);
    free(p);

    f = fopen(kTmp, "w");
    if (f == NULL) {
        printf("Y9C:file=openfail\n");
        return 1;
    }
    if (fputs("y9io", f) == EOF || fclose(f) != 0) {
        printf("Y9C:file=writefail\n");
        return 1;
    }
    f = fopen(kTmp, "r");
    if (f == NULL) {
        printf("Y9C:file=readfail\n");
        return 1;
    }
    memset(buf, 0, sizeof(buf));
    if (fgets(buf, (int)sizeof(buf), f) == NULL) {
        printf("Y9C:file=getsfail\n");
        fclose(f);
        return 1;
    }
    fclose(f);
    remove(kTmp);
    printf("Y9C:file=%s\n", buf);

    v = getenv("Y9_MARK");
    printf("Y9C:env=%s\n", v != NULL ? v : "unset");

    t = time(NULL);
    printf("Y9C:time=%s\n", t > 0 ? "ok" : "bad");
    printf("Y9C:ptr=%d\n", (int)sizeof(void *));
    return 0;
}
