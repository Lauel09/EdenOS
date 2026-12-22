/* SPDX-License-Identifier: MPL-2.0 */
/* Host-only: dump CopyICCData bytes per space and PNG iCCP payloads. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_file(const char *dir, const char *label, const char *ext, const void *buf, size_t len)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.%s", dir, label, ext);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    fwrite(buf, 1, len, f);
    fclose(f);
    printf("wrote %s (%zu)\n", path, len);
}

static CGImageRef rgbsynth(CGColorSpaceRef cs)
{
    static unsigned char buf[8 * 6 * 3];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 37 + 11);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(8, 6, 8, 24, 24, cs, kCGImageAlphaNone,
                                  dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    return im;
}

static CGImageRef graysynth(CGColorSpaceRef cs)
{
    static unsigned char buf[8 * 6];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 29 + 5);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(8, 6, 8, 8, 8, cs, kCGImageAlphaNone,
                                  dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    return im;
}

static void dump_png_iccp(const char *dir, const char *label, CGImageRef im)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 1, NULL);
    if (!dst || !im) { if (dst) CFRelease(dst); CFRelease(out); return; }
    CGImageDestinationAddImage(dst, im, NULL);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    if (!ok) { CFRelease(out); return; }
    const unsigned char *p = CFDataGetBytePtr(out);
    CFIndex len = CFDataGetLength(out);
    for (CFIndex pos = 8; pos + 12 <= len; ) {
        uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
        if (!memcmp(p + pos + 4, "iCCP", 4))
            write_file(dir, label, "iccp", p + pos + 8, clen);
        pos += 12 + clen;
    }
    CFRelease(out);
}

static void dump_space(const char *dir, const char *label, CGColorSpaceRef cs, int gray)
{
    CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
    if (icc) {
        write_file(dir, label, "icc", CFDataGetBytePtr(icc), (size_t)CFDataGetLength(icc));
        CFRelease(icc);
    } else {
        printf("%s: CopyICCData NULL\n", label);
    }
    CGImageRef im = gray ? graysynth(cs) : rgbsynth(cs);
    if (im) { dump_png_iccp(dir, label, im); CGImageRelease(im); }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/f151-icc";
    CGColorSpaceRef cs;
    cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); dump_space(dir, "srgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2); dump_space(dir, "gray22", cs, 1); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGray); dump_space(dir, "genericgray", cs, 1); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3); dump_space(dir, "p3", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceAdobeRGB1998); dump_space(dir, "adobe", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB); dump_space(dir, "linearsrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceExtendedSRGB); dump_space(dir, "extsrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceITUR_2020); dump_space(dir, "itur2020", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericRGB); dump_space(dir, "genericrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateDeviceRGB(); dump_space(dir, "devrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateDeviceGray(); dump_space(dir, "devgray", cs, 1); if (cs) CGColorSpaceRelease(cs);
    return 0;
}
