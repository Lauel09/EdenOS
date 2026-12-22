/* D2-namedprobe: host-vs-guest +[NSImage imageNamed:] selection probe.
 *
 * Compiles twice: on the host with public AppKit APIs, and in the guest with
 * the clean-room NSAssetCatalog reader (guest NSImage has no
 * CGImageForProposedRect:).  Both print the same D2N SEL facts: which pixel
 * size is chosen for a point size, CTM scale and appearance, plus an FNV-1a
 * hash of the selected RGBA8 pixels when they can be decoded.
 *
 * Cases: ApplicationStub (zip, decodable) and accentDot (1x/2x light/dark).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#ifdef __ravynos__
#import <AppKit/NSAssetCatalog.h>
#endif
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static uint64_t d2fnv(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static void printHash(const char *label, NSUInteger width, NSData *rgba)
{
    if (rgba == nil || [rgba length] == 0) {
        printf("D2N SEL %s %lu NODECODE\n", label, (unsigned long)width);
        return;
    }
    printf("D2N SEL %s %lu %016llx\n", label, (unsigned long)width,
        (unsigned long long)d2fnv((const uint8_t *)[rgba bytes], [rgba length]));
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool=[NSAutoreleasePool new];
    if (argc < 2) { printf("D2NAMED-ARG\n"); return 2; }
    NSString *name=[NSString stringWithUTF8String:argv[1]];
    BOOL stub=[name isEqual:@"ApplicationStub"];
    const char **labels=calloc(4,sizeof(char *));
    CGFloat *points=calloc(4,sizeof(CGFloat)), *scales=calloc(4,sizeof(CGFloat));
    int *modes=calloc(4,sizeof(int));   /* 0 = Aqua, 1 = DarkAqua */
    if (stub) {
        const char *l[] = { "a1", "a2", "a3", "a4" };
        CGFloat p[] = { 16, 32, 256, 512 };
        CGFloat s[] = { 1, 2, 1, 2 };
        for (int i=0;i<4;i++) { labels[i]=l[i]; points[i]=p[i]; scales[i]=s[i]; modes[i]=0; }
    } else {
        const char *l[] = { "d1", "d2", "d3", "d4" };
        CGFloat p[] = { 16, 16, 16, 16 };
        CGFloat s[] = { 1, 2, 1, 2 };
        int m[] = { 0, 0, 1, 1 };
        for (int i=0;i<4;i++) { labels[i]=l[i]; points[i]=p[i]; scales[i]=s[i]; modes[i]=m[i]; }
    }

    NSImage *image=[NSImage imageNamed:name];
    printf("D2N IMG %s %gx%g %lu\n", [name UTF8String],
        image == nil ? -1.0 : [image size].width,
        image == nil ? -1.0 : [image size].height,
        image == nil ? 0UL : (unsigned long)[[image representations] count]);

#ifdef __ravynos__
    NSString *resource=[[NSBundle mainBundle] resourcePath];
    NSString *catalogPath=resource == nil ? nil :
        [resource stringByAppendingPathComponent:@"Assets.car"];
    NSAssetCatalog *cat=[NSAssetCatalog catalogWithContentsOfFile:catalogPath];
    for (int i = 0; i < 4; i++) {
        NSAssetCatalogRendition *r=[cat renditionForName:name
            points:(NSUInteger)points[i] scale:(NSUInteger)scales[i]
            appearanceID:(NSUInteger)modes[i]];
        NSData *rgba=r != nil ? D2CARDecodeRGBA(r) : nil;
        printHash(labels[i], r != nil ? r->_pixelWidth : 0, rgba);
        if (!stub && r != nil)
            printf("D2N SRC %s %s %lu\n", labels[i], [r->_sourceName UTF8String],
                (unsigned long)r->_pixelWidth);
    }
#else
    for (int i = 0; i < 4; i++) {
        NSString *appearanceName = modes[i] ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua;
        NSAppearance *appearance=[NSAppearance appearanceNamed:appearanceName];
        [appearance performAsCurrentDrawingAppearance:^{
            NSRect rect=NSMakeRect(0, 0, points[i], points[i]);
            NSAffineTransform *ctm=[NSAffineTransform transform];
            [ctm scaleBy:scales[i]];
            CGImageRef cg=[image CGImageForProposedRect:&rect context:nil
                hints:@{NSImageHintCTM: ctm}];
            if (cg == NULL) { printf("D2N SEL %s NONE\n", labels[i]); return; }
            NSBitmapImageRep *rep=[[[NSBitmapImageRep alloc] initWithCGImage:cg]
                autorelease];
            unsigned w=(unsigned)CGImageGetWidth(cg);
            unsigned h=(unsigned)CGImageGetHeight(cg);
            unsigned char *data=[rep bitmapData];
            NSUInteger bpr=[rep bytesPerRow];
            uint8_t *rgba=malloc((size_t)w*h*4);
            for (unsigned y=0; y<h; y++)
                memcpy(rgba+(size_t)y*w*4, data+(size_t)y*bpr, (size_t)w*4);
            NSData *d=[NSData dataWithBytesNoCopy:rgba length:(size_t)w*h*4
                                    freeWhenDone:YES];
            printHash(labels[i], w, d);
        }];
    }
#endif
    printf("D2NAMED-DONE-%s-%d\n", stub ? "STUB" : "DOT", 6 * 13);
    [pool release];
    return 0;
}
