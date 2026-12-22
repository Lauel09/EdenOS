/* SPDX-License-Identifier: MPL-2.0 */
/* F123 incremental JPEG probe: per-step status/count/type/props/img for
   truncated incremental JPEG feeds (the F120 survey's inc2-jpg cases,
   which crashed the guest with sig=5). Fields are host-golden checked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <CoreFoundation/CoreFoundation.h>
#include <ImageIO/ImageIO.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static struct { const char *n; const unsigned char *b; unsigned long l; } g_fx[] = {
    {"jpg", kFxJpegPlain, kFxJpegPlainLen},
    {"jpg6", kFxJpegO6, kFxJpegO6Len},
};
#define NFX (sizeof g_fx / sizeof g_fx[0])

#define RUN_CASE(label, ...) do { \
    printf("J MARK %s\n", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        printf("J CRASH %s sig=%d rc=%d\n", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
    fflush(stdout); \
} while (0)

static void inc_case(size_t fi, const double *fr, int nfr)
{
    const unsigned char *b = g_fx[fi].b; unsigned long n = g_fx[fi].l;
    const char *name = g_fx[fi].n;
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    printf("J %s start st=%d s0=%d cnt=%zu type=%d\n", name,
           (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
           CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
    for (int i = 0; i < nfr; i++) {
        unsigned long upto = (unsigned long)(n * fr[i]);
        CFDataRef d = CFDataCreate(NULL, b, (CFIndex)upto);
        CGImageSourceUpdateData(s, d, false); CFRelease(d);
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        printf("J %s inc%d len=%lu st=%d s0=%d s1=%d cnt=%zu type=%d props=%d img=%d",
               name, i, upto, (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
               (int)CGImageSourceGetStatusAtIndex(s, 1), CGImageSourceGetCount(s),
               CGImageSourceGetType(s) ? 1 : 0, p ? 1 : 0, im ? 1 : 0);
        if (im) printf(" w=%zu h=%zu", CGImageGetWidth(im), CGImageGetHeight(im));
        printf("\n");
        if (p) CFRelease(p);
        if (im) CGImageRelease(im);
    }
    CFDataRef full = CFDataCreate(NULL, b, (CFIndex)n);
    CGImageSourceUpdateData(s, full, true);
    CFRelease(full);
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    printf("J %s final st=%d s0=%d cnt=%zu img=%d", name,
           (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
           CGImageSourceGetCount(s), im ? 1 : 0);
    if (im) printf(" w=%zu h=%zu", CGImageGetWidth(im), CGImageGetHeight(im));
    printf("\n");
    if (im) CGImageRelease(im);
    CFDataRef tail = CFDataCreate(NULL, b + n / 2, (CFIndex)(n - n / 2));
    CGImageSourceUpdateData(s, tail, false); CFRelease(tail);
    printf("J %s postfinal st=%d cnt=%zu\n", name, (int)CGImageSourceGetStatus(s), CGImageSourceGetCount(s));
    CFRelease(s);
}

int main(void)
{
    double fr2[] = {0.20, 0.50, 0.90};
    for (size_t i = 0; i < NFX; i++) {
        char lab[32];
        snprintf(lab, sizeof lab, "inc2-%s", g_fx[i].n);
        RUN_CASE(lab, inc_case(i, fr2, 3));
    }
    printf("J DONE\n");
    return 0;
}
