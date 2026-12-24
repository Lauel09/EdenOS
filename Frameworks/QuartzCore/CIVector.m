#import <QuartzCore/CIVector.h>
#import <Foundation/NSZone.h>
#include <string.h>

@implementation CIVector

+ (CIVector *)vectorWithValues:(const CGFloat *)values count:(size_t)count {
    return [[[self alloc] initWithValues:values count:count] autorelease];
}

+ (CIVector *)vectorWithX:(CGFloat)x {
    return [[[self alloc] initWithX:x] autorelease];
}

+ (CIVector *)vectorWithX:(CGFloat)x Y:(CGFloat)y {
    return [[[self alloc] initWithX:x Y:y] autorelease];
}

+ (CIVector *)vectorWithX:(CGFloat)x Y:(CGFloat)y Z:(CGFloat)z {
    return [[[self alloc] initWithX:x Y:y Z:z] autorelease];
}

+ (CIVector *)vectorWithX:(CGFloat)x Y:(CGFloat)y Z:(CGFloat)z W:(CGFloat)w {
    return [[[self alloc] initWithX:x Y:y Z:z W:w] autorelease];
}

+ (CIVector *)vectorWithCGPoint:(CGPoint)p {
    return [[[self alloc] initWithCGPoint:p] autorelease];
}

+ (CIVector *)vectorWithCGRect:(CGRect)r {
    return [[[self alloc] initWithCGRect:r] autorelease];
}

+ (CIVector *)vectorWithCGAffineTransform:(CGAffineTransform)t {
    return [[[self alloc] initWithCGAffineTransform:t] autorelease];
}

- (instancetype)initWithValues:(const CGFloat *)values count:(size_t)count {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _count = count;
    _values = NULL;
    if (count > 0) {
        _values = NSZoneMalloc(NULL, sizeof(CGFloat) * count);
        if (_values == NULL) {
            [self release];
            return nil;
        }
        if (values != NULL) {
            memcpy(_values, values, sizeof(CGFloat) * count);
        } else {
            memset(_values, 0, sizeof(CGFloat) * count);
        }
    }
    return self;
}

- (void)dealloc {
    if (_values != NULL) {
        NSZoneFree(NULL, _values);
    }
    [super dealloc];
}

- (instancetype)initWithX:(CGFloat)x {
    return [self initWithValues:&x count:1];
}

- (instancetype)initWithX:(CGFloat)x Y:(CGFloat)y {
    CGFloat values[2] = {x, y};
    return [self initWithValues:values count:2];
}

- (instancetype)initWithX:(CGFloat)x Y:(CGFloat)y Z:(CGFloat)z {
    CGFloat values[3] = {x, y, z};
    return [self initWithValues:values count:3];
}

- (instancetype)initWithX:(CGFloat)x Y:(CGFloat)y Z:(CGFloat)z W:(CGFloat)w {
    CGFloat values[4] = {x, y, z, w};
    return [self initWithValues:values count:4];
}

- (instancetype)initWithCGPoint:(CGPoint)p {
    CGFloat values[2] = {p.x, p.y};
    return [self initWithValues:values count:2];
}

- (instancetype)initWithCGRect:(CGRect)r {
    CGFloat values[4] = {r.origin.x, r.origin.y, r.size.width, r.size.height};
    return [self initWithValues:values count:4];
}

- (instancetype)initWithCGAffineTransform:(CGAffineTransform)t {
    CGFloat values[6] = {t.a, t.b, t.c, t.d, t.tx, t.ty};
    return [self initWithValues:values count:6];
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (size_t)count {
    return _count;
}

- (CGFloat)valueAtIndex:(size_t)index {
    if (index >= _count || _values == NULL) {
        return 0.0;
    }
    return _values[index];
}

- (CGFloat)X {
    return [self valueAtIndex:0];
}

- (CGFloat)Y {
    return [self valueAtIndex:1];
}

- (CGFloat)Z {
    return [self valueAtIndex:2];
}

- (CGFloat)W {
    return [self valueAtIndex:3];
}

- (CGPoint)CGPointValue {
    return CGPointMake([self X], [self Y]);
}

- (CGRect)CGRectValue {
    return CGRectMake([self X], [self Y], [self Z], [self W]);
}

- (CGAffineTransform)CGAffineTransformValue {
    return CGAffineTransformMake([self valueAtIndex:0], [self valueAtIndex:1],
                                 [self valueAtIndex:2], [self valueAtIndex:3],
                                 [self valueAtIndex:4], [self valueAtIndex:5]);
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CIVector class]]) {
        return NO;
    }
    CIVector *other = (CIVector *)object;
    if (_count != other->_count) {
        return NO;
    }
    for (size_t i = 0; i < _count; i++) {
        if (_values[i] != other->_values[i]) {
            return NO;
        }
    }
    return YES;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_count;
    for (size_t i = 0; i < _count; i++) {
        union {
            CGFloat f;
            NSUInteger u;
        } bits;
        bits.u = 0;
        bits.f = _values[i];
        h = h * 31 + bits.u;
    }
    return h;
}

@end
