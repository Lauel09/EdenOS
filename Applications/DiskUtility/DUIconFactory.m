/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUIconFactory.h"
#import "DUDiskModel.h"
#import "DULayoutMetrics.h"

DUIconKind DUIconKindForDiskItem(DUDiskItem *item) {
    if (!item) {
        return DUIconKindInternalDrive;
    }
    if (item.isDiskImage) {
        return DUIconKindDiskImage;
    }
    if (!item.isInternal || item.isRemovable) {
        return DUIconKindExternalDrive;
    }
    if (!item.isWhole) {
        return DUIconKindVolume;
    }
    return DUIconKindInternalDrive;
}

static void DUDrawDriveArtwork(NSRect rect, BOOL externalAmber, BOOL showMountedLED, BOOL dark) {
    CGFloat w = rect.size.width;
    CGFloat h = rect.size.height;
    CGFloat padX = w * 0.08;
    CGFloat padY = h * 0.12;
    CGFloat bodyW = w - (padX * 2.0);
    CGFloat bodyH = h - (padY * 2.0);
    CGFloat frontH = bodyH * 0.28;
    CGFloat topH = bodyH - frontH;
    CGFloat r = MAX(2.0, MIN(w, h) * 0.09);

    /* Subtle drop shadow beneath the drive base */
    NSRect shadowRect =
        NSMakeRect(padX + w * 0.03, padY - h * 0.04, bodyW - w * 0.06, frontH * 0.65);
    NSBezierPath *shadowPath = [NSBezierPath bezierPathWithRoundedRect:shadowRect
                                                               xRadius:r
                                                               yRadius:r];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:dark ? 0.35 : 0.14] setFill];
    [shadowPath fill];

    /* Upper angled drive enclosure (perspective trapezoid with rounded corners) */
    CGFloat insetTop = bodyW * 0.08;
    CGFloat bottomY = padY + frontH * 0.85;
    CGFloat topY = padY + bodyH;
    NSBezierPath *topBody = [NSBezierPath bezierPath];
    [topBody moveToPoint:NSMakePoint(padX, bottomY)];
    [topBody lineToPoint:NSMakePoint(padX + insetTop, topY - r)];
    [topBody curveToPoint:NSMakePoint(padX + insetTop + r, topY)
            controlPoint1:NSMakePoint(padX + insetTop, topY)
            controlPoint2:NSMakePoint(padX + insetTop, topY)];
    [topBody lineToPoint:NSMakePoint(padX + bodyW - insetTop - r, topY)];
    [topBody curveToPoint:NSMakePoint(padX + bodyW - insetTop, topY - r)
            controlPoint1:NSMakePoint(padX + bodyW - insetTop, topY)
            controlPoint2:NSMakePoint(padX + bodyW - insetTop, topY)];
    [topBody lineToPoint:NSMakePoint(padX + bodyW, bottomY)];
    [topBody closePath];

    NSGradient *topGrad = nil;
    if (externalAmber) {
        NSColor *c1 = dark ? DUColorHex(0xF7B71A, 1.0) : DUColorHex(0xFCBC1B, 1.0);
        NSColor *c2 = dark ? DUColorHex(0xE8A00E, 1.0) : DUColorHex(0xF5AE11, 1.0);
        NSColor *c3 = dark ? DUColorHex(0xD68D04, 1.0) : DUColorHex(0xEFA206, 1.0);
        topGrad = [[NSGradient alloc] initWithColorsAndLocations:c1, 0.0, c2, 0.55, c3, 1.0, nil];
    } else {
        NSColor *c1 = dark ? DUColorHex(0xC2C9CE, 1.0) : DUColorHex(0xE4E8EB, 1.0);
        NSColor *c2 = dark ? DUColorHex(0x9FA7AE, 1.0) : DUColorHex(0xCFD5D9, 1.0);
        NSColor *c3 = dark ? DUColorHex(0x868F97, 1.0) : DUColorHex(0xB8C0C5, 1.0);
        topGrad = [[NSGradient alloc] initWithColorsAndLocations:c1, 0.0, c2, 0.55, c3, 1.0, nil];
    }
    [topGrad drawInBezierPath:topBody angle:-90.0];

    /* Subtle top-surface specular highlight */
    if (w >= 28.0) {
        NSRect glossRect = NSMakeRect(padX + insetTop + r * 0.7, topY - topH * 0.34,
                                      bodyW - (insetTop * 2.0) - r * 1.4, topH * 0.24);
        NSBezierPath *gloss = [NSBezierPath bezierPathWithRoundedRect:glossRect
                                                              xRadius:r * 0.5
                                                              yRadius:r * 0.5];
        [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0
                             alpha:externalAmber ? 0.22 : 0.28] setFill];
        [gloss fill];
    }

    /* Outline on upper body */
    NSColor *bevelStroke = externalAmber
                               ? (dark ? DUColorHex(0x9E6B0A, 1.0) : DUColorHex(0xC88A0A, 1.0))
                               : (dark ? DUColorHex(0x6E7479, 1.0) : DUColorHex(0xA0A1A1, 1.0));
    [bevelStroke setStroke];
    [topBody setLineWidth:MAX(0.8, w * 0.018)];
    [topBody stroke];

    /* Brushed metallic front bezel */
    NSRect frontRect = NSMakeRect(padX, padY, bodyW, frontH);
    NSBezierPath *frontPath = [NSBezierPath bezierPathWithRoundedRect:frontRect
                                                              xRadius:r * 0.65
                                                              yRadius:r * 0.65];
    NSColor *frontTop = dark ? DUColorHex(0xA8B1B6, 1.0) : DUColorHex(0xD8DFE2, 1.0);
    NSColor *frontBot = dark ? DUColorHex(0x7B8388, 1.0) : DUColorHex(0xB9C2C6, 1.0);
    NSGradient *frontGrad = [[NSGradient alloc] initWithStartingColor:frontTop
                                                          endingColor:frontBot];
    [frontGrad drawInBezierPath:frontPath angle:-90.0];

    [(dark ? DUColorHex(0x5E6468, 1.0) : DUColorHex(0x949A9E, 1.0)) setStroke];
    [frontPath setLineWidth:MAX(0.8, w * 0.018)];
    [frontPath stroke];

    /* Recessed front slot */
    CGFloat slotW = bodyW * 0.52;
    CGFloat slotH = MAX(1.5, frontH * 0.24);
    NSRect slotRect = NSMakeRect(padX + bodyW * 0.12, padY + (frontH - slotH) * 0.5, slotW, slotH);
    NSBezierPath *slotPath = [NSBezierPath bezierPathWithRoundedRect:slotRect
                                                             xRadius:slotH * 0.5
                                                             yRadius:slotH * 0.5];
    [(dark ? DUColorHex(0x3B4044, 1.0) : DUColorHex(0x6C7378, 1.0)) setFill];
    [slotPath fill];

    /* Status LED on the right side of the front bezel */
    CGFloat ledSize = MAX(2.0, frontH * 0.34);
    NSRect ledRect = NSMakeRect(padX + bodyW - (bodyW * 0.14) - ledSize * 0.5,
                                padY + (frontH - ledSize) * 0.5, ledSize, ledSize);
    NSBezierPath *ledPath = [NSBezierPath bezierPathWithOvalInRect:ledRect];
    if (showMountedLED) {
        [DUColorHex(0x71DD47, 1.0) setFill];
    } else {
        [(dark ? DUColorHex(0x555B60, 1.0) : DUColorHex(0x98A0A6, 1.0)) setFill];
    }
    [ledPath fill];
}

static void DUDrawDiskImageArtwork(NSRect rect, BOOL dark) {
    CGFloat w = rect.size.width;
    CGFloat h = rect.size.height;
    CGFloat insetX = w * 0.16;
    CGFloat insetY = h * 0.08;
    NSRect sheetRect = NSMakeRect(insetX, insetY, w - insetX * 2.0, h - insetY * 2.0);
    CGFloat r = MAX(2.0, w * 0.08);
    NSBezierPath *sheet = [NSBezierPath bezierPathWithRoundedRect:sheetRect xRadius:r yRadius:r];
    NSGradient *grad = [[NSGradient alloc]
        initWithStartingColor:(dark ? DUColorHex(0xD2D7DC, 1.0) : DUColorHex(0xFFFFFF, 1.0))
                  endingColor:(dark ? DUColorHex(0xA6AEB5, 1.0) : DUColorHex(0xE2E6EA, 1.0))];
    [grad drawInBezierPath:sheet angle:-90.0];
    [(dark ? DUColorHex(0x737A80, 1.0) : DUColorHex(0x9FA6AC, 1.0)) setStroke];
    [sheet setLineWidth:MAX(0.9, w * 0.022)];
    [sheet stroke];

    /* Platter ring inside disk image */
    CGFloat ringD = MIN(sheetRect.size.width, sheetRect.size.height) * 0.58;
    NSRect ringRect =
        NSMakeRect(NSMidX(sheetRect) - ringD * 0.5, NSMidY(sheetRect) - ringD * 0.5, ringD, ringD);
    NSBezierPath *outerRing = [NSBezierPath bezierPathWithOvalInRect:ringRect];
    [DUColorHex(0x12BBFA, 0.85) setFill];
    [outerRing fill];

    CGFloat hubD = ringD * 0.36;
    NSRect hubRect =
        NSMakeRect(NSMidX(sheetRect) - hubD * 0.5, NSMidY(sheetRect) - hubD * 0.5, hubD, hubD);
    NSBezierPath *hub = [NSBezierPath bezierPathWithOvalInRect:hubRect];
    [(dark ? DUColorHex(0xD2D7DC, 1.0) : DUColorHex(0xFFFFFF, 1.0)) setFill];
    [hub fill];
}

static void DUDrawToolbarGlyph(DUIconKind kind, NSRect rect) {
    CGFloat w = rect.size.width;
    CGFloat h = rect.size.height;
    CGFloat cx = NSMidX(rect);
    CGFloat cy = NSMidY(rect);
    CGFloat lw = 1.25;

    [[NSColor labelColor] setStroke];
    [[NSColor labelColor] setFill];

    switch (kind) {
    case DUIconKindToolbarViewMenu: {
        /* Sidebar outline on left (18x13) + small downward chevron on right */
        CGFloat boxH = MIN(h - 2.0, 13.0);
        CGFloat boxW = 18.0;
        CGFloat boxY = floor((h - boxH) * 0.5);
        NSRect box = NSMakeRect(1.0, boxY, boxW, boxH);
        NSBezierPath *outline = [NSBezierPath bezierPathWithRoundedRect:box
                                                                xRadius:2.2
                                                                yRadius:2.2];
        [outline setLineWidth:lw];
        [outline stroke];

        NSBezierPath *div = [NSBezierPath bezierPath];
        [div moveToPoint:NSMakePoint(box.origin.x + 6.0, box.origin.y + 0.5)];
        [div lineToPoint:NSMakePoint(box.origin.x + 6.0, NSMaxY(box) - 0.5)];
        [div setLineWidth:lw];
        [div stroke];

        /* Two tiny sidebar lines */
        NSBezierPath *lines = [NSBezierPath bezierPath];
        [lines moveToPoint:NSMakePoint(box.origin.x + 2.2, NSMaxY(box) - 4.0)];
        [lines lineToPoint:NSMakePoint(box.origin.x + 4.4, NSMaxY(box) - 4.0)];
        [lines moveToPoint:NSMakePoint(box.origin.x + 2.2, NSMaxY(box) - 7.0)];
        [lines lineToPoint:NSMakePoint(box.origin.x + 4.4, NSMaxY(box) - 7.0)];
        [lines setLineWidth:1.0];
        [lines stroke];

        /* Chevron on the right */
        CGFloat chevX = box.origin.x + boxW + 6.5;
        NSBezierPath *chev = [NSBezierPath bezierPath];
        [chev moveToPoint:NSMakePoint(chevX - 3.0, cy + 1.5)];
        [chev lineToPoint:NSMakePoint(chevX, cy - 1.8)];
        [chev lineToPoint:NSMakePoint(chevX + 3.0, cy + 1.5)];
        [chev setLineWidth:lw];
        [chev setLineCapStyle:NSLineCapStyleRound];
        [chev setLineJoinStyle:NSLineJoinStyleRound];
        [chev stroke];
        break;
    }
    case DUIconKindToolbarVolumeAdd: {
        CGFloat r = MIN(w, h) * 0.28;
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(cx - r, cy)];
        [p lineToPoint:NSMakePoint(cx + r, cy)];
        [p moveToPoint:NSMakePoint(cx, cy - r)];
        [p lineToPoint:NSMakePoint(cx, cy + r)];
        [p setLineWidth:1.4];
        [p setLineCapStyle:NSLineCapStyleRound];
        [p stroke];
        break;
    }
    case DUIconKindToolbarVolumeRemove: {
        CGFloat r = MIN(w, h) * 0.28;
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(cx - r, cy)];
        [p lineToPoint:NSMakePoint(cx + r, cy)];
        [p setLineWidth:1.4];
        [p setLineCapStyle:NSLineCapStyleRound];
        [p stroke];
        break;
    }
    case DUIconKindToolbarFirstAid: {
        /* Circle with medical cross */
        NSRect circle = NSMakeRect(2.0, 2.0, w - 4.0, h - 4.0);
        NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:circle];
        [ring setLineWidth:lw];
        [ring stroke];
        CGFloat arm = (w - 4.0) * 0.27;
        NSBezierPath *cross = [NSBezierPath bezierPath];
        [cross moveToPoint:NSMakePoint(cx - arm, cy)];
        [cross lineToPoint:NSMakePoint(cx + arm, cy)];
        [cross moveToPoint:NSMakePoint(cx, cy - arm)];
        [cross lineToPoint:NSMakePoint(cx, cy + arm)];
        [cross setLineWidth:1.4];
        [cross setLineCapStyle:NSLineCapStyleRound];
        [cross stroke];
        break;
    }
    case DUIconKindToolbarPartition: {
        /* Pie chart icon */
        NSRect circle = NSMakeRect(2.0, 2.0, w - 4.0, h - 4.0);
        NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:circle];
        [ring setLineWidth:lw];
        [ring stroke];
        CGFloat rad = (w - 4.0) * 0.5;
        NSBezierPath *spokes = [NSBezierPath bezierPath];
        [spokes moveToPoint:NSMakePoint(cx, cy)];
        [spokes lineToPoint:NSMakePoint(cx, cy + rad)];
        [spokes moveToPoint:NSMakePoint(cx, cy)];
        [spokes lineToPoint:NSMakePoint(cx + rad * 0.86, cy - rad * 0.45)];
        [spokes setLineWidth:lw];
        [spokes stroke];
        break;
    }
    case DUIconKindToolbarErase: {
        /* Tilted eraser outline + baseline */
        NSBezierPath *base = [NSBezierPath bezierPath];
        [base moveToPoint:NSMakePoint(2.5, 3.0)];
        [base lineToPoint:NSMakePoint(w - 2.5, 3.0)];
        [base setLineWidth:lw];
        [base setLineCapStyle:NSLineCapStyleRound];
        [base stroke];

        NSBezierPath *block = [NSBezierPath bezierPath];
        [block moveToPoint:NSMakePoint(5.0, 4.5)];
        [block lineToPoint:NSMakePoint(11.0, 14.5)];
        [block lineToPoint:NSMakePoint(15.5, 11.5)];
        [block lineToPoint:NSMakePoint(9.8, 4.5)];
        [block closePath];
        [block setLineWidth:lw];
        [block setLineJoinStyle:NSLineJoinStyleRound];
        [block stroke];
        break;
    }
    case DUIconKindToolbarRestore: {
        /* Circular return arrow */
        CGFloat rad = (MIN(w, h) - 4.5) * 0.5;
        NSBezierPath *arc = [NSBezierPath bezierPath];
        [arc appendBezierPathWithArcWithCenter:NSMakePoint(cx, cy)
                                        radius:rad
                                    startAngle:20.0
                                      endAngle:315.0
                                     clockwise:NO];
        [arc setLineWidth:lw];
        [arc setLineCapStyle:NSLineCapStyleRound];
        [arc stroke];

        NSBezierPath *head = [NSBezierPath bezierPath];
        [head moveToPoint:NSMakePoint(cx + rad * 0.65, cy + rad * 0.85)];
        [head lineToPoint:NSMakePoint(cx + rad * 0.96, cy + rad * 0.30)];
        [head lineToPoint:NSMakePoint(cx + rad * 0.36, cy + rad * 0.30)];
        [head setLineWidth:lw];
        [head setLineCapStyle:NSLineCapStyleRound];
        [head setLineJoinStyle:NSLineJoinStyleRound];
        [head stroke];
        break;
    }
    case DUIconKindToolbarUnmount:
    case DUIconKindInlineEject: {
        /* Classic eject triangle + horizontal bar */
        CGFloat pad = w * 0.22;
        CGFloat barY = h * 0.24;
        CGFloat triBotY = h * 0.42;
        CGFloat triTopY = h * 0.78;

        NSBezierPath *tri = [NSBezierPath bezierPath];
        [tri moveToPoint:NSMakePoint(cx, triTopY)];
        [tri lineToPoint:NSMakePoint(w - pad, triBotY)];
        [tri lineToPoint:NSMakePoint(pad, triBotY)];
        [tri closePath];
        [tri fill];

        NSRect bar = NSMakeRect(pad, barY, w - pad * 2.0, MAX(1.8, h * 0.10));
        NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:bar
                                                                xRadius:0.8
                                                                yRadius:0.8];
        [barPath fill];
        break;
    }
    case DUIconKindToolbarMount: {
        /* Downward mount arrow into tray */
        CGFloat pad = w * 0.22;
        CGFloat barY = h * 0.24;
        CGFloat triBotY = h * 0.42;
        CGFloat triTopY = h * 0.78;

        NSBezierPath *tri = [NSBezierPath bezierPath];
        [tri moveToPoint:NSMakePoint(cx, triBotY)];
        [tri lineToPoint:NSMakePoint(w - pad, triTopY)];
        [tri lineToPoint:NSMakePoint(pad, triTopY)];
        [tri closePath];
        [tri fill];

        NSRect bar = NSMakeRect(pad, barY, w - pad * 2.0, MAX(1.8, h * 0.10));
        NSBezierPath *barPath = [NSBezierPath bezierPathWithRoundedRect:bar
                                                                xRadius:0.8
                                                                yRadius:0.8];
        [barPath fill];
        break;
    }
    case DUIconKindToolbarInfo: {
        /* Circle with 'i' */
        NSRect circle = NSMakeRect(2.0, 2.0, w - 4.0, h - 4.0);
        NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:circle];
        [ring setLineWidth:lw];
        [ring stroke];

        CGFloat dotR = 1.1;
        NSBezierPath *dot = [NSBezierPath
            bezierPathWithOvalInRect:NSMakeRect(cx - dotR, cy + 2.8, dotR * 2.0, dotR * 2.0)];
        [dot fill];

        NSBezierPath *stem = [NSBezierPath bezierPath];
        [stem moveToPoint:NSMakePoint(cx, cy + 1.0)];
        [stem lineToPoint:NSMakePoint(cx, cy - 4.2)];
        [stem setLineWidth:1.4];
        [stem setLineCapStyle:NSLineCapStyleRound];
        [stem stroke];
        break;
    }
    default:
        break;
    }
}

@implementation DUIconFactory

+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)pointSize {
    return [self iconForKind:kind size:pointSize dark:DUIsDarkAppearance(nil)];
}

+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)pointSize dark:(BOOL)dark {
    NSSize imgSize = NSMakeSize(pointSize, pointSize);
    if (kind == DUIconKindToolbarViewMenu) {
        imgSize = NSMakeSize(kDUToolbarViewIconWidth, kDUToolbarViewIconHeight);
    }

    BOOL isTemplate = (kind >= DUIconKindToolbarViewMenu);
    NSImage *image = [NSImage imageWithSize:imgSize
                                    flipped:NO
                             drawingHandler:^BOOL(NSRect dstRect) {
                                 [NSGraphicsContext saveGraphicsState];
                                 NSAffineTransform *xf = [NSAffineTransform transform];
                                 [xf translateXBy:dstRect.origin.x yBy:dstRect.origin.y];
                                 [xf concat];
                                 NSRect localRect =
                                     NSMakeRect(0.0, 0.0, dstRect.size.width, dstRect.size.height);
                                 if (isTemplate) {
                                     DUDrawToolbarGlyph(kind, localRect);
                                 } else if (kind == DUIconKindDiskImage) {
                                     DUDrawDiskImageArtwork(localRect, dark);
                                 } else if (kind == DUIconKindExternalDrive) {
                                     DUDrawDriveArtwork(localRect, YES, YES, dark);
                                 } else if (kind == DUIconKindVolume) {
                                     DUDrawDriveArtwork(localRect, NO, YES, dark);
                                 } else {
                                     DUDrawDriveArtwork(localRect, NO, YES, dark);
                                 }
                                 [NSGraphicsContext restoreGraphicsState];
                                 return YES;
                             }];
    [image setTemplate:isTemplate];
    return image;
}

+ (NSImage *)iconForDiskItem:(DUDiskItem *)item size:(CGFloat)pointSize dark:(BOOL)dark {
    DUIconKind kind = DUIconKindForDiskItem(item);
    BOOL externalAmber = (kind == DUIconKindExternalDrive);
    BOOL mounted = (item == nil) ? YES : (item.isMounted || item.isWhole);

    if (kind == DUIconKindDiskImage) {
        return [self iconForKind:DUIconKindDiskImage size:pointSize dark:dark];
    }

    NSSize imgSize = NSMakeSize(pointSize, pointSize);
    NSImage *image = [NSImage imageWithSize:imgSize
                                    flipped:NO
                             drawingHandler:^BOOL(NSRect dstRect) {
                                 [NSGraphicsContext saveGraphicsState];
                                 NSAffineTransform *xf = [NSAffineTransform transform];
                                 [xf translateXBy:dstRect.origin.x yBy:dstRect.origin.y];
                                 [xf concat];
                                 NSRect localRect =
                                     NSMakeRect(0.0, 0.0, dstRect.size.width, dstRect.size.height);
                                 DUDrawDriveArtwork(localRect, externalAmber, mounted, dark);
                                 [NSGraphicsContext restoreGraphicsState];
                                 return YES;
                             }];
    [image setTemplate:NO];
    return image;
}

+ (NSImage *)viewMenuToolbarIcon {
    return [self iconForKind:DUIconKindToolbarViewMenu size:kDUToolbarViewIconHeight dark:NO];
}

@end
