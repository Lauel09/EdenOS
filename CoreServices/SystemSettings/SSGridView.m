/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import "SSGridView.h"
#import "SSPaneViews.h"
#import <eden/HarmonyMetrics.h>

/* ---- Hand-drawn vector icons (56pt design box, shared light/shading) ---- */

/* Filled arc band between radii rIn..rOut over a0..a1 degrees (y-up math
 * angles). Filled geometry only: EdenOS NSBezierPath -stroke of open/curve
 * paths does not paint reliably, so arcs are closed polylines. */
static void SSIconPathAppendArcBand(NSBezierPath *path, NSPoint c, CGFloat rIn, CGFloat rOut,
                                    CGFloat a0, CGFloat a1) {
    const NSInteger steps = 24;
    for (NSInteger i = 0; i <= steps; i++) {
        CGFloat t = (CGFloat)i / (CGFloat)steps;
        CGFloat a = (a0 + (a1 - a0) * t) * (CGFloat)M_PI / 180.0;
        NSPoint pt = NSMakePoint(c.x + rOut * (CGFloat)cos(a), c.y + rOut * (CGFloat)sin(a));
        if (i == 0)
            [path moveToPoint:pt];
        else
            [path lineToPoint:pt];
    }
    for (NSInteger i = steps; i >= 0; i--) {
        CGFloat t = (CGFloat)i / (CGFloat)steps;
        CGFloat a = (a0 + (a1 - a0) * t) * (CGFloat)M_PI / 180.0;
        [path lineToPoint:NSMakePoint(c.x + rIn * (CGFloat)cos(a), c.y + rIn * (CGFloat)sin(a))];
    }
    [path closePath];
}

static NSColor *SSIconRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
}

static NSColor *SSIconMix(NSColor *a, NSColor *b, CGFloat t) {
    NSColor *ca = [a colorUsingColorSpace:[NSColorSpace sRGBColorSpace]] ?: a;
    NSColor *cb = [b colorUsingColorSpace:[NSColorSpace sRGBColorSpace]] ?: b;
    CGFloat ar = 0, ag = 0, ab = 0, aa = 1, br = 0, bg = 0, bb = 0, ba = 1;
    [ca getRed:&ar green:&ag blue:&ab alpha:&aa];
    [cb getRed:&br green:&bg blue:&bb alpha:&ba];
    return SSIconRGB(ar + (br - ar) * t, ag + (bg - ag) * t, ab + (bb - ab) * t,
                     aa + (ba - aa) * t);
}

/* Theme-lifted base colour: dark surfaces lift every hue so saturated icons
 * (Appearance amber, Displays blue, graphite General) stay legible. */
static NSColor *SSIconBase(NSColor *tint, BOOL dark) {
    NSColor *rgb = [tint colorUsingColorSpace:[NSColorSpace sRGBColorSpace]] ?: tint;
    CGFloat r = 0.5, g = 0.5, b = 0.5, a = 1.0;
    [rgb getRed:&r green:&g blue:&b alpha:&a];
    if (dark) {
        r = r + (1.0 - r) * 0.24;
        g = g + (1.0 - g) * 0.24;
        b = b + (1.0 - b) * 0.24;
    }
    return SSIconRGB(r, g, b, 1.0);
}

/* Every icon body shares one top-left light source (-45deg axial shade),
 * a top-left gloss bloom and a bottom-right occlusion shade. */
static void SSIconFillBody(NSBezierPath *path, NSColor *base, NSRect box, BOOL dark) {
    NSColor *white = SSIconRGB(1, 1, 1, 1);
    NSColor *black = SSIconRGB(0, 0, 0, 1);
    NSColor *light = SSIconMix(base, white, dark ? 0.42 : 0.34);
    NSColor *deep = SSIconMix(base, black, dark ? 0.24 : 0.34);
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:light endingColor:deep];
    [grad drawInBezierPath:path angle:-45.0];

    [NSGraphicsContext saveGraphicsState];
    [path addClip];
    [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:(dark ? 0.22 : 0.26)] setFill];
    NSRect gloss =
        NSMakeRect(box.origin.x + box.size.width * 0.06, box.origin.y + box.size.height * 0.50,
                   box.size.width * 0.60, box.size.height * 0.40);
    [[NSBezierPath bezierPathWithOvalInRect:gloss] fill];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.26 : 0.20)] setFill];
    NSRect shade =
        NSMakeRect(box.origin.x + box.size.width * 0.34, box.origin.y - box.size.height * 0.08,
                   box.size.width * 0.78, box.size.height * 0.55);
    [[NSBezierPath bezierPathWithOvalInRect:shade] fill];
    [NSGraphicsContext restoreGraphicsState];
}

static void SSIconFillSolidGradient(NSBezierPath *path, NSColor *start, NSColor *end,
                                    CGFloat angle) {
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:start endingColor:end];
    [grad drawInBezierPath:path angle:angle];
}

static NSBezierPath *SSIconCapsule(NSPoint a, NSPoint b, CGFloat radius) {
    CGFloat dx = b.x - a.x, dy = b.y - a.y;
    CGFloat len = hypot(dx, dy);
    if (len < 1e-6)
        len = 1e-6;
    CGFloat baseAng = atan2(dy, dx);
    NSBezierPath *p = [NSBezierPath bezierPath];
    const NSInteger steps = 10;
    for (NSInteger i = 0; i <= steps; i++) {
        CGFloat ang = baseAng + (CGFloat)M_PI * 0.5 + (CGFloat)M_PI * (CGFloat)i / (CGFloat)steps;
        NSPoint pt = NSMakePoint(a.x + cos(ang) * radius, a.y + sin(ang) * radius);
        if (i == 0)
            [p moveToPoint:pt];
        else
            [p lineToPoint:pt];
    }
    for (NSInteger i = 0; i <= steps; i++) {
        CGFloat ang = baseAng - (CGFloat)M_PI * 0.5 + (CGFloat)M_PI * (CGFloat)i / (CGFloat)steps;
        NSPoint pt = NSMakePoint(b.x + cos(ang) * radius, b.y + sin(ang) * radius);
        [p lineToPoint:pt];
    }
    [p closePath];
    return p;
}

/* Rotated local brush helpers: origin O, along unit u, across unit v. */
static NSPoint SSIconBrushPoint(NSPoint origin, CGFloat ux, CGFloat uy, CGFloat along,
                                CGFloat across) {
    return NSMakePoint(origin.x + ux * along - uy * across, origin.y + uy * along + ux * across);
}

static NSPoint SSIconCogPoint(NSPoint c, CGFloat radius, CGFloat angle) {
    return NSMakePoint(c.x + cos(angle) * radius, c.y + sin(angle) * radius);
}

void SSDrawSettingsIcon(NSRect iconRect, SSIconKind kind, NSColor *tint) {
    BOOL dark = [SSTheme currentTheme].dark;
    NSColor *base = SSIconBase(tint ?: [NSColor controlAccentColor], dark);
    NSColor *white = SSIconRGB(1, 1, 1, 1);
    NSColor *black = SSIconRGB(0, 0, 0, 1);
    NSColor *light = SSIconMix(base, white, dark ? 0.46 : 0.38);
    NSColor *deep = SSIconMix(base, black, dark ? 0.26 : 0.38);
    CGFloat x0 = NSMinX(iconRect), y0 = NSMinY(iconRect);
    NSRect box = NSMakeRect(x0, y0, 56.0, 56.0);

    switch (kind) {
    case SSIconKindGeneral: {
        /* Steel cog: 8-tooth gear, glossed body, layered hub and axle. */
        NSPoint c = NSMakePoint(x0 + 28.0, y0 + 28.0);
        const NSInteger teeth = 8;
        const CGFloat rOuter = 22.5, rInner = 15.0;
        const CGFloat half = (CGFloat)(M_PI / (double)teeth) * 0.30;
        NSBezierPath *cog = [NSBezierPath bezierPath];
        for (NSInteger i = 0; i < teeth; i++) {
            CGFloat a = (CGFloat)((double)i * 2.0 * M_PI / (double)teeth);
            NSPoint p0 = SSIconCogPoint(c, rInner, a - half);
            NSPoint p1 = SSIconCogPoint(c, rOuter, a - half * 0.82);
            NSPoint p2 = SSIconCogPoint(c, rOuter, a + half * 0.82);
            NSPoint p3 = SSIconCogPoint(c, rInner, a + half);
            if (i == 0)
                [cog moveToPoint:p0];
            else
                [cog lineToPoint:p0];
            [cog lineToPoint:p1];
            [cog lineToPoint:p2];
            [cog lineToPoint:p3];
        }
        [cog closePath];
        SSIconFillBody(cog, base, box, dark);

        /* Recessed hub ring + brushed cap + dark axle hole with specular dot. */
        NSBezierPath *hubOuter =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 11.0, c.y - 11.0, 22.0, 22.0)];
        SSIconFillSolidGradient(hubOuter, SSIconMix(base, black, dark ? 0.42 : 0.48),
                                SSIconMix(base, black, dark ? 0.60 : 0.65), -45.0);
        NSBezierPath *hubCap =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 8.0, c.y - 8.0, 16.0, 16.0)];
        SSIconFillSolidGradient(hubCap, light, SSIconMix(base, black, dark ? 0.22 : 0.30), -45.0);
        NSBezierPath *axle =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 3.7, c.y - 3.7, 7.4, 7.4)];
        [SSIconMix(base, black, dark ? 0.62 : 0.72) setFill];
        [axle fill];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.55 : 0.65)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 2.7, c.y + 0.5, 2.6, 2.2)] fill];
        break;
    }
    case SSIconKindAppearance: {
        /* Diagonal amber brush (rounded wooden handle, steel ferrule, bristle
         * fan) plus a complementary blue paint drop. */
        NSPoint handleA = NSMakePoint(x0 + 11.0, y0 + 8.5);
        NSPoint handleB = NSMakePoint(x0 + 27.0, y0 + 24.5);
        NSBezierPath *handle = SSIconCapsule(handleA, handleB, 3.9);
        SSIconFillBody(handle, base, NSMakeRect(x0 + 6.0, y0 + 4.0, 26.0, 26.0), dark);
        /* handle wood grain highlight stripe (top-left) */
        [NSGraphicsContext saveGraphicsState];
        [handle addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.42 : 0.46)] setFill];
        NSBezierPath *grain = SSIconCapsule(NSMakePoint(x0 + 12.0, y0 + 13.0),
                                            NSMakePoint(x0 + 26.0, y0 + 27.0), 1.0);
        [grain fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Steel ferrule band across the brush axis. */
        const CGFloat ux = 0.70710678, uy = 0.70710678;
        NSPoint ferruleOrigin = NSMakePoint(x0 + 26.5, y0 + 24.0);
        NSBezierPath *ferrule = [NSBezierPath bezierPath];
        NSPoint f0 = SSIconBrushPoint(ferruleOrigin, ux, uy, -1.4, -4.5);
        NSPoint f1 = SSIconBrushPoint(ferruleOrigin, ux, uy, 4.4, -4.5);
        NSPoint f2 = SSIconBrushPoint(ferruleOrigin, ux, uy, 4.4, 4.5);
        NSPoint f3 = SSIconBrushPoint(ferruleOrigin, ux, uy, -1.4, 4.5);
        [ferrule moveToPoint:f0];
        [ferrule lineToPoint:f1];
        [ferrule lineToPoint:f2];
        [ferrule lineToPoint:f3];
        [ferrule closePath];
        NSColor *steelLight =
            dark ? SSIconRGB(0.84, 0.87, 0.90, 1.0) : SSIconRGB(0.80, 0.83, 0.87, 1.0);
        NSColor *steelDark =
            dark ? SSIconRGB(0.44, 0.49, 0.55, 1.0) : SSIconRGB(0.38, 0.43, 0.50, 1.0);
        SSIconFillSolidGradient(ferrule, steelLight, steelDark, -45.0);
        [NSGraphicsContext saveGraphicsState];
        [ferrule addClip];
        [[NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:0.26] setFill];
        NSRect fShade = NSMakeRect(x0 + 24.0, y0 + 20.0, 12.0, 7.0);
        [[NSBezierPath bezierPathWithOvalInRect:fShade] fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Bristle fan tapering to a rounded tip. */
        NSPoint bristleOrigin = SSIconBrushPoint(ferruleOrigin, ux, uy, 4.2, 0.0);
        NSBezierPath *bristles = [NSBezierPath bezierPath];
        NSPoint b0 = SSIconBrushPoint(bristleOrigin, ux, uy, 0.0, -5.0);
        NSPoint b1 = SSIconBrushPoint(bristleOrigin, ux, uy, 6.0, -5.6);
        NSPoint b2 = SSIconBrushPoint(bristleOrigin, ux, uy, 11.5, -2.6);
        NSPoint b3 = SSIconBrushPoint(bristleOrigin, ux, uy, 14.5, 0.0);
        NSPoint b4 = SSIconBrushPoint(bristleOrigin, ux, uy, 11.5, 2.6);
        NSPoint b5 = SSIconBrushPoint(bristleOrigin, ux, uy, 6.0, 5.6);
        NSPoint b6 = SSIconBrushPoint(bristleOrigin, ux, uy, 0.0, 5.0);
        [bristles moveToPoint:b0];
        [bristles curveToPoint:b1
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 2.0, -5.3)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 4.5, -5.6)];
        [bristles curveToPoint:b2
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 8.5, -4.8)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 10.5, -3.8)];
        [bristles curveToPoint:b3
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 13.2, -1.4)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 14.5, -0.6)];
        [bristles curveToPoint:b4
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 14.5, 0.6)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 13.2, 1.4)];
        [bristles curveToPoint:b5
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 10.5, 3.8)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 8.5, 4.8)];
        [bristles curveToPoint:b6
                 controlPoint1:SSIconBrushPoint(bristleOrigin, ux, uy, 4.5, 5.6)
                 controlPoint2:SSIconBrushPoint(bristleOrigin, ux, uy, 2.0, 5.3)];
        [bristles closePath];
        NSColor *bristleLight = SSIconMix(base, white, dark ? 0.52 : 0.44);
        NSColor *bristleDeep =
            SSIconMix(base, SSIconRGB(0.55, 0.22, 0.05, 1.0), dark ? 0.45 : 0.55);
        SSIconFillSolidGradient(bristles, bristleLight, bristleDeep, -45.0);
        [NSGraphicsContext saveGraphicsState];
        [bristles addClip];
        /* Bristle streaks along the fan */
        [[NSColor colorWithSRGBRed:0.42 green:0.18 blue:0.04 alpha:(dark ? 0.42 : 0.48)] setFill];
        for (NSInteger s = -1; s <= 1; s++) {
            CGFloat off = (CGFloat)s * 2.4;
            NSBezierPath *streak = [NSBezierPath bezierPath];
            [streak moveToPoint:SSIconBrushPoint(bristleOrigin, ux, uy, 2.0, off - 0.6)];
            [streak lineToPoint:SSIconBrushPoint(bristleOrigin, ux, uy, 11.0, off * 0.5 - 0.35)];
            [streak lineToPoint:SSIconBrushPoint(bristleOrigin, ux, uy, 11.0, off * 0.5 + 0.35)];
            [streak lineToPoint:SSIconBrushPoint(bristleOrigin, ux, uy, 2.0, off + 0.6)];
            [streak closePath];
            [streak fill];
        }
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.36 : 0.46)] setFill];
        NSBezierPath *bGloss =
            SSIconCapsule(SSIconBrushPoint(bristleOrigin, ux, uy, 3.0, 2.6),
                          SSIconBrushPoint(bristleOrigin, ux, uy, 9.5, 1.4), 1.1);
        [bGloss fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Blue paint drop (teardrop) for complementary rich colour. */
        NSPoint dc = NSMakePoint(x0 + 42.5, y0 + 14.0);
        NSBezierPath *drop = [NSBezierPath bezierPath];
        [drop moveToPoint:NSMakePoint(dc.x, dc.y + 11.5)];
        [drop curveToPoint:NSMakePoint(dc.x + 6.0, dc.y)
             controlPoint1:NSMakePoint(dc.x + 2.4, dc.y + 6.0)
             controlPoint2:NSMakePoint(dc.x + 6.0, dc.y + 3.0)];
        [drop curveToPoint:NSMakePoint(dc.x, dc.y - 6.0)
             controlPoint1:NSMakePoint(dc.x + 6.0, dc.y - 3.3)
             controlPoint2:NSMakePoint(dc.x + 3.3, dc.y - 6.0)];
        [drop curveToPoint:NSMakePoint(dc.x - 6.0, dc.y)
             controlPoint1:NSMakePoint(dc.x - 3.3, dc.y - 6.0)
             controlPoint2:NSMakePoint(dc.x - 6.0, dc.y - 3.3)];
        [drop curveToPoint:NSMakePoint(dc.x, dc.y + 11.5)
             controlPoint1:NSMakePoint(dc.x - 6.0, dc.y + 3.0)
             controlPoint2:NSMakePoint(dc.x - 2.4, dc.y + 6.0)];
        [drop closePath];
        NSColor *dropLight =
            dark ? SSIconRGB(0.62, 0.85, 1.0, 1.0) : SSIconRGB(0.36, 0.67, 0.94, 1.0);
        NSColor *dropDeep =
            dark ? SSIconRGB(0.14, 0.48, 0.78, 1.0) : SSIconRGB(0.10, 0.36, 0.66, 1.0);
        SSIconFillSolidGradient(drop, dropLight, dropDeep, -45.0);
        [NSGraphicsContext saveGraphicsState];
        [drop addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:0.65] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(dc.x - 3.6, dc.y + 0.8, 3.0, 4.2)] fill];
        [NSGraphicsContext restoreGraphicsState];
        break;
    }
    case SSIconKindPrivacy: {
        /* Emerald shield with bevel sheen and cream keyhole. */
        NSBezierPath *shield = [NSBezierPath bezierPath];
        [shield moveToPoint:NSMakePoint(x0 + 28.0, y0 + 51.0)];
        [shield curveToPoint:NSMakePoint(x0 + 48.0, y0 + 44.5)
               controlPoint1:NSMakePoint(x0 + 39.0, y0 + 50.0)
               controlPoint2:NSMakePoint(x0 + 45.0, y0 + 47.5)];
        [shield lineToPoint:NSMakePoint(x0 + 48.0, y0 + 28.5)];
        [shield curveToPoint:NSMakePoint(x0 + 28.0, y0 + 6.0)
               controlPoint1:NSMakePoint(x0 + 48.0, y0 + 19.0)
               controlPoint2:NSMakePoint(x0 + 36.0, y0 + 10.5)];
        [shield curveToPoint:NSMakePoint(x0 + 8.0, y0 + 28.5)
               controlPoint1:NSMakePoint(x0 + 20.0, y0 + 10.5)
               controlPoint2:NSMakePoint(x0 + 8.0, y0 + 19.0)];
        [shield lineToPoint:NSMakePoint(x0 + 8.0, y0 + 44.5)];
        [shield curveToPoint:NSMakePoint(x0 + 28.0, y0 + 51.0)
               controlPoint1:NSMakePoint(x0 + 11.0, y0 + 47.5)
               controlPoint2:NSMakePoint(x0 + 17.0, y0 + 50.0)];
        [shield closePath];
        SSIconFillBody(shield, base, box, dark);

        /* Inner rim highlight: a smaller shield tinted lighter along the top-left. */
        NSBezierPath *rim = [NSBezierPath bezierPath];
        [rim moveToPoint:NSMakePoint(x0 + 28.0, y0 + 47.5)];
        [rim curveToPoint:NSMakePoint(x0 + 44.5, y0 + 42.6)
            controlPoint1:NSMakePoint(x0 + 37.5, y0 + 46.8)
            controlPoint2:NSMakePoint(x0 + 42.2, y0 + 44.9)];
        [rim lineToPoint:NSMakePoint(x0 + 44.5, y0 + 29.2)];
        [rim curveToPoint:NSMakePoint(x0 + 28.0, y0 + 10.5)
            controlPoint1:NSMakePoint(x0 + 44.5, y0 + 21.0)
            controlPoint2:NSMakePoint(x0 + 34.5, y0 + 14.5)];
        [rim curveToPoint:NSMakePoint(x0 + 11.5, y0 + 29.2)
            controlPoint1:NSMakePoint(x0 + 22.0, y0 + 14.5)
            controlPoint2:NSMakePoint(x0 + 11.5, y0 + 21.0)];
        [rim lineToPoint:NSMakePoint(x0 + 11.5, y0 + 42.6)];
        [rim curveToPoint:NSMakePoint(x0 + 28.0, y0 + 47.5)
            controlPoint1:NSMakePoint(x0 + 14.0, y0 + 44.9)
            controlPoint2:NSMakePoint(x0 + 18.5, y0 + 46.8)];
        [rim closePath];
        [NSGraphicsContext saveGraphicsState];
        [shield addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.12 : 0.16)] setFill];
        [rim fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Keyhole with subtle drop shade for crispness on the bright shield. */
        NSBezierPath *keyHead =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 23.2, y0 + 29.6, 9.6, 9.6)];
        NSBezierPath *stem = [NSBezierPath bezierPath];
        [stem moveToPoint:NSMakePoint(x0 + 25.6, y0 + 30.4)];
        [stem lineToPoint:NSMakePoint(x0 + 30.4, y0 + 30.4)];
        [stem lineToPoint:NSMakePoint(x0 + 32.2, y0 + 17.5)];
        [stem lineToPoint:NSMakePoint(x0 + 23.8, y0 + 17.5)];
        [stem closePath];
        [[NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:(dark ? 0.34 : 0.26)] setFill];
        NSBezierPath *stemShadow = [stem copy];
        NSAffineTransform *down = [NSAffineTransform transform];
        [down translateXBy:0.0 yBy:-1.2];
        [stemShadow transformUsingAffineTransform:down];
        [stemShadow fill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 23.2, y0 + 28.4, 9.6, 9.6)] fill];
        NSColor *keyLight = SSIconRGB(1.0, 0.985, 0.94, 1.0);
        NSColor *keyDeep = SSIconRGB(0.89, 0.85, 0.72, 1.0);
        SSIconFillSolidGradient(stem, keyLight, keyDeep, -90.0);
        SSIconFillSolidGradient(keyHead, keyLight, keyDeep, -45.0);
        break;
    }
    case SSIconKindDisplays: {
        /* Indigo display with metallic bezel/stand and a bright landscape on
         * screen (sky, sun, layered hills) so it reads on dark surfaces. */
        NSColor *bezelLight =
            dark ? SSIconRGB(0.48, 0.55, 0.66, 1.0) : SSIconRGB(0.42, 0.49, 0.60, 1.0);
        NSColor *bezelDeep =
            dark ? SSIconRGB(0.16, 0.20, 0.27, 1.0) : SSIconRGB(0.12, 0.15, 0.21, 1.0);
        NSBezierPath *bezel =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 4.5, y0 + 16.0, 47.0, 36.0)
                                            xRadius:6.5
                                            yRadius:6.5];
        SSIconFillSolidGradient(bezel, bezelLight, bezelDeep, -45.0);
        NSRect screenRect = NSMakeRect(x0 + 7.6, y0 + 19.2, 40.8, 29.6);
        NSBezierPath *screen = [NSBezierPath bezierPathWithRoundedRect:screenRect
                                                               xRadius:3.8
                                                               yRadius:3.8];
        NSColor *skyTop = dark ? SSIconRGB(0.62, 0.86, 1.0, 1.0) : SSIconRGB(0.47, 0.77, 0.98, 1.0);
        NSColor *skyBottom =
            dark ? SSIconRGB(0.10, 0.38, 0.78, 1.0) : SSIconRGB(0.08, 0.29, 0.64, 1.0);
        SSIconFillSolidGradient(screen, skyTop, skyBottom, -90.0);
        [NSGraphicsContext saveGraphicsState];
        [screen addClip];
        /* Sun disc top-left with soft halo */
        [[NSColor colorWithSRGBRed:1 green:0.96 blue:0.80 alpha:0.34] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 11.0, y0 + 35.0, 15.0, 15.0)] fill];
        [[NSColor colorWithSRGBRed:1 green:0.97 blue:0.86 alpha:0.95] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 14.4, y0 + 38.2, 8.2, 8.2)] fill];
        /* Distant hill */
        NSBezierPath *hillFar = [NSBezierPath bezierPath];
        [hillFar moveToPoint:NSMakePoint(x0 + 7.0, y0 + 18.0)];
        [hillFar lineToPoint:NSMakePoint(x0 + 7.0, y0 + 28.0)];
        [hillFar curveToPoint:NSMakePoint(x0 + 29.0, y0 + 26.0)
                controlPoint1:NSMakePoint(x0 + 14.0, y0 + 31.5)
                controlPoint2:NSMakePoint(x0 + 21.0, y0 + 26.0)];
        [hillFar curveToPoint:NSMakePoint(x0 + 49.0, y0 + 28.5)
                controlPoint1:NSMakePoint(x0 + 36.0, y0 + 26.0)
                controlPoint2:NSMakePoint(x0 + 43.0, y0 + 31.0)];
        [hillFar lineToPoint:NSMakePoint(x0 + 49.0, y0 + 18.0)];
        [hillFar closePath];
        [[NSColor colorWithSRGBRed:(dark ? 0.24 : 0.16)
                             green:(dark ? 0.67 : 0.52)blue:(dark ? 0.60 : 0.46)alpha:1.0] setFill];
        [hillFar fill];
        /* Near hill */
        NSBezierPath *hillNear = [NSBezierPath bezierPath];
        [hillNear moveToPoint:NSMakePoint(x0 + 7.0, y0 + 18.0)];
        [hillNear lineToPoint:NSMakePoint(x0 + 7.0, y0 + 23.5)];
        [hillNear curveToPoint:NSMakePoint(x0 + 26.0, y0 + 22.5)
                 controlPoint1:NSMakePoint(x0 + 12.0, y0 + 26.5)
                 controlPoint2:NSMakePoint(x0 + 18.0, y0 + 22.5)];
        [hillNear curveToPoint:NSMakePoint(x0 + 49.0, y0 + 24.0)
                 controlPoint1:NSMakePoint(x0 + 34.0, y0 + 22.5)
                 controlPoint2:NSMakePoint(x0 + 42.0, y0 + 26.0)];
        [hillNear lineToPoint:NSMakePoint(x0 + 49.0, y0 + 18.0)];
        [hillNear closePath];
        [[NSColor colorWithSRGBRed:(dark ? 0.14 : 0.09)
                             green:(dark ? 0.46 : 0.32)blue:(dark ? 0.46 : 0.33)alpha:1.0] setFill];
        [hillNear fill];
        /* Diagonal glass sheen across upper-left */
        NSBezierPath *sheen = [NSBezierPath bezierPath];
        [sheen moveToPoint:NSMakePoint(x0 + 10.0, y0 + 49.0)];
        [sheen lineToPoint:NSMakePoint(x0 + 20.0, y0 + 49.0)];
        [sheen lineToPoint:NSMakePoint(x0 + 10.0, y0 + 33.0)];
        [sheen lineToPoint:NSMakePoint(x0 + 10.0, y0 + 40.0)];
        [sheen closePath];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:0.30] setFill];
        [sheen fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Stand neck + curved base in brushed metal. */
        NSColor *metalLight =
            dark ? SSIconRGB(0.86, 0.89, 0.93, 1.0) : SSIconRGB(0.78, 0.82, 0.87, 1.0);
        NSColor *metalDeep =
            dark ? SSIconRGB(0.42, 0.47, 0.55, 1.0) : SSIconRGB(0.36, 0.41, 0.49, 1.0);
        NSBezierPath *neck = [NSBezierPath bezierPath];
        [neck moveToPoint:NSMakePoint(x0 + 23.8, y0 + 16.4)];
        [neck lineToPoint:NSMakePoint(x0 + 32.2, y0 + 16.4)];
        [neck lineToPoint:NSMakePoint(x0 + 34.2, y0 + 9.6)];
        [neck lineToPoint:NSMakePoint(x0 + 21.8, y0 + 9.6)];
        [neck closePath];
        SSIconFillSolidGradient(neck, metalDeep, metalLight, -45.0);
        NSBezierPath *base =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 13.5, y0 + 5.0, 29.0, 5.6)
                                            xRadius:2.8
                                            yRadius:2.8];
        SSIconFillSolidGradient(base, metalLight, metalDeep, -45.0);
        [NSGraphicsContext saveGraphicsState];
        [base addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:0.45] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 16.0, y0 + 8.4, 18.0, 3.4)] fill];
        [NSGraphicsContext restoreGraphicsState];
        break;
    }
    case SSIconKindSound: {
        /* Warm coral speaker horn with depth driver and two sound-wave arcs. */
        NSBezierPath *horn = [NSBezierPath bezierPath];
        [horn moveToPoint:NSMakePoint(x0 + 7.0, y0 + 22.5)];
        [horn lineToPoint:NSMakePoint(x0 + 15.5, y0 + 22.5)];
        [horn curveToPoint:NSMakePoint(x0 + 29.0, y0 + 12.0)
             controlPoint1:NSMakePoint(x0 + 19.5, y0 + 22.5)
             controlPoint2:NSMakePoint(x0 + 24.5, y0 + 16.5)];
        [horn lineToPoint:NSMakePoint(x0 + 32.0, y0 + 9.5)];
        [horn curveToPoint:NSMakePoint(x0 + 34.5, y0 + 10.5)
             controlPoint1:NSMakePoint(x0 + 33.0, y0 + 8.5)
             controlPoint2:NSMakePoint(x0 + 34.5, y0 + 9.0)];
        [horn lineToPoint:NSMakePoint(x0 + 34.5, y0 + 45.5)];
        [horn curveToPoint:NSMakePoint(x0 + 32.0, y0 + 46.5)
             controlPoint1:NSMakePoint(x0 + 34.5, y0 + 47.0)
             controlPoint2:NSMakePoint(x0 + 33.0, y0 + 47.5)];
        [horn lineToPoint:NSMakePoint(x0 + 29.0, y0 + 44.0)];
        [horn curveToPoint:NSMakePoint(x0 + 15.5, y0 + 33.5)
             controlPoint1:NSMakePoint(x0 + 24.5, y0 + 39.5)
             controlPoint2:NSMakePoint(x0 + 19.5, y0 + 33.5)];
        [horn lineToPoint:NSMakePoint(x0 + 7.0, y0 + 33.5)];
        [horn curveToPoint:NSMakePoint(x0 + 5.0, y0 + 31.5)
             controlPoint1:NSMakePoint(x0 + 5.9, y0 + 33.5)
             controlPoint2:NSMakePoint(x0 + 5.0, y0 + 32.6)];
        [horn lineToPoint:NSMakePoint(x0 + 5.0, y0 + 24.5)];
        [horn curveToPoint:NSMakePoint(x0 + 7.0, y0 + 22.5)
             controlPoint1:NSMakePoint(x0 + 5.0, y0 + 23.4)
             controlPoint2:NSMakePoint(x0 + 5.9, y0 + 22.5)];
        [horn closePath];
        SSIconFillBody(horn, base, NSMakeRect(x0 + 4.0, y0 + 8.0, 32.0, 40.0), dark);
        /* Darker front bonnet ellipse gives the horn depth. */
        [NSGraphicsContext saveGraphicsState];
        [horn addClip];
        NSBezierPath *mouth =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 29.0, y0 + 9.5, 9.5, 37.0)];
        [SSIconMix(base, black, dark ? 0.44 : 0.52) setFill];
        [mouth fill];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.42 : 0.48)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 30.4, y0 + 25.0, 2.4, 14.0)] fill];
        [NSGraphicsContext restoreGraphicsState];

        /* Two filled wave arcs fanning right. */
        NSPoint wc = NSMakePoint(x0 + 33.0, y0 + 28.0);
        NSBezierPath *waves = [NSBezierPath bezierPath];
        SSIconPathAppendArcBand(waves, wc, 6.2, 9.2, -48.0, 48.0);
        SSIconPathAppendArcBand(waves, wc, 12.6, 15.8, -48.0, 48.0);
        SSIconFillSolidGradient(waves, SSIconMix(base, white, dark ? 0.46 : 0.36),
                                SSIconMix(base, SSIconRGB(0.55, 0.12, 0.08, 1.0), 0.28), -45.0);
        [NSGraphicsContext saveGraphicsState];
        [waves addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.36 : 0.42)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 32.0, y0 + 37.0, 18.0, 9.0)] fill];
        [NSGraphicsContext restoreGraphicsState];
        break;
    }
    case SSIconKindKeyboard: {
        /* Steel-blue keyboard slab with three beveled key rows + spacebar. */
        NSBezierPath *body =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 4.0, y0 + 14.0, 48.0, 29.0)
                                            xRadius:6.0
                                            yRadius:6.0];
        SSIconFillBody(body, base, NSMakeRect(x0 + 4.0, y0 + 14.0, 48.0, 29.0), dark);
        NSColor *keyTop =
            dark ? SSIconRGB(0.93, 0.95, 0.97, 1.0) : SSIconRGB(0.98, 0.97, 0.94, 1.0);
        NSColor *keyBottom =
            dark ? SSIconRGB(0.66, 0.72, 0.79, 1.0) : SSIconRGB(0.76, 0.80, 0.84, 1.0);
        NSColor *keyEdge = SSIconMix(base, black, dark ? 0.50 : 0.52);
        const CGFloat rowY[3] = {34.4, 28.2, 20.8};
        const CGFloat rowH[3] = {4.3, 4.3, 5.2};
        for (NSInteger row = 0; row < 3; row++) {
            if (row < 2) {
                const CGFloat keyW = 4.0, gap = 1.15;
                CGFloat startX = x0 + 28.0 - (8.0 * keyW + 7.0 * gap) * 0.5;
                for (NSInteger k = 0; k < 8; k++) {
                    NSRect kr = NSMakeRect(startX + (CGFloat)k * (keyW + gap), y0 + rowY[row], keyW,
                                           rowH[row]);
                    NSBezierPath *edge =
                        [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(kr, -0.4, -0.6)
                                                        xRadius:1.5
                                                        yRadius:1.5];
                    [keyEdge setFill];
                    [edge fill];
                    NSBezierPath *key = [NSBezierPath bezierPathWithRoundedRect:kr
                                                                        xRadius:1.1
                                                                        yRadius:1.1];
                    SSIconFillSolidGradient(key, keyTop, keyBottom, -90.0);
                }
            } else {
                const CGFloat keyW = 4.0, gap = 1.15;
                const CGFloat smallTotal = 3.0 * keyW + 2.0 * gap;
                const CGFloat spaceW = 9.0;
                const CGFloat total = smallTotal * 2.0 + spaceW + 2.0 * gap;
                CGFloat startX = x0 + 28.0 - total * 0.5;
                for (NSInteger side = 0; side < 2; side++) {
                    CGFloat sx = (side == 0) ? startX : (startX + total - smallTotal);
                    for (NSInteger k = 0; k < 3; k++) {
                        NSRect kr = NSMakeRect(sx + (CGFloat)k * (keyW + gap), y0 + rowY[row], keyW,
                                               rowH[row]);
                        NSBezierPath *edge =
                            [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(kr, -0.4, -0.6)
                                                            xRadius:1.5
                                                            yRadius:1.5];
                        [keyEdge setFill];
                        [edge fill];
                        NSBezierPath *key = [NSBezierPath bezierPathWithRoundedRect:kr
                                                                            xRadius:1.1
                                                                            yRadius:1.1];
                        SSIconFillSolidGradient(key, keyTop, keyBottom, -90.0);
                    }
                }
                NSRect sr =
                    NSMakeRect(startX + smallTotal + gap, y0 + rowY[row], spaceW, rowH[row]);
                NSBezierPath *edge =
                    [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(sr, -0.4, -0.6)
                                                    xRadius:1.5
                                                    yRadius:1.5];
                [keyEdge setFill];
                [edge fill];
                NSBezierPath *space = [NSBezierPath bezierPathWithRoundedRect:sr
                                                                      xRadius:1.1
                                                                      yRadius:1.1];
                SSIconFillSolidGradient(space, keyTop, keyBottom, -90.0);
            }
        }
        break;
    }
    case SSIconKindNetwork: {
        /* Jade Wi-Fi fan: gradient central dot + three filled arc bands. */
        NSPoint hub = NSMakePoint(x0 + 28.0, y0 + 10.8);
        NSBezierPath *dot =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(hub.x - 4.2, hub.y - 4.2, 8.4, 8.4)];
        SSIconFillSolidGradient(dot, light, deep, -45.0);
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.55 : 0.62)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(hub.x - 2.4, hub.y + 0.8, 2.6, 2.2)]
            fill];
        const CGFloat radii[3][2] = {{10.0, 14.4}, {19.5, 24.0}, {29.0, 33.5}};
        NSBezierPath *fan = [NSBezierPath bezierPath];
        for (NSInteger i = 0; i < 3; i++) {
            SSIconPathAppendArcBand(fan, hub, radii[i][0], radii[i][1], 40.0, 140.0);
        }
        NSColor *fanLight = SSIconMix(base, white, dark ? 0.52 : 0.42);
        NSColor *fanDeep = SSIconMix(base, black, dark ? 0.24 : 0.34);
        SSIconFillSolidGradient(fan, fanLight, fanDeep, -45.0);
        [NSGraphicsContext saveGraphicsState];
        [fan addClip];
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.26 : 0.34)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 8.0, y0 + 25.0, 24.0, 18.0)] fill];
        [[NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:(dark ? 0.24 : 0.16)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 27.0, y0 + 13.0, 26.0, 24.0)] fill];
        [NSGraphicsContext restoreGraphicsState];
        break;
    }
    case SSIconKindUsers: {
        /* Two olive figures: lighter rear person, richer foreground person,
         * both with lit shoulders and specular heads. */
        NSColor *rearBase = SSIconMix(base, SSIconRGB(0.82, 0.86, 0.72, 1.0), dark ? 0.45 : 0.38);
        NSColor *frontBase = base;

        NSBezierPath *rearHead =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 32.4, y0 + 31.0, 13.2, 13.2)];
        SSIconFillSolidGradient(rearHead, SSIconMix(rearBase, white, dark ? 0.46 : 0.36),
                                SSIconMix(rearBase, black, 0.22), -45.0);
        NSBezierPath *rearBust = [NSBezierPath bezierPath];
        [rearBust moveToPoint:NSMakePoint(x0 + 28.0, y0 + 20.0)];
        [rearBust curveToPoint:NSMakePoint(x0 + 39.0, y0 + 27.0)
                 controlPoint1:NSMakePoint(x0 + 30.0, y0 + 24.0)
                 controlPoint2:NSMakePoint(x0 + 34.0, y0 + 27.0)];
        [rearBust curveToPoint:NSMakePoint(x0 + 50.0, y0 + 20.0)
                 controlPoint1:NSMakePoint(x0 + 44.0, y0 + 27.0)
                 controlPoint2:NSMakePoint(x0 + 48.0, y0 + 24.0)];
        [rearBust lineToPoint:NSMakePoint(x0 + 50.0, y0 + 13.5)];
        [rearBust lineToPoint:NSMakePoint(x0 + 28.0, y0 + 13.5)];
        [rearBust closePath];
        SSIconFillBody(rearBust, rearBase, NSMakeRect(x0 + 28.0, y0 + 13.0, 22.0, 15.0), dark);

        NSBezierPath *frontHead =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 13.3, y0 + 25.0, 16.4, 16.4)];
        SSIconFillSolidGradient(frontHead, SSIconMix(frontBase, white, dark ? 0.50 : 0.40),
                                SSIconMix(frontBase, black, dark ? 0.20 : 0.32), -45.0);
        [[NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:(dark ? 0.44 : 0.50)] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 16.2, y0 + 35.4, 4.4, 4.0)] fill];
        NSBezierPath *frontBust = [NSBezierPath bezierPath];
        [frontBust moveToPoint:NSMakePoint(x0 + 7.0, y0 + 8.0)];
        [frontBust curveToPoint:NSMakePoint(x0 + 21.5, y0 + 20.8)
                  controlPoint1:NSMakePoint(x0 + 9.0, y0 + 15.0)
                  controlPoint2:NSMakePoint(x0 + 14.5, y0 + 20.8)];
        [frontBust curveToPoint:NSMakePoint(x0 + 36.0, y0 + 8.0)
                  controlPoint1:NSMakePoint(x0 + 28.5, y0 + 20.8)
                  controlPoint2:NSMakePoint(x0 + 34.0, y0 + 15.0)];
        [frontBust closePath];
        SSIconFillBody(frontBust, frontBase, NSMakeRect(x0 + 6.0, y0 + 7.0, 31.0, 15.0), dark);
        break;
    }
    case SSIconKindDock: {
        /* Rounded dock bar with three colored app icon tiles. */
        NSBezierPath *bar =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 5.0, y0 + 13.0, 46.0, 18.0)
                                            xRadius:6.0
                                            yRadius:6.0];
        SSIconFillBody(bar, base, NSMakeRect(x0 + 5.0, y0 + 13.0, 46.0, 18.0), dark);
        NSColor *tileColors[3] = {
            SSIconRGB(0.28, 0.56, 0.92, 1.0),
            SSIconRGB(0.95, 0.62, 0.22, 1.0),
            SSIconRGB(0.32, 0.78, 0.52, 1.0),
        };
        for (NSInteger i = 0; i < 3; i++) {
            NSRect tr = NSMakeRect(x0 + 10.5 + (CGFloat)i * 12.5, y0 + 19.0, 10.0, 10.0);
            NSBezierPath *tp = [NSBezierPath bezierPathWithRoundedRect:tr xRadius:2.5 yRadius:2.5];
            SSIconFillSolidGradient(tp, SSIconMix(tileColors[i], white, 0.28),
                                    SSIconMix(tileColors[i], black, 0.18), -45.0);
        }
        /* Subtle desktop backdrop band above the dock */
        NSBezierPath *screen =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 8.0, y0 + 34.0, 40.0, 13.0)
                                            xRadius:3.0
                                            yRadius:3.0];
        SSIconFillSolidGradient(screen, light, deep, -45.0);
        break;
    }
    case SSIconKindBattery: {
        /* Horizontal battery body + terminal nub + bright green charge fill. */
        NSBezierPath *body =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 6.0, y0 + 16.0, 40.0, 24.0)
                                            xRadius:5.0
                                            yRadius:5.0];
        SSIconFillBody(body, SSIconRGB(0.38, 0.42, 0.46, 1.0),
                       NSMakeRect(x0 + 6.0, y0 + 16.0, 40.0, 24.0), dark);
        NSBezierPath *nub =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 46.0, y0 + 23.0, 4.5, 10.0)
                                            xRadius:2.0
                                            yRadius:2.0];
        SSIconFillSolidGradient(nub, SSIconRGB(0.68, 0.72, 0.76, 1.0),
                                SSIconRGB(0.38, 0.42, 0.46, 1.0), -45.0);
        NSBezierPath *inner =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 9.5, y0 + 19.5, 33.0, 17.0)
                                            xRadius:3.0
                                            yRadius:3.0];
        [SSIconRGB(0.14, 0.16, 0.18, 1.0) setFill];
        [inner fill];
        NSBezierPath *charge =
            [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x0 + 11.0, y0 + 21.0, 24.0, 14.0)
                                            xRadius:2.2
                                            yRadius:2.2];
        SSIconFillSolidGradient(charge, SSIconMix(base, white, dark ? 0.36 : 0.28),
                                SSIconMix(base, black, dark ? 0.18 : 0.22), -45.0);
        break;
    }
    case SSIconKindDateTime: {
        /* Analog clock bezel, light face, filled hour & minute hands, center dot. */
        NSBezierPath *bezel =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 6.0, y0 + 6.0, 44.0, 44.0)];
        SSIconFillBody(bezel, base, NSMakeRect(x0 + 6.0, y0 + 6.0, 44.0, 44.0), dark);
        NSBezierPath *face =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x0 + 10.5, y0 + 10.5, 35.0, 35.0)];
        SSIconFillSolidGradient(face, SSIconRGB(0.98, 0.98, 0.99, 1.0),
                                SSIconRGB(0.84, 0.87, 0.91, 1.0), -45.0);
        NSPoint c = NSMakePoint(x0 + 28.0, y0 + 28.0);
        NSBezierPath *hourHand =
            SSIconCapsule(c, NSMakePoint(c.x - 6.5, c.y + 7.5), 1.9);
        [SSIconRGB(0.16, 0.19, 0.24, 1.0) setFill];
        [hourHand fill];
        NSBezierPath *minHand =
            SSIconCapsule(c, NSMakePoint(c.x + 9.0, c.y + 9.0), 1.4);
        [SSIconRGB(0.16, 0.19, 0.24, 1.0) setFill];
        [minHand fill];
        NSBezierPath *secHand =
            SSIconCapsule(c, NSMakePoint(c.x + 2.0, c.y - 11.0), 0.9);
        [SSIconRGB(0.86, 0.22, 0.22, 1.0) setFill];
        [secHand fill];
        NSBezierPath *hub =
            [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 2.6, c.y - 2.6, 5.2, 5.2)];
        [SSIconRGB(0.16, 0.19, 0.24, 1.0) setFill];
        [hub fill];
        break;
    }
    }
}

/* ---- Tile ---- */

static NSArray<NSString *> *SSWrapTileTitle(NSString *title, NSDictionary *attrs, CGFloat maxW) {
    if (title.length == 0)
        return @[];
    if ([title sizeWithAttributes:attrs].width <= maxW)
        return @[ title ];
    NSArray<NSString *> *words = [title componentsSeparatedByString:@" "];
    if (words.count > 1) {
        NSString *best1 = nil, *best2 = nil;
        CGFloat bestMax = 1e9;
        for (NSUInteger i = 1; i < words.count; i++) {
            NSString *l1 =
                [[words subarrayWithRange:NSMakeRange(0, i)] componentsJoinedByString:@" "];
            NSString *l2 = [[words subarrayWithRange:NSMakeRange(i, words.count - i)]
                componentsJoinedByString:@" "];
            CGFloat w1 = [l1 sizeWithAttributes:attrs].width;
            CGFloat w2 = [l2 sizeWithAttributes:attrs].width;
            if (w1 > maxW || w2 > maxW)
                continue;
            CGFloat mx = MAX(w1, w2);
            if (mx < bestMax) {
                bestMax = mx;
                best1 = l1;
                best2 = l2;
            }
        }
        if (best1 && best2)
            return @[ best1, best2 ];
    }
    /* Single unbreakable word too long: truncate once with an ellipsis. */
    NSMutableString *trunc = [title mutableCopy];
    while ([trunc length] > 1 &&
           [[trunc stringByAppendingString:@"…"] sizeWithAttributes:attrs].width > maxW) {
        [trunc deleteCharactersInRange:NSMakeRange(trunc.length - 1, 1)];
    }
    return @[ [trunc stringByAppendingString:@"…"] ];
}

@implementation SSGridTileView {
    NSString *_ssAccessibilityLabel;
}

@synthesize accessibilityLabel = _ssAccessibilityLabel;

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    if (self.focused) {
        /* Filled even-odd ring (EdenOS stroke of rounded paths is unreliable). */
        NSRect outer = NSInsetRect(b, 2.0, 3.0);
        NSRect inner = NSInsetRect(outer, HM_SS_FOCUS_RING_PT, HM_SS_FOCUS_RING_PT);
        NSBezierPath *ring = [NSBezierPath bezierPathWithRoundedRect:outer
                                                             xRadius:HM_CORNER_RADIUS_CONTROL_PT
                                                             yRadius:HM_CORNER_RADIUS_CONTROL_PT];
        NSBezierPath *hole = [NSBezierPath
            bezierPathWithRoundedRect:inner
                              xRadius:HM_CORNER_RADIUS_CONTROL_PT - HM_SS_FOCUS_RING_PT
                              yRadius:HM_CORNER_RADIUS_CONTROL_PT - HM_SS_FOCUS_RING_PT];
        [ring appendBezierPath:hole];
        [ring setWindingRule:NSEvenOddWindingRule];
        [[NSColor controlAccentColor] setFill];
        [ring fill];
    }

    if (self.dimmed) {
        /* Composite the tile at 25% via an offscreen rep (NSGraphicsContext on
         * EdenOS has no -setAlpha:; lockFocus keeps this portable to both SDKs). */
        NSRect b = [self bounds];
        NSImage *rep = [[NSImage alloc] initWithSize:b.size];
        [rep lockFocus];
        [self drawIconAndTitleInRect:NSMakeRect(0.0, 0.0, b.size.width, b.size.height)];
        [rep unlockFocus];
        [rep drawInRect:b
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:0.25];
    } else {
        [self drawIconAndTitleInRect:[self bounds]];
    }
}

- (void)drawIconAndTitleInRect:(NSRect)b {
    CGFloat iconSize = HM_SS_TILE_ICON_PT;
    /* Tiles are y-up: icon sits in the top band, wrapped label underneath. */
    CGFloat iconY = NSMaxY(b) - HM_SS_TILE_ICON_TOP_PT - iconSize;
    NSRect iconRect =
        NSMakeRect(floor(NSMidX(b) - iconSize * 0.5), floor(iconY), iconSize, iconSize);
    SSDrawSettingsIcon(iconRect, self.iconKind, self.iconTint);

    NSString *t = self.title ?: @"";
    NSDictionary *attrs = @{
        NSFontAttributeName : SSUIFont(11.0, NSFontWeightMedium),
        NSForegroundColorAttributeName : [NSColor labelColor]
    };
    NSArray<NSString *> *lines = SSWrapTileTitle(t, attrs, b.size.width - 2.0);
    CGFloat lineH = HM_SS_TILE_TITLE_LINE_H_PT;
    NSRect labelBox = NSMakeRect(NSMinX(b), NSMinY(b) + 7.0, b.size.width, 34.0);
    /* Top-align the first line on every tile, as Mavericks does; a second line
       sits directly beneath it instead of shifting single-line labels down. */
    CGFloat firstLineY = floor(NSMaxY(labelBox) - lineH - 4.0);
    for (NSUInteger i = 0; i < lines.count; i++) {
        NSString *line = lines[i];
        NSSize sz = [line sizeWithAttributes:attrs];
        CGFloat x = floor(NSMidX(labelBox) - sz.width * 0.5);
        CGFloat y = firstLineY - (CGFloat)i * lineH;
        [line drawAtPoint:NSMakePoint(x, y) withAttributes:attrs];
    }
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    /* The action can trigger a synchronous pane rebuild that removes and
     * releases this view; keep it alive for the rest of mouseDown:. */
    __attribute__((objc_precise_lifetime)) __typeof(self) keepAlive = self;
    (void)keepAlive;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ---- Grid ---- */

@interface SSGridView () {
    NSMutableArray<SSGridTileView *> *_tiles; /* reading order */
    NSMutableArray<NSMutableArray<SSGridTileView *> *> *_groups;
    SSGridTileView *_focusedTile;
    SSAlignedLabelView *_noResultsLabel;
    CGFloat _columnOriginX;
    BOOL _showsNoResults;
}
@end

@implementation SSGridView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _tiles = [NSMutableArray array];
        _groups = [NSMutableArray array];
        _columnOriginX = 0.0;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isOpaque {
    return NO;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSUInteger bands = MAX(self.groupTitles.count, _groups.count);

    /* Alternating band tints span the full grid width; no visible group names. */
    for (NSUInteger g = 0; g < bands; g++) {
        NSColor *tint = [SSTheme gridBandBackgroundColorAtIndex:g];
        [tint setFill];
        NSRectFill(
            NSMakeRect(0.0, hm_ss_band_y_pt((unsigned)g), b.size.width, HM_SS_GRID_BAND_H_PT));
    }

    /* Thin hairlines between bands, spanning the full view width. */
    [[NSColor separatorColor] setFill];
    for (NSUInteger g = 0; g + 1 < bands; g++) {
        CGFloat y = hm_ss_band_y_pt((unsigned)(g + 1)) - HM_SS_GRID_HAIRLINE_PT;
        NSRectFill(NSMakeRect(0.0, floor(y), b.size.width, HM_SS_GRID_HAIRLINE_PT));
    }
}

- (NSUInteger)groupCount {
    return self.groupTitles.count;
}

- (void)addTile:(SSGridTileView *)tile group:(NSUInteger)groupIndex slot:(NSUInteger)slotIndex {
    while (_groups.count <= groupIndex) {
        [_groups addObject:[NSMutableArray array]];
    }
    [_groups[groupIndex] addObject:tile];
    [_tiles addObject:tile];
    /* Group names stay available to assistive tech even though the bands no
       longer paint visible headings. */
    NSString *groupName =
        (groupIndex < self.groupTitles.count) ? self.groupTitles[groupIndex] : @"";
    tile.accessibilityLabel = groupName.length
                                  ? [NSString stringWithFormat:@"%@, %@", groupName, tile.title]
                                  : (tile.title ?: @"");
    if ([tile respondsToSelector:@selector(setAccessibilityRoleDescription:)]) {
        [tile setAccessibilityRoleDescription:@"settings page"];
    }
    [self addSubview:tile];
    [self layoutTilesForWidth:[self bounds].size.width];
    (void)slotIndex;
}

- (NSArray<SSGridTileView *> *)tiles {
    return [_tiles copy];
}

- (NSArray<SSGridTileView *> *)tilesInGroup:(NSUInteger)groupIndex {
    return (groupIndex < _groups.count) ? [_groups[groupIndex] copy] : @[];
}

- (NSUInteger)groupIndexOfTile:(SSGridTileView *)tile {
    for (NSUInteger g = 0; g < _groups.count; g++) {
        if ([_groups[g] containsObject:tile]) {
            return g;
        }
    }
    return NSUIntegerMax;
}

- (void)layoutTilesForWidth:(CGFloat)width {
    _columnOriginX = (width > HM_SS_WIN_WIDTH_PT) ? floor((width - HM_SS_WIN_WIDTH_PT) * 0.5) : 0.0;
    for (NSUInteger g = 0; g < _groups.count; g++) {
        NSArray<SSGridTileView *> *group = _groups[g];
        for (NSUInteger s = 0; s < group.count; s++) {
            NSRect f = NSMakeRect(_columnOriginX + hm_ss_tile_x_pt((unsigned)s),
                                  hm_ss_tile_y_pt((unsigned)g), HM_SS_TILE_W_PT, HM_SS_TILE_H_PT);
            [group[s] setFrame:f];
        }
    }
    if (_noResultsLabel) {
        NSRect nf = NSMakeRect(_columnOriginX, 0.0, HM_SS_WIN_WIDTH_PT, [self bounds].size.height);
        [_noResultsLabel setFrame:nf];
    }
    [self setNeedsDisplay:YES];
}

- (void)setTilesDimmed:(BOOL)dimmed exceptIdentifiers:(NSSet<NSString *> *)matchedIDs {
    for (SSGridTileView *tile in _tiles) {
        BOOL match = (matchedIDs == nil || [matchedIDs containsObject:tile.paneIdentifier]);
        tile.dimmed = (dimmed && !match);
        [tile setNeedsDisplay:YES];
    }
}

- (SSGridTileView *)focusedTile {
    return _focusedTile;
}

- (void)clearFocus {
    SSGridTileView *prev = _focusedTile;
    _focusedTile = nil;
    if (prev) {
        prev.focused = NO;
        [prev setNeedsDisplay:YES];
    }
}

- (void)setFocusedInternal:(SSGridTileView *)tile {
    if (_focusedTile == tile) {
        return;
    }
    [self clearFocus];
    _focusedTile = tile;
    if (tile) {
        tile.focused = YES;
        [tile setNeedsDisplay:YES];
    }
}

- (SSGridTileView *)firstNonDimmedTile {
    for (SSGridTileView *tile in _tiles) {
        if (!tile.dimmed) {
            return tile;
        }
    }
    return nil;
}

- (void)moveFocusFromTile:(SSGridTileView *)origin
              groupOffset:(NSInteger)groupOffset
                  lateral:(NSInteger)lateralSteps {
    if ([self tiles].count == 0) {
        return;
    }
    if (!_focusedTile) {
        SSGridTileView *first = [self firstNonDimmedTile] ?: _tiles[0];
        [self setFocusedInternal:first];
        return;
    }
    NSUInteger group = [self groupIndexOfTile:_focusedTile];
    if (groupOffset != 0) {
        /* Vertical: nearest tile in the next/previous band by x distance. */
        NSInteger targetGroup = (NSInteger)group + groupOffset;
        if (targetGroup < 0 || (NSUInteger)targetGroup >= _groups.count) {
            return;
        }
        NSArray<SSGridTileView *> *band = _groups[(NSUInteger)targetGroup];
        CGFloat x = NSMidX(_focusedTile.frame);
        SSGridTileView *best = nil;
        CGFloat bestDist = 1e9;
        for (SSGridTileView *tile in band) {
            if (tile.dimmed) {
                continue;
            }
            CGFloat dist = fabs(NSMidX(tile.frame) - x);
            if (dist < bestDist) {
                bestDist = dist;
                best = tile;
            }
        }
        if (best) {
            [self setFocusedInternal:best];
        } else {
            /* Next band has fewer columns (3/3/1/1): pick nearest column. */
            CGFloat bestDist2 = 1e9;
            for (SSGridTileView *tile in band) {
                CGFloat dist = fabs(NSMidX(tile.frame) - x);
                if (dist < bestDist2) {
                    bestDist2 = dist;
                    best = tile;
                }
            }
            if (best) {
                [self setFocusedInternal:best];
            }
        }
        return;
    }
    /* Lateral: step |lateralSteps| times within the same band, skipping dimmed tiles. */
    NSArray<SSGridTileView *> *band = _groups[group];
    NSInteger idx = (NSInteger)[band indexOfObject:_focusedTile];
    NSInteger step = (lateralSteps > 0) ? 1 : -1;
    NSInteger remaining = (lateralSteps > 0) ? lateralSteps : -lateralSteps;
    NSInteger target = idx;
    while (remaining-- > 0) {
        target += step;
        while (target >= 0 && (NSUInteger)target < band.count && band[(NSUInteger)target].dimmed) {
            target += step;
        }
        if (target < 0 || (NSUInteger)target >= band.count)
            return;
    }
    if (target != idx) {
        [self setFocusedInternal:band[(NSUInteger)target]];
    }
}

- (void)setShowsNoResults:(BOOL)show {
    _showsNoResults = show;
    if (show && !_noResultsLabel) {
        _noResultsLabel = [[SSAlignedLabelView alloc]
            initWithFrame:NSMakeRect(_columnOriginX, 0.0, HM_SS_WIN_WIDTH_PT,
                                     [self bounds].size.height)];
        _noResultsLabel.text = @"No matching settings";
        _noResultsLabel.font = SSUIFont(14.0, NSFontWeightMedium);
        _noResultsLabel.textColor = [NSColor secondaryLabelColor];
        _noResultsLabel.alignMode = 1;
        [self addSubview:_noResultsLabel];
    } else if (!show && _noResultsLabel) {
        [_noResultsLabel removeFromSuperview];
        _noResultsLabel = nil;
    }
    if (_noResultsLabel) {
        _noResultsLabel.hidden = !show;
    }
}

@end
