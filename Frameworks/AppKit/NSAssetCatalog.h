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
- (NSAssetCatalogRendition *)renditionForName:(NSString *)name
                                       points:(NSUInteger)points
                                        scale:(NSUInteger)scale
                                 appearanceID:(NSUInteger)appearanceID;
- (NSAssetCatalogRendition *)renditionForSourceName:(NSString *)sourceName
                                              width:(NSUInteger)width;
@end

/* assetutil-compatible Encoding name for a CSI pixel-format fourcc (§3.2). */
NSString *D2CAREncodingName(NSUInteger pixelFormat);
NSArray *D2CARReducedLines(NSAssetCatalog *catalog, NSString *label);
/* RGBA8 bitmap bytes, or nil for an unsupported pixel format/compression. */
NSData *D2CARDecodeRGBA(NSAssetCatalogRendition *rendition);
