#import <QuartzCore/CALayer.h>

typedef NSString * CAShapeLayerFillRule;
typedef NSString * CAShapeLayerLineJoin;
typedef NSString * CAShapeLayerLineCap;

CA_EXPORT CAShapeLayerFillRule const kCAFillRuleNonZero;
CA_EXPORT CAShapeLayerFillRule const kCAFillRuleEvenOdd;

CA_EXPORT CAShapeLayerLineJoin const kCALineJoinMiter;
CA_EXPORT CAShapeLayerLineJoin const kCALineJoinRound;
CA_EXPORT CAShapeLayerLineJoin const kCALineJoinBevel;

CA_EXPORT CAShapeLayerLineCap const kCALineCapButt;
CA_EXPORT CAShapeLayerLineCap const kCALineCapRound;
CA_EXPORT CAShapeLayerLineCap const kCALineCapSquare;

@interface CAShapeLayer : CALayer {
    CGPathRef _path;
    CGColorRef _fillColor;
    CGColorRef _strokeColor;
    CAShapeLayerFillRule _fillRule;
    CAShapeLayerLineJoin _lineJoin;
    CAShapeLayerLineCap _lineCap;
    CGFloat _strokeStart;
    CGFloat _strokeEnd;
    CGFloat _lineWidth;
    CGFloat _miterLimit;
    CGFloat _lineDashPhase;
    NSArray *_lineDashPattern;
}

@property CGPathRef path;
@property CGColorRef fillColor;
@property(copy) CAShapeLayerFillRule fillRule;
@property CGColorRef strokeColor;
@property CGFloat strokeStart;
@property CGFloat strokeEnd;
@property CGFloat lineWidth;
@property CGFloat miterLimit;
@property(copy) CAShapeLayerLineCap lineCap;
@property(copy) CAShapeLayerLineJoin lineJoin;
@property CGFloat lineDashPhase;
@property(copy) NSArray *lineDashPattern;

@end
