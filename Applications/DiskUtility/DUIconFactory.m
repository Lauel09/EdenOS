/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUIconFactory.h"

@implementation DUIconFactory

+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)size {
    if (size < 8.0) {
        size = 16.0;
    }

    NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(size, size)];
    [image lockFocus];

    NSColor *stroke = [NSColor labelColor];
    NSColor *secondary = [NSColor secondaryLabelColor];
    NSColor *accent = [NSColor controlAccentColor];
    CGFloat lw = (size >= 36.0) ? 2.0 : 1.35;

    switch (kind) {
    case DUIconKindInternalDrive:
    case DUIconKindExternalDrive: {
        NSRect body = NSMakeRect(size * 0.14, size * 0.18, size * 0.72, size * 0.64);
        NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:body
                                                            xRadius:size * 0.10
                                                            yRadius:size * 0.10];
        [(kind == DUIconKindExternalDrive ? accent : secondary) setFill];
        [[(kind == DUIconKindExternalDrive ? accent : secondary) colorWithAlphaComponent:0.16]
            setFill];
        [box fill];
        [box setLineWidth:lw];
        [stroke setStroke];
        [box stroke];

        NSBezierPath *bay = [NSBezierPath bezierPath];
        [bay moveToPoint:NSMakePoint(NSMinX(body) + size * 0.08, NSMinY(body) + size * 0.18)];
        [bay lineToPoint:NSMakePoint(NSMaxX(body) - size * 0.08, NSMinY(body) + size * 0.18)];
        [bay setLineWidth:lw];
        [stroke setStroke];
        [bay stroke];

        NSRect led = NSMakeRect(NSMaxX(body) - size * 0.18, NSMinY(body) + size * 0.06, size * 0.07,
                                size * 0.07);
        NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:led];
        [accent setFill];
        [dot fill];
        break;
    }

    case DUIconKindVolume: {
        NSRect body = NSMakeRect(size * 0.16, size * 0.14, size * 0.68, size * 0.72);
        NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:body
                                                            xRadius:size * 0.12
                                                            yRadius:size * 0.12];
        [[accent colorWithAlphaComponent:0.14] setFill];
        [box fill];
        [box setLineWidth:lw];
        [stroke setStroke];
        [box stroke];

        NSRect platter = NSMakeRect(size * 0.30, size * 0.34, size * 0.40, size * 0.40);
        NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:platter];
        [ring setLineWidth:lw];
        [stroke setStroke];
        [ring stroke];

        NSRect hub = NSMakeRect(size * 0.45, size * 0.49, size * 0.10, size * 0.10);
        NSBezierPath *hubPath = [NSBezierPath bezierPathWithOvalInRect:hub];
        [stroke setFill];
        [hubPath fill];
        break;
    }

    case DUIconKindDiskImage: {
        NSRect page = NSMakeRect(size * 0.18, size * 0.12, size * 0.64, size * 0.76);
        NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:page
                                                            xRadius:size * 0.08
                                                            yRadius:size * 0.08];
        [[secondary colorWithAlphaComponent:0.14] setFill];
        [box fill];
        [box setLineWidth:lw];
        [stroke setStroke];
        [box stroke];

        NSRect disc = NSMakeRect(size * 0.31, size * 0.30, size * 0.38, size * 0.38);
        NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:disc];
        [circle setLineWidth:lw];
        [stroke setStroke];
        [circle stroke];
        break;
    }

    case DUIconKindToolbarSidebar: {
        NSRect r = NSMakeRect(size * 0.12, size * 0.18, size * 0.76, size * 0.64);
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:r
                                                          xRadius:size * 0.10
                                                          yRadius:size * 0.10];
        [p setLineWidth:lw];
        [stroke setStroke];
        [p stroke];

        NSBezierPath *div = [NSBezierPath bezierPath];
        [div moveToPoint:NSMakePoint(size * 0.40, NSMinY(r))];
        [div lineToPoint:NSMakePoint(size * 0.40, NSMaxY(r))];
        [div setLineWidth:lw];
        [div stroke];
        break;
    }

    case DUIconKindToolbarAddVolume:
    case DUIconKindToolbarRemoveVolume: {
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(size * 0.22, size * 0.50)];
        [p lineToPoint:NSMakePoint(size * 0.78, size * 0.50)];
        if (kind == DUIconKindToolbarAddVolume) {
            [p moveToPoint:NSMakePoint(size * 0.50, size * 0.22)];
            [p lineToPoint:NSMakePoint(size * 0.50, size * 0.78)];
        }
        [p setLineWidth:lw + 0.3];
        [stroke setStroke];
        [p stroke];
        break;
    }

    case DUIconKindToolbarFirstAid: {
        NSRect circle = NSMakeRect(size * 0.14, size * 0.14, size * 0.72, size * 0.72);
        NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:circle];
        [c setLineWidth:lw];
        [stroke setStroke];
        [c stroke];

        NSBezierPath *plus = [NSBezierPath bezierPath];
        [plus moveToPoint:NSMakePoint(size * 0.32, size * 0.50)];
        [plus lineToPoint:NSMakePoint(size * 0.68, size * 0.50)];
        [plus moveToPoint:NSMakePoint(size * 0.50, size * 0.32)];
        [plus lineToPoint:NSMakePoint(size * 0.50, size * 0.68)];
        [plus setLineWidth:lw];
        [plus stroke];
        break;
    }

    case DUIconKindToolbarPartition: {
        NSRect circle = NSMakeRect(size * 0.14, size * 0.14, size * 0.72, size * 0.72);
        NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:circle];
        [c setLineWidth:lw];
        [stroke setStroke];
        [c stroke];

        NSBezierPath *cut = [NSBezierPath bezierPath];
        [cut moveToPoint:NSMakePoint(size * 0.50, size * 0.50)];
        [cut lineToPoint:NSMakePoint(size * 0.50, size * 0.86)];
        [cut moveToPoint:NSMakePoint(size * 0.50, size * 0.50)];
        [cut lineToPoint:NSMakePoint(size * 0.84, size * 0.36)];
        [cut setLineWidth:lw];
        [cut stroke];
        break;
    }

    case DUIconKindToolbarErase: {
        NSRect r = NSMakeRect(size * 0.18, size * 0.24, size * 0.64, size * 0.52);
        NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:r
                                                            xRadius:size * 0.10
                                                            yRadius:size * 0.10];
        [box setLineWidth:lw];
        [stroke setStroke];
        [box stroke];

        NSBezierPath *slash = [NSBezierPath bezierPath];
        [slash moveToPoint:NSMakePoint(size * 0.48, NSMinY(r))];
        [slash lineToPoint:NSMakePoint(size * 0.48, NSMaxY(r))];
        [slash setLineWidth:lw];
        [slash stroke];
        break;
    }

    case DUIconKindToolbarRestore: {
        NSRect r = NSMakeRect(size * 0.18, size * 0.18, size * 0.64, size * 0.64);
        NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:r];
        [c setLineWidth:lw];
        [stroke setStroke];
        [c stroke];

        NSBezierPath *arrow = [NSBezierPath bezierPath];
        [arrow moveToPoint:NSMakePoint(size * 0.50, size * 0.30)];
        [arrow lineToPoint:NSMakePoint(size * 0.50, size * 0.68)];
        [arrow moveToPoint:NSMakePoint(size * 0.36, size * 0.54)];
        [arrow lineToPoint:NSMakePoint(size * 0.50, size * 0.68)];
        [arrow lineToPoint:NSMakePoint(size * 0.64, size * 0.54)];
        [arrow setLineWidth:lw];
        [arrow stroke];
        break;
    }

    case DUIconKindToolbarUnmount:
    case DUIconKindInlineEject: {
        NSBezierPath *tri = [NSBezierPath bezierPath];
        [tri moveToPoint:NSMakePoint(size * 0.20, size * 0.42)];
        [tri lineToPoint:NSMakePoint(size * 0.50, size * 0.78)];
        [tri lineToPoint:NSMakePoint(size * 0.80, size * 0.42)];
        [tri closePath];
        [stroke setFill];
        [tri fill];

        NSRect bar = NSMakeRect(size * 0.20, size * 0.20, size * 0.60, size * 0.12);
        NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:bar
                                                                xRadius:1.0
                                                                yRadius:1.0];
        [barPath fill];
        break;
    }

    case DUIconKindToolbarMount: {
        NSBezierPath *tri = [NSBezierPath bezierPath];
        [tri moveToPoint:NSMakePoint(size * 0.20, size * 0.58)];
        [tri lineToPoint:NSMakePoint(size * 0.50, size * 0.22)];
        [tri lineToPoint:NSMakePoint(size * 0.80, size * 0.58)];
        [tri closePath];
        [stroke setFill];
        [tri fill];

        NSRect bar = NSMakeRect(size * 0.20, size * 0.68, size * 0.60, size * 0.12);
        NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:bar
                                                                xRadius:1.0
                                                                yRadius:1.0];
        [barPath fill];
        break;
    }

    case DUIconKindToolbarInfo: {
        NSRect circle = NSMakeRect(size * 0.14, size * 0.14, size * 0.72, size * 0.72);
        NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:circle];
        [c setLineWidth:lw];
        [stroke setStroke];
        [c stroke];

        NSRect dot = NSMakeRect(size * 0.45, size * 0.64, size * 0.10, size * 0.10);
        [[NSBezierPath bezierPathWithOvalInRect:dot] fill];

        NSBezierPath *stem = [NSBezierPath bezierPath];
        [stem moveToPoint:NSMakePoint(size * 0.50, size * 0.28)];
        [stem lineToPoint:NSMakePoint(size * 0.50, size * 0.56)];
        [stem setLineWidth:lw + 0.3];
        [stroke setStroke];
        [stem stroke];
        break;
    }
    }

    [image unlockFocus];
    if (kind >= DUIconKindToolbarSidebar) {
        [image setTemplate:YES];
    }
    return image;
}

@end
