/* SPDX-License-Identifier: MPL-2.0 */
/* F120 incremental-source probe: per-step status/count/type/props for
   PNG incremental feeds, status at tiny prefixes, and APNG frame-0 status.
   Fields are limited to those host-golden-checked by F120-incgate. */
#include <stdio.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>
#include <ImageIO/ImageIO.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static struct { const char *n; const unsigned char *b; unsigned long l; } g_fx[] = {
    {"apng", kFxApng, kFxApngLen},
    {"apng2", kFx84Apng2, kFx84Apng2Len},
    {"png16rgb", kFxPng16Rgb, kFxPng16RgbLen},
    {"png16rgba", kFxPng16Rgba, kFxPng16RgbaLen},
    {"pngalpha", kFxPngAlpha, kFxPngAlphaLen},
    {"pngexif", kFxPngExif, kFxPngExifLen},
};
#define NFX (sizeof g_fx / sizeof g_fx[0])

static CFDataRef file_data(const unsigned char *b, unsigned long n)
{
    return CFDataCreate(NULL, b, (CFIndex)n);
}

int main(void)
{
    static const double fr[] = {0.02, 0.05, 0.10, 0.20, 0.35, 0.50, 0.70, 0.85, 0.95, 1.0};
    for (size_t fi = 0; fi < NFX; fi++) {
        const unsigned char *b = g_fx[fi].b;
        unsigned long n = g_fx[fi].l;
        CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
        for (int i = 0; i < 10; i++) {
            unsigned long upto = (unsigned long)(n * fr[i]);
            CFDataRef d = file_data(b, upto);
            CGImageSourceUpdateData(s, d, false);
            CFRelease(d);
            CFStringRef t = CGImageSourceGetType(s);
            CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
            if (strncmp(g_fx[fi].n, "apng", 4) == 0) {
                printf("I.%s step%d len=%lu s0=%d\n", g_fx[fi].n, i, upto,
                       (int)CGImageSourceGetStatusAtIndex(s, 0));
            } else {
                printf("I.%s step%d len=%lu st=%d s1=%d cnt=%zu type=%d props=%d\n",
                       g_fx[fi].n, i, upto, (int)CGImageSourceGetStatus(s),
                       (int)CGImageSourceGetStatusAtIndex(s, 1), CGImageSourceGetCount(s),
                       t ? 1 : 0, p ? 1 : 0);
            }
            if (p) CFRelease(p);
        }
        CFRelease(s);
    }
    /* Tiny prefixes: host returns ReadingHeader below 5 bytes and
       UnknownType from 5 bytes until a type is recognized. */
    for (unsigned long len = 0; len <= 9; len++) {
        CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
        CFDataRef d = file_data(kFxPng16Rgb, len);
        CGImageSourceUpdateData(s, d, false);
        CFRelease(d);
        printf("T.len%lu s0=%d\n", len, (int)CGImageSourceGetStatusAtIndex(s, 0));
        CFRelease(s);
    }
    return 0;
}
