/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUUsageBarView.h"
#import "DUDiskModel.h"
#import "DULayoutMetrics.h"

@implementation DUUsageBarView

- (BOOL)isFlipped {
    return YES;
}

- (void)setDiskItem:(DUDiskItem *)diskItem {
    _diskItem = diskItem;
    [self setNeedsDisplay:YES];
}

- (void)drawLegendColumnAtX:(CGFloat)x
                          y:(CGFloat)y
                      width:(CGFloat)width
                   dotColor:(NSColor *)dotColor
               strokeBorder:(BOOL)strokeBorder
                      title:(NSString *)title
                      value:(NSString *)value
                       dark:(BOOL)dark {
    /* Circular 10x10 pt El Capitan legend dot */
    NSRect dotRect = NSMakeRect(x, y + 2.0, kDUUsageLegendSwatchSize, kDUUsageLegendSwatchSize);
    NSBezierPath *dotPath = [NSBezierPath bezierPathWithOvalInRect:dotRect];
    [dotColor setFill];
    [dotPath fill];
    if (strokeBorder) {
        [DUCardBorderColor(dark) setStroke];
        [dotPath setLineWidth:1.0];
        [dotPath stroke];
    }

    CGFloat textX = x + kDUUsageLegendSwatchSize + kDUUsageLegendSwatchGap;
    CGFloat textW = MAX(0.0, width - (textX - x) - 6.0);

    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    [ps setLineBreakMode:NSLineBreakByTruncatingTail];

    NSDictionary *titleAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageLegendLabelFontSize
                                                weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : ps,
    };
    [title drawInRect:NSMakeRect(textX, y, textW, 16.0) withAttributes:titleAttrs];

    NSDictionary *valueAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageLegendValueFontSize
                                                weight:NSFontWeightRegular],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
        NSParagraphStyleAttributeName : ps,
    };
    [value drawInRect:NSMakeRect(textX, y + kDUUsageLegendValueTopGap, textW, 16.0)
        withAttributes:valueAttrs];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect bounds = [self bounds];
    BOOL dark = DUIsDarkAppearance(self);

    NSRect barRect =
        NSMakeRect(0.5, 0.5, MAX(0.0, bounds.size.width - 1.0), kDUUsageBarHeight - 1.0);
    NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:barRect
                                                            xRadius:kDUUsageBarCornerRadius
                                                            yRadius:kDUUsageBarCornerRadius];

    /* Free / base track */
    [DUUsageBarFreeTrackColor(dark) setFill];
    [barPath fill];

    DUDiskItem *item = self.diskItem;
    BOOL hasStats = (item != nil && item.hasUsageStats);

    if (hasStats) {
        uint64_t total = item.capacityBytes;
        uint64_t used = item.usedBytes;
        uint64_t other = item.otherVolumesBytes;
        /* Clamp total denominator so segments never overflow the bar */
        uint64_t denom = total;
        if (used + other > denom) {
            denom = used + other;
        }
        double usedRatio = (denom > 0) ? ((double)used / (double)denom) : 0.0;
        double otherRatio = (denom > 0) ? ((double)other / (double)denom) : 0.0;
        if (usedRatio > 1.0) {
            usedRatio = 1.0;
        }
        if (usedRatio + otherRatio > 1.0) {
            otherRatio = MAX(0.0, 1.0 - usedRatio);
        }

        CGFloat usedW = floor(barRect.size.width * usedRatio);
        if (used > 0 && usedW < 3.0) {
            usedW = 3.0;
        }
        CGFloat otherW = floor(barRect.size.width * otherRatio);
        if (other > 0 && otherW < 3.0) {
            otherW = 3.0;
        }
        if (usedW + otherW > barRect.size.width) {
            otherW = MAX(0.0, barRect.size.width - usedW);
        }

        [NSGraphicsContext saveGraphicsState];
        [barPath addClip];

        if (usedW > 0.0) {
            [DUUsageBarUsedColor(dark) setFill];
            NSRectFill(NSMakeRect(barRect.origin.x, barRect.origin.y, usedW, barRect.size.height));
        }
        if (otherW > 0.0) {
            [DUUsageBarOtherColor(dark) setFill];
            NSRectFill(NSMakeRect(barRect.origin.x + usedW, barRect.origin.y, otherW,
                                  barRect.size.height));
        }

        [NSGraphicsContext restoreGraphicsState];
    }

    /* Crisp 1 pt outer outline */
    [DUUsageBarBorderColor(dark) setStroke];
    [barPath setLineWidth:1.0];
    [barPath stroke];

    /* 3-column legend below usage bar */
    CGFloat legendY = kDUUsageBarHeight + kDUUsageLegendTopGap;
    if (hasStats) {
        CGFloat colW = floor(bounds.size.width / 3.0);
        NSString *usedStr = [DUDiskItem formatByteCount:item.usedBytes];
        NSString *otherStr = [DUDiskItem formatByteCount:item.otherVolumesBytes];
        NSString *freeStr = [DUDiskItem formatByteCount:item.availableBytes];

        [self drawLegendColumnAtX:0.0
                                y:legendY
                            width:colW
                         dotColor:DUUsageBarUsedColor(dark)
                     strokeBorder:NO
                            title:@"Used"
                            value:usedStr
                             dark:dark];

        [self drawLegendColumnAtX:colW
                                y:legendY
                            width:colW
                         dotColor:DUUsageBarOtherColor(dark)
                     strokeBorder:NO
                            title:@"Other Volumes"
                            value:otherStr
                             dark:dark];

        [self drawLegendColumnAtX:colW * 2.0
                                y:legendY
                            width:bounds.size.width - (colW * 2.0)
                         dotColor:DUUsageBarFreeDotColor(dark)
                     strokeBorder:YES
                            title:@"Free"
                            value:freeStr
                             dark:dark];
    } else {
        NSString *msg = @"Usage information is unavailable.";
        if (item != nil) {
            if (item.isWhole && !item.isMounted) {
                msg = @"Physical disk — select a mounted volume to view space usage.";
            } else if (!item.isMounted) {
                msg = @"Volume is not mounted — mount it to view space usage.";
            }
        }
        NSDictionary *attrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageLegendValueFontSize
                                                    weight:NSFontWeightRegular],
            NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
        };
        [msg drawInRect:NSMakeRect(0.0, legendY + 4.0, bounds.size.width, 20.0)
            withAttributes:attrs];
    }
}

@end
