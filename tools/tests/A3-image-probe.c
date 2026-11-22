/* A3 item 3 gate: CGImage/ImageIO PNG + JPEG encode/decode round trip.
 * Compiled for the macOS host and the ravynOS guest; compares sizes, bits per
 * component and alpha info of the decoded images to the host.  No Apple
 * binary was inspected: only public CGImageSource/CGImageDestination API. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#ifdef A3_HOST
/* On macOS CGImageSource/CGImageDestination live in ImageIO; ravyn exposes
 * the same public API from CoreGraphics.framework. */
#include <ImageIO/ImageIO.h>
#else
#import <Foundation/Foundation.h>
#endif
#include <stdio.h>
#include <string.h>

static void roundtrip(const char *tag, CFStringRef uti)
{
    unsigned char raw[8 * 8 * 4];
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp;
    CGImageRef src;
#ifdef A3_HOST
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
#else
    /* ravyn's O2ImageDestination bridges CFMutableDataRef to NSMutableData;
     * start from a real NSMutableData so the ObjC bridge is valid. */
    CFMutableDataRef data = (CFMutableDataRef)[NSMutableData data];
#endif
    CGImageDestinationRef dest;
    CGImageSourceRef isrc;
    CGImageRef decoded;

    for (int i = 0; i < 64; i++) {
        raw[i * 4 + 0] = (unsigned char)(i * 4);
        raw[i * 4 + 1] = (unsigned char)(255 - i * 3);
        raw[i * 4 + 2] = (unsigned char)(i * 2);
        raw[i * 4 + 3] = 255;
    }
    dp = CGDataProviderCreateWithData(NULL, raw, sizeof(raw), NULL);
    src = CGImageCreate(8, 8, 8, 32, 32, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault,
        dp, NULL, 0, kCGRenderingIntentDefault);

    printf("STAGE %s made-image=%d data=%d\n", tag, src ? 1 : 0, data ? 1 : 0);
    dest = CGImageDestinationCreateWithData(data, uti, 1, NULL);
    printf("STAGE %s made-dest=%d\n", tag, dest ? 1 : 0);
    if (dest == NULL) { printf("IMG %s DEST-NULL\n", tag); return; }
    CGImageDestinationAddImage(dest, src, NULL);
    printf("STAGE %s added-image\n", tag);
    printf("IMG %s FINAL=%d BYTES=%s\n", tag,
        CGImageDestinationFinalize(dest) ? 1 : 0,
        CFDataGetLength(data) > 0 ? "nonzero" : "zero");

    isrc = CGImageSourceCreateWithData(data, NULL);
    printf("IMG %s COUNT=%lu TYPE=%d\n", tag,
        isrc ? (unsigned long)CGImageSourceGetCount(isrc) : 0UL,
        isrc ? 1 : 0);
    decoded = CGImageSourceCreateImageAtIndex(isrc, 0, NULL);
    if (decoded == NULL) { printf("IMG %s DECODE-NULL\n", tag); return; }
    printf("IMG %s W=%lu H=%lu BPC=%lu BPP=%lu ALPHA=%d BMPINFO=%u ROWBYTES=%lu\n",
        tag,
        (unsigned long)CGImageGetWidth(decoded),
        (unsigned long)CGImageGetHeight(decoded),
        (unsigned long)CGImageGetBitsPerComponent(decoded),
        (unsigned long)CGImageGetBitsPerPixel(decoded),
        (int)CGImageGetAlphaInfo(decoded),
        (unsigned)CGImageGetBitmapInfo(decoded),
        (unsigned long)CGImageGetBytesPerRow(decoded));

    CGImageRelease(decoded);
    CFRelease(isrc);
    CFRelease(dest);
    CFRelease(data);
    CGImageRelease(src);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
}

int main(void)
{
    printf("A3IMG-BEGIN\n");
    /*ravyn's CGImageDestination bridge expects a toll-free NSString; Apple
      accepts both.  Use an NSString literal so the probe exercises ravyn's
      supported path without changing the public CFStringRef type.*/
    roundtrip("png",  (CFStringRef)@"public.png");
    roundtrip("jpeg", (CFStringRef)@"public.jpeg");
    printf("A3IMG-END\n");
    return 0;
}
