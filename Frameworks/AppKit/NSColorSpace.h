/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <ApplicationServices/ApplicationServices.h>

/* SDK AppKit.framework/Headers/NSColorSpace.h lines 20-29. */
typedef NS_ENUM(NSInteger, NSColorSpaceModel) {
    NSColorSpaceModelUnknown = -1,
    NSColorSpaceModelGray,
    NSColorSpaceModelRGB,
    NSColorSpaceModelCMYK,
    NSColorSpaceModelLAB,
    NSColorSpaceModelDeviceN,
    NSColorSpaceModelIndexed,
    NSColorSpaceModelPatterned
};

@interface NSColorSpace : NSObject <NSSecureCoding> {
    CGColorSpaceRef _cgColorSpace;
    NSColorSpaceModel _model;
    NSInteger _numberOfColorComponents;
    NSString *_localizedName;
    NSInteger _kind;
    NSData *_iccData;
}

+ (NSColorSpace *)sRGBColorSpace;
+ (NSColorSpace *)genericGamma22GrayColorSpace;
+ (NSColorSpace *)extendedSRGBColorSpace;
+ (NSColorSpace *)extendedGenericGamma22GrayColorSpace;
+ (NSColorSpace *)displayP3ColorSpace;
+ (NSColorSpace *)adobeRGB1998ColorSpace;
+ (NSColorSpace *)genericRGBColorSpace;
+ (NSColorSpace *)genericGrayColorSpace;
+ (NSColorSpace *)genericCMYKColorSpace;
+ (NSColorSpace *)deviceRGBColorSpace;
+ (NSColorSpace *)deviceGrayColorSpace;
+ (NSColorSpace *)deviceCMYKColorSpace;

- (id)initWithCGColorSpace:(CGColorSpaceRef)cgColorSpace;
/* SDK NSColorSpace.h:34-35. */
- (instancetype)initWithICCProfileData:(NSData *)iccData;
- (NSData *)ICCProfileData;

- (CGColorSpaceRef)CGColorSpace;
- (NSInteger)numberOfColorComponents;
- (NSColorSpaceModel)colorSpaceModel;
- (NSString *)localizedName;
- (NSString *)colorSpaceName;

/* SDK NSColorSpace.h:71. */
+ (NSArray<NSColorSpace *> *)availableColorSpacesWithModel:(NSColorSpaceModel)model;

/* Internal: identity of a well-known named space (0 = none). */
- (NSInteger)_d2Kind;

@end

/* _d2Kind values used by NSColor conversion. */
enum {
    D2SpaceOther = 0,
    D2SpaceSRGB,
    D2SpaceGenericGamma22Gray,
    D2SpaceExtendedSRGB,
    D2SpaceExtendedGenericGamma22Gray,
    D2SpaceDisplayP3,
    D2SpaceDeviceRGB,
    D2SpaceDeviceGray,
    D2SpaceGenericRGB,
    D2SpaceGenericGray,
    D2SpaceAdobeRGB,
};
