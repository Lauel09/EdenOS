/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSVisualEffectView.m — Real SkyLight-backed vibrancy & backdrop material view
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSVisualEffectView.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Private.h>
#import <CoreUI/HarmonyTheme.h>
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

@interface NSObject (EdenVisualEffectDeallocState)
- (BOOL)_isDeallocating;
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
    if (![NSAppearance _harmonyBackdropBlurEnabled]) {
        return YES;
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
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    double winRadius = 10.0, menuRadius = 9.0, cardRadius = 10.0;
    CUIHarmonyThemeGetMetric(family, "windowCornerRadius", &winRadius);
    CUIHarmonyThemeGetMetric(family, "menuCornerRadius", &menuRadius);
    CUIHarmonyThemeGetMetric(family, "cardCornerRadius", &cardRadius);

    int32_t slApp = dark ? SLBackdropAppearanceDark : SLBackdropAppearanceLight;
    int32_t slMat = SLBackdropMaterialSidebar;
    float blur = 24.0f;
    float corner = (float)winRadius;
    float tint = dark ? 0.54f : 0.58f;

    switch (_material) {
        case NSVisualEffectMaterialTitlebar:
        case NSVisualEffectMaterialHeaderView:
            slMat = SLBackdropMaterialTitlebar;
            blur = 22.0f;
            corner = (float)winRadius;
            tint = dark ? 0.62f : 0.68f;
            break;

        case NSVisualEffectMaterialMenu:
        case NSVisualEffectMaterialToolTip:
            slMat = SLBackdropMaterialMenu;
            blur = 28.0f;
            corner = (float)menuRadius;
            tint = dark ? 0.58f : 0.64f;
            break;

        case NSVisualEffectMaterialPopover:
        case NSVisualEffectMaterialSheet:
            slMat = SLBackdropMaterialPopover;
            blur = 28.0f;
            corner = (float)cardRadius;
            tint = dark ? 0.56f : 0.62f;
            break;

        case NSVisualEffectMaterialHUDWindow:
            slMat = SLBackdropMaterialHUDWindow;
            blur = 32.0f;
            corner = (float)cardRadius;
            tint = dark ? 0.50f : 0.56f;
            break;

        case NSVisualEffectMaterialUltraDark:
            slMat = SLBackdropMaterialHUDWindow;
            slApp = SLBackdropAppearanceDark;
            blur = 32.0f;
            corner = (float)cardRadius;
            tint = 0.56f;
            break;

        case NSVisualEffectMaterialFullScreenUI:
            slMat = SLBackdropMaterialFullScreenUI;
            blur = 36.0f;
            corner = (float)winRadius;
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
            corner = (float)winRadius;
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
    /* Do not schedule work on a window that is already running -dealloc:
     * retaining a deallocating object cannot keep it alive, and the delayed
     * perform would later message freed memory (Atlas window-close crash,
     * issue #146). A nil newWindow still leaves oldWindow eligible while it
     * is alive; only a deallocating oldWindow is skipped. */
    if (oldWindow != nil && oldWindow != newWindow &&
        ![oldWindow _isDeallocating]) {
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

- (CUIHarmonyAppearance)_harmonyAppearanceForDrawing {
    if (_material == NSVisualEffectMaterialDark ||
        _material == NSVisualEffectMaterialUltraDark) {
        return [NSAppearance _harmonyIncreaseContrastEnabled]
            ? CUIHarmonyAppearanceHighContrastDark
            : CUIHarmonyAppearanceDark;
    }
    if (_material == NSVisualEffectMaterialLight ||
        _material == NSVisualEffectMaterialMediumLight) {
        return [NSAppearance _harmonyIncreaseContrastEnabled]
            ? CUIHarmonyAppearanceHighContrastLight
            : CUIHarmonyAppearanceLight;
    }
    NSAppearance *eff = [self effectiveAppearance];
    if (eff != nil)
        return (CUIHarmonyAppearance)[eff _harmonyAppearanceCode];
    return [self _isDarkEffectiveAppearance]
        ? CUIHarmonyAppearanceDark
        : CUIHarmonyAppearanceLight;
}

- (void)_drawSidebarSeamIfNeededInContext:(CGContextRef)ctx bounds:(NSRect)bounds {
    NSWindow *win = [self window];
    if (win == nil)
        return;
    NSRect winFrame = [win frame];
    NSRect inWin = [self convertRect:bounds toView:nil];
    if (NSMaxX(inWin) < winFrame.size.width - 2.0) {
        CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
        CUIHarmonyAppearance appCode = [self _harmonyAppearanceForDrawing];
        CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];
        double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.16;
        CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);
        double bw = 1.0;
        CUIHarmonyThemeGetMetric(family, "borderWidth", &bw);
        CGFloat seamW = (bw >= 1.0) ? (CGFloat)bw : 1.0;
        CGContextSaveGState(ctx);
        CGContextSetRGBFillColor(ctx, sr, sg, sb, sa);
        CGContextFillRect(ctx, CGRectMake(NSMaxX(bounds) - seamW, bounds.origin.y,
                                          seamW, bounds.size.height));
        CGContextRestoreGState(ctx);
    }
}

- (void)_drawHarmonySurfaceInContext:(CGContextRef)ctx bounds:(NSRect)bounds {
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = [self _harmonyAppearanceForDrawing];
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    const char *token = "underPageBackgroundColor";
    BOOL isFloating = NO;
    BOOL isTitlebar = NO;

    switch (_material) {
        case NSVisualEffectMaterialTitlebar:
        case NSVisualEffectMaterialHeaderView:
            token = "titlebarBackgroundColor";
            isTitlebar = YES;
            break;
        case NSVisualEffectMaterialPopover:
        case NSVisualEffectMaterialMenu:
        case NSVisualEffectMaterialHUDWindow:
        case NSVisualEffectMaterialSheet:
        case NSVisualEffectMaterialToolTip:
            token = "menuBackgroundColor";
            isFloating = YES;
            break;
        case NSVisualEffectMaterialWindowBackground:
        case NSVisualEffectMaterialContentBackground:
            token = "windowBackgroundColor";
            break;
        case NSVisualEffectMaterialSidebar:
            token = "sidebarBackgroundColor";
            break;
        case NSVisualEffectMaterialUnderWindowBackground:
        case NSVisualEffectMaterialUnderPageBackground:
        default:
            token = "underPageBackgroundColor";
            break;
    }

    double r = 0.94, g = 0.93, b = 0.92, a = 1.0;
    if (_material == NSVisualEffectMaterialSidebar) {
        NSHarmonyControlTheme ct;
        [NSAppearance _getHarmonyControlTheme:&ct forAppearance:[self effectiveAppearance]];
        r = ct.sidebarBg[0];
        g = ct.sidebarBg[1];
        b = ct.sidebarBg[2];
        a = ct.sidebarBg[3];
    } else {
        NSString *tidObj = [NSAppearance _harmonyThemeId];
        const char *tid = tidObj ? [tidObj UTF8String] : "modern";
        CUIHarmonyThemeCopyColorForId(tid, appCode, accent, token, &r, &g, &b, &a);
    }
    /* When blur is disabled, render crisp opaque Harmony elevated surfaces. */
    if (_blendingMode == NSVisualEffectBlendingModeBehindWindow) {
        a = 1.0;
    } else if (a < 0.96) {
        a = 0.96;
    }

    CGFloat radius = 0.0;
    if ([self layer] != nil && [[self layer] cornerRadius] > 0.0) {
        radius = [[self layer] cornerRadius];
    } else if (isFloating) {
        double mr = 9.0;
        CUIHarmonyThemeGetMetric(family,
            (_material == NSVisualEffectMaterialMenu || _material == NSVisualEffectMaterialToolTip)
                ? "menuCornerRadius"
                : "cardCornerRadius",
            &mr);
        radius = (CGFloat)mr;
    }

    CGContextSaveGState(ctx);
    if (radius > 0.5) {
        CGContextBeginPath(ctx);
        _addRoundedRectPath(ctx, bounds, radius);
        CGContextClip(ctx);
    }
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    CGContextFillRect(ctx, bounds);
    CGContextRestoreGState(ctx);

    if (isFloating) {
        double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.16;
        double bw = 1.0;
        CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);
        CUIHarmonyThemeGetMetric(family, "borderWidth", &bw);
        CGContextSaveGState(ctx);
        CGRect inset = CGRectInset(bounds, 0.5, 0.5);
        CGContextBeginPath(ctx);
        _addRoundedRectPath(ctx, inset, fmax(0.0, radius - 0.5));
        CGContextSetLineWidth(ctx, (CGFloat)fmax(bw, 0.5));
        CGContextSetRGBStrokeColor(ctx, sr, sg, sb, sa);
        CGContextStrokePath(ctx);
        CGContextRestoreGState(ctx);
    } else if (isTitlebar) {
        double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.16;
        CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);
        CGContextSaveGState(ctx);
        CGContextSetRGBFillColor(ctx, sr, sg, sb, sa);
        CGContextFillRect(ctx, CGRectMake(bounds.origin.x, bounds.origin.y, bounds.size.width, 1.0));
        CGContextRestoreGState(ctx);
    } else {
        [self _drawSidebarSeamIfNeededInContext:ctx bounds:bounds];
    }
}

- (void)_drawWithinWindowFrostedInContext:(CGContextRef)ctx bounds:(NSRect)bounds dark:(BOOL)dark {
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = [self _harmonyAppearanceForDrawing];
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    CGFloat radius = 0.0;
    if ([self layer] != nil && [[self layer] cornerRadius] > 0.0) {
        radius = [[self layer] cornerRadius];
    } else if (_material == NSVisualEffectMaterialMenu ||
               _material == NSVisualEffectMaterialPopover ||
               _material == NSVisualEffectMaterialHUDWindow) {
        double mr = 9.0;
        CUIHarmonyThemeGetMetric(family, "menuCornerRadius", &mr);
        radius = (CGFloat)mr;
    }

    double baseR = dark ? 0.15 : 0.96;
    double baseG = dark ? 0.15 : 0.96;
    double baseB = dark ? 0.16 : 0.96;
    double baseA = 0.80;
    CUIHarmonyThemeCopyColor(family, appCode, accent, "menuBackgroundColor",
                             &baseR, &baseG, &baseB, &baseA);
    baseA = (_material == NSVisualEffectMaterialHUDWindow) ? 0.82 : 0.76;
    if (_emphasized) {
        baseA = fmin(0.88, baseA + 0.06);
    }

    CGContextSaveGState(ctx);
    if (radius > 0.5) {
        CGContextBeginPath(ctx);
        _addRoundedRectPath(ctx, bounds, radius);
        CGContextClip(ctx);
    }

    CGContextSetRGBFillColor(ctx, baseR, baseG, baseB, baseA);
    CGContextFillRect(ctx, bounds);

    /* Subtle top-edge luminance sheen when blur is opted in */
    CGFloat sheenH = fmin(bounds.size.height * 0.35, 36.0);
    CGRect topStrip = CGRectMake(bounds.origin.x, NSMaxY(bounds) - sheenH,
                                 bounds.size.width, sheenH);
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, dark ? 0.05 : 0.14);
    CGContextFillRect(ctx, topStrip);
    CGContextRestoreGState(ctx);

    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.16;
    CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);
    CGContextSaveGState(ctx);
    CGRect inset = CGRectInset(bounds, 0.5, 0.5);
    CGContextBeginPath(ctx);
    _addRoundedRectPath(ctx, inset, fmax(0.0, radius - 0.5));
    CGContextSetLineWidth(ctx, 1.0);
    CGContextSetRGBStrokeColor(ctx, sr, sg, sb, sa);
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
    BOOL blurEnabled = [NSAppearance _harmonyBackdropBlurEnabled];

    if (_blendingMode == NSVisualEffectBlendingModeBehindWindow) {
        if (active && blurEnabled) {
            /* Opt-in backdrop blur enabled: clear alpha=0 in our bounds so
             * SkyLight's blurred backdrop shows cleanly through the window. */
            CGContextClearRect(ctx, dirtyRect);

            if (_maskImage != nil) {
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

            [self _drawSidebarSeamIfNeededInContext:ctx bounds:bounds];
        } else {
            /* Default (EnableBackdropBlur=false) or inactive window:
             * crisp opaque Harmony elevated surface from CoreUI tokens. */
            [self _drawHarmonySurfaceInContext:ctx bounds:bounds];
        }
    } else {
        /* NSVisualEffectBlendingModeWithinWindow */
        if (active && blurEnabled) {
            [self _drawWithinWindowFrostedInContext:ctx bounds:bounds dark:dark];
        } else {
            [self _drawHarmonySurfaceInContext:ctx bounds:bounds];
        }
    }
}

@end
