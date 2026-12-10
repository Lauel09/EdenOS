/* NSAssetCatalog — reader for Apple compiled asset catalogs (Assets.car).
 *
 * Clean-room implementation from Docs/specs/coreui-car.md (sprint-10 R2):
 * BOMStore container (§1), CAR blocks/keys/trees (§2) and CSI records and
 * payloads (§3).  No closed Apple binary was inspected.  The macOS reader
 * is the private CoreUI.framework; this reader is ravyn-original code in
 * AppKit, called from +[NSImage imageNamed:] only.
 */
#import <Foundation/Foundation.h>

@interface NSAssetCatalogRendition : NSObject {
@public
    NSString *_facetName;       /* FACETKEYS name (assetutil "Name") */
    NSString *_sourceName;      /* CSI source filename */
    NSString *_appearanceName;  /* APPEARANCEKEYS name, "System" when absent */
    NSUInteger _idiom;          /* KEYFORMAT attribute 15 */
    NSUInteger _scale;          /* KEYFORMAT attribute 12 */
    NSUInteger _appearanceID;   /* KEYFORMAT attribute 7 */
    NSUInteger _pixelWidth;     /* CSI offset 12 */
    NSUInteger _pixelHeight;    /* CSI offset 16 */
    NSUInteger _pixelFormat;    /* CSI offset 24, on-disk fourcc, LE uint32 */
    NSUInteger _layout;         /* CSI offset 36 */
    NSUInteger _flags;          /* CSI offset 8 */
    NSUInteger _colorSpace;     /* CSI offset 28 */
    NSUInteger _compressionID;  /* CELM compression ID (§3.4) */
    NSData     *_bitmapData;    /* encoded bytes after the CELM header */
}
@end

@interface NSAssetCatalog : NSObject {
    NSArray      *_renditions;
    NSDictionary *_appearanceNames;
}
+ (NSAssetCatalog *)catalogWithContentsOfFile:(NSString *)path;
- (NSArray *)renditions;
- (NSArray *)renditionsForName:(NSString *)name;
- (NSAssetCatalogRendition *)renditionForName:(NSString *)name
                                        scale:(NSUInteger)scale
                                 appearanceID:(NSUInteger)appearanceID;
/* Host-probed selection: smallest bitmap at least `points` * `scale` pixels
 * wide; falls back to the largest bitmap when none is large enough. */
- (NSAssetCatalogRendition *)renditionForName:(NSString *)name
                                       points:(NSUInteger)points
                                        scale:(NSUInteger)scale
                                 appearanceID:(NSUInteger)appearanceID;
- (NSAssetCatalogRendition *)renditionForSourceName:(NSString *)sourceName
                                              width:(NSUInteger)width;
@end

/* assetutil-compatible Encoding name for a CSI pixel-format fourcc (§3.2). */
NSString *D2CAREncodingName(NSUInteger pixelFormat);
/* Reduced, sorted rendition facts for the parity probe (one line each). */
NSArray *D2CARReducedLines(NSAssetCatalog *catalog, NSString *label);
/* RGBA8 bitmap bytes, or nil for an unsupported pixel format/compression. */
NSData *D2CARDecodeRGBA(NSAssetCatalogRendition *rendition);
