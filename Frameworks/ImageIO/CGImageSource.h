#ifndef IMAGEIO_CGIMAGESOURCE_H
#define IMAGEIO_CGIMAGESOURCE_H 1
#import <CoreGraphics/CGImageSource.h>
#import <CoreGraphics/CGDataProvider.h>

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

CGImageSourceRef CGImageSourceCreateWithDataProvider(CGDataProviderRef provider, CFDictionaryRef options);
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

#endif
