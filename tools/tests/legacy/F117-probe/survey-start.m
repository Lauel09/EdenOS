/* SPDX-License-Identifier: MPL-2.0 */
/* F117 startup bisect: prints markers with unbuffered write so a crash point
   is visible even before stdio flushing. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <unistd.h>
#include "F80-fixtures.h"
extern bool CGImageSourceCanAnimate(CGImageSourceRef);
#define M(s) do { write(2, s "\n", sizeof(s)); } while (0)
int main(void)
{
    M("F117S-START");
    CFDataRef d = CFDataCreate(NULL, kFxGif3, (CFIndex)kFxGif3Len);
    M("F117S-DATA");
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    M("F117S-SRC");
    size_t cnt = CGImageSourceGetCount(s);
    printf("F117S cnt=%zu\n", cnt); fflush(stdout);
    int ca = CGImageSourceCanAnimate(s) ? 1 : 0;
    printf("F117S can=%d\n", ca); fflush(stdout);
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    printf("F117S img=%d\n", im ? 1 : 0); fflush(stdout);
    if (im) CGImageRelease(im);
    CFRelease(s); CFRelease(d);
    M("F117S-END");
    return 0;
}
