/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "SIIconFactory.h"
#import "SILayoutMetrics.h"

@implementation SIIconFactory

+ (void)drawComputerIconInRect:(NSRect)rect portable:(BOOL)portable dark:(BOOL)dark {
    CGFloat x = rect.origin.x;
    CGFloat y = rect.origin.y;
    CGFloat w = rect.size.width;
    CGFloat h = rect.size.height;
    if (w <= 2.0 || h <= 2.0) {
        return;
    }

    /* Vector computer glyph for the 14x11 pt status bar icon */
    if (portable) {
        CGFloat lidInsetX = w * 0.12;
        CGFloat lidW = w - (lidInsetX * 2.0);
        CGFloat lidH = h * 0.68;
        CGFloat lidY = y + h * 0.08;
        NSRect bezelRect = NSMakeRect(x + lidInsetX, lidY, lidW, lidH);
        NSBezierPath *bezel = [NSBezierPath bezierPathWithRoundedRect:bezelRect
                                                              xRadius:1.1
                                                              yRadius:1.1];
        [SIColorHex(dark ? 0x2C3038 : 0x2A2E35, 1.0) setFill];
        [bezel fill];

        NSRect screenRect = NSInsetRect(bezelRect, 1.0, 1.0);
        if (screenRect.size.width > 1.0 && screenRect.size.height > 1.0) {
            NSGradient *scrGrad =
                [[NSGradient alloc] initWithStartingColor:SIColorHex(0x5CA4E6, 1.0)
                                              endingColor:SIColorHex(0x2F6EB5, 1.0)];
            [scrGrad drawInRect:screenRect angle:90.0];
        }

        CGFloat baseY = lidY + lidH;
        CGFloat baseH = MAX(1.5, h * 0.16);
        NSBezierPath *deck = [NSBezierPath bezierPath];
        [deck moveToPoint:NSMakePoint(x + lidInsetX * 0.5, baseY)];
        [deck lineToPoint:NSMakePoint(x + w - lidInsetX * 0.5, baseY)];
        [deck lineToPoint:NSMakePoint(x + w, baseY + baseH)];
        [deck lineToPoint:NSMakePoint(x, baseY + baseH)];
        [deck closePath];
        [SIColorHex(dark ? 0xB8BFC7 : 0x9AA1AA, 1.0) setFill];
        [deck fill];
        [SIColorHex(dark ? 0x6D737B : 0x666C74, 1.0) setStroke];
        [deck setLineWidth:0.5];
        [deck stroke];
    } else {
        CGFloat monInsetX = w * 0.10;
        CGFloat monW = w - (monInsetX * 2.0);
        CGFloat monH = h * 0.68;
        CGFloat monY = y + h * 0.06;
        NSRect bezelRect = NSMakeRect(x + monInsetX, monY, monW, monH);
        NSBezierPath *bezel = [NSBezierPath bezierPathWithRoundedRect:bezelRect
                                                              xRadius:1.2
                                                              yRadius:1.2];
        [SIColorHex(dark ? 0x2C3038 : 0x2A2E35, 1.0) setFill];
        [bezel fill];

        NSRect screenRect = NSInsetRect(bezelRect, 1.0, 1.0);
        if (screenRect.size.width > 1.0 && screenRect.size.height > 1.0) {
            NSGradient *scrGrad =
                [[NSGradient alloc] initWithStartingColor:SIColorHex(0x5CA4E6, 1.0)
                                              endingColor:SIColorHex(0x2F6EB5, 1.0)];
            [scrGrad drawInRect:screenRect angle:90.0];
        }

        CGFloat neckW = MAX(2.0, w * 0.22);
        CGFloat neckH = MAX(1.5, h * 0.14);
        NSRect neck = NSMakeRect(x + (w - neckW) * 0.5, monY + monH, neckW, neckH);
        [SIColorHex(dark ? 0xAFB6BE : 0x8F969F, 1.0) setFill];
        NSRectFill(neck);

        CGFloat footW = w * 0.52;
        NSRect foot = NSMakeRect(x + (w - footW) * 0.5, monY + monH + neckH, footW, 1.2);
        NSRectFill(foot);
    }
}

@end
