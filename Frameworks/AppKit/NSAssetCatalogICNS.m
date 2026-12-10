/* NSICNSImageRep — .icns container and RLE payload reader.
 *
 * Sources: spec: Docs/specs/icns.md §§1-4 (container, element codes, ARGB
 * RLE planes and known-input control bytes).  PNG elements are handed to
 * NSBitmapImageRep's PNG decoder (already in AppKit).  Sizes come from the
 * element type table in §3.  No closed Apple binary was inspected.
 */
#import <AppKit/NSAssetCatalogICNS.h>
#import <AppKit/NSBitmapImageRep.h>
#include <string.h>

static uint32_t d2be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static NSUInteger d2icnsPixels(const char *type)
{
    if (strncmp(type, "icp4", 4) == 0 || strncmp(type, "is32", 4) == 0 ||
        strncmp(type, "ics#", 4) == 0 || strncmp(type, "ics4", 4) == 0 ||
        strncmp(type, "ics8", 4) == 0 || strncmp(type, "ic04", 4) == 0 ||
        strncmp(type, "icsb", 4) == 0) return 16;
    if (strncmp(type, "icp5", 4) == 0 || strncmp(type, "il32", 4) == 0 ||
        strncmp(type, "ICN#", 4) == 0 || strncmp(type, "icl4", 4) == 0 ||
        strncmp(type, "icl8", 4) == 0 || strncmp(type, "ic05", 4) == 0 ||
        strncmp(type, "ic11", 4) == 0) return 32;
    if (strncmp(type, "ih32", 4) == 0 || strncmp(type, "ich#", 4) == 0 ||
        strncmp(type, "ich4", 4) == 0 || strncmp(type, "ich8", 4) == 0 ||
        strncmp(type, "h8mk", 4) == 0 || strncmp(type, "SB24", 4) == 0) return 48;
    if (strncmp(type, "it32", 4) == 0 || strncmp(type, "t8mk", 4) == 0 ||
        strncmp(type, "ic07", 4) == 0) return 128;
    if (strncmp(type, "ic08", 4) == 0 || strncmp(type, "ic12", 4) == 0 ||
        strncmp(type, "ic13", 4) == 0) return 256;
    if (strncmp(type, "ic09", 4) == 0 || strncmp(type, "ic14", 4) == 0) return 512;
    if (strncmp(type, "ic10", 4) == 0) return 1024;
    if (strncmp(type, "icsB", 4) == 0) return 36;
    if (strncmp(type, "sb24", 4) == 0) return 24;
    return 0;
}

/* ARGB RLE: four planes in alpha, red, green, blue order.  Literal runs are
 * control+1 bytes; repeat runs are control-0x80+3 copies of the next byte
 * (spec §4, confirmed with iconutil-generated solid-colour icons). */
static NSData *d2argbRLE(const uint8_t *p, size_t len, NSUInteger side)
{
    size_t plane = side * side;
    /* RLE is compressed: the payload is usually much shorter than 4 planes. */
    if (len < 4 || memcmp(p, "ARGB", 4) != 0) return nil;
    p += 4;
    len -= 4;
    uint8_t *planes[4];
    for (int c = 0; c < 4; c++) {
        planes[c] = malloc(plane);
        if (planes[c] == NULL) { for (int k=0;k<c;k++) free(planes[k]); return nil; }
        size_t i = 0;
        while (i < plane && len > 0) {
            uint8_t control = *p++; len--;
            size_t count, j;
            if (control < 0x80) {
                count = control + 1;
                if (count > len) break;
                for (j = 0; j < count && i < plane; j++) planes[c][i++] = *p++;
                len -= count;
            } else {
                count = (size_t)control - 0x80 + 3;
                if (len < 1) break;
                uint8_t value = *p++; len--;
                for (j = 0; j < count && i < plane; j++) planes[c][i++] = value;
            }
        }
        if (i != plane) { for (int k=0;k<=c;k++) free(planes[k]); return nil; }
    }
    NSMutableData *rgba = [NSMutableData dataWithLength:plane * 4];
    uint8_t *out = [rgba mutableBytes];
    for (size_t i = 0; i < plane; i++) {
        out[4*i]     = planes[1][i];
        out[4*i + 1] = planes[2][i];
        out[4*i + 2] = planes[3][i];
        out[4*i + 3] = planes[0][i];
    }
    for (int c = 0; c < 4; c++) free(planes[c]);
    return rgba;
}

static NSBitmapImageRep *d2repFromRGBA(NSData *rgba, NSUInteger side);

/* Onyx2D's PNG decode yields BGRA samples; NSBitmapImageRep's host icns
 * representations expose RGBA.  Copy with channels swapped into a fresh rep. */
static NSBitmapImageRep *d2repFromPNG(NSData *data, NSUInteger side)
{
    NSBitmapImageRep *decoded=[NSBitmapImageRep imageRepWithData:data];
    if (decoded == nil) return nil;
    unsigned w=(unsigned)[decoded pixelsWide], h=(unsigned)[decoded pixelsHigh];
    NSUInteger bpr=[decoded bytesPerRow];
    NSMutableData *rgba=[NSMutableData dataWithLength:(size_t)w*h*4];
    uint8_t *out=[rgba mutableBytes], *in=[decoded bitmapData];
    for (unsigned y=0;y<h;y++) {
        for (unsigned x=0;x<w;x++) {
            const uint8_t *src=in+(size_t)y*bpr+(size_t)x*4;
            uint8_t *dst=out+((size_t)y*w+x)*4;
            dst[0]=src[2]; dst[1]=src[1]; dst[2]=src[0]; dst[3]=src[3];
        }
    }
    return d2repFromRGBA(rgba, side);
}

static NSBitmapImageRep *d2repFromRGBA(NSData *rgba, NSUInteger side)
{
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL
                      pixelsWide:(int)side pixelsHigh:(int)side
                   bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
                  colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0
                    bitsPerPixel:32] autorelease];
    if (rep != nil && [rgba length] >= side * side * 4)
        memcpy([rep bitmapData], [rgba bytes], side * side * 4);
    [rep setSize:NSMakeSize(side, side)];
    return rep;
}

@implementation NSICNSImageRep

+ (void)load
{
    /* +load runs before NSImageRep +initialize creates the registry; force it
     * first so our class is registered last and wins the "icns" file type. */
    [NSImageRep class];
    [NSImageRep registerImageRepClass:self];
}

+ (NSArray *)imageUnfilteredFileTypes
{
    return [NSArray arrayWithObjects:@"icns", @"ICNS", nil];
}

+ (NSArray *)imageRepsWithContentsOfFile:(NSString *)path
{
    /* NSImageRep's generic implementation redirects to the class it just
     * chose; without this override that is an infinite recursion. */
    NSData *data=[NSData dataWithContentsOfFile:path];
    return data == nil ? nil : [self imageRepsWithData:data];
}

+ (BOOL)canInitWithData:(NSData *)data
{
    return [data length] >= 8 && memcmp([data bytes], "icns", 4) == 0;
}

+ (NSArray *)imageRepsWithData:(NSData *)data
{
    if (![self canInitWithData:data]) return nil;
    const uint8_t *bytes = (const uint8_t *)[data bytes];
    size_t length = [data length];
    if (d2be32(bytes + 4) > length) return nil;
    NSMutableArray *result = [NSMutableArray array];
    size_t offset = 8;
    while (offset + 8 <= length) {
        const char *type = (const char *)bytes + offset;
        uint32_t elementLength = d2be32(bytes + offset + 4);
        if (elementLength < 8 || elementLength > length - offset) break;
        const uint8_t *payload = bytes + offset + 8;
        size_t payloadLength = elementLength - 8;
        NSUInteger side = d2icnsPixels(type);
        NSBitmapImageRep *rep = nil;
        if (side != 0 && payloadLength >= 8 &&
            memcmp(payload, "\x89PNG\r\n\x1a\n", 8) == 0) {
            rep = d2repFromPNG([NSData dataWithBytes:payload
                length:payloadLength], side);
        } else if (side != 0 && (strncmp(type, "ic04", 4) == 0 ||
                                 strncmp(type, "ic05", 4) == 0 ||
                                 strncmp(type, "icsb", 4) == 0)) {
            rep = d2repFromRGBA(d2argbRLE(payload, payloadLength, side), side);
        }
        if (rep != nil) [result addObject:rep];
        offset += elementLength;
    }
    return result;
}

- (id)initWithData:(NSData *)data
{
    [self release];
    NSArray *reps = [NSICNSImageRep imageRepsWithData:data];
    if ([reps count] == 0) return nil;
    return [[reps objectAtIndex:0] retain];
}

- (BOOL)draw
{
    return NO;
}

@end
