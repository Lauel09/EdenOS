#import <QuartzCore/CIColor.h>
#include <math.h>

@implementation CIColor

+ (CIColor *)colorWithCGColor:(CGColorRef)cgColor {
    return [[[self alloc] initWithCGColor:cgColor] autorelease];
}

+ (CIColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue {
    return [[[self alloc] initWithRed:red green:green blue:blue alpha:1.0] autorelease];
}

+ (CIColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
    return [[[self alloc] initWithRed:red green:green blue:blue alpha:alpha] autorelease];
}

- (instancetype)initWithCGColor:(CGColorRef)cgColor {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    if (cgColor == NULL) {
        [self release];
        return nil;
    }
    _cgColor = CGColorRetain(cgColor);
    return self;
}

- (instancetype)initWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
    CGColorRef cgColor = CGColorCreateGenericRGB(red, green, blue, alpha);
    self = [self initWithCGColor:cgColor];
    CGColorRelease(cgColor);
    return self;
}

- (instancetype)initWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue {
    return [self initWithRed:red green:green blue:blue alpha:1.0];
}

- (void)dealloc {
    CGColorRelease(_cgColor);
    [super dealloc];
}

- (size_t)numberOfComponents {
    if (_cgColor == NULL) {
        return 0;
    }
    return CGColorGetNumberOfComponents(_cgColor);
}

- (CGColorSpaceRef)colorSpace {
    if (_cgColor == NULL) {
        return NULL;
    }
    return CGColorGetColorSpace(_cgColor);
}

- (const CGFloat *)components {
    if (_cgColor == NULL) {
        return NULL;
    }
    return CGColorGetComponents(_cgColor);
}

- (CGFloat)red {
    size_t n = [self numberOfComponents];
    const CGFloat *c = [self components];
    if (c == NULL || n == 0) {
        return 0.0;
    }
    return c[0];
}

- (CGFloat)green {
    size_t n = [self numberOfComponents];
    const CGFloat *c = [self components];
    if (c == NULL || n == 0) {
        return 0.0;
    }
    if (n <= 2) {
        return c[0];
    }
    return c[1];
}

- (CGFloat)blue {
    size_t n = [self numberOfComponents];
    const CGFloat *c = [self components];
    if (c == NULL || n == 0) {
        return 0.0;
    }
    if (n <= 2) {
        return c[0];
    }
    return c[2];
}

- (CGFloat)alpha {
    size_t n = [self numberOfComponents];
    const CGFloat *c = [self components];
    if (c == NULL || n == 0) {
        return 0.0;
    }
    if (n == 1) {
        return 1.0;
    }
    return c[n - 1];
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CIColor class]]) {
        return NO;
    }
    CIColor *other = (CIColor *)object;
    return fabs([self red] - [other red]) < 1e-6 &&
           fabs([self green] - [other green]) < 1e-6 &&
           fabs([self blue] - [other blue]) < 1e-6 &&
           fabs([self alpha] - [other alpha]) < 1e-6;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)([self red] * 255.0);
    h = h * 31 + (NSUInteger)([self green] * 255.0);
    h = h * 31 + (NSUInteger)([self blue] * 255.0);
    h = h * 31 + (NSUInteger)([self alpha] * 255.0);
    return h;
}

@end
