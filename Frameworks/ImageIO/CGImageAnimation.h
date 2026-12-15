/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IMAGEIO_CGIMAGEANIMATION_H
#define IMAGEIO_CGIMAGEANIMATION_H 1
#import <CoreFoundation/CFBase.h>
#import <CoreFoundation/CFData.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFURL.h>
#import <CoreGraphics/CGImage.h>

typedef CF_ENUM(int32_t, CGImageAnimationStatus) {
    kCGImageAnimationStatus_ParameterError = -22140,
    kCGImageAnimationStatus_CorruptInputImage = -22141,
    kCGImageAnimationStatus_UnsupportedFormat = -22142,
    kCGImageAnimationStatus_IncompleteInputImage = -22143,
    kCGImageAnimationStatus_AllocationFailure = -22144
};

typedef void (^CGImageSourceAnimationBlock)(size_t index, CGImageRef image, bool *stop);

extern const CFStringRef kCGImageAnimationStartIndex;
extern const CFStringRef kCGImageAnimationDelayTime;
extern const CFStringRef kCGImageAnimationLoopCount;

int32_t CGAnimateImageAtURLWithBlock(CFURLRef url, CFDictionaryRef options, CGImageSourceAnimationBlock block);
int32_t CGAnimateImageDataWithBlock(CFDataRef data, CFDictionaryRef options, CGImageSourceAnimationBlock block);

#endif
