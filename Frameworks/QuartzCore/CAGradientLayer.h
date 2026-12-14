/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CALayer.h>
#import <Foundation/NSArray.h>

typedef NSString * CAGradientLayerType;

CA_EXPORT CAGradientLayerType const kCAGradientLayerAxial;
CA_EXPORT CAGradientLayerType const kCAGradientLayerRadial;
CA_EXPORT CAGradientLayerType const kCAGradientLayerConic;

@interface CAGradientLayer : CALayer {
    NSArray *_colors;
    NSArray *_locations;
    CGPoint _startPoint;
    CGPoint _endPoint;
    CAGradientLayerType _type;
}

@property(copy) NSArray *colors;
@property(copy) NSArray *locations;
@property CGPoint startPoint;
@property CGPoint endPoint;
@property(copy) CAGradientLayerType type;

@end
