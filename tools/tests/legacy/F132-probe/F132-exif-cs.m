/* SPDX-License-Identifier: MPL-2.0 */
/* F132 Exif ColorSpace probe: encode a small or decoded image to JPEG/PNG
   and print the Exif ColorSpace / pixel-dimension tags the host wrote. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static CGImageRef make_img(CGColorSpaceRef cs)
{
    CGColorSpaceModel m = CGColorSpaceGetModel(cs);
    int ncomp = m == kCGColorSpaceModelMonochrome ? 1 : 4;
    size_t w = 8, h = 6, rb = w * ncomp;
    unsigned char *buf = calloc(h, rb);
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, rb, cs,
        ncomp == 1 ? kCGImageAlphaNone : (kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    if (!ctx) { free(buf); return NULL; }
    CGContextSetRGBFillColor(ctx, 0.9, 0.2, 0.4, 0.8);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 3));
    CGContextSetRGBFillColor(ctx, 0.1, 0.7, 0.3, 1.0);
    CGContextFillRect(ctx, CGRectMake(4, 3, 4, 3));
    CGImageRef im = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return im;
}

static double num(CFDictionaryRef d, CFStringRef key)
{
    CFNumberRef n = d ? (CFNumberRef)CFDictionaryGetValue(d, key) : NULL;
    double v = -1;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v;
}

static void run(const char *name, CFStringRef type, CGImageRef im, CFDictionaryRef props)
{
    if (!im) { printf("F132E %s im=null\n", name); return; }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst) { printf("F132E %s dst=null\n", name); CGImageRelease(im); CFRelease(out); return; }
    CGImageDestinationAddImage(dst, im, props);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    CGImageSourceRef rs = ok ? CGImageSourceCreateWithData(out, NULL) : NULL;
    CFDictionaryRef p = rs ? CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL) : NULL;
    CFDictionaryRef exif = p ? (CFDictionaryRef)CFDictionaryGetValue(p, kCGImagePropertyExifDictionary) : NULL;
    printf("F132E %s ok=%d exifCS=%g pxd=%g pyd=%g\n", name, ok ? 1 : 0,
           num(exif, kCGImagePropertyExifColorSpace),
           num(exif, kCGImagePropertyExifPixelXDimension),
           num(exif, kCGImagePropertyExifPixelYDimension));
    if (p) CFRelease(p);
    if (rs) CFRelease(rs);
    CGImageRelease(im);
    CFRelease(out);
}

static CGImageRef decode(const unsigned char *b, unsigned long n)
{
    CFDataRef d = CFDataCreate(NULL, b, (CFIndex)n);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    if (s) CFRelease(s);
    CFRelease(d);
    return im;
}

int main(void)
{
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef devrgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CFStringRef jpg = CFSTR("public.jpeg"), png = CFSTR("public.png");

    run("jpg-srgb-none", jpg, make_img(srgb), NULL);
    run("jpg-devrgb-none", jpg, make_img(devrgb), NULL);
    run("jpg-gray-none", jpg, make_img(gray), NULL);
    run("png-srgb-none", png, make_img(srgb), NULL);
    run("png-devrgb-none", png, make_img(devrgb), NULL);
    run("png-gray-none", png, make_img(gray), NULL);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef e = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int zero = 0;
    CFNumberRef zn = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFDictionarySetValue(e, kCGImagePropertyExifColorSpace, zn);
    CFDictionarySetValue(d, kCGImagePropertyExifDictionary, e);
    run("jpg-exifcs0", jpg, make_img(srgb), d);
    run("png-exifcs0", png, make_img(srgb), d);
    CFRelease(zn); CFRelease(e); CFRelease(d);

    run("rt-jpg-jpg", jpg, decode(kFxJpegPlain, kFxJpegPlainLen), NULL);
    run("rt-jpg-png", png, decode(kFxJpegPlain, kFxJpegPlainLen), NULL);
    run("rt-jpg6-jpg", jpg, decode(kFxJpegO6, kFxJpegO6Len), NULL);
    run("rt-png16rgb-jpg", jpg, decode(kFxPng16Rgb, kFxPng16RgbLen), NULL);
    run("rt-png16rgb-png", png, decode(kFxPng16Rgb, kFxPng16RgbLen), NULL);
    run("rt-png16rgba-png", png, decode(kFxPng16Rgba, kFxPng16RgbaLen), NULL);
    run("rt-pngalpha-png", png, decode(kFxPngAlpha, kFxPngAlphaLen), NULL);
    run("rt-pngexif-jpg", jpg, decode(kFxPngExif, kFxPngExifLen), NULL);
    run("rt-pngexif-png", png, decode(kFxPngExif, kFxPngExifLen), NULL);
    run("rt-apng-png", png, decode(kFxApng, kFxApngLen), NULL);
    run("rt-apng2-png", png, decode(kFx84Apng2, kFx84Apng2Len), NULL);
    run("rt-gif3-png", png, decode(kFxGif3, kFxGif3Len), NULL);
    run("rt-gif3-jpg", jpg, decode(kFxGif3, kFxGif3Len), NULL);

    CGColorSpaceRelease(srgb);
    CGColorSpaceRelease(devrgb);
    CGColorSpaceRelease(gray);
    printf("F132E DONE\n");
    return 0;
}
