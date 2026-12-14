/* SPDX-License-Identifier: MPL-2.0 */
/* F20 ImageIO probe: destination UTI list, PNG encode chunk census and
   round-trip properties, nested Exif contents. Same source host + guest. */
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static void dump_value(const void *val, int depth);

static void dump_dict(CFDictionaryRef d, int depth)
{
    CFIndex n = CFDictionaryGetCount(d);
    const void *keys[64], *vals[64];
    if (n > 64) n = 64;
    CFDictionaryGetKeysAndValues(d, keys, vals);
    for (CFIndex i = 0; i < n; i++) {
        char k[128] = "?";
        if (CFGetTypeID(keys[i]) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)keys[i], k, sizeof k, kCFStringEncodingUTF8);
        printf("IOP %*s%s=", depth * 2, "", k);
        dump_value(vals[i], depth);
    }
}

static void dump_value(const void *val, int depth)
{
    if (CFGetTypeID(val) == CFStringGetTypeID()) {
        char v[256] = "?";
        CFStringGetCString((CFStringRef)val, v, sizeof v, kCFStringEncodingUTF8);
        printf("str:%s\n", v);
    } else if (CFGetTypeID(val) == CFNumberGetTypeID()) {
        long long num = 0;
        CFNumberGetValue((CFNumberRef)val, kCFNumberLongLongType, &num);
        printf("num:%lld\n", num);
    } else if (CFGetTypeID(val) == CFDictionaryGetTypeID()) {
        printf("dict{\n");
        dump_dict((CFDictionaryRef)val, depth + 1);
        printf("IOP %*s}\n", depth * 2, "");
    } else if (CFGetTypeID(val) == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)val;
        printf("array[%ld]", (long)CFArrayGetCount(a));
        for (CFIndex i = 0; i < CFArrayGetCount(a) && i < 8; i++) {
            const void *e = CFArrayGetValueAtIndex(a, i);
            if (CFGetTypeID(e) == CFNumberGetTypeID()) {
                double d = 0;
                CFNumberGetValue((CFNumberRef)e, kCFNumberDoubleType, &d);
                printf(" %.6g", d);
            } else if (CFGetTypeID(e) == CFStringGetTypeID()) {
                char s[64] = "?";
                CFStringGetCString((CFStringRef)e, s, sizeof s, kCFStringEncodingUTF8);
                printf(" %s", s);
            } else {
                printf(" type:%lu", (unsigned long)CFGetTypeID(e));
            }
        }
        printf("\n");
    } else if (CFGetTypeID(val) == CFDataGetTypeID()) {
        CFDataRef d = (CFDataRef)val;
        printf("data[%ld]", (long)CFDataGetLength(d));
        const unsigned char *p = CFDataGetBytePtr(d);
        for (CFIndex i = 0; i < CFDataGetLength(d) && i < 64; i++) printf(" %02x", p[i]);
        printf("\n");
    } else if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
        printf("bool:%d\n", CFBooleanGetValue((CFBooleanRef)val));
    } else {
        printf("type:%lu\n", (unsigned long)CFGetTypeID(val));
    }
}

static void chunks(CFDataRef png)
{
    const unsigned char *p = CFDataGetBytePtr(png);
    CFIndex n = CFDataGetLength(png), i = 8;
    printf("IOP png bytes=%ld\n", (long)n);
    while (i + 12 <= n) {
        unsigned len = (p[i] << 24) | (p[i+1] << 16) | (p[i+2] << 8) | p[i+3];
        char t[5] = { (char)p[i+4], (char)p[i+5], (char)p[i+6], (char)p[i+7], 0 };
        printf("IOP chunk %s %u", t, len);
        if (len <= 80) {
            for (unsigned j = 0; j < len; j++) printf(" %02x", p[i+8+j]);
        }
        printf("\n");
        i += 12 + len;
        if (strcmp(t, "IEND") == 0) break;
    }
}

int main(void)
{
    printf("IOP-BEGIN\n"); fflush(stdout);

    CFArrayRef ids = CGImageDestinationCopyTypeIdentifiers();
    printf("IOP destids count=%ld\n", ids ? (long)CFArrayGetCount(ids) : -1L);
    if (ids) {
        for (CFIndex i = 0; i < CFArrayGetCount(ids); i++) {
            char b[128] = "?";
            CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(ids, i), b, sizeof b, kCFStringEncodingUTF8);
            printf("IOP destid %s\n", b);
        }
        CFRelease(ids);
    }

    static const unsigned char fixed_png[] = {
        0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,0x52,
        0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x02,0x08,0x06,0x00,0x00,0x00,0x72,0xb6,0x0d,
        0x24,0x00,0x00,0x00,0x14,0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xf8,0xcf,0xc0,0xf0,
        0x1f,0x0c,0x81,0x34,0x10,0x30,0x34,0x00,0x00,0x47,0x4b,0x08,0x79,0x13,0xf1,0x60,
        0xd0,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82
    };
    {
        CFDataRef fixed = CFDataCreate(NULL, fixed_png, sizeof fixed_png);
        CGImageSourceRef fs = CGImageSourceCreateWithData(fixed, NULL);
        if (fs) {
            CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(fs, 0, NULL);
            printf("IOP fixed props count=%ld\n", props ? (long)CFDictionaryGetCount(props) : -1L);
            if (props) { dump_dict(props, 0); CFRelease(props); }
            CFRelease(fs);
        }
        CFRelease(fixed);
    }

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
    if (dest && img) {
        CGImageDestinationAddImage(dest, img, NULL);
        int ok = CGImageDestinationFinalize(dest);
        printf("IOP enc ok=%d\n", ok);
        chunks(md);
        CGImageSourceRef rs = CGImageSourceCreateWithData(md, NULL);
        if (rs) {
            CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL);
            printf("IOP rt props count=%ld\n", props ? (long)CFDictionaryGetCount(props) : -1L);
            if (props) { dump_dict(props, 0); CFRelease(props); }
            CFRelease(rs);
        }
    }
    if (dest) CFRelease(dest);

    if (img) CGImageRelease(img);
    if (dp) CGDataProviderRelease(dp);
    CGColorSpaceRelease(rgb);
    CFRelease(md);
    printf("IOP-END\n"); fflush(stdout);
    return 0;
}
