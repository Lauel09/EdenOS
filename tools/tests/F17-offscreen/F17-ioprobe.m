/* SPDX-License-Identifier: MPL-2.0 */
/* F17 ImageIO probe: PNG decode of a fixed byte stream, encode/decode
   roundtrip, source type/count, properties dictionary, destination type
   identifiers. Same source host + guest; prints IOP key=value lines. */
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static const unsigned char fixed_png[] = {
    0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,0x52,
    0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x02,0x08,0x06,0x00,0x00,0x00,0x72,0xb6,0x0d,
    0x24,0x00,0x00,0x00,0x14,0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xf8,0xcf,0xc0,0xf0,
    0x1f,0x0c,0x81,0x34,0x10,0x30,0x34,0x00,0x00,0x47,0x4b,0x08,0x79,0x13,0xf1,0x60,
    0xd0,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82
};

static void dump_props(CFDictionaryRef props)
{
    if (!props) { printf("IOP props=NULL\n"); return; }
    CFIndex n = CFDictionaryGetCount(props);
    printf("IOP props count=%ld\n", (long)n);
    const void *keys[64], *vals[64];
    if (n > 64) n = 64;
    CFDictionaryGetKeysAndValues(props, keys, vals);
    for (CFIndex i = 0; i < n; i++) {
        char k[128] = "?", v[256] = "?";
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)keys[i], k, sizeof k, kCFStringEncodingUTF8);
        if (CFGetTypeID(vals[i]) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)vals[i], v, sizeof v, kCFStringEncodingUTF8);
        else if (CFGetTypeID(vals[i]) == CFNumberGetTypeID()) {
            long long num = 0;
            CFNumberGetValue((CFNumberRef)vals[i], kCFNumberLongLongType, &num);
            snprintf(v, sizeof v, "%lld", num);
        } else if (CFGetTypeID(vals[i]) == CFDictionaryGetTypeID())
            snprintf(v, sizeof v, "{dict}");
        else if (CFGetTypeID(vals[i]) == CFArrayGetTypeID())
            snprintf(v, sizeof v, "[array]");
        printf("IOP prop %s=%s\n", k, v);
    }
}

static unsigned fnv(const unsigned char *p, size_t n)
{
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

static void describe_image(CGImageRef img, const char *tag)
{
    if (!img) { printf("IOP %s image=NULL\n", tag); return; }
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    printf("IOP %s W=%lu H=%lu BPC=%lu BPP=%lu BPR=%lu alpha=%d model=%d big=%d\n",
        tag, (unsigned long)w, (unsigned long)h,
        (unsigned long)CGImageGetBitsPerComponent(img), (unsigned long)CGImageGetBitsPerPixel(img),
        (unsigned long)CGImageGetBytesPerRow(img), (int)CGImageGetAlphaInfo(img),
        cs ? (int)CGColorSpaceGetModel(cs) : -1,
        (int)(CGImageGetBitmapInfo(img) & kCGBitmapByteOrder32Big));
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    CFDataRef data = dp ? CGDataProviderCopyData(dp) : NULL;
    if (data) {
        printf("IOP %s bytes=%lu fnv=%08x\n", tag,
            (unsigned long)CFDataGetLength(data), fnv(CFDataGetBytePtr(data), CFDataGetLength(data)));
        CFRelease(data);
    }
}

int main(void)
{
    printf("IOP-BEGIN\n"); fflush(stdout);

    CFDataRef fixed = CFDataCreate(NULL, fixed_png, sizeof fixed_png);
    CGImageSourceRef fs = CGImageSourceCreateWithData(fixed, NULL);
    printf("IOP fixed src=%d count=%lu\n", fs?1:0, fs?(unsigned long)CGImageSourceGetCount(fs):0UL);
    if (fs) {
        CFStringRef t = CGImageSourceGetType(fs);
        char tb[128] = "?";
        if (t) CFStringGetCString(t, tb, sizeof tb, kCFStringEncodingUTF8);
        printf("IOP fixed type=%s\n", tb);
        dump_props(CGImageSourceCopyPropertiesAtIndex(fs, 0, NULL));
        describe_image(CGImageSourceCreateImageAtIndex(fs, 0, NULL), "fixed");
        CFRelease(fs);
    }
    CFRelease(fixed);

    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    unsigned char raw[32*24*4];
    for (int y = 0; y < 24; y++) for (int x = 0; x < 32; x++) {
        unsigned char *p = raw + (y*32+x)*4;
        p[0] = (unsigned char)(x*8); p[1] = (unsigned char)(y*10); p[2] = (unsigned char)(x+y); p[3] = 255;
    }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
    CGImageRef img = CGImageCreate(32,24,8,32,128,rgb,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big,dp,NULL,0,kCGRenderingIntentDefault);
    CGImageDestinationRef dest = CGImageDestinationCreateWithData(md, (CFStringRef)@"public.png", 1, NULL);
    printf("IOP enc dest=%d img=%d\n", dest?1:0, img?1:0);
    if (dest && img) {
        CGImageDestinationAddImage(dest, img, NULL);
        int ok = CGImageDestinationFinalize(dest);
        printf("IOP enc ok=%d bytes=%lu\n", ok, (unsigned long)CFDataGetLength(md));
        CGImageSourceRef rs = CGImageSourceCreateWithData(md, NULL);
        printf("IOP rt src=%d count=%lu\n", rs?1:0, rs?(unsigned long)CGImageSourceGetCount(rs):0UL);
        if (rs) {
            dump_props(CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL));
            describe_image(CGImageSourceCreateImageAtIndex(rs, 0, NULL), "rt");
            CFRelease(rs);
        }
    }
    if (dest) CFRelease(dest);

    CFArrayRef ids = CGImageDestinationCopyTypeIdentifiers();
    printf("IOP destids count=%ld\n", ids ? (long)CFArrayGetCount(ids) : -1L);
    if (ids) {
        CFIndex n = CFArrayGetCount(ids);
        for (CFIndex i = 0; i < n && i < 12; i++) {
            char b[128] = "?";
            CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(ids, i), b, sizeof b, kCFStringEncodingUTF8);
            printf("IOP destid %s\n", b);
        }
        CFRelease(ids);
    }

    if (img) CGImageRelease(img);
    if (dp) CGDataProviderRelease(dp);
    CGColorSpaceRelease(rgb);
    CFRelease(md);
    printf("IOP-END\n"); fflush(stdout);
    return 0;
}
