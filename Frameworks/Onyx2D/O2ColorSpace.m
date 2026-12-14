/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2ColorSpace.h>
#import <Foundation/NSString.h>
#import <CoreFoundation/CFBase.h>
#include <math.h>
#include <pthread.h>

/* Profile side table: O2ColorSpace's layout is shared with prebuilt clients
   (CoreGraphics, CoreText), so no ivar may be added to it. */
typedef struct {
   O2ColorSpaceRef space;
   O2ColorSpaceProfile profile;
} O2ColorSpaceProfileEntry;

static O2ColorSpaceProfileEntry sProfileEntries[256];
static size_t sProfileCount = 0;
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
   if (i == sProfileCount && sProfileCount < sizeof sProfileEntries / sizeof sProfileEntries[0])
    sProfileCount++;
   if (i < sizeof sProfileEntries / sizeof sProfileEntries[0]) {
    sProfileEntries[i].space = self;
    sProfileEntries[i].profile = profile;
   }
   pthread_mutex_unlock(&sProfileLock);
}

- (void)dealloc {
   size_t i;

   pthread_mutex_lock(&sProfileLock);
   for (i = 0; i < sProfileCount; i++)
    if (sProfileEntries[i].space == self) {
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
   return profile == kO2ColorSpaceProfileGray || profile == kO2ColorSpaceProfileLinearGray;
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
   O2ColorSpaceProfile sourceProfile = O2ColorSpaceGetProfile(source);
   O2ColorSpaceProfile destinationProfile = O2ColorSpaceGetProfile(destination);
   size_t sourceComponentsCount = O2ColorSpaceGetNumberOfComponents(source);
   size_t destinationComponentsCount = O2ColorSpaceGetNumberOfComponents(destination);
   BOOL hasAlpha = sourceCount > sourceComponentsCount;
   size_t i;

   if (sourceProfile == kO2ColorSpaceProfileUnknown ||
       destinationProfile == kO2ColorSpaceProfileUnknown)
    return NO;
   if (destinationCount < destinationComponentsCount + (hasAlpha ? 1 : 0))
    return NO;

   if (sourceProfile == destinationProfile || (profileIsGray(sourceProfile) && profileIsGray(destinationProfile))) {
      for (i = 0; i < destinationComponentsCount && i < sourceComponentsCount; i++)
       destinationComponents[i] = sourceComponents[i];
      if (hasAlpha)
       destinationComponents[destinationComponentsCount] = sourceComponents[sourceComponentsCount];
      return YES;
   }

   if (profileIsGray(sourceProfile) && profileIsRGB(destinationProfile)) {
      O2Float gray = sourceComponents[0];
      for (i = 0; i < 3; i++)
       destinationComponents[i] = gray;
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
