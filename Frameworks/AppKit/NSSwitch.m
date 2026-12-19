/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSSwitch.m - Modern macOS pill toggle switch control for EdenOS AppKit
 */

#import <sys/param.h>
#import <AppKit/NSSwitch.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSWindow.h>
#import <ApplicationServices/ApplicationServices.h>

static BOOL _edenSwitchIsDarkAppearance(void) {
    Class cls = NSClassFromString(@"NSAppearance");
    if (cls != Nil) {
        id app = nil;
        if ([cls respondsToSelector:@selector(currentDrawingAppearance)])
            app = [cls performSelector:@selector(currentDrawingAppearance)];
        if (app == nil && [cls respondsToSelector:@selector(currentAppearance)])
            app = [cls performSelector:@selector(currentAppearance)];
        if (app != nil && [app respondsToSelector:@selector(name)]) {
            NSString *name = [app performSelector:@selector(name)];
            if (name != nil && [name rangeOfString:@"Dark"].location != NSNotFound)
                return YES;
        }
    }
    return NO;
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
    return NSMakeSize(38.0, 22.0);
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
    [self setState:(_state == NSOnState) ? NSOffState : NSOnState];
    [self sendAction:[self action] to:[self target]];
}

- (void)mouseDown:(NSEvent *)event {
    if (![self isEnabled])
        return;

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
    CGFloat trackW = MIN(b.size.width - 2.0, 38.0);
    CGFloat trackH = MIN(b.size.height - 2.0, 22.0);
    if (trackW < 24.0) trackW = b.size.width - 2.0;
    if (trackH < 14.0) trackH = b.size.height - 2.0;
    if (trackW <= 0.0 || trackH <= 0.0)
        return;

    NSRect trackRect = NSMakeRect(
        floor(b.origin.x + (b.size.width - trackW) * 0.5) + 0.5,
        floor(b.origin.y + (b.size.height - trackH) * 0.5) + 0.5,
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

    NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:trackRect
                                                              xRadius:radius
                                                              yRadius:radius];

    if (isOn) {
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
        NSColor *offFill = dark
            ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.16 * alphaMult]
            : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.11 * alphaMult];
        [offFill setFill];
        [trackPath fill];

        /* Subtle top inner recess shadow */
        NSColor *offBorder = dark
            ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.16 * alphaMult]
            : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.16 * alphaMult];
        [offBorder setStroke];
        [trackPath setLineWidth:0.75];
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

    /* Crisp white thumb fill + subtle hairline rim */
    NSBezierPath *thumbPath = [NSBezierPath bezierPathWithRoundedRect:thumbRect
                                                              xRadius:thumbR
                                                              yRadius:thumbR];
    [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:alphaMult] setFill];
    [thumbPath fill];

    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:(dark ? 0.20 : 0.10) * alphaMult] setStroke];
    [thumbPath setLineWidth:0.5];
    [thumbPath stroke];

    CGContextRestoreGState(ctx);
}

@end
