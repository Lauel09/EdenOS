/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSSwitch.m - Modern macOS pill toggle switch control for EdenOS AppKit
 */

#import <sys/param.h>
#import <AppKit/NSSwitch.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSWindow.h>
#import <ApplicationServices/ApplicationServices.h>
#import <CoreUI/HarmonyTheme.h>

static BOOL _edenSwitchIsDarkAppearance(void) {
    NSAppearance *app = [NSAppearance currentDrawingAppearance];
    CUIHarmonyAppearance code = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                    : CUIHarmonyAppearanceLight;
    return (code == CUIHarmonyAppearanceDark || code == CUIHarmonyAppearanceHighContrastDark);
}

@implementation NSSwitch

- (id)initWithFrame:(NSRect)frame {
    if ((self = [super initWithFrame:frame])) {
        _state = NSOffState;
        _isHighlighted = NO;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    if ((self = [super initWithCoder:coder])) {
        _state = NSOffState;
        _isHighlighted = NO;
        if ([coder allowsKeyedCoding] && [coder containsValueForKey:@"NSState"]) {
            _state = [coder decodeIntegerForKey:@"NSState"];
        }
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (NSSize)intrinsicContentSize {
    return NSMakeSize(54.0, 24.0);
}

- (NSInteger)state {
    return _state;
}

- (void)setState:(NSInteger)state {
    NSInteger normalized = (state != 0) ? NSOnState : NSOffState;
    if (_state != normalized) {
        _state = normalized;
        [self setNeedsDisplay:YES];
    }
}

- (int)intValue {
    return (int)_state;
}

- (void)setIntValue:(int)value {
    [self setState:value];
}

- (NSInteger)integerValue {
    return _state;
}

- (void)setIntegerValue:(NSInteger)value {
    [self setState:value];
}

- (void)performClick:(id)sender {
    if (![self isEnabled])
        return;
    [[self retain] autorelease];
    [self setState:(_state == NSOnState) ? NSOffState : NSOnState];
    [self sendAction:[self action] to:[self target]];
}

- (void)mouseDown:(NSEvent *)event {
    if (![self isEnabled])
        return;

    [[self retain] autorelease];
    _isHighlighted = YES;
    [self setNeedsDisplay:YES];

    BOOL inside = YES;
    NSEvent *curr = event;
    while ([curr type] != NSLeftMouseUp) {
        NSPoint pt = [self convertPoint:[curr locationInWindow] fromView:nil];
        BOOL nowInside = NSPointInRect(pt, [self bounds]);
        if (nowInside != inside) {
            inside = nowInside;
            _isHighlighted = inside;
            [self setNeedsDisplay:YES];
        }
        curr = [[self window] nextEventMatchingMask:(NSLeftMouseDraggedMask | NSLeftMouseUpMask)];
        if (curr == nil)
            break;
    }

    _isHighlighted = NO;
    if (inside) {
        [self setState:(_state == NSOnState) ? NSOffState : NSOnState];
        [self sendAction:[self action] to:[self target]];
    } else {
        [self setNeedsDisplay:YES];
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    NSRect b = [self bounds];
    CGFloat trackW = MIN(b.size.width, 54.0);
    CGFloat trackH = MIN(b.size.height, 24.0);
    if (trackW <= 0.0 || trackH <= 0.0)
        return;

    NSRect trackRect = NSMakeRect(
        floor(b.origin.x + (b.size.width - trackW) * 0.5),
        floor(b.origin.y + (b.size.height - trackH) * 0.5),
        floor(trackW),
        floor(trackH)
    );
    CGFloat radius = trackRect.size.height * 0.5;
    BOOL isOn = (_state == NSOnState);
    BOOL dark = _edenSwitchIsDarkAppearance();
    BOOL enabled = [self isEnabled];
    CGFloat alphaMult = enabled ? 1.0 : 0.45;

    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    CGContextSaveGState(ctx);

    NSHarmonyControlTheme ct;
    [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];

    NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:trackRect
                                                              xRadius:radius
                                                              yRadius:radius];

    /* Designed Classic Mavericks look for NSSwitch (NSSwitch arrived in macOS 10.15):
     * glossy Aqua blue track when ON, inset metallic track when OFF, raised silver thumb. */
    if (ct.buttonClassic) {
        CGContextSaveGState(ctx);
        [trackPath addClip];
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        const CGFloat *tTop = isOn ? ct.buttonAccentTop : ct.switchOffTop;
        const CGFloat *tBot = isOn ? ct.buttonAccentBottom : ct.switchOffBottom;
        CGFloat comps[8] = {
            tTop[0], tTop[1], tTop[2], tTop[3] * alphaMult,
            tBot[0], tBot[1], tBot[2], tBot[3] * alphaMult
        };
        CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
        CGContextDrawLinearGradient(ctx, grad,
                                    CGPointMake(NSMidX(trackRect), NSMinY(trackRect)),
                                    CGPointMake(NSMidX(trackRect), NSMaxY(trackRect)), 0);
        CGGradientRelease(grad);
        CGColorSpaceRelease(cs);
        CGContextRestoreGState(ctx);

        const CGFloat *bCol = isOn ? ct.buttonAccentBorder : ct.buttonBorder;
        [[NSColor colorWithSRGBRed:bCol[0] green:bCol[1] blue:bCol[2] alpha:bCol[3] * alphaMult] setStroke];
        [trackPath setLineWidth:1.0];
        [trackPath stroke];
    } else if (isOn) {
        NSColor *accent = [[NSColor controlAccentColor] colorWithAlphaComponent:alphaMult];
        [accent setFill];
        [trackPath fill];

        /* Subtle top inner specular sheen */
        NSRect sheenRect = NSInsetRect(trackRect, 1.0, 1.0);
        sheenRect.size.height = floor(sheenRect.size.height * 0.5);
        NSBezierPath *sheenPath = [NSBezierPath bezierPathWithRoundedRect:sheenRect
                                                                  xRadius:sheenRect.size.height * 0.5
                                                                  yRadius:sheenRect.size.height * 0.5];
        [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:(dark ? 0.14 : 0.16) * alphaMult] setFill];
        [sheenPath fill];

        /* Subtle outer hairline border */
        [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.22 : 0.12) * alphaMult] setStroke];
        [trackPath setLineWidth:0.75];
        [trackPath stroke];
    } else {
        NSColor *offFill = [[NSColor unemphasizedSelectedContentBackgroundColor] colorWithAlphaComponent:0.55 * alphaMult];
        [offFill setFill];
        [trackPath fill];

        NSColor *offBorder = [[NSColor separatorColor] colorWithAlphaComponent:alphaMult];
        [offBorder setStroke];
        [trackPath setLineWidth:(CGFloat)MAX(ct.borderWidth, 0.75)];
        [trackPath stroke];
    }

    /* Circular thumb with subtle horizontal stretch when pressed */
    CGFloat inset = 2.0;
    CGFloat thumbD = trackRect.size.height - inset * 2.0;
    CGFloat thumbW = _isHighlighted ? (thumbD + 3.0) : thumbD;
    CGFloat thumbX = isOn
        ? (NSMaxX(trackRect) - inset - thumbW)
        : (NSMinX(trackRect) + inset);
    CGFloat thumbY = NSMinY(trackRect) + inset;
    NSRect thumbRect = NSMakeRect(thumbX, thumbY, thumbW, thumbD);
    CGFloat thumbR = thumbD * 0.5;

    /* Soft contact shadow beneath thumb */
    NSRect shadowRect1 = NSOffsetRect(thumbRect, 0.0, 1.0);
    NSBezierPath *shadow1 = [NSBezierPath bezierPathWithRoundedRect:shadowRect1 xRadius:thumbR yRadius:thumbR];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.36 : 0.22) * alphaMult] setFill];
    [shadow1 fill];

    NSRect shadowRect2 = NSInsetRect(NSOffsetRect(thumbRect, 0.0, 1.5), -0.5, -0.5);
    NSBezierPath *shadow2 = [NSBezierPath bezierPathWithRoundedRect:shadowRect2 xRadius:thumbR + 0.5 yRadius:thumbR + 0.5];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.18 : 0.10) * alphaMult] setFill];
    [shadow2 fill];

    NSBezierPath *thumbPath = [NSBezierPath bezierPathWithRoundedRect:thumbRect
                                                              xRadius:thumbR
                                                              yRadius:thumbR];
    if (ct.buttonClassic) {
        CGContextSaveGState(ctx);
        [thumbPath addClip];
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[8] = {
            ct.switchThumbTop[0], ct.switchThumbTop[1], ct.switchThumbTop[2], ct.switchThumbTop[3] * alphaMult,
            ct.switchThumbBottom[0], ct.switchThumbBottom[1], ct.switchThumbBottom[2], ct.switchThumbBottom[3] * alphaMult
        };
        CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
        CGContextDrawLinearGradient(ctx, grad,
                                    CGPointMake(NSMidX(thumbRect), NSMinY(thumbRect)),
                                    CGPointMake(NSMidX(thumbRect), NSMaxY(thumbRect)), 0);
        CGGradientRelease(grad);
        CGColorSpaceRelease(cs);
        CGContextRestoreGState(ctx);

        [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                              blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3] * alphaMult] setStroke];
        [thumbPath setLineWidth:0.75];
        [thumbPath stroke];
    } else {
        [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:alphaMult] setFill];
        [thumbPath fill];

        [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.20 : 0.10) * alphaMult] setStroke];
        [thumbPath setLineWidth:0.5];
        [thumbPath stroke];
    }

    CGContextRestoreGState(ctx);
}

@end
