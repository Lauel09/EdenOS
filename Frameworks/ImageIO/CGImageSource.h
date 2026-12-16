#ifndef IMAGEIO_CGIMAGESOURCE_H
#define IMAGEIO_CGIMAGESOURCE_H 1
#import <CoreGraphics/CGImageSource.h>
#import <CoreGraphics/CGDataProvider.h>
#import <ImageIO/CGImageMetadata.h>

typedef enum {
    kCGImageStatusUnexpectedEOF = -5,
    kCGImageStatusInvalidData = -4,
    kCGImageStatusUnknownType = -3,
    kCGImageStatusReadingHeader = -2,
    kCGImageStatusIncomplete = -1,
    kCGImageStatusComplete = 0
} CGImageSourceStatus;

/* Source options (public ImageIO API). */
extern const CFStringRef kCGImageSourceTypeIdentifierHint;
extern const CFStringRef kCGImageSourceShouldCache;
extern const CFStringRef kCGImageSourceShouldAllowFloat;
extern const CFStringRef kCGImageSourceCreateThumbnailFromImageIfAbsent;
extern const CFStringRef kCGImageSourceCreateThumbnailFromImageAlways;
extern const CFStringRef kCGImageSourceThumbnailMaxPixelSize;
extern const CFStringRef kCGImageSourceCreateThumbnailWithTransform;

extern const CFStringRef kCGImageSourceShouldCacheImmediately;
extern const CFStringRef kCGImageSourceSubsampleFactor;
extern const CFStringRef kCGImageAuxiliaryDataTypeDepth;
CGImageMetadataRef CGImageSourceCopyMetadataAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);

CGImageSourceRef CGImageSourceCreateWithDataProvider(CGDataProviderRef provider, CFDictionaryRef options);
CGImageSourceRef CGImageSourceCreateWithData(CFDataRef data, CFDictionaryRef options);
CGImageSourceRef CGImageSourceCreateWithURL(CFURLRef url, CFDictionaryRef options);
CGImageSourceRef CGImageSourceCreateIncremental(CFDictionaryRef options);
void CGImageSourceUpdateData(CGImageSourceRef source, CFDataRef data, bool final);
void CGImageSourceUpdateDataProvider(CGImageSourceRef source, CGDataProviderRef provider, bool final);
CFTypeID CGImageSourceGetTypeID(void);
CFArrayRef CGImageSourceCopyTypeIdentifiers(void);
CFDictionaryRef CGImageSourceCopyProperties(CGImageSourceRef source, CFDictionaryRef options);
CGImageSourceStatus CGImageSourceGetStatus(CGImageSourceRef source);
CGImageSourceStatus CGImageSourceGetStatusAtIndex(CGImageSourceRef source, size_t index);
CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);
size_t CGImageSourceGetPrimaryImageIndex(CGImageSourceRef source);
size_t CGImageSourceGetCount(CGImageSourceRef source);
CFStringRef CGImageSourceGetType(CGImageSourceRef source);
CFDictionaryRef CGImageSourceCopyPropertiesAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);
CGImageRef CGImageSourceCreateImageAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options);
void CGImageSourceRemoveCacheAtIndex(CGImageSourceRef source, size_t index);
CFDictionaryRef CGImageSourceCopyAuxiliaryDataInfoAtIndex(CGImageSourceRef source, size_t index, CFStringRef auxiliaryImageDataType);
CFDictionaryRef CGImageSourceCopyAuxiliaryDataInfoAtIndexWithOptions(CGImageSourceRef source, size_t index, CFStringRef auxiliaryImageDataType, CFDictionaryRef options);
int32_t CGImageSourceCanAnimate(CGImageSourceRef source);
int32_t CGImageSourceSetAllowableTypes(CFArrayRef allowableTypes);
CFStringRef CGImageSourceGetTypeWithData(CFDataRef data);
CFStringRef CGImageSourceGetTypeWithDataProvider(CGDataProviderRef provider);
CFStringRef CGImageSourceGetTypeWithURL(CFURLRef url);
CFStringRef CGImageSourceGetTypeWithExtension(CFStringRef extension);
CFArrayRef CGImageSourceCopyTypeExtensions(void);

extern const CFStringRef kCGImageAuxiliaryDataInfoColorSpace;
extern const CFStringRef kCGImageAuxiliaryDataInfoData;
extern const CFStringRef kCGImageAuxiliaryDataInfoDataDescription;
extern const CFStringRef kCGImageAuxiliaryDataInfoMetadata;
extern const CFStringRef kCGImageAuxiliaryDataTypeDisparity;
extern const CFStringRef kCGImageAuxiliaryDataTypeHDRGainMap;
extern const CFStringRef kCGImageAuxiliaryDataTypeISOGainMap;
extern const CFStringRef kCGImageAuxiliaryDataTypePortraitEffectsMatte;
extern const CFStringRef kCGImageAuxiliaryDataTypeSemanticSegmentationGlassesMatte;
extern const CFStringRef kCGImageAuxiliaryDataTypeSemanticSegmentationHairMatte;
extern const CFStringRef kCGImageAuxiliaryDataTypeSemanticSegmentationSkinMatte;
extern const CFStringRef kCGImageAuxiliaryDataTypeSemanticSegmentationSkyMatte;
extern const CFStringRef kCGImageAuxiliaryDataTypeSemanticSegmentationTeethMatte;
extern const CFStringRef kCGImageProviderPreferredTileHeight;
extern const CFStringRef kCGImageProviderPreferredTileWidth;
extern const CFStringRef kCGImageSourceDecodeRequest;
extern const CFStringRef kCGImageSourceDecodeRequestOptions;
extern const CFStringRef kCGImageSourceDecodeToHDR;
extern const CFStringRef kCGImageSourceDecodeToSDR;
extern const CFStringRef kCGImageSourceGenerateImageSpecificLumaScaling;

#endif
