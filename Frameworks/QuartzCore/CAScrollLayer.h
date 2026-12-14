/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CALayer.h>

typedef NSString * CAScrollLayerScrollMode;

CA_EXPORT CAScrollLayerScrollMode const kCAScrollNone;
CA_EXPORT CAScrollLayerScrollMode const kCAScrollVertically;
CA_EXPORT CAScrollLayerScrollMode const kCAScrollHorizontally;
CA_EXPORT CAScrollLayerScrollMode const kCAScrollBoth;

@interface CAScrollLayer : CALayer {
    CAScrollLayerScrollMode _scrollMode;
}

- (void)scrollToPoint:(CGPoint)p;
- (void)scrollToRect:(CGRect)r;

@property(copy) CAScrollLayerScrollMode scrollMode;

@end

@interface CALayer (CALayerScrolling)

- (void)scrollPoint:(CGPoint)p;
- (void)scrollRectToVisible:(CGRect)r;
@property(readonly) CGRect visibleRect;

@end
