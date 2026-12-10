/* D2-icnsprobe: host/guest parity probe for -[NSImage initWithContentsOfFile:]
 * on an unmodified host app icon (.icns).  Prints one D2I REP fact per
 * bitmap representation: pixel size and FNV-1a of its RGBA8 bytes.
 * Clean room: uses only the clean-room reader in NSAssetCatalogICNS.m.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdint.h>

static uint64_t d2fnv(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool=[NSAutoreleasePool new];
    if (argc < 2) { printf("D2ICNS-ARG\n"); return 2; }
    NSImage *image=[[[NSImage alloc] initWithContentsOfFile:
        [NSString stringWithUTF8String:argv[1]]] autorelease];
    printf("D2I IMG %d\n", image == nil ? 0 : 1);
    if (image != nil) {
        for (NSImageRep *rep in [image representations]) {
            if (![rep isKindOfClass:[NSBitmapImageRep class]]) continue;
            NSBitmapImageRep *bitmap=(NSBitmapImageRep *)rep;
            unsigned w=(unsigned)[bitmap pixelsWide], h=(unsigned)[bitmap pixelsHigh];
            unsigned char *data=[bitmap bitmapData];
            NSUInteger bpr=[bitmap bytesPerRow];
            uint8_t *rgba=malloc((size_t)w*h*4);
            for (unsigned y=0;y<h;y++)
                memcpy(rgba+(size_t)y*w*4, data+(size_t)y*bpr, (size_t)w*4);
            printf("D2I REP %ux%u %016llx\n", w, h,
                (unsigned long long)d2fnv(rgba, (size_t)w*h*4));
            free(rgba);
        }
    }
    printf("D2ICNS-DONE-%d\n", 6 * 17);
    [pool release];
    return 0;
}
