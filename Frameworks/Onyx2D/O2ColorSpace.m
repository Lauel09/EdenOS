/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2ColorTransformCache.h>
#import <Foundation/NSString.h>
#import <CoreFoundation/CFBase.h>
#import <CoreFoundation/CFData.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* Profile side table: O2ColorSpace's layout is shared with prebuilt clients
   (CoreGraphics, CoreText), so no ivar may be added to it.  Use a dynamically
   growing heap array so arbitrary numbers of live color spaces retain their
   profiles without silently dropping entries past 256. */
typedef struct {
   O2ColorSpaceRef space;
   O2ColorSpaceProfile profile;
   uint8_t *iccBytes;
   size_t iccLength;
} O2ColorSpaceProfileEntry;

static O2ColorSpaceProfileEntry *sProfileEntries = NULL;
static size_t sProfileCount = 0;
static size_t sProfileCapacity = 0;
static pthread_mutex_t sProfileLock = PTHREAD_MUTEX_INITIALIZER;

@implementation O2ColorSpace

-(O2ColorSpaceRef)baseColorSpace {
   return nil;
}

-initWithDeviceGray {
   _type=kO2ColorSpaceModelMonochrome;
   _isPlatformRGB=NO;
   return self;
}

-initWithDeviceRGB {
   _type=kO2ColorSpaceModelRGB;
   _isPlatformRGB=NO;
   return self;
}

-initWithDeviceCMYK {
   _type=kO2ColorSpaceModelCMYK;
   _isPlatformRGB=NO;
   return self;
}

-initWithPlatformRGB {
   _type=kO2ColorSpaceModelRGB;
   _isPlatformRGB=NO;
   return self;
}

-initWithPattern {
   _type=kO2ColorSpaceModelPattern;
   _isPlatformRGB=NO;
   return self;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(O2ColorSpaceModel)type {
   return _type;
}

O2ColorSpaceRef O2ColorSpaceRetain(O2ColorSpaceRef self) {
   return (self!=NULL)?(O2ColorSpaceRef)CFRetain(self):NULL;
}

void O2ColorSpaceRelease(O2ColorSpaceRef self) {
   if(self!=NULL)
    CFRelease(self);
}

O2ColorSpaceRef O2ColorSpaceCreateDeviceGray(void) {
   return [[O2ColorSpace alloc] initWithDeviceGray];
}

O2ColorSpaceRef O2ColorSpaceCreateDeviceRGB(void) {
   O2ColorSpaceRef self=[O2ColorSpace allocWithZone:NULL];
   self->_type=kO2ColorSpaceModelRGB;
   self->_isPlatformRGB=NO;
   O2ColorSpaceSetProfile(self,kO2ColorSpaceProfileSRGB);
   return self;
}

O2ColorSpaceRef O2ColorSpaceCreateDeviceCMYK(void) {
   return [[O2ColorSpace alloc] initWithDeviceCMYK];
}

O2ColorSpaceRef O2ColorSpaceCreatePlatformRGB(void) {
   return [[O2ColorSpace alloc] initWithPlatformRGB];
}

O2ColorSpaceRef O2ColorSpaceCreatePattern(O2ColorSpaceRef baseSpace) {
   return [[O2ColorSpace alloc] initWithPattern];
}

O2ColorSpaceRef O2ColorSpaceCreateDeviceN(const char **names,O2ColorSpaceRef alternateSpace,O2FunctionRef tintTransform) {
   return [[O2ColorSpace_DeviceN alloc] initWithComponentNames:names alternateSpace:alternateSpace tintTransform:tintTransform];
}

BOOL O2ColorSpaceIsPlatformRGB(O2ColorSpaceRef self) {
   return self->_isPlatformRGB;
}

size_t O2ColorSpaceGetNumberOfComponents(O2ColorSpaceRef self) {
   if(self==nil)
    return 0;
   switch(self->_type){
   
    case kO2ColorSpaceModelMonochrome:
     return 1;
     
    case kO2ColorSpaceModelRGB: 
     return 3;
     
    case kO2ColorSpaceModelCMYK:
     return 4;
     
    case kO2ColorSpaceModelIndexed:
     return 1;

    case kO2ColorSpaceModelLab:
     return 3;

    case kO2ColorSpaceModelXYZ:
     return 3;

    case kO2ColorSpaceModelPattern: {
     O2ColorSpaceRef base=[self baseColorSpace];
     return base!=NULL?O2ColorSpaceGetNumberOfComponents(base):0;
    }
     
    case kO2ColorSpaceModelDeviceN:
     return ((O2ColorSpace_DeviceN *)self)->_numberOfComponents;
     
    default:
     return 0;
   }
}

O2ColorSpaceModel O2ColorSpaceGetModel(O2ColorSpaceRef self) {
   if(self==nil)
    return (O2ColorSpaceModel)-1;
   return self->_type;
}

O2ColorSpaceProfile O2ColorSpaceGetProfile(O2ColorSpaceRef self) {
   O2ColorSpaceProfile result = kO2ColorSpaceProfileUnknown;
   size_t i;

   if (self == nil)
    return result;
   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++)
    if (sProfileEntries[i].space == self) {
     result = sProfileEntries[i].profile;
     break;
    }
   pthread_mutex_unlock(&sProfileLock);
   return result;
}

void O2ColorSpaceSetProfile(O2ColorSpaceRef self, O2ColorSpaceProfile profile) {
   size_t i;

   if (self == nil)
    return;
   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++)
    if (sProfileEntries[i].space == self)
     break;
   if (i == sProfileCount) {
    if (sProfileCount == sProfileCapacity) {
     size_t newCap = sProfileCapacity == 0 ? 256 : sProfileCapacity * 2;
     O2ColorSpaceProfileEntry *newEntries = (O2ColorSpaceProfileEntry *)realloc(
         sProfileEntries, newCap * sizeof(O2ColorSpaceProfileEntry));
     if (newEntries == NULL) {
      pthread_mutex_unlock(&sProfileLock);
      return;
     }
     sProfileEntries = newEntries;
     sProfileCapacity = newCap;
    }
    sProfileEntries[i].iccBytes = NULL;
    sProfileEntries[i].iccLength = 0;
    sProfileCount++;
   }
   sProfileEntries[i].space = self;
   sProfileEntries[i].profile = profile;
   pthread_mutex_unlock(&sProfileLock);
}

void O2ColorSpaceSetICCDataBytes(O2ColorSpaceRef self, const void *bytes, size_t length) {
   size_t i;
   uint8_t *copy = NULL;

   if (self == nil)
    return;
   if (bytes != NULL && length > 0) {
    copy = (uint8_t *)malloc(length);
    if (copy == NULL)
     return;
    memcpy(copy, bytes, length);
   }
   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++)
    if (sProfileEntries[i].space == self)
     break;
   if (i == sProfileCount) {
    if (sProfileCount == sProfileCapacity) {
     size_t newCap = sProfileCapacity == 0 ? 256 : sProfileCapacity * 2;
     O2ColorSpaceProfileEntry *newEntries = (O2ColorSpaceProfileEntry *)realloc(
         sProfileEntries, newCap * sizeof(O2ColorSpaceProfileEntry));
     if (newEntries == NULL) {
      pthread_mutex_unlock(&sProfileLock);
      free(copy);
      return;
     }
     sProfileEntries = newEntries;
     sProfileCapacity = newCap;
    }
    sProfileEntries[i].space = self;
    sProfileEntries[i].profile = kO2ColorSpaceProfileUnknown;
    sProfileEntries[i].iccBytes = NULL;
    sProfileEntries[i].iccLength = 0;
    sProfileCount++;
   }
   free(sProfileEntries[i].iccBytes);
   sProfileEntries[i].iccBytes = copy;
   sProfileEntries[i].iccLength = (copy != NULL) ? length : 0;
   pthread_mutex_unlock(&sProfileLock);
}

const void *O2ColorSpaceGetICCDataBytes(O2ColorSpaceRef self, size_t *outLength) {
   const uint8_t *bytes = NULL;
   size_t len = 0;
   size_t i;

   if (outLength != NULL)
    *outLength = 0;
   if (self == nil)
    return NULL;
   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++) {
    if (sProfileEntries[i].space == self) {
     bytes = sProfileEntries[i].iccBytes;
     len = sProfileEntries[i].iccLength;
     break;
    }
   }
   pthread_mutex_unlock(&sProfileLock);
   if (bytes != NULL && len > 0) {
    if (outLength != NULL)
     *outLength = len;
    return bytes;
   }
   if ([(id)self respondsToSelector:@selector(iccData)]) {
    CFDataRef data = (CFDataRef)[(id)self performSelector:@selector(iccData)];
    if (data != NULL) {
     CFIndex dataLen = CFDataGetLength(data);
     if (dataLen > 0) {
      if (outLength != NULL)
       *outLength = (size_t)dataLen;
      return CFDataGetBytePtr(data);
     }
    }
   }
   return NULL;
}

- (void)dealloc {
   size_t i;

   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++)
    if (sProfileEntries[i].space == self) {
     free(sProfileEntries[i].iccBytes);
     sProfileEntries[i] = sProfileEntries[--sProfileCount];
     break;
    }
   pthread_mutex_unlock(&sProfileLock);
   [super dealloc];
}

/* Linear-light RGB to CIE XYZ (D65) matrices derived from the published
   primaries: sRGB (0.64,0.33)(0.30,0.60)(0.15,0.06) and Display P3
   (0.680,0.320)(0.265,0.690)(0.150,0.060), white D65 (0.3127,0.3290). */
static const double sRGBToP3Linear[9] = {
    0.822461969, 0.177538031, 0.0,
    0.033194199, 0.966805801, 0.0,
    0.017082631, 0.072397441, 0.910519929,
};
static const double P3TosRGBLinear[9] = {
    1.224940177, -0.224940177, 0.0,
   -0.042056955,  1.042056955, 0.0,
   -0.019637555, -0.078636047, 1.098273601,
};

static BOOL profileIsRGB(O2ColorSpaceProfile profile) {
   return profile == kO2ColorSpaceProfileSRGB ||
          profile == kO2ColorSpaceProfileLinearSRGB ||
          profile == kO2ColorSpaceProfileDisplayP3 ||
          profile == kO2ColorSpaceProfileLinearDisplayP3;
}

static BOOL profileIsGray(O2ColorSpaceProfile profile) {
   return profile == kO2ColorSpaceProfileGray || profile == kO2ColorSpaceProfileGrayGamma22 ||
          profile == kO2ColorSpaceProfileLinearGray;
}

static double grayGamma(O2ColorSpaceProfile profile) {
   if (profile == kO2ColorSpaceProfileGrayGamma22) return 2.2;
   if (profile == kO2ColorSpaceProfileLinearGray) return 1.0;
   return 1.8; /* GenericGray / DeviceGray host TRC gamma (F86 host measure) */
}

static BOOL profileIsLinear(O2ColorSpaceProfile profile) {
   return profile == kO2ColorSpaceProfileLinearSRGB ||
          profile == kO2ColorSpaceProfileLinearDisplayP3 ||
          profile == kO2ColorSpaceProfileLinearGray;
}

static BOOL profileIsP3(O2ColorSpaceProfile profile) {
   return profile == kO2ColorSpaceProfileDisplayP3 ||
          profile == kO2ColorSpaceProfileLinearDisplayP3;
}

static double decodeSRGB(double value) {
   double sign = value < 0 ? -1 : 1;
   double magnitude = fabs(value);
   if (magnitude <= 0.04045)
    return sign * magnitude / 12.92;
   return sign * pow((magnitude + 0.055) / 1.055, 2.4);
}

static double encodeSRGB(double value) {
   double sign = value < 0 ? -1 : 1;
   double magnitude = fabs(value);
   if (magnitude <= 0.0031308)
    return sign * magnitude * 12.92;
   return sign * (1.055 * pow(magnitude, 1.0 / 2.4) - 0.055);
}

BOOL O2ColorSpaceConvertComponents(O2ColorSpaceRef source, const O2Float *sourceComponents, size_t sourceCount, O2ColorSpaceRef destination, O2Float *destinationComponents, size_t destinationCount) {
   return O2ColorSpaceConvertComponentsWithIntent(source, sourceComponents, sourceCount,
                                                  destination, destinationComponents, destinationCount,
                                                  kO2RenderingIntentDefault);
}

BOOL O2ColorSpaceConvertComponentsWithIntent(O2ColorSpaceRef source, const O2Float *sourceComponents, size_t sourceCount, O2ColorSpaceRef destination, O2Float *destinationComponents, size_t destinationCount, O2ColorRenderingIntent intent) {
   O2ColorSpaceProfile sourceProfile = O2ColorSpaceGetProfile(source);
   O2ColorSpaceProfile destinationProfile = O2ColorSpaceGetProfile(destination);
   size_t sourceComponentsCount = O2ColorSpaceGetNumberOfComponents(source);
   size_t destinationComponentsCount = O2ColorSpaceGetNumberOfComponents(destination);
   BOOL hasAlpha = sourceCount > sourceComponentsCount;
   size_t i;

   if (destinationCount < destinationComponentsCount + (hasAlpha ? 1 : 0))
    return NO;

   {
      O2ColorSpaceModel sourceModel = O2ColorSpaceGetModel(source);
      O2ColorSpaceModel destinationModel = O2ColorSpaceGetModel(destination);

      if (sourceModel == kO2ColorSpaceModelIndexed && [source isKindOfClass:[O2ColorSpace_indexed class]]) {
         O2ColorSpace_indexed *indexed = (O2ColorSpace_indexed *)source;
         O2ColorSpaceRef base = [indexed baseColorSpace];
         size_t baseCount = O2ColorSpaceGetNumberOfComponents(base);
         O2Float baseComps[16];
         long index = lround(sourceComponents[0]);
         const unsigned char *palette = [indexed paletteBytes];
         if (index < 0) index = 0;
         if (index > (long)[indexed hival]) index = [indexed hival];
         for (i = 0; i < baseCount && i < 16; i++)
          baseComps[i] = palette[index * baseCount + i] / 255.0f;
         if (hasAlpha)
          baseComps[baseCount] = sourceComponents[sourceComponentsCount];
         return O2ColorSpaceConvertComponentsWithIntent(base, baseComps, baseCount + (hasAlpha ? 1 : 0),
                                                        destination, destinationComponents, destinationCount,
                                                        intent);
      }

      /* Try the 3-tier O2ColorTransformCache (Tier-0 identity, Tier-1 sRGB<->P3,
         Tier-2 lcms2 ICC/CMYK/all-4-intents) for non-calibrated/Lab spaces. */
      if (![source isKindOfClass:[O2ColorSpace_calibrated class]] &&
          ![source isKindOfClass:[O2ColorSpace_lab class]] &&
          ![destination isKindOfClass:[O2ColorSpace_calibrated class]] &&
          ![destination isKindOfClass:[O2ColorSpace_lab class]] &&
          sourceCount <= 8 && destinationCount <= 8) {
         size_t srcIccLen = 0;
         size_t dstIccLen = 0;
         const void *srcIcc = O2ColorSpaceGetICCDataBytes(source, &srcIccLen);
         const void *dstIcc = O2ColorSpaceGetICCDataBytes(destination, &dstIccLen);
         BOOL hasICC = (srcIcc != NULL && srcIccLen > 0) || (dstIcc != NULL && dstIccLen > 0);
         BOOL isP3Pair = (sourceProfile == kO2ColorSpaceProfileSRGB && destinationProfile == kO2ColorSpaceProfileDisplayP3) ||
                         (sourceProfile == kO2ColorSpaceProfileDisplayP3 && destinationProfile == kO2ColorSpaceProfileSRGB);
         if (hasICC || isP3Pair) {
            O2ColorTransformSpaceDesc srcDesc = { (int)sourceModel, (int)sourceProfile, srcIcc, srcIccLen };
            O2ColorTransformSpaceDesc dstDesc = { (int)destinationModel, (int)destinationProfile, dstIcc, dstIccLen };
            O2ColorTransformRef xform = O2ColorTransformCacheGet(&srcDesc, &dstDesc, (int)intent);
            if (xform != NULL) {
               float srcF[8];
               float dstF[8];
               for (i = 0; i < sourceCount; i++)
                srcF[i] = (float)sourceComponents[i];
               bool ok = O2ColorTransformApplyComponents(xform, srcF, sourceCount, dstF, destinationCount);
               O2ColorTransformRelease(xform);
               if (ok) {
                  size_t outN = destinationComponentsCount + (hasAlpha ? 1 : 0);
                  for (i = 0; i < outN; i++)
                   destinationComponents[i] = (O2Float)dstF[i];
                  return YES;
               }
            }
         }
      }

      if (sourceModel == kO2ColorSpaceModelCMYK && destinationModel == kO2ColorSpaceModelCMYK) {
         for (i = 0; i < 4 && i < destinationCount; i++)
          destinationComponents[i] = sourceComponents[i];
         if (hasAlpha)
          destinationComponents[4] = sourceComponents[sourceComponentsCount];
         return YES;
      }

      if (sourceModel == kO2ColorSpaceModelCMYK && destinationModel == kO2ColorSpaceModelRGB) {
         double c = sourceComponents[0], m = sourceComponents[1];
         double y = sourceComponents[2], k = sourceComponents[3];
         destinationComponents[0] = (O2Float)((1.0 - c) * (1.0 - k));
         destinationComponents[1] = (O2Float)((1.0 - m) * (1.0 - k));
         destinationComponents[2] = (O2Float)((1.0 - y) * (1.0 - k));
         if (hasAlpha)
          destinationComponents[3] = sourceComponents[sourceComponentsCount];
         return YES;
      }

      if ([source isKindOfClass:[O2ColorSpace_calibrated class]] &&
          destinationModel == kO2ColorSpaceModelRGB) {
         O2ColorSpace_calibrated *cal = (O2ColorSpace_calibrated *)source;
         const O2Float *gamma = [cal gamma];
         if (sourceModel == kO2ColorSpaceModelMonochrome) {
            double g = gamma[0] != 0 ? gamma[0] : 1.0;
            O2Float enc = (O2Float)encodeSRGB(pow(fmax((double)sourceComponents[0], 0.0), g));
            for (i = 0; i < 3; i++)
             destinationComponents[i] = enc;
            if (hasAlpha)
             destinationComponents[3] = sourceComponents[sourceComponentsCount];
            return YES;
         }
         {
            /* RGB -> XYZ via the stored matrix, then XYZ -> linear sRGB. */
            static const double xyzToLinearSRGB[9] = {
                3.2404542, -1.5371385, -0.4985314,
               -0.9692660,  1.8760108,  0.0415560,
                0.0556434, -0.2040259,  1.0572252,
            };
            const O2Float *matrix = [cal matrix];
            double linear[3];
            double xyz[3];
            for (i = 0; i < 3; i++) {
               double g = gamma[i] != 0 ? gamma[i] : 1.0;
               linear[i] = pow(fmax((double)sourceComponents[i], 0.0), g);
            }
            for (i = 0; i < 3; i++)
             xyz[i] = matrix[i * 3] * linear[0] + matrix[i * 3 + 1] * linear[1] + matrix[i * 3 + 2] * linear[2];
            for (i = 0; i < 3; i++) {
               double v = xyzToLinearSRGB[i * 3] * xyz[0] + xyzToLinearSRGB[i * 3 + 1] * xyz[1] + xyzToLinearSRGB[i * 3 + 2] * xyz[2];
               destinationComponents[i] = (O2Float)encodeSRGB(v);
            }
            if (hasAlpha)
             destinationComponents[3] = sourceComponents[sourceComponentsCount];
            return YES;
         }
      }

      if ([source isKindOfClass:[O2ColorSpace_lab class]] &&
          destinationModel == kO2ColorSpaceModelRGB) {
         O2ColorSpace_lab *lab = (O2ColorSpace_lab *)source;
         const O2Float *white = [lab whitePoint];
         double L = sourceComponents[0], a = sourceComponents[1], b = sourceComponents[2];
         double fy = (L + 16.0) / 116.0;
         double fx = fy + a / 500.0;
         double fz = fy - b / 200.0;
         const double eps = 216.0 / 24389.0;
         const double kappa = 24389.0 / 27.0;
         double xr = fx * fx * fx > eps ? fx * fx * fx : (116.0 * fx - 16.0) / kappa;
         double yr = L > kappa * eps ? fy * fy * fy : L / kappa;
         double zr = fz * fz * fz > eps ? fz * fz * fz : (116.0 * fz - 16.0) / kappa;
         static const double xyzToLinearSRGB[9] = {
             3.2404542, -1.5371385, -0.4985314,
            -0.9692660,  1.8760108,  0.0415560,
             0.0556434, -0.2040259,  1.0572252,
         };
         double xyz[3] = {xr * white[0], yr * white[1], zr * white[2]};
         for (i = 0; i < 3; i++) {
            double v = xyzToLinearSRGB[i * 3] * xyz[0] + xyzToLinearSRGB[i * 3 + 1] * xyz[1] + xyzToLinearSRGB[i * 3 + 2] * xyz[2];
            destinationComponents[i] = (O2Float)encodeSRGB(v);
         }
         if (hasAlpha)
          destinationComponents[3] = sourceComponents[sourceComponentsCount];
         return YES;
      }
   }

   if (sourceProfile == kO2ColorSpaceProfileUnknown ||
       destinationProfile == kO2ColorSpaceProfileUnknown)
    return NO;

   if (sourceProfile == destinationProfile || (profileIsGray(sourceProfile) && profileIsGray(destinationProfile))) {
      for (i = 0; i < destinationComponentsCount && i < sourceComponentsCount; i++)
       destinationComponents[i] = sourceComponents[i];
      if (hasAlpha)
       destinationComponents[destinationComponentsCount] = sourceComponents[sourceComponentsCount];
      return YES;
   }

   if (profileIsGray(destinationProfile) && profileIsRGB(sourceProfile)) {
      /* RGB -> gray (luma of linear-light values, recollected with the
         destination gray TRC). */
      double linear[3];
      for (i = 0; i < 3; i++)
       linear[i] = profileIsLinear(sourceProfile) ? sourceComponents[i] : decodeSRGB(sourceComponents[i]);
      double lum = 0.2126 * linear[0] + 0.7152 * linear[1] + 0.0722 * linear[2];
      double g = grayGamma(destinationProfile);
      destinationComponents[0] = (O2Float)(g == 1.0 ? lum : pow(fmax(lum, 0.0), 1.0 / g));
      if (hasAlpha)
       destinationComponents[1] = sourceComponents[sourceComponentsCount];
      return YES;
   }

   if (profileIsGray(sourceProfile) && profileIsRGB(destinationProfile)) {
      double linear = pow(fmax((double)sourceComponents[0], 0.0), grayGamma(sourceProfile));
      O2Float enc = (O2Float)encodeSRGB(linear);
      for (i = 0; i < 3; i++)
       destinationComponents[i] = enc;
      if (hasAlpha)
       destinationComponents[3] = sourceComponents[sourceComponentsCount];
      return YES;
   }

   if (profileIsRGB(sourceProfile) && profileIsRGB(destinationProfile)) {
      double linear[3];
      const double *matrix = NULL;

      for (i = 0; i < 3; i++)
       linear[i] = profileIsLinear(sourceProfile) ? sourceComponents[i] : decodeSRGB(sourceComponents[i]);

      if (profileIsP3(sourceProfile) != profileIsP3(destinationProfile))
       matrix = profileIsP3(destinationProfile) ? sRGBToP3Linear : P3TosRGBLinear;

      if (matrix != NULL) {
       double out[3];
       out[0] = matrix[0] * linear[0] + matrix[1] * linear[1] + matrix[2] * linear[2];
       out[1] = matrix[3] * linear[0] + matrix[4] * linear[1] + matrix[5] * linear[2];
       out[2] = matrix[6] * linear[0] + matrix[7] * linear[1] + matrix[8] * linear[2];
       linear[0] = out[0];
       linear[1] = out[1];
       linear[2] = out[2];
      }

      for (i = 0; i < 3; i++)
       destinationComponents[i] = profileIsLinear(destinationProfile) ? linear[i] : encodeSRGB(linear[i]);
      if (hasAlpha)
       destinationComponents[3] = sourceComponents[sourceComponentsCount];
      return YES;
   }

   return NO;
}

-(BOOL)isEqualToColorSpace:(O2ColorSpaceRef)other {
   if(self->_type!=other->_type)
    return NO;
   return YES;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@: %p, type=%d>",object_getClass(self),self,_type];
}

@end

@implementation O2ColorSpace_calibrated

- initWithWhitePoint:(const O2Float *)white blackPoint:(const O2Float *)black gamma:(const O2Float *)gamma matrix:(const O2Float *)matrix isGray:(BOOL)isGray {
   int i;
   _type = isGray ? kO2ColorSpaceModelMonochrome : kO2ColorSpaceModelRGB;
   _isGray = isGray;
   for (i = 0; i < 3; i++) {
      _white[i] = white ? white[i] : 0;
      _black[i] = black ? black[i] : 0;
      _gamma[i] = gamma ? gamma[i] : 1.0f;
   }
   for (i = 0; i < 9; i++)
      _matrix[i] = matrix ? matrix[i] : 0;
   return self;
}

- (const O2Float *)whitePoint { return _white; }
- (const O2Float *)gamma { return _gamma; }
- (const O2Float *)matrix { return _matrix; }

@end

O2ColorSpaceRef O2ColorSpaceCreateCalibratedGray(const O2Float whitePoint[3], const O2Float blackPoint[3], O2Float gamma) {
   O2Float g[3] = {gamma, gamma, gamma};
   return [[O2ColorSpace_calibrated alloc] initWithWhitePoint:whitePoint blackPoint:blackPoint gamma:g matrix:NULL isGray:YES];
}

O2ColorSpaceRef O2ColorSpaceCreateCalibratedRGB(const O2Float whitePoint[3], const O2Float blackPoint[3], const O2Float gamma[3], const O2Float matrix[9]) {
   return [[O2ColorSpace_calibrated alloc] initWithWhitePoint:whitePoint blackPoint:blackPoint gamma:gamma matrix:matrix isGray:NO];
}

@implementation O2ColorSpace_lab

- initWithWhitePoint:(const O2Float *)white blackPoint:(const O2Float *)black range:(const O2Float *)range {
   int i;
   _type = kO2ColorSpaceModelLab;
   for (i = 0; i < 3; i++) {
      _white[i] = white ? white[i] : 0;
      _black[i] = black ? black[i] : 0;
   }
   for (i = 0; i < 4; i++)
      _range[i] = range ? range[i] : 0;
   return self;
}

- (const O2Float *)whitePoint { return _white; }

@end

O2ColorSpaceRef O2ColorSpaceCreateLab(const O2Float whitePoint[3], const O2Float blackPoint[3], const O2Float range[4]) {
   return [[O2ColorSpace_lab alloc] initWithWhitePoint:whitePoint blackPoint:blackPoint range:range];
}

@implementation O2ColorSpace_indexed

-initWithColorSpace:(O2ColorSpaceRef)baseColorSpace hival:(unsigned)hival bytes:(const unsigned char *)bytes  {
   int i,max=O2ColorSpaceGetNumberOfComponents(baseColorSpace)*(hival+1);
  
   _type=kO2ColorSpaceModelIndexed;
   _base=[baseColorSpace retain];
   _hival=hival;
   _bytes=NSZoneMalloc(NSDefaultMallocZone(),max);
   for(i=0;i<max;i++)
    _bytes[i]=bytes[i];
   return self;
}

-(void)dealloc {
   [_base release];
   NSZoneFree(NSDefaultMallocZone(),_bytes);
   [super dealloc];
}

-(BOOL)isEqualToColorSpace:(O2ColorSpaceRef)otherX {
   O2ColorSpace_indexed *other=(O2ColorSpace_indexed *)other;
   if(self->_type!=other->_type)
    return NO;
    
   if(![self->_base isEqualToColorSpace:other->_base])
    return NO;
   if(self->_hival!=other->_hival)
    return NO;
    
   int i,max=O2ColorSpaceGetNumberOfComponents(self->_base)*(self->_hival+1);
   for(i=0;i<max;i++)
    if(self->_bytes[i]!=other->_bytes[i])
     return NO;
     
   return YES;
}

-(O2ColorSpaceRef)baseColorSpace {
   return _base;
}

-(unsigned)hival {
   return _hival;
}

-(const unsigned char *)paletteBytes {
   return _bytes;
}

@end


@implementation O2ColorSpace_DeviceN

-initWithComponentNames:(const char **)names alternateSpace:(O2ColorSpaceRef)altSpace tintTransform:(O2FunctionRef)tintTransform {
   int i;
   
   for(i=0;names[i]!=NULL;i++)
    _numberOfComponents++;
    
   _names=malloc(sizeof(char *)*_numberOfComponents);
   
   for(i=0;i<_numberOfComponents;i++){
    size_t length=strlen(names[i]);
    _names[i]=malloc(length+1);
    
    strcpy(_names[i],names[i]);
   }
    
   _type=kO2ColorSpaceModelDeviceN;
   _alternateSpace=O2ColorSpaceRetain(altSpace);
   _tintTransform=O2FunctionRetain(tintTransform);
   return self;
}

-(void)dealloc {
   int i;
   
   for(i=0;i<_numberOfComponents;i++)
    free(_names[i]);
   free(_names);
   
   O2ColorSpaceRelease(_alternateSpace);
   O2FunctionRelease(_tintTransform);
   [super dealloc];
}

-(O2ColorSpaceRef)alternateSpace {
   return _alternateSpace;
}

-(O2FunctionRef)tintTransform {
   return _tintTransform;
}

@end
