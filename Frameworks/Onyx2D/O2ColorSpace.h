/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>

@class O2ColorSpace;

typedef O2ColorSpace *O2ColorSpaceRef;

#import <Onyx2D/O2Function.h>

typedef enum {
    kO2RenderingIntentDefault,
    kO2RenderingIntentAbsoluteColorimetric,
    kO2RenderingIntentRelativeColorimetric,
    kO2RenderingIntentPerceptual,
    kO2RenderingIntentSaturation,
} O2ColorRenderingIntent;

typedef enum {
    kO2ColorSpaceModelMonochrome,
    kO2ColorSpaceModelRGB,
    kO2ColorSpaceModelCMYK,
    kO2ColorSpaceModelLab,
    kO2ColorSpaceModelDeviceN,
    kO2ColorSpaceModelIndexed,
    kO2ColorSpaceModelPattern,
    kO2ColorSpaceModelXYZ,
} O2ColorSpaceModel;

/* Colorimetry of a color space, when it is a known standard space. Device
   RGB is sRGB and Device Gray has the generic-gray TRC (host-measured). */
typedef enum {
    kO2ColorSpaceProfileUnknown,
    kO2ColorSpaceProfileSRGB,
    kO2ColorSpaceProfileLinearSRGB,
    kO2ColorSpaceProfileDisplayP3,
    kO2ColorSpaceProfileLinearDisplayP3,
    kO2ColorSpaceProfileGray,
    kO2ColorSpaceProfileGrayGamma22,
    kO2ColorSpaceProfileLinearGray,
} O2ColorSpaceProfile;

@interface O2ColorSpace : NSObject <NSCopying> {
    O2ColorSpaceModel _type;
    BOOL _isPlatformRGB;
}

- (O2ColorSpaceModel)type;

- (O2ColorSpaceRef)baseColorSpace;

O2ColorSpaceRef O2ColorSpaceRetain(O2ColorSpaceRef self);
void O2ColorSpaceRelease(O2ColorSpaceRef self);

O2ColorSpaceRef O2ColorSpaceCreateDeviceGray(void);
O2ColorSpaceRef O2ColorSpaceCreateDeviceRGB(void);
O2ColorSpaceRef O2ColorSpaceCreateDeviceCMYK(void);
O2ColorSpaceRef O2ColorSpaceCreatePattern(O2ColorSpaceRef baseSpace);
O2ColorSpaceRef O2ColorSpaceCreateDeviceN(const char **names, O2ColorSpaceRef alternateSpace, O2FunctionRef tintTransform);
O2ColorSpaceRef O2ColorSpaceCreateCalibratedGray(const O2Float whitePoint[3], const O2Float blackPoint[3], O2Float gamma);
O2ColorSpaceRef O2ColorSpaceCreateCalibratedRGB(const O2Float whitePoint[3], const O2Float blackPoint[3], const O2Float gamma[3], const O2Float matrix[9]);
O2ColorSpaceRef O2ColorSpaceCreateLab(const O2Float whitePoint[3], const O2Float blackPoint[3], const O2Float range[4]);

O2ColorSpaceRef O2ColorSpaceCreatePlatformRGB(void);
BOOL O2ColorSpaceIsPlatformRGB(O2ColorSpaceRef self);

size_t O2ColorSpaceGetNumberOfComponents(O2ColorSpaceRef self);

O2ColorSpaceModel O2ColorSpaceGetModel(O2ColorSpaceRef self);

O2ColorSpaceProfile O2ColorSpaceGetProfile(O2ColorSpaceRef self);
void O2ColorSpaceSetProfile(O2ColorSpaceRef self, O2ColorSpaceProfile profile);

const void *O2ColorSpaceGetICCDataBytes(O2ColorSpaceRef self, size_t *outLength);
void O2ColorSpaceSetICCDataBytes(O2ColorSpaceRef self, const void *bytes, size_t length);

/* Convert source colour components (including alpha when present) into the
   destination space's components. Returns NO when either space has no known
   colorimetry or the models cannot be related. */
BOOL O2ColorSpaceConvertComponents(O2ColorSpaceRef source, const O2Float *sourceComponents, size_t sourceCount, O2ColorSpaceRef destination, O2Float *destinationComponents, size_t destinationCount);
BOOL O2ColorSpaceConvertComponentsWithIntent(O2ColorSpaceRef source, const O2Float *sourceComponents, size_t sourceCount, O2ColorSpaceRef destination, O2Float *destinationComponents, size_t destinationCount, O2ColorRenderingIntent intent);

- initWithPlatformRGB;

- (BOOL)isEqualToColorSpace:(O2ColorSpaceRef)other;

@end

@interface O2ColorSpace_indexed : O2ColorSpace {
    O2ColorSpace *_base;
    unsigned _hival;
    unsigned char *_bytes;
}

- initWithColorSpace:(O2ColorSpaceRef)baseColorSpace hival:(unsigned)hival bytes:(const unsigned char *)bytes;
- (O2ColorSpaceRef)baseColorSpace;
- (unsigned)hival;
- (const unsigned char *)paletteBytes;

@end

@interface O2ColorSpace_calibrated : O2ColorSpace {
    O2Float _white[3];
    O2Float _black[3];
    O2Float _gamma[3];
    O2Float _matrix[9];
    BOOL _isGray;
}

- initWithWhitePoint:(const O2Float *)white blackPoint:(const O2Float *)black gamma:(const O2Float *)gamma matrix:(const O2Float *)matrix isGray:(BOOL)isGray;
- (const O2Float *)whitePoint;
- (const O2Float *)gamma;
- (const O2Float *)matrix;

@end

@interface O2ColorSpace_lab : O2ColorSpace {
    O2Float _white[3];
    O2Float _black[3];
    O2Float _range[4];
}

- initWithWhitePoint:(const O2Float *)white blackPoint:(const O2Float *)black range:(const O2Float *)range;
- (const O2Float *)whitePoint;

@end

@interface O2ColorSpace_DeviceN : O2ColorSpace {
  @public
    unsigned _numberOfComponents;
  @protected
    char **_names;
    O2ColorSpaceRef _alternateSpace;
    O2FunctionRef _tintTransform;
}

- initWithComponentNames:(const char **)names alternateSpace:(O2ColorSpaceRef)altSpace tintTransform:(O2FunctionRef)tintTransform;

- (O2ColorSpaceRef)alternateSpace;
- (O2FunctionRef)tintTransform;

@end
