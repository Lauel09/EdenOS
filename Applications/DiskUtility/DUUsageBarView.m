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

- (void)drawSwatchAtPoint:(NSPoint)origin
                    color:(NSColor *)color
                    label:(NSString *)label
                    value:(NSString *)value
                 maxWidth:(CGFloat)maxWidth {
    NSRect swatchRect = NSMakeRect(origin.x, origin.y + kDUUsageBarSwatchTopInset,
                                   kDUUsageBarSwatchSize, kDUUsageBarSwatchSize);
    NSBezierPath *swatch = [NSBezierPath bezierPathWithRoundedRect:swatchRect
                                                           xRadius:kDUUsageBarSwatchRadius
                                                           yRadius:kDUUsageBarSwatchRadius];
    [color setFill];
    [swatch fill];
    [[NSColor separatorColor] setStroke];
    [swatch setLineWidth:kDUUsageBarBorderWidth];
    [swatch stroke];

    CGFloat textX = NSMaxX(swatchRect) + kDUSidebarIconTextGap;
    CGFloat textW = maxWidth - (kDUUsageBarSwatchSize + kDUSidebarIconTextGap);
    if (textW < 0.0) {
        textW = 0.0;
    }

    NSDictionary *labelAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageBarLegendFontSize],
        NSForegroundColorAttributeName : [NSColor labelColor],
    };
    NSDictionary *valueAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageBarLegendValueFontSize],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
    };

    [label drawInRect:NSMakeRect(textX, origin.y, textW, kDUUsageBarLegendLineHeight)
        withAttributes:labelAttrs];
    [value drawInRect:NSMakeRect(textX, origin.y + kDUUsageBarLegendValueOffsetY, textW,
                                 kDUUsageBarLegendLineHeight)
        withAttributes:valueAttrs];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;

    NSRect bounds = [self bounds];
    NSRect barRect = NSMakeRect(0.0, 0.0, bounds.size.width, kDUUsageBarHeight);
    if (barRect.size.width <= 2.0) {
        return;
    }

    /* Track background */
    NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:barRect
                                                              xRadius:kDUUsageBarCornerRadius
                                                              yRadius:kDUUsageBarCornerRadius];
    [[NSColor underPageBackgroundColor] setFill];
    [trackPath fill];

    BOOL hasStats = (_diskItem != nil && _diskItem.hasUsageStats && _diskItem.capacityBytes > 0);
    if (hasStats) {
        double usedFraction = (double)_diskItem.usedBytes / (double)_diskItem.capacityBytes;
        if (usedFraction < 0.0) {
            usedFraction = 0.0;
        } else if (usedFraction > 1.0) {
            usedFraction = 1.0;
        }
        CGFloat usedWidth = barRect.size.width * (CGFloat)usedFraction;
        if (_diskItem.usedBytes > 0 && usedWidth < kDUUsageBarMinFillWidth) {
            usedWidth = kDUUsageBarMinFillWidth;
        }

        if (usedWidth > 0.0) {
            [NSGraphicsContext saveGraphicsState];
            [trackPath addClip];
            NSRect usedRect =
                NSMakeRect(barRect.origin.x, barRect.origin.y, usedWidth, barRect.size.height);
            [[NSColor controlAccentColor] setFill];
            NSRectFill(usedRect);
            [NSGraphicsContext restoreGraphicsState];
        }
    }

    /* Crisp 1pt border around the bar */
    NSRect borderRect = NSInsetRect(barRect, 0.5, 0.5);
    NSBezierPath *borderPath = [NSBezierPath bezierPathWithRoundedRect:borderRect
                                                               xRadius:kDUUsageBarCornerRadius
                                                               yRadius:kDUUsageBarCornerRadius];
    [[NSColor separatorColor] setStroke];
    [borderPath setLineWidth:kDUUsageBarBorderWidth];
    [borderPath stroke];

    /* Legend row below bar */
    CGFloat legendY = NSMaxY(barRect) + kDUUsageBarLegendGap;
    if (hasStats) {
        CGFloat itemW = (bounds.size.width - kDUUsageBarLegendItemGap) * 0.5;
        if (itemW < kDUUsageBarLegendItemMinWidth) {
            itemW = kDUUsageBarLegendItemMinWidth;
        }
        NSString *usedStr = [DUDiskItem formatByteCount:_diskItem.usedBytes];
        NSString *availStr = [DUDiskItem formatByteCount:_diskItem.availableBytes];

        [self drawSwatchAtPoint:NSMakePoint(0.0, legendY)
                          color:[NSColor controlAccentColor]
                          label:@"Used"
                          value:usedStr
                       maxWidth:itemW];
        [self drawSwatchAtPoint:NSMakePoint(itemW + kDUUsageBarLegendItemGap, legendY)
                          color:[NSColor underPageBackgroundColor]
                          label:@"Available"
                          value:availStr
                       maxWidth:itemW];
    } else if (_diskItem != nil) {
        NSString *statusText = nil;
        if (_diskItem.isWhole && !_diskItem.isMounted) {
            NSString *cap = [DUDiskItem formatByteCount:_diskItem.mediaSizeBytes];
            statusText = [NSString
                stringWithFormat:
                    @"Physical device (%@) — usage statistics apply to mounted volumes.", cap];
        } else if (!_diskItem.isMounted) {
            statusText = @"Volume is not mounted. Mount the volume to inspect space usage.";
        } else {
            statusText = @"Usage statistics unavailable.";
        }

        NSDictionary *statusAttrs = @{
            NSFontAttributeName : [NSFont systemFontOfSize:kDUUsageBarLegendFontSize],
            NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
        };
        [statusText
                drawInRect:NSMakeRect(0.0, legendY, bounds.size.width, kDUUsageBarStatusTextHeight)
            withAttributes:statusAttrs];
    }
}

@end
