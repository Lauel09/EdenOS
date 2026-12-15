/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IMAGEIO_CGIMAGEDESTINATION_H
#define IMAGEIO_CGIMAGEDESTINATION_H 1
#import <CoreGraphics/CGImageDestination.h>
#import <ImageIO/CGImageMetadata.h>

extern const CFStringRef kCGImageDestinationLossyCompressionQuality;
extern const CFStringRef kCGImageDestinationBackgroundColor;
extern const CFStringRef kCGImageDestinationImageMaxPixelSize;
extern const CFStringRef kCGImageDestinationEmbedThumbnail;
extern const CFStringRef kCGImageDestinationOptimizeColorForSharing;
extern const CFStringRef kCGImageDestinationMetadata;
extern const CFStringRef kCGImageDestinationMergeMetadata;
extern const CFStringRef kCGImageDestinationDateTime;
extern const CFStringRef kCGImageDestinationOrientation;
extern const CFStringRef kCGImageDestinationPreserveGainMap;
extern const CFStringRef kCGImageMetadataShouldExcludeXMP;
extern const CFStringRef kCGImageMetadataShouldExcludeGPS;

void CGImageDestinationAddImageAndMetadata(CGImageDestinationRef dst, CGImageRef image, CGImageMetadataRef metadata, CFDictionaryRef options);
void CGImageDestinationAddImageWithMetadata(CGImageDestinationRef dst, CGImageRef image, CGImageMetadataRef metadata, CFDictionaryRef options);
void CGImageDestinationAddImageFromSourceWithMetadata(CGImageDestinationRef dst, CGImageSourceRef source, size_t index, CGImageMetadataRef metadata, CFDictionaryRef options);
bool CGImageDestinationCopyImageSource(CGImageDestinationRef dst, CGImageSourceRef source, CFDictionaryRef options, CFErrorRef *err);
void CGImageDestinationAddAuxiliaryDataInfo(CGImageDestinationRef dst, CFStringRef auxiliaryImageDataType, CFDictionaryRef auxiliaryDataInfoDictionary);
CFArrayRef CGImageDestinationCopyImageFormats(void);

#endif
