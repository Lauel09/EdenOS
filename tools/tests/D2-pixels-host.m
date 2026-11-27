/* D2-pixels-host: host ground truth for decoded catalog pixels.
 *
 * Runs from a minimal .app bundle containing an unmodified host Assets.car;
 * for each point size, public NSImage/CGImage APIs select the best rendition
 * and NSBitmapImageRep exposes its RGBA bytes.  FNV-1a over those bytes is
 * compared to the guest reader's decode (D2-pixels.host.txt).
 * Clean room: public API only, no private CoreUI calls, no disassembly.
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

int main(void)
{
    @autoreleasepool {
        NSImage *image = [NSImage imageNamed:@"ApplicationStub"];
        if (image == nil) { fprintf(stderr, "D2-pixels-host: no image\n"); return 2; }
        /* Point sizes of the five host-exposed zip renditions (pixels/2). */
        CGFloat points[] = { 16, 32, 128, 256, 512 };
        for (unsigned i = 0; i < 5; i++) {
            NSRect rect = NSMakeRect(0, 0, points[i], points[i]);
            CGImageRef cg = [image CGImageForProposedRect:&rect context:nil
                                                  hints:nil];
            if (cg == NULL) { printf("D2P %d NONE\n", (int)(points[i] * 2)); continue; }
            NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
                initWithCGImage:cg] autorelease];
            unsigned w = (unsigned)CGImageGetWidth(cg);
            unsigned char *data = [rep bitmapData];
            NSUInteger bpr = [rep bytesPerRow];
            uint8_t *rgba = malloc((size_t)w * CGImageGetHeight(cg) * 4);
            for (size_t y = 0; y < CGImageGetHeight(cg); y++)
                memcpy(rgba + y * w * 4, data + y * bpr, (size_t)w * 4);
            size_t n = (size_t)w * CGImageGetHeight(cg) * 4;
            printf("D2P %u %016llx %02x%02x%02x%02x %02x%02x%02x%02x\n", w,
                (unsigned long long)d2fnv(rgba, n),
                rgba[0], rgba[1], rgba[2], rgba[3],
                rgba[n-4], rgba[n-3], rgba[n-2], rgba[n-1]);
            free(rgba);
        }
        printf("D2PIXELS-DONE-%d\n", 6 * 11);
    }
    return 0;
}
