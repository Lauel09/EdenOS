#import <Foundation/Foundation.h>
#import <Foundation/NSRaise.h>
#import <QuartzCore/CAMediaTimingFunction.h>
#include <stdint.h>
#include <string.h>

NSString *const kCAMediaTimingFunctionLinear = @"linear";
NSString *const kCAMediaTimingFunctionEaseIn = @"easeIn";
NSString *const kCAMediaTimingFunctionEaseOut = @"easeOut";
NSString *const kCAMediaTimingFunctionEaseInEaseOut = @"easeInEaseOut";
NSString *const kCAMediaTimingFunctionDefault = @"default";

@implementation CAMediaTimingFunction

- (id)initWithControlPoints:(float)c1x:(float)c1y:(float)c2x:(float)c2y {
    self = [super init];
    if (self != nil) {
        _c1x = c1x;
        _c1y = c1y;
        _c2x = c2x;
        _c2y = c2y;
    }
    return self;
}

+ (id)functionWithControlPoints:(float)c1x:(float)c1y:(float)c2x:(float)c2y {
    return [[[self alloc] initWithControlPoints:c1x:c1y:c2x:c2y] autorelease];
}

+ (id)functionWithName:(NSString *)name {
    if ([name isEqualToString:kCAMediaTimingFunctionLinear]) {
        return [self functionWithControlPoints:0:0:1:1];
    }
    if ([name isEqualToString:kCAMediaTimingFunctionEaseIn]) {
        return [self functionWithControlPoints:0.42f:0:1:1];
    }
    if ([name isEqualToString:kCAMediaTimingFunctionEaseOut]) {
        return [self functionWithControlPoints:0:0:0.58f:1];
    }
    if ([name isEqualToString:kCAMediaTimingFunctionEaseInEaseOut]) {
        return [self functionWithControlPoints:0.42f:0:0.58f:1];
    }
    if ([name isEqualToString:kCAMediaTimingFunctionDefault]) {
        return [self functionWithControlPoints:0.25f:0.1f:0.25f:1];
    }

    return nil;
}

- (void)getControlPointAtIndex:(size_t)index values:(float[2])ptr {
    switch (index) {
        default:
        case 0:
            ptr[0] = 0;
            ptr[1] = 0;
            break;

        case 1:
            ptr[0] = _c1x;
            ptr[1] = _c1y;
            break;

        case 2:
            ptr[0] = _c2x;
            ptr[1] = _c2y;
            break;

        case 3:
            ptr[0] = 1;
            ptr[1] = 1;
            break;
    }
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CAMediaTimingFunction class]]) {
        return NO;
    }
    CAMediaTimingFunction *other = (CAMediaTimingFunction *)object;
    return _c1x == other->_c1x && _c1y == other->_c1y && _c2x == other->_c2x &&
           _c2y == other->_c2y;
}

- (NSUInteger)hash {
    float vals[4] = {
        _c1x == 0.0f ? 0.0f : _c1x,
        _c1y == 0.0f ? 0.0f : _c1y,
        _c2x == 0.0f ? 0.0f : _c2x,
        _c2y == 0.0f ? 0.0f : _c2y,
    };
    NSUInteger h = 1469598103UL;
    for (int i = 0; i < 4; i++) {
        uint32_t bits = 0;
        memcpy(&bits, &vals[i], sizeof(bits));
        h ^= (NSUInteger)bits;
        h *= 16777619UL;
    }
    return h;
}

@end
