/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CALayer.h>
#import <CoreGraphics/CGColor.h>

typedef NSString * CATextLayerTruncationMode;
typedef NSString * CATextLayerAlignmentMode;

CA_EXPORT CATextLayerTruncationMode const kCATruncationNone;
CA_EXPORT CATextLayerTruncationMode const kCATruncationStart;
CA_EXPORT CATextLayerTruncationMode const kCATruncationEnd;
CA_EXPORT CATextLayerTruncationMode const kCATruncationMiddle;

CA_EXPORT CATextLayerAlignmentMode const kCAAlignmentNatural;
CA_EXPORT CATextLayerAlignmentMode const kCAAlignmentLeft;
CA_EXPORT CATextLayerAlignmentMode const kCAAlignmentRight;
CA_EXPORT CATextLayerAlignmentMode const kCAAlignmentCenter;
CA_EXPORT CATextLayerAlignmentMode const kCAAlignmentJustified;

@interface CATextLayer : CALayer {
    id _string;
    CFTypeRef _font;
    CGFloat _fontSize;
    CGColorRef _foregroundColor;
    BOOL _wrapped;
    CATextLayerTruncationMode _truncationMode;
    CATextLayerAlignmentMode _alignmentMode;
    BOOL _allowsFontSubpixelQuantization;
}

@property(copy) id string;
@property CFTypeRef font;
@property CGFloat fontSize;
@property CGColorRef foregroundColor;
@property(getter=isWrapped) BOOL wrapped;
@property(copy) CATextLayerTruncationMode truncationMode;
@property(copy) CATextLayerAlignmentMode alignmentMode;
@property BOOL allowsFontSubpixelQuantization;

@end
