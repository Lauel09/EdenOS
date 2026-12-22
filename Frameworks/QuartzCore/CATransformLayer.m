/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CATransformLayer.h>

@implementation CATransformLayer

- (id)hitTest:(CGPoint)p {
    (void)p;
    return nil;
}

@end
