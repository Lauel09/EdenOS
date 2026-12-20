// SPDX-License-Identifier: MPL-2.0
// Provides NSValue(CATransform3DAdditions) selectors for Swift's
// CATransform3D _ObjectiveCBridgeable and NSValue(caTransform3D:) APIs.

#import <Foundation/Foundation.h>
#import <QuartzCore/CATransform3D.h>

@implementation NSValue (EdenCATransform3DAdditions)

+ (NSValue *)valueWithCATransform3D:(CATransform3D)t {
    return [NSValue valueWithBytes:&t objCType:@encode(CATransform3D)];
}

- (CATransform3D)CATransform3DValue {
    CATransform3D t = CATransform3DIdentity;
    [self getValue:&t];
    return t;
}

@end
