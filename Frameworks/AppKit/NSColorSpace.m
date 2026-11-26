/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColorSpace.h>

/* SDK AppKit NSColorSpace.h declares these as strong class properties, i.e.
 * stable singletons.  Values of the properties come from Apple's system ICC
 * profiles (host probe: D2-host-values.txt, 2026-11-26):
 *   sRGB      -> RGB, 3,  "sRGB IEC61966-2.1"
 *   gamma22   -> Gray, 1, "Generic Gamma 2.2 Gray Profile"
 *   P3        -> RGB, 3,  "Display P3"
 *   deviceRGB -> RGB, 3,  "Device RGB"
 *   genericRGB-> RGB, 3,  "Generic RGB"
 * Ravyn's CoreGraphics only implements device spaces, so a named space is
 * backed by the device CG space of the same model for drawing; the reported
 * model/component count/localized name are the SDK/Apple values. */
@implementation NSColorSpace

static NSColorSpace *sRGBSpace = nil;
static NSColorSpace *gamma22Space = nil;
static NSColorSpace *extendedSRGBSpace = nil;
static NSColorSpace *extendedGamma22Space = nil;
static NSColorSpace *displayP3Space = nil;
static NSColorSpace *adobeRGBSpace = nil;
static NSColorSpace *deviceRGBSpace = nil;
static NSColorSpace *deviceGraySpace = nil;
static NSColorSpace *deviceCMYKSpace = nil;
static NSColorSpace *genericRGBSpace = nil;
static NSColorSpace *genericGraySpace = nil;
static NSColorSpace *genericCMYKSpace = nil;

+ (NSColorSpace *)_makeModel:(NSColorSpaceModel)model components:(NSInteger)components
                        name:(NSString *)name kind:(NSInteger)kind gray:(BOOL)gray
                       cache:(NSColorSpace **)cache
{
    if (*cache == nil) {
        NSColorSpace *space = [[self alloc] init];
        space->_model = model;
        space->_numberOfColorComponents = components;
        space->_localizedName = [name copy];
        space->_kind = kind;
        CGColorSpaceRef cg = gray ? CGColorSpaceCreateDeviceGray()
                                  : CGColorSpaceCreateDeviceRGB();
        space->_cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
        *cache = space;
    }
    return *cache;
}

+ (NSColorSpace *)sRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"sRGB IEC61966-2.1" kind:D2SpaceSRGB gray:NO cache:&sRGBSpace];
}

+ (NSColorSpace *)genericGamma22GrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray Gamma 2.2 Profile"
                       kind:D2SpaceGenericGamma22Gray gray:YES cache:&gamma22Space];
}

+ (NSColorSpace *)extendedSRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"sRGB IEC61966-2.1" kind:D2SpaceExtendedSRGB gray:NO
                       cache:&extendedSRGBSpace];
}

+ (NSColorSpace *)extendedGenericGamma22GrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray Gamma 2.2 Profile"
                       kind:D2SpaceExtendedGenericGamma22Gray gray:YES
                       cache:&extendedGamma22Space];
}

+ (NSColorSpace *)displayP3ColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Display P3" kind:D2SpaceDisplayP3 gray:NO cache:&displayP3Space];
}

+ (NSColorSpace *)adobeRGB1998ColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Adobe RGB (1998)" kind:D2SpaceOther gray:NO cache:&adobeRGBSpace];
}

+ (NSColorSpace *)deviceRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Device RGB" kind:D2SpaceDeviceRGB gray:NO cache:&deviceRGBSpace];
}

+ (NSColorSpace *)deviceGrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Device Gray" kind:D2SpaceDeviceGray gray:YES cache:&deviceGraySpace];
}

+ (NSColorSpace *)deviceCMYKColorSpace {
    return [self _makeModel:NSColorSpaceModelCMYK components:4
                       name:@"Device CMYK" kind:D2SpaceOther gray:NO cache:&deviceCMYKSpace];
}

+ (NSColorSpace *)genericRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Generic RGB" kind:D2SpaceGenericRGB gray:NO cache:&genericRGBSpace];
}

+ (NSColorSpace *)genericGrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray" kind:D2SpaceGenericGray gray:YES cache:&genericGraySpace];
}

+ (NSColorSpace *)genericCMYKColorSpace {
    return [self _makeModel:NSColorSpaceModelCMYK components:4
                       name:@"Generic CMYK" kind:D2SpaceOther gray:NO cache:&genericCMYKSpace];
}

-initWithCGColorSpace:(CGColorSpaceRef)cgColorSpace {
    self = [super init];
    if (self == nil)
        return nil;
    _cgColorSpace = CGColorSpaceRetain(cgColorSpace);
    CGColorSpaceModel cgModel = CGColorSpaceGetModel(cgColorSpace);
    switch (cgModel) {
        case kCGColorSpaceModelMonochrome:
            _model = NSColorSpaceModelGray;
            _numberOfColorComponents = 1;
            _localizedName = [@"Device Gray" copy];
            break;
        case kCGColorSpaceModelCMYK:
            _model = NSColorSpaceModelCMYK;
            _numberOfColorComponents = 4;
            _localizedName = [@"Device CMYK" copy];
            break;
        case kCGColorSpaceModelRGB:
        default:
            _model = NSColorSpaceModelRGB;
            _numberOfColorComponents = 3;
            _localizedName = [@"Device RGB" copy];
            break;
    }
    _kind = D2SpaceOther;
    return self;
}

-(void)dealloc {
    CGColorSpaceRelease(_cgColorSpace);
    [_localizedName release];
    [super dealloc];
}

-(CGColorSpaceRef)CGColorSpace {
    return _cgColorSpace;
}

-(NSInteger)numberOfColorComponents {
    return _numberOfColorComponents;
}

-(NSColorSpaceModel)colorSpaceModel {
    return _model;
}

-(NSString *)localizedName {
    return _localizedName;
}

-(NSInteger)_d2Kind {
    return _kind;
}

@end
