/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSVisualEffectView.m — Real SkyLight-backed vibrancy & backdrop material view
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSVisualEffectView.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Private.h>
#import <QuartzCore/CALayer.h>
#import <SkyLight/SkyLight.h>
#import <math.h>

@interface NSVisualEffectView (EdenInternal)
- (BOOL)_isEffectivelyActive;
- (BOOL)_isDarkEffectiveAppearance;
- (void)_resolveSkyLightMaterial:(int32_t *)outMaterial
                      appearance:(int32_t *)outAppearance
                      blurRadius:(float *)outBlur
                    cornerRadius:(float *)outCorner
                     tintOpacity:(float *)outTint;
@end

@implementation NSVisualEffectView

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _material = NSVisualEffectMaterialAppearanceBased;
        _blendingMode = NSVisualEffectBlendingModeBehindWindow;
        _state = NSVisualEffectStateFollowsWindowActiveState;
        _maskImage = nil;
        _emphasized = NO;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _material = NSVisualEffectMaterialAppearanceBased;
        _blendingMode = NSVisualEffectBlendingModeBehindWindow;
        _state = NSVisualEffectStateFollowsWindowActiveState;
        _maskImage = nil;
        _emphasized = NO;
        if ([coder allowsKeyedCoding]) {
            if ([coder containsValueForKey:@"NSVisualEffectViewMaterial"])
                _material = [coder decodeIntegerForKey:@"NSVisualEffectViewMaterial"];
            if ([coder containsValueForKey:@"NSVisualEffectViewBlendingMode"])
                _blendingMode = [coder decodeIntegerForKey:@"NSVisualEffectViewBlendingMode"];
            if ([coder containsValueForKey:@"NSVisualEffectViewState"])
                _state = [coder decodeIntegerForKey:@"NSVisualEffectViewState"];
            if ([coder containsValueForKey:@"NSVisualEffectViewEmphasized"])
                _emphasized = [coder decodeBoolForKey:@"NSVisualEffectViewEmphasized"];
        }
    }
    return self;
}

- (void)dealloc {
    [_maskImage release];
    _maskImage = nil;
    [super dealloc];
}

#pragma mark - Properties

- (NSVisualEffectMaterial)material {
    return _material;
}

- (void)setMaterial:(NSVisualEffectMaterial)material {
    if (_material != material) {
        _material = material;
        [[self window] _updateVisualEffectBackdrop];
        [self setNeedsDisplay:YES];
    }
}

- (NSVisualEffectBlendingMode)blendingMode {
    return _blendingMode;
}

- (void)setBlendingMode:(NSVisualEffectBlendingMode)blendingMode {
    if (_blendingMode != blendingMode) {
        _blendingMode = blendingMode;
        [[self window] _updateVisualEffectBackdrop];
        [self setNeedsDisplay:YES];
    }
}

- (NSVisualEffectState)state {
    return _state;
}

- (void)setState:(NSVisualEffectState)state {
    if (_state != state) {
        _state = state;
        [[self window] _updateVisualEffectBackdrop];
        [self setNeedsDisplay:YES];
    }
}

- (NSImage *)maskImage {
    return _maskImage;
}

- (void)setMaskImage:(NSImage *)maskImage {
    if (_maskImage != maskImage) {
        [_maskImage release];
        _maskImage = [maskImage retain];
        [[self window] _updateVisualEffectBackdrop];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isEmphasized {
    return _emphasized;
}

- (void)setEmphasized:(BOOL)emphasized {
    BOOL flag = emphasized ? YES : NO;
    if (_emphasized != flag) {
        _emphasized = flag;
        [[self window] _updateVisualEffectBackdrop];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)allowsVibrancy {
    return YES;
}

- (BOOL)isOpaque {
    if (_blendingMode == NSVisualEffectBlendingModeWithinWindow) {
        return NO;
    }
    if ([self _isEffectivelyActive]) {
        return NO;
    }
    return YES;
}

- (BOOL)_isDarkEffectiveAppearance {
    if (_material == NSVisualEffectMaterialDark ||
        _material == NSVisualEffectMaterialUltraDark) {
        return YES;
    }
    if (_material == NSVisualEffectMaterialLight ||
        _material == NSVisualEffectMaterialMediumLight) {
        return NO;
    }
    NSAppearance *eff = [self effectiveAppearance];
    NSString *name = [eff name];
    if (name != nil && [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
        return YES;
    }
    return NO;
}

- (NSBackgroundStyle)interiorBackgroundStyle {
    return [self _isDarkEffectiveAppearance] ? NSBackgroundStyleDark : NSBackgroundStyleLight;
}

- (BOOL)_isEffectivelyActive {
    if (_state == NSVisualEffectStateActive)
        return YES;
    if (_state == NSVisualEffectStateInactive)
        return NO;
    /* NSVisualEffectStateFollowsWindowActiveState */
    NSWindow *win = [self window];
    if (win == nil)
        return NO;
    return ([win isKeyWindow] || [win isMainWindow]);
}

#pragma mark - SkyLight Material Mapping

- (void)_resolveSkyLightMaterial:(int32_t *)outMaterial
                      appearance:(int32_t *)outAppearance
                      blurRadius:(float *)outBlur
                    cornerRadius:(float *)outCorner
                     tintOpacity:(float *)outTint {
    BOOL dark = [self _isDarkEffectiveAppearance];
    int32_t slApp = dark ? SLBackdropAppearanceDark : SLBackdropAppearanceLight;
    int32_t slMat = SLBackdropMaterialSidebar;
    float blur = 24.0f;
    float corner = 12.0f;
    float tint = dark ? 0.54f : 0.58f;

    switch (_material) {
        case NSVisualEffectMaterialTitlebar:
        case NSVisualEffectMaterialHeaderView:
            slMat = SLBackdropMaterialTitlebar;
            blur = 22.0f;
            corner = 12.0f;
            tint = dark ? 0.62f : 0.68f;
            break;

        case NSVisualEffectMaterialMenu:
        case NSVisualEffectMaterialToolTip:
            slMat = SLBackdropMaterialMenu;
            blur = 28.0f;
            corner = 10.0f;
            tint = dark ? 0.58f : 0.64f;
            break;

        case NSVisualEffectMaterialPopover:
        case NSVisualEffectMaterialSheet:
            slMat = SLBackdropMaterialPopover;
            blur = 28.0f;
            corner = 12.0f;
            tint = dark ? 0.56f : 0.62f;
            break;

        case NSVisualEffectMaterialHUDWindow:
            slMat = SLBackdropMaterialHUDWindow;
            blur = 32.0f;
            corner = 14.0f;
            tint = dark ? 0.50f : 0.56f;
            break;

        case NSVisualEffectMaterialUltraDark:
            slMat = SLBackdropMaterialHUDWindow;
            slApp = SLBackdropAppearanceDark;
            blur = 32.0f;
            corner = 14.0f;
            tint = 0.56f;
            break;

        case NSVisualEffectMaterialFullScreenUI:
            slMat = SLBackdropMaterialFullScreenUI;
            blur = 36.0f;
            corner = 14.0f;
            tint = dark ? 0.54f : 0.58f;
            break;

        case NSVisualEffectMaterialSidebar:
        case NSVisualEffectMaterialUnderWindowBackground:
        case NSVisualEffectMaterialWindowBackground:
        case NSVisualEffectMaterialContentBackground:
        case NSVisualEffectMaterialUnderPageBackground:
        case NSVisualEffectMaterialSelection:
        case NSVisualEffectMaterialAppearanceBased:
        case NSVisualEffectMaterialLight:
        case NSVisualEffectMaterialMediumLight:
        case NSVisualEffectMaterialDark:
        default:
            slMat = SLBackdropMaterialSidebar;
            blur = 24.0f;
            corner = 12.0f;
            tint = dark ? 0.52f : 0.56f;
            break;
    }

    if ([self layer] != nil && [[self layer] cornerRadius] > 0.0) {
        corner = (float)[[self layer] cornerRadius];
    }

    if (outMaterial) *outMaterial = slMat;
    if (outAppearance) *outAppearance = slApp;
    if (outBlur) *outBlur = blur;
    if (outCorner) *outCorner = corner;
    if (outTint) *outTint = tint;
}

#pragma mark - Lifecycle & Window Synchronization

- (void)viewWillMoveToWindow:(NSWindow *)newWindow {
    NSWindow *oldWindow = [self window];
    [super viewWillMoveToWindow:newWindow];
    if (oldWindow != nil && oldWindow != newWindow) {
        /* Defer re-evaluation until after _window has been updated in _setWindow: */
        [oldWindow performSelector:@selector(_updateVisualEffectBackdrop)
                        withObject:nil
                        afterDelay:0.0];
    }
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    NSWindow *win = [self window];
    if (win != nil) {
        [win _updateVisualEffectBackdrop];
    }
    [self setNeedsDisplay:YES];
}

- (void)removeFromSuperviewWithoutNeedingDisplay {
    NSWindow *oldWindow = [self window];
    [super removeFromSuperviewWithoutNeedingDisplay];
    if (oldWindow != nil) {
        [oldWindow _updateVisualEffectBackdrop];
    }
}

- (void)viewDidHide {
    [super viewDidHide];
    [[self window] _updateVisualEffectBackdrop];
}

- (void)viewDidUnhide {
    [super viewDidUnhide];
    [[self window] _updateVisualEffectBackdrop];
    [self setNeedsDisplay:YES];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [[self window] _updateVisualEffectBackdrop];
    [self setNeedsDisplay:YES];
}

- (void)setFrame:(NSRect)frame {
    [super setFrame:frame];
    [[self window] _updateVisualEffectBackdrop];
}

#pragma mark - Drawing

static void _addRoundedRectPath(CGContextRef ctx, CGRect r, CGFloat radius) {
    if (radius <= 0.5) {
        CGContextAddRect(ctx, r);
        return;
    }
    CGFloat maxR = fmin(r.size.width, r.size.height) * 0.5;
    if (radius > maxR) radius = maxR;
    CGFloat x0 = CGRectGetMinX(r), y0 = CGRectGetMinY(r);
    CGFloat x1 = CGRectGetMaxX(r), y1 = CGRectGetMaxY(r);
    CGContextMoveToPoint(ctx, x0 + radius, y0);
    CGContextAddLineToPoint(ctx, x1 - radius, y0);
    CGContextAddArcToPoint(ctx, x1, y0, x1, y0 + radius, radius);
    CGContextAddLineToPoint(ctx, x1, y1 - radius);
    CGContextAddArcToPoint(ctx, x1, y1, x1 - radius, y1, radius);
    CGContextAddLineToPoint(ctx, x0 + radius, y1);
    CGContextAddArcToPoint(ctx, x0, y1, x0, y1 - radius, radius);
    CGContextAddLineToPoint(ctx, x0, y0 + radius);
    CGContextAddArcToPoint(ctx, x0, y0, x0 + radius, y0, radius);
    CGContextClosePath(ctx);
}

- (void)_drawInactiveFallbackInContext:(CGContextRef)ctx bounds:(NSRect)bounds dark:(BOOL)dark {
    CGFloat r, g, b;
    switch (_material) {
        case NSVisualEffectMaterialPopover:
        case NSVisualEffectMaterialMenu:
        case NSVisualEffectMaterialHUDWindow:
        case NSVisualEffectMaterialSheet:
            if (dark) { r = 46.0/255.0; g = 46.0/255.0; b = 50.0/255.0; }
            else      { r = 242.0/255.0; g = 242.0/255.0; b = 246.0/255.0; }
            break;
        case NSVisualEffectMaterialSidebar:
        default:
            if (dark) { r = 40.0/255.0; g = 40.0/255.0; b = 44.0/255.0; }
            else      { r = 236.0/255.0; g = 236.0/255.0; b = 240.0/255.0; }
            break;
    }
    CGContextSetRGBFillColor(ctx, r, g, b, 1.0);
    CGContextFillRect(ctx, bounds);
}

- (void)_drawWithinWindowFrostedInContext:(CGContextRef)ctx bounds:(NSRect)bounds dark:(BOOL)dark {
    CGFloat radius = 0.0;
    if ([self layer] != nil && [[self layer] cornerRadius] > 0.0) {
        radius = [[self layer] cornerRadius];
    } else if (_material == NSVisualEffectMaterialMenu ||
               _material == NSVisualEffectMaterialPopover ||
               _material == NSVisualEffectMaterialHUDWindow) {
        radius = 10.0;
    }

    CGContextSaveGState(ctx);
    if (radius > 0.5) {
        CGContextBeginPath(ctx);
        _addRoundedRectPath(ctx, bounds, radius);
        CGContextClip(ctx);
    }

    /* Translucent frosted tint over sibling views in the same window */
    CGFloat baseR = dark ? 38.0/255.0 : 246.0/255.0;
    CGFloat baseG = dark ? 40.0/255.0 : 247.0/255.0;
    CGFloat baseB = dark ? 46.0/255.0 : 250.0/255.0;
    CGFloat baseA = (_material == NSVisualEffectMaterialHUDWindow) ? 0.78 : 0.72;
    if (_emphasized) {
        baseA = fmin(0.86, baseA + 0.06);
    }
    CGContextSetRGBFillColor(ctx, baseR, baseG, baseB, baseA);
    CGContextFillRect(ctx, bounds);

    /* Subtle top-edge luminance sheen for glass depth */
    CGFloat sheenH = fmin(bounds.size.height * 0.35, 36.0);
    CGRect topStrip = CGRectMake(bounds.origin.x, NSMaxY(bounds) - sheenH,
                                 bounds.size.width, sheenH);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, dark ? 0.05 : 0.14);
    CGContextFillRect(ctx, topStrip);
    CGContextRestoreGState(ctx);

    /* Crisp 1px specular inner highlight + subtle outer hairline */
    CGContextSaveGState(ctx);
    CGRect inset = CGRectInset(bounds, 0.5, 0.5);
    CGContextBeginPath(ctx);
    _addRoundedRectPath(ctx, inset, fmax(0.0, radius - 0.5));
    CGContextSetLineWidth(ctx, 1.0);
    if (dark) {
        CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.18);
    } else {
        CGContextSetRGBStrokeColor(ctx, 0.0, 0.0, 0.0, 0.12);
    }
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);
}

- (void)drawRect:(NSRect)dirtyRect {
    NSGraphicsContext *gc = [NSGraphicsContext currentContext];
    CGContextRef ctx = [gc graphicsPort];
    if (ctx == NULL)
        return;

    NSRect bounds = [self bounds];
    BOOL active = [self _isEffectivelyActive];
    BOOL dark = [self _isDarkEffectiveAppearance];

    if (_blendingMode == NSVisualEffectBlendingModeBehindWindow) {
        if (active) {
            /* Clear alpha=0 in our bounds so SkyLight's real blurred backdrop
             * shows cleanly through the window's backing IOSurface without
             * opaque white/grey overdraw from NSThemeFrame. */
            CGContextClearRect(ctx, dirtyRect);

            /* If a maskImage is set, clip/mask outer alpha region subtly. */
            if (_maskImage != nil) {
                /* Preserve full clear inside bounds; maskImage bounds define active glass. */
                CGSize ms = [_maskImage size];
                if (ms.width > 0 && ms.height > 0) {
                    CGFloat mr = fmin(ms.width, ms.height) * 0.25;
                    if (mr > 16.0) mr = 16.0;
                    CGContextSaveGState(ctx);
                    CGContextBeginPath(ctx);
                    _addRoundedRectPath(ctx, CGRectInset(bounds, 0.5, 0.5), mr);
                    CGContextSetLineWidth(ctx, 1.0);
                    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, dark ? 0.16 : 0.35);
                    CGContextStrokePath(ctx);
                    CGContextRestoreGState(ctx);
                }
            }

            /* Subtle 1px inner specular highlight along top edge for glass crispness */
            CGContextSaveGState(ctx);
            CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, dark ? 0.10 : 0.32);
            CGContextFillRect(ctx, CGRectMake(bounds.origin.x, NSMaxY(bounds) - 1.0,
                                              bounds.size.width, 1.0));
            CGContextRestoreGState(ctx);

            /* Split-view / sidebar seam: if this view covers a left sub-rect
             * of its window, draw a crisp 1pt vertical separator on its right edge
             * and a subtle 1px inner specular highlight beside it. */
            NSWindow *win = [self window];
            if (win != nil) {
                NSRect winFrame = [win frame];
                NSRect inWin = [self convertRect:bounds toView:nil];
                if (NSMaxX(inWin) < winFrame.size.width - 2.0) {
                    CGContextSaveGState(ctx);
                    if (dark) {
                        CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 0.38);
                    } else {
                        CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 0.11);
                    }
                    CGContextFillRect(ctx, CGRectMake(NSMaxX(bounds) - 1.0, bounds.origin.y,
                                                      1.0, bounds.size.height));
                    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, dark ? 0.06 : 0.26);
                    CGContextFillRect(ctx, CGRectMake(NSMaxX(bounds) - 2.0, bounds.origin.y,
                                                      1.0, bounds.size.height));
                    CGContextRestoreGState(ctx);
                }
            }
        } else {
            /* Inactive state: authentic macOS opaque fallback material */
            [self _drawInactiveFallbackInContext:ctx bounds:bounds dark:dark];
            NSWindow *win = [self window];
            if (win != nil) {
                NSRect winFrame = [win frame];
                NSRect inWin = [self convertRect:bounds toView:nil];
                if (NSMaxX(inWin) < winFrame.size.width - 2.0) {
                    CGContextSaveGState(ctx);
                    CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, dark ? 0.36 : 0.12);
                    CGContextFillRect(ctx, CGRectMake(NSMaxX(bounds) - 1.0, bounds.origin.y,
                                                      1.0, bounds.size.height));
                    CGContextRestoreGState(ctx);
                }
            }
        }
    } else {
        /* NSVisualEffectBlendingModeWithinWindow */
        if (active) {
            [self _drawWithinWindowFrostedInContext:ctx bounds:bounds dark:dark];
        } else {
            [self _drawInactiveFallbackInContext:ctx bounds:bounds dark:dark];
        }
    }
}

@end
