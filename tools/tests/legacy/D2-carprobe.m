/* D2-carprobe: guest-side parity probe for the Assets.car reader.
 *
 *  D2-carprobe dump <label> <path> [<label> <path> ...]
 *  D2-carprobe pixels <path> <source-name> <width> [...]
 *  D2-carprobe pxwidth <path> <width> [...]
 *
 * Prints D2R reduced rendition facts and D2P FNV-1a hashes of decoded RGBA8
 * pixels.  Host ground truth is D2-car.host.txt (assetutil -I reduced to the
 * same fields) and D2-pixels.host.txt (NSImage -> CGImage pixels).
 * Clean room: no private CoreUI use, no disassembly.
 */
#import <Foundation/Foundation.h>
#import <AppKit/NSAssetCatalog.h>
#include <stdio.h>
#include <string.h>

static uint64_t d2fnv(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    if (argc < 3) { printf("D2CAR-ARG\n"); return 2; }
    if (strcmp(argv[1], "dump") == 0) {
        for (int i = 2; i + 1 < argc; i += 2) {
            NSAssetCatalog *cat = [NSAssetCatalog catalogWithContentsOfFile:
                [NSString stringWithUTF8String:argv[i + 1]]];
            if (cat == nil) { printf("D2CAR-OPEN %s\n", argv[i + 1]); continue; }
            for (NSString *line in D2CARReducedLines(cat,
                    [NSString stringWithUTF8String:argv[i]])) {
                printf("%s\n", [line UTF8String]);
            }
        }
    } else if (strcmp(argv[1], "pixels") == 0) {
        NSAssetCatalog *cat = [NSAssetCatalog catalogWithContentsOfFile:
            [NSString stringWithUTF8String:argv[2]]];
        if (cat == nil) { printf("D2CAR-OPEN %s\n", argv[2]); return 3; }
        for (int i = 3; i + 1 < argc; i += 2) {
            NSString *source = [NSString stringWithUTF8String:argv[i]];
            NSUInteger width = (NSUInteger)strtoul(argv[i + 1], NULL, 10);
            NSAssetCatalogRendition *r = [cat renditionForSourceName:source
                                                              width:width];
            NSData *rgba = r != nil ? D2CARDecodeRGBA(r) : nil;
            if (rgba == nil) {
                printf("D2P %lu NONE\n", (unsigned long)width);
                continue;
            }
            printf("D2P %lu %016llx %02x%02x%02x%02x %02x%02x%02x%02x\n",
                (unsigned long)width,
                (unsigned long long)d2fnv((const uint8_t *)[rgba bytes], [rgba length]),
                ((const uint8_t *)[rgba bytes])[0], ((const uint8_t *)[rgba bytes])[1],
                ((const uint8_t *)[rgba bytes])[2], ((const uint8_t *)[rgba bytes])[3],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 4],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 3],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 2],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 1]);
        }
    } else if (strcmp(argv[1], "pxwidth") == 0) {
        NSAssetCatalog *cat = [NSAssetCatalog catalogWithContentsOfFile:
            [NSString stringWithUTF8String:argv[2]]];
        if (cat == nil) { printf("D2CAR-OPEN %s\n", argv[2]); return 3; }
        for (int i = 3; i < argc; i++) {
            NSUInteger width = (NSUInteger)strtoul(argv[i], NULL, 10);
            NSAssetCatalogRendition *found = nil;
            for (NSAssetCatalogRendition *r in [cat renditions]) {
                if (r->_pixelWidth == width && r->_bitmapData != nil &&
                    [r->_facetName isEqual:@"ApplicationStub"] &&
                    [D2CAREncodingName(r->_pixelFormat) isEqual:@"ARGB"]) {
                    found = r; break;
                }
            }
            NSData *rgba = found != nil ? D2CARDecodeRGBA(found) : nil;
            if (rgba == nil) {
                printf("D2P %lu NONE\n", (unsigned long)width);
                continue;
            }
            printf("D2P %lu %016llx %02x%02x%02x%02x %02x%02x%02x%02x\n",
                (unsigned long)width,
                (unsigned long long)d2fnv((const uint8_t *)[rgba bytes], [rgba length]),
                ((const uint8_t *)[rgba bytes])[0], ((const uint8_t *)[rgba bytes])[1],
                ((const uint8_t *)[rgba bytes])[2], ((const uint8_t *)[rgba bytes])[3],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 4],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 3],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 2],
                ((const uint8_t *)[rgba bytes])[[rgba length] - 1]);
        }
    }
    printf("D2CAR-DONE-%d\n", 6 * 7);
    [pool release];
    return 0;
}
