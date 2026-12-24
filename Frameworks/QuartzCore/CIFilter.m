#import <QuartzCore/CIFilter.h>
#import <QuartzCore/CIImage.h>
#import <QuartzCore/CIColor.h>
#import <QuartzCore/CIVector.h>
#import <Foundation/NSAffineTransform.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSValue.h>
#include <math.h>

@interface CIImage (CIPrivate)
- (void)setFilter:(CIFilter *)filter;
- (void)setExtent:(CGRect)extent;
@end

static BOOL ci_is_supported_filter_name(NSString *name) {
    if (name == nil) {
        return NO;
    }
    return [name isEqualToString:@"CIGaussianBlur"] ||
           [name isEqualToString:@"CIBoxBlur"] ||
           [name isEqualToString:@"CILinearGradient"] ||
           [name isEqualToString:@"CIConstantColorGenerator"] ||
           [name isEqualToString:@"CIAffineTransform"] ||
           [name isEqualToString:@"CICrop"] ||
           [name isEqualToString:@"CISourceOverCompositing"] ||
           [name isEqualToString:@"CIBloom"];
}

static CGAffineTransform ci_extract_transform(id obj) {
    if ([obj isKindOfClass:[NSAffineTransform class]]) {
        NSAffineTransformStruct ts = [(NSAffineTransform *)obj transformStruct];
        return CGAffineTransformMake(ts.m11, ts.m12, ts.m21, ts.m22, ts.tX, ts.tY);
    }
    if ([obj isKindOfClass:[NSValue class]]) {
        CGAffineTransform t = CGAffineTransformIdentity;
        [(NSValue *)obj getValue:&t];
        return t;
    }
    return CGAffineTransformIdentity;
}

@implementation CIFilter

- (instancetype)initWithName:(NSString *)name {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _keyValues = [[NSMutableDictionary alloc] init];
    [_keyValues setObject:[name copy] forKey:@"kCIAttributeFilterName"];
    [[_keyValues objectForKey:@"kCIAttributeFilterName"] release];
    [self setDefaults];
    return self;
}

- (void)dealloc {
    [_keyValues release];
    [super dealloc];
}

+ (CIFilter *)filterWithName:(NSString *)name {
    if (!ci_is_supported_filter_name(name)) {
        return nil;
    }
    return [[[self alloc] initWithName:name] autorelease];
}

+ (CIFilter *)filterWithName:(NSString *)name withInputParameters:(NSDictionary *)params {
    CIFilter *filter = [self filterWithName:name];
    if (filter == nil) {
        return nil;
    }
    if (params != nil) {
        for (NSString *key in params) {
            [filter setValue:[params objectForKey:key] forKey:key];
        }
    }
    return filter;
}

- (NSString *)name {
    return [_keyValues objectForKey:@"kCIAttributeFilterName"];
}

- (void)setDefaults {
    NSString *fname = [self name];
    if ([fname isEqualToString:@"CIGaussianBlur"] || [fname isEqualToString:@"CIBoxBlur"]) {
        [_keyValues setObject:[NSNumber numberWithDouble:10.0] forKey:@"inputRadius"];
    } else if ([fname isEqualToString:@"CILinearGradient"]) {
        [_keyValues setObject:[CIVector vectorWithX:0.0 Y:0.0] forKey:@"inputPoint0"];
        [_keyValues setObject:[CIVector vectorWithX:200.0 Y:200.0] forKey:@"inputPoint1"];
        [_keyValues setObject:[CIColor colorWithRed:1.0 green:1.0 blue:1.0 alpha:1.0]
                       forKey:@"inputColor0"];
        [_keyValues setObject:[CIColor colorWithRed:0.0 green:0.0 blue:0.0 alpha:1.0]
                       forKey:@"inputColor1"];
    } else if ([fname isEqualToString:@"CIConstantColorGenerator"]) {
        [_keyValues setObject:[CIColor colorWithRed:1.0 green:0.0 blue:0.0 alpha:1.0]
                       forKey:@"inputColor"];
    } else if ([fname isEqualToString:@"CIAffineTransform"]) {
        [_keyValues setObject:[NSAffineTransform transform] forKey:@"inputTransform"];
    } else if ([fname isEqualToString:@"CICrop"]) {
        [_keyValues setObject:[CIVector vectorWithCGRect:CGRectInfinite] forKey:@"inputRectangle"];
    } else if ([fname isEqualToString:@"CIBloom"]) {
        [_keyValues setObject:[NSNumber numberWithDouble:10.0] forKey:@"inputRadius"];
        [_keyValues setObject:[NSNumber numberWithDouble:0.5] forKey:@"inputIntensity"];
    }
}

- (void)setValue:(id)value forKey:(NSString *)key {
    if (key == nil) {
        return;
    }
    if (value != nil) {
        [_keyValues setObject:value forKey:key];
    } else {
        [_keyValues removeObjectForKey:key];
    }
}

- (CGRect)_computedOutputExtent {
    NSString *fname = [self name];
    if ([fname isEqualToString:@"CIConstantColorGenerator"] ||
        [fname isEqualToString:@"CILinearGradient"]) {
        return CGRectInfinite;
    }
    CIImage *input = [_keyValues objectForKey:@"inputImage"];
    if ([fname isEqualToString:@"CIGaussianBlur"]) {
        if (input == nil) {
            return CGRectZero;
        }
        CGRect ext = [input extent];
        if (CGRectIsEmpty(ext)) {
            return CGRectZero;
        }
        if (CGRectIsInfinite(ext)) {
            return CGRectInfinite;
        }
        NSNumber *rNum = [_keyValues objectForKey:@"inputRadius"];
        double r = rNum ? [rNum doubleValue] : 10.0;
        if (r < 0.0) {
            r = 0.0;
        }
        CGFloat pad = (CGFloat)ceil(3.0 * r);
        return CGRectInset(ext, -pad, -pad);
    }
    if ([fname isEqualToString:@"CIBoxBlur"]) {
        if (input == nil) {
            return CGRectZero;
        }
        CGRect ext = [input extent];
        if (CGRectIsEmpty(ext)) {
            return CGRectZero;
        }
        if (CGRectIsInfinite(ext)) {
            return CGRectInfinite;
        }
        NSNumber *rNum = [_keyValues objectForKey:@"inputRadius"];
        double r = rNum ? [rNum doubleValue] : 10.0;
        if (r < 0.0) {
            r = 0.0;
        }
        CGFloat pad = (CGFloat)floor(r / 2.0);
        return CGRectInset(ext, -pad, -pad);
    }
    if ([fname isEqualToString:@"CICrop"]) {
        if (input == nil) {
            return CGRectZero;
        }
        CGRect ext = [input extent];
        CIVector *rectVec = [_keyValues objectForKey:@"inputRectangle"];
        if (rectVec == nil) {
            return ext;
        }
        CGRect cropRect = [rectVec CGRectValue];
        if (CGRectIsInfinite(ext)) {
            return cropRect;
        }
        if (CGRectIsEmpty(ext) || CGRectIsEmpty(cropRect)) {
            return CGRectZero;
        }
        CGRect inter = CGRectIntersection(ext, cropRect);
        return CGRectIsNull(inter) ? CGRectZero : inter;
    }
    if ([fname isEqualToString:@"CIAffineTransform"]) {
        if (input == nil) {
            return CGRectZero;
        }
        CGRect ext = [input extent];
        if (CGRectIsEmpty(ext)) {
            return CGRectZero;
        }
        if (CGRectIsInfinite(ext)) {
            return CGRectInfinite;
        }
        id tObj = [_keyValues objectForKey:@"inputTransform"];
        CGAffineTransform t = ci_extract_transform(tObj);
        return CGRectApplyAffineTransform(ext, t);
    }
    if ([fname isEqualToString:@"CISourceOverCompositing"]) {
        CIImage *bg = [_keyValues objectForKey:@"inputBackgroundImage"];
        CGRect fgExt = input ? [input extent] : CGRectZero;
        CGRect bgExt = bg ? [bg extent] : CGRectZero;
        if (CGRectIsInfinite(fgExt) || CGRectIsInfinite(bgExt)) {
            return CGRectInfinite;
        }
        if (CGRectIsEmpty(fgExt)) {
            return bgExt;
        }
        if (CGRectIsEmpty(bgExt)) {
            return fgExt;
        }
        return CGRectUnion(fgExt, bgExt);
    }
    if (input != nil) {
        return [input extent];
    }
    return CGRectZero;
}

- (CIImage *)outputImage {
    CIImage *image = [CIImage emptyImage];
    [image setFilter:self];
    [image setExtent:[self _computedOutputExtent]];
    return image;
}

- (id)valueForKey:(NSString *)key {
    if ([key isEqualToString:@"outputImage"]) {
        return [self outputImage];
    }
    return [_keyValues objectForKey:key];
}

@end
