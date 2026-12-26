/* SPDX-License-Identifier: MPL-2.0 */
/* NSCIImageRep — NSImageRep backed by a Core Image image. */
#ifndef EDEN_NS_CI_IMAGE_REP_H
#define EDEN_NS_CI_IMAGE_REP_H

#import <AppKit/NSImageRep.h>
#import <QuartzCore/CIImage.h>

@class NSBitmapImageRep;

@interface NSCIImageRep : NSImageRep
+ (instancetype)imageRepWithCIImage:(CIImage *)image;
- (instancetype)initWithCIImage:(CIImage *)image;
@property (readonly, strong) CIImage *CIImage;
@end

@interface CIImage (CIImageRepAdditions)
- (instancetype)initWithBitmapImageRep:(NSBitmapImageRep *)bitmapImageRep;
@end

#endif /* EDEN_NS_CI_IMAGE_REP_H */
