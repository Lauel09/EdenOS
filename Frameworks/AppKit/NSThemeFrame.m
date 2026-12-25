/*
 * Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Copyright (C) 2024 Zoe Knox <zoe@ravynsoft.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#import <AppKit/NSThemeFrame.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSWindowTabGroup.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSToolbarView.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSStringDrawer.h>
#import <CoreUI/HarmonyTheme.h>
#import <Onyx2D/O2Context.h>
#import <objc/runtime.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>

extern void CGNativeBorderFrameWidthsForStyle(unsigned styleMask, CGFloat *top,
    CGFloat *left, CGFloat *bottom, CGFloat *right);

static const CGFloat kEdenTabBarHeight = 28.0;

@implementation NSThemeFrame

// ABI-preserved constants; dynamic Harmony metrics are queried from CoreUI at draw time.
const float NSWindowTitleHeight = HM_CSD_TITLEBAR_HEIGHT_PT;
const float NSWindowEdgePad = 2;
const float NSWindowCornerRadius = 8;
const float NSWindowControlDiameter = 14;
const float NSWindowControlSpacing = 10;

static void _harmonyAddRoundedRect(O2Context *ctx, CGRect r, CGFloat radius) {
    if (radius <= 0.5) {
        O2ContextAddRect(ctx, r);
        return;
    }
    CGFloat maxR = fmin(r.size.width, r.size.height) * 0.5;
    if (radius > maxR) radius = maxR;
    CGFloat x0 = CGRectGetMinX(r), y0 = CGRectGetMinY(r);
    CGFloat x1 = CGRectGetMaxX(r), y1 = CGRectGetMaxY(r);
    O2ContextMoveToPoint(ctx, x0 + radius, y0);
    O2ContextAddLineToPoint(ctx, x1 - radius, y0);
    O2ContextAddArcToPoint(ctx, x1, y0, x1, y0 + radius, radius);
    O2ContextAddLineToPoint(ctx, x1, y1 - radius);
    O2ContextAddArcToPoint(ctx, x1, y1, x1 - radius, y1, radius);
    O2ContextAddLineToPoint(ctx, x0 + radius, y1);
    O2ContextAddArcToPoint(ctx, x0, y1, x0, y1 - radius, radius);
    O2ContextAddLineToPoint(ctx, x0, y0 + radius);
    O2ContextAddArcToPoint(ctx, x0, y0, x0 + radius, y0, radius);
    O2ContextClosePath(ctx);
}

static void _drawHarmonyWindowControl(O2Context *ctx,
                                      CGRect rect,
                                      int kind, /* 0=close, 1=minimize, 2=zoom */
                                      BOOL hovered,
                                      BOOL keyWindow,
                                      CUIHarmonyThemeFamily family,
                                      CUIHarmonyAppearance appCode,
                                      CUIHarmonyAccent accent) {
    CGFloat rx = (family == CUIHarmonyThemeFamilyClassic) ? 3.0 : 4.5;
    double fr = 0.0, fg = 0.0, fb = 0.0, fa = 0.08;
    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.16;
    double gr = 0.25, gg = 0.25, gb = 0.28, ga = 1.0;

    CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);

    if (hovered) {
        const char *hoverToken = (kind == 0) ? "windowControlCloseHover"
                               : (kind == 1) ? "windowControlMinimizeHover"
                                             : "windowControlZoomHover";
        CUIHarmonyThemeCopyColor(family, appCode, accent, hoverToken, &fr, &fg, &fb, &fa);
        gr = 1.0; gg = 1.0; gb = 1.0; ga = 1.0;
    } else if (keyWindow) {
        CUIHarmonyThemeCopyColor(family, appCode, accent, "windowControlIdleFill", &fr, &fg, &fb, &fa);
        CUIHarmonyThemeCopyColor(family, appCode, accent, "windowControlIdleGlyph", &gr, &gg, &gb, &ga);
    } else {
        CUIHarmonyThemeCopyColor(family, appCode, accent, "windowControlIdleFill", &fr, &fg, &fb, &fa);
        fa *= 0.55;
        CUIHarmonyThemeCopyColor(family, appCode, accent, "tertiaryLabelColor", &gr, &gg, &gb, &ga);
    }

    /* Rounded-square control plate */
    O2ContextSaveGState(ctx);
    O2ContextBeginPath(ctx);
    _harmonyAddRoundedRect(ctx, rect, rx);
    O2ContextSetRGBFillColor(ctx, fr, fg, fb, fa);
    O2ContextFillPath(ctx);

    if (!hovered) {
        O2ContextBeginPath(ctx);
        _harmonyAddRoundedRect(ctx, CGRectInset(rect, 0.5, 0.5), fmax(0.5, rx - 0.5));
        O2ContextSetLineWidth(ctx, 0.75);
        O2ContextSetRGBStrokeColor(ctx, sr, sg, sb, keyWindow ? sa : sa * 0.65);
        O2ContextStrokePath(ctx);
    }

    /* Crisp geometric glyph centered inside 16x16pt control */
    CGFloat cx = CGRectGetMidX(rect);
    CGFloat cy = CGRectGetMidY(rect);
    O2ContextSetRGBStrokeColor(ctx, gr, gg, gb, ga);
    O2ContextSetLineWidth(ctx, 1.35);
    O2ContextSetLineCap(ctx, kO2LineCapRound);

    if (kind == 0) {
        /* Close: crisp X */
        CGFloat d = 3.2;
        O2ContextBeginPath(ctx);
        O2ContextMoveToPoint(ctx, cx - d, cy - d);
        O2ContextAddLineToPoint(ctx, cx + d, cy + d);
        O2ContextMoveToPoint(ctx, cx + d, cy - d);
        O2ContextAddLineToPoint(ctx, cx - d, cy + d);
        O2ContextStrokePath(ctx);
    } else if (kind == 1) {
        /* Minimize: horizontal bar */
        CGFloat d = 3.6;
        O2ContextBeginPath(ctx);
        O2ContextMoveToPoint(ctx, cx - d, cy);
        O2ContextAddLineToPoint(ctx, cx + d, cy);
        O2ContextStrokePath(ctx);
    } else {
        /* Zoom/Expand: clean geometric square / diagonal corners */
        CGFloat d = 3.2;
        O2ContextBeginPath(ctx);
        O2ContextMoveToPoint(ctx, cx - d, cy + d - 2.2);
        O2ContextAddLineToPoint(ctx, cx - d, cy + d);
        O2ContextAddLineToPoint(ctx, cx - d + 2.2, cy + d);
        O2ContextMoveToPoint(ctx, cx + d, cy - d + 2.2);
        O2ContextAddLineToPoint(ctx, cx + d, cy - d);
        O2ContextAddLineToPoint(ctx, cx + d - 2.2, cy - d);
        O2ContextStrokePath(ctx);
    }
    O2ContextRestoreGState(ctx);
}

-initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    pointer = NSZeroPoint;
    return self;
}

-(BOOL)isOpaque {
   return ![[self window] _hasActiveBehindWindowVisualEffectView];
}

static const char kEdenThemeFrameControlHoverKey = 0;

-(NSRect)_titleBarRect {
    if ([[self window] styleMask] == NSBorderlessWindowMask)
        return NSZeroRect;
    CGFloat h = NSHeight(_frame);
    CGFloat th = (h < NSWindowTitleHeight) ? h : NSWindowTitleHeight;
    return NSMakeRect(0, h - th, NSWidth(_frame), th);
}

-(void)viewDidChangeEffectiveAppearance {
    [self setNeedsDisplay:YES];
    NSRect titleRect = [self _titleBarRect];
    if (!NSIsEmptyRect(titleRect))
        [self setNeedsDisplayInRect:titleRect];
}

-(NSView *)hitTest:(NSPoint)point {
    NSNumber *prevObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlHoverKey);
    BOOL inRect = (prevObj != nil) ? [prevObj boolValue] : NO;

    pointer = point;
    BOOL nowInRect = NSPointInRect(pointer, controls);
    if (nowInRect != inRect) {
        objc_setAssociatedObject(self, &kEdenThemeFrameControlHoverKey,
                                 [NSNumber numberWithBool:nowInRect],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        NSRect titleRect = [self _titleBarRect];
        if (!NSIsEmptyRect(titleRect))
            [self setNeedsDisplayInRect:titleRect];
    }

    return [super hitTest:point];
}

-(NSWindowBorderType)windowBorderType {
   return _borderType;
}

-(void)setWindowBorderType:(NSWindowBorderType)borderType {
   _borderType = borderType;
   [self setNeedsDisplay:YES];
}

-(void)drawRect:(NSRect)rect {
    NSRect bounds = [NSWindow contentRectForFrameRect:[self bounds]
        styleMask:[[self window] styleMask]];
    BOOL isSheet = [[self window] isSheet];
    float cheatSheet = 0;

    switch(_borderType){
        case NSNoBorder:
            break;

        case NSWindowToolTipBorderType:
            [[NSColor blackColor] setStroke];
            NSFrameRect(bounds);
            bounds = NSInsetRect(bounds, 1, 1);
            cheatSheet = 1;
            break;

        case NSWindowSheetBorderType:
            break;
    }

    NSWindow *window = [self window];
    NSGraphicsContext *gc = [NSGraphicsContext currentContext];
    if (gc == nil)
        gc = [window graphicsContext];
    O2Context *_context = [gc graphicsPort];
    BOOL hasBackdrop = [window _hasActiveBehindWindowVisualEffectView];
    NSAppearance *effApp = [window effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    double winRadius = NSWindowCornerRadius;
    double titleFontSize = 13.0;
    double borderW = 1.0;
    CUIHarmonyThemeGetMetric(family, "windowCornerRadius", &winRadius);
    CUIHarmonyThemeGetMetric(family, "titlebarFontSize", &titleFontSize);
    CUIHarmonyThemeGetMetric(family, "borderWidth", &borderW);

    double tbR = 0.94, tbG = 0.94, tbB = 0.93, tbA = 1.0;
    double tbBotR = 0.90, tbBotG = 0.90, tbBotB = 0.89, tbBotA = 1.0;
    double sepR = 0.0, sepG = 0.0, sepB = 0.0, sepA = 0.14;
    CUIHarmonyThemeCopyColor(family, appCode, accent, "titlebarBackgroundColor", &tbR, &tbG, &tbB, &tbA);
    CUIHarmonyThemeCopyColor(family, appCode, accent, "titlebarBottomColor", &tbBotR, &tbBotG, &tbBotB, &tbBotA);
    CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sepR, &sepG, &sepB, &sepA);

    if (isSheet) {
        CGFloat br = 0.95, bg = 0.95, bb = 0.94, ba = 1.0;
        [[window backgroundColor] getRed:&br green:&bg blue:&bb alpha:&ba];
        NSRect full = [self bounds];
        O2ContextSaveGState(_context);
        O2ContextSetRGBFillColor(_context, br, bg, bb, 1.0);
        O2ContextFillRect(_context, full);
        O2ContextBeginPath(_context);
        _harmonyAddRoundedRect(_context, NSInsetRect(full, 0.5, 0.5), (CGFloat)winRadius);
        O2ContextSetLineWidth(_context, (CGFloat)(borderW >= 1.0 ? borderW : 1.0));
        O2ContextSetRGBStrokeColor(_context, sepR, sepG, sepB,
                                   sepA > 0.0 ? sepA : 0.18);
        O2ContextStrokePath(_context);
        O2ContextRestoreGState(_context);
        return;
    }

    if (hasBackdrop) {
        /* Preserve alpha=0 so SkyLight's opt-in blurred backdrop shows cleanly
         * through NSVisualEffectView regions without opaque overdraw. */
        NSRect clearRect = NSIntersectionRect(rect, [self bounds]);
        if (!NSIsEmptyRect(clearRect))
            O2ContextClearRect(_context, clearRect);
    } else {
        NSRect bodyRect = NSIntersectionRect(rect, bounds);
        if (!NSIsEmptyRect(bodyRect)) {
            CGFloat r, g, b, a;
            [[[self window] backgroundColor] getRed:&r green:&g blue:&b alpha:&a];
            O2ContextSetRGBStrokeColor(_context, r, g, b, a);
            O2ContextSetRGBFillColor(_context, r, g, b, a);
            O2ContextFillRect(_context, bodyRect);
        }
    }

    if([[self window] styleMask] == NSBorderlessWindowMask)
        return;

    if([[self window] isSheet])
        bounds.size.height += cheatSheet;

    NSRect titleBarRect = NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                     _frame.size.width, NSWindowTitleHeight);

    if (hasBackdrop) {
        /* Translucent titlebar strip for opt-in backdrop-enabled windows */
        O2ContextSetRGBFillColor(_context, tbR, tbG, tbB, 0.24);
        O2ContextFillRect(_context, titleBarRect);
        O2ContextSetRGBFillColor(_context, sepR, sepG, sepB, sepA);
        O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                               _frame.size.width, (CGFloat)fmax(borderW, 1.0)));
    } else {
        /* Harmony opaque titlebar surface with rounded top corners */
        O2ContextSaveGState(_context);
        O2ContextBeginPath(_context);
        _harmonyAddRoundedRect(_context, _frame, (CGFloat)winRadius);
        O2ContextClip(_context);

        O2ContextSetRGBFillColor(_context, tbR, tbG, tbB, tbA);
        O2ContextFillRect(_context, titleBarRect);

        if (CUIHarmonyThemeSupportsClassicBevel(family)) {
            /* Harmony Classic: subtle lower-half titlebar shading + crisp inner highlight */
            NSRect lowerHalf = NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                          _frame.size.width, NSWindowTitleHeight * 0.5);
            O2ContextSetRGBFillColor(_context, tbBotR, tbBotG, tbBotB, 0.55);
            O2ContextFillRect(_context, lowerHalf);
            O2ContextSetRGBFillColor(_context, 1.0, 1.0, 1.0, 0.28);
            O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - 1.0,
                                                   _frame.size.width, 1.0));
        }

        O2ContextSetRGBFillColor(_context, sepR, sepG, sepB, sepA);
        O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                               _frame.size.width, (CGFloat)fmax(borderW, 1.0)));
        O2ContextRestoreGState(_context);
    }

    /* EdenOS Harmony Geometric Window Controls (16x16pt rounded squares) */
    [self _updateWindowControlRects];
    controls = NSMakeRect(_closeButtonRect.origin.x, _closeButtonRect.origin.y,
                          3.0 * HM_CSD_CONTROL_SIZE_PT + 2.0 * HM_CSD_CONTROL_GAP_PT,
                          HM_CSD_CONTROL_SIZE_PT);

    BOOL keyWin = [window isKeyWindow];
    BOOL closeHover = NSPointInRect(pointer, _closeButtonRect);
    BOOL miniHover  = NSPointInRect(pointer, _miniButtonRect);
    BOOL zoomHover  = NSPointInRect(pointer, _zoomButtonRect);

    _drawHarmonyWindowControl(_context, _closeButtonRect, 0, closeHover, keyWin, family, appCode, accent);
    _drawHarmonyWindowControl(_context, _miniButtonRect,  1, miniHover,  keyWin, family, appCode, accent);
    _drawHarmonyWindowControl(_context, _zoomButtonRect,  2, zoomHover,  keyWin, family, appCode, accent);

    NSString *t = [[self window] title];
    if(t != nil && [t length] > 0) {
        double lr = 0.1, lg = 0.1, lb = 0.1, la = 1.0;
        CUIHarmonyThemeCopyColor(family, appCode, accent,
                                 keyWin ? "labelColor" : "secondaryLabelColor",
                                 &lr, &lg, &lb, &la);
        NSColor *titleColor = [NSColor colorWithSRGBRed:(CGFloat)lr green:(CGFloat)lg blue:(CGFloat)lb alpha:(CGFloat)la];
        NSDictionary *attrs = @{
            NSFontAttributeName : [NSFont titleBarFontOfSize:(CGFloat)titleFontSize],
            NSForegroundColorAttributeName : titleColor
        };
        NSAttributedString *title = [[NSAttributedString alloc] initWithString:t attributes:attrs];
        CGFloat titleX = NSMaxX(_zoomButtonRect) + HM_SPACING_SM_PT;
        CGFloat titleW = fmax(0.0, _frame.size.width - titleX - HM_SPACING_LG_PT);
        CGFloat titleY = _frame.size.height - NSWindowTitleHeight +
            (NSWindowTitleHeight - HM_CSD_CONTROL_SIZE_PT) * 0.5;
        NSRect titleRect = NSMakeRect(titleX, titleY, titleW, HM_CSD_CONTROL_SIZE_PT);
        if (titleW > 0.0)
            [title _clipAndDrawInRect:titleRect truncatingTail:YES];
        [title release];
    }
    [self _edenDrawTabBarInContext:_context];
}

-(NSRect)_edenTabBarRect {
    if ([[self window] styleMask] == NSBorderlessWindowMask)
        return NSZeroRect;
    NSWindowTabGroup *group = [[self window] tabGroup];
    if (group == nil || ![group isTabBarVisible] || [[group windows] count] == 0)
        return NSZeroRect;
    NSRect contentFrame = [[[self window] class] contentRectForFrameRect:[self bounds]
                                                               styleMask:[[self window] styleMask]];
    CGFloat toolbarHeight = 0.0;
    for (NSView *view in _subviews) {
        if ([view isKindOfClass:[NSToolbarView class]])
            toolbarHeight = [view frame].size.height;
    }
    CGFloat barTop = NSMaxY(contentFrame) - toolbarHeight;
    return NSMakeRect(0.0, barTop - kEdenTabBarHeight,
                      _frame.size.width, kEdenTabBarHeight);
}

-(void)_edenApplyTabInset {
    [self resizeSubviewsWithOldSize:[self bounds].size];
    [self setNeedsDisplay:YES];
}

-(void)_edenDrawTabBarInContext:(O2Context *)context {
    NSWindowTabGroup *group = [[self window] tabGroup];
    NSRect bar = [self _edenTabBarRect];
    if (group == nil || NSIsEmptyRect(bar))
        return;
    NSArray *windows = [group windows];
    NSUInteger count = [windows count];
    if (count == 0)
        return;

    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    NSAppearance *effApp = [[self window] effectiveAppearance];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];
    double br = 0.92, bg = 0.92, bb = 0.91, ba = 1.0;
    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.14;
    double lr = 0.1, lg = 0.1, lb = 0.1, la = 0.85;
    CUIHarmonyThemeCopyColor(family, appCode, accent, "titlebarBottomColor", &br, &bg, &bb, &ba);
    CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa);
    CUIHarmonyThemeCopyColor(family, appCode, accent, "labelColor", &lr, &lg, &lb, &la);

    O2ContextSaveGState(context);
    O2ContextSetRGBFillColor(context, br, bg, bb, ba);
    O2ContextFillRect(context, bar);
    O2ContextSetRGBFillColor(context, sr, sg, sb, sa);
    O2ContextFillRect(context, NSMakeRect(bar.origin.x, bar.origin.y,
                                          bar.size.width, 1.0));

    BOOL keyWin = [[self window] isKeyWindow];
    CGFloat plusWidth = 30.0;
    CGFloat tabWidth = (bar.size.width - plusWidth) / (CGFloat)count;
    if (tabWidth > 220.0)
        tabWidth = 220.0;
    if (tabWidth < 1.0)
        tabWidth = 1.0;
    NSWindow *selected = [group selectedWindow];

    for (NSUInteger i = 0; i < count; i++) {
        NSWindow *tabWindow = [windows objectAtIndex:i];
        NSRect tab = NSMakeRect(bar.origin.x + (CGFloat)i * tabWidth, bar.origin.y,
                                tabWidth, bar.size.height);
        BOOL isSelected = (tabWindow == selected);
        if (isSelected) {
            O2ContextSetRGBFillColor(context, sr, sg, sb, 0.14);
            O2ContextBeginPath(context);
            _harmonyAddRoundedRect(context, NSInsetRect(tab, 4.0, 3.0), 7.0);
            O2ContextFillPath(context);
        }
        NSString *title = [tabWindow title] ?: @"";
        if ([title length] > 0) {
            NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
            [ps setLineBreakMode:NSLineBreakByTruncatingTail];
            [ps setAlignment:NSCenterTextAlignment];
            CGFloat alpha = isSelected ? (keyWin ? 0.88 : 0.55) : 0.65;
            NSColor *textColor = [NSColor colorWithSRGBRed:(CGFloat)lr green:(CGFloat)lg
                                                      blue:(CGFloat)lb alpha:alpha];
            NSDictionary *attrs = @{
                NSFontAttributeName : [NSFont systemFontOfSize:12.0],
                NSForegroundColorAttributeName : textColor,
                NSParagraphStyleAttributeName : ps
            };
            NSAttributedString *as = [[NSAttributedString alloc] initWithString:title attributes:attrs];
            NSRect titleRect = NSMakeRect(tab.origin.x + 22.0, tab.origin.y + 6.0,
                                          fmax(0.0, tab.size.width - 44.0), 16.0);
            [as _clipAndDrawInRect:titleRect truncatingTail:YES];
            [as release];
            [ps release];
        }
        if (isSelected) {
            CGFloat cx = tab.origin.x + 14.0;
            CGFloat cy = NSMidY(tab);
            O2ContextSetRGBStrokeColor(context, lr, lg, lb, 0.8);
            O2ContextSetLineWidth(context, 1.2);
            O2ContextSetLineCap(context, kO2LineCapRound);
            O2ContextBeginPath(context);
            O2ContextMoveToPoint(context, cx - 3.0, cy - 3.0);
            O2ContextAddLineToPoint(context, cx + 3.0, cy + 3.0);
            O2ContextMoveToPoint(context, cx - 3.0, cy + 3.0);
            O2ContextAddLineToPoint(context, cx + 3.0, cy - 3.0);
            O2ContextStrokePath(context);
        }
    }

    CGFloat cx = NSMaxX(bar) - 15.0;
    CGFloat cy = NSMidY(bar);
    O2ContextSetRGBStrokeColor(context, lr, lg, lb, 0.7);
    O2ContextSetLineWidth(context, 1.3);
    O2ContextSetLineCap(context, kO2LineCapRound);
    O2ContextBeginPath(context);
    O2ContextMoveToPoint(context, cx - 5.0, cy);
    O2ContextAddLineToPoint(context, cx + 5.0, cy);
    O2ContextMoveToPoint(context, cx, cy - 5.0);
    O2ContextAddLineToPoint(context, cx, cy + 5.0);
    O2ContextStrokePath(context);
    O2ContextRestoreGState(context);
}

-(void)resizeSubviewsWithOldSize:(NSSize)oldSize {
   NSToolbarView *toolbarView=nil;
   NSView *contentView=nil;

// tile the subviews, when/if we add titlebars and such do it here
   for(NSView *view in _subviews){
    if([view isKindOfClass:[NSToolbarView class]])
     toolbarView=(NSToolbarView *)view;
    else
     contentView=view;
   }

   NSRect toolbarFrame=(toolbarView!=nil)?[toolbarView frame]:NSZeroRect;
   NSRect contentFrame=[[[self window] class] contentRectForFrameRect:[self bounds] styleMask:[[self window] styleMask]];
   toolbarFrame.origin.y=NSMaxY(contentFrame)-toolbarFrame.size.height;
   toolbarFrame.origin.x=contentFrame.origin.x;
   toolbarFrame.size.width=contentFrame.size.width;

   [toolbarView setFrame:toolbarFrame];
   [toolbarView layoutViews];

   contentFrame.size.height-=toolbarFrame.size.height;
   NSRect tabBar = [self _edenTabBarRect];
   if (!NSIsEmptyRect(tabBar))
      contentFrame.size.height = fmax(0.0, contentFrame.size.height - tabBar.size.height);
   [contentView setFrame:contentFrame];
}

-(void)_updateWindowControlRects {
    const CGFloat ctrlSize = HM_CSD_CONTROL_SIZE_PT;
    const CGFloat ctrlGap = HM_CSD_CONTROL_GAP_PT;
    CGRect button = NSMakeRect(HM_CSD_CONTROL_INSET_PT,
        _frame.size.height - NSWindowTitleHeight * 0.5 - ctrlSize * 0.5,
        ctrlSize, ctrlSize);
    _closeButtonRect = button;
    button.origin.x += ctrlSize + ctrlGap;
    _miniButtonRect = button;
    button.origin.x += ctrlSize + ctrlGap;
    _zoomButtonRect = button;
}

-(void)setFrameSize:(NSSize)size {
    [super setFrameSize:size];
    [self _updateWindowControlRects];
}

-(void)mouseDown:(NSEvent *)event {
    CGFloat top, left, right, bottom;
    CGNativeBorderFrameWidthsForStyle([[self window] styleMask], &top, &left, &bottom, &right);
    [self _updateWindowControlRects];
    NSPoint pos = [event locationInWindow];

    NSRect tabBar = [self _edenTabBarRect];
    NSWindowTabGroup *group = [[self window] tabGroup];
    if (group != nil && !NSIsEmptyRect(tabBar) && NSPointInRect(pos, tabBar)) {
        NSArray *windows = [group windows];
        NSUInteger count = [windows count];
        if (pos.x > NSMaxX(tabBar) - 30.0) {
            [NSApp sendAction:@selector(newWindowForTab:) to:nil from:[group selectedWindow]];
            return;
        }
        CGFloat tabWidth = (tabBar.size.width - 30.0) / (CGFloat)(count ? count : 1);
        if (tabWidth > 220.0)
            tabWidth = 220.0;
        for (NSUInteger i = 0; i < count; i++) {
            NSRect tab = NSMakeRect(tabBar.origin.x + (CGFloat)i * tabWidth,
                                    tabBar.origin.y, tabWidth, tabBar.size.height);
            if (!NSPointInRect(pos, tab))
                continue;
            NSWindow *tabWindow = [windows objectAtIndex:i];
            if (tabWindow == [group selectedWindow] &&
                pos.x < tab.origin.x + 26.0) {
                [tabWindow performClose:self];
            } else {
                [group setSelectedWindow:tabWindow];
            }
            return;
        }
        return;
    }

    _pressedPoint = pos;
    if(NSPointInRect(pos, _closeButtonRect) || NSPointInRect(pos, _miniButtonRect) ||
       NSPointInRect(pos, _zoomButtonRect))
        return; // the controls act on release, see mouseUp:
    if(pos.y > (NSMaxY(_frame) - top)) // in titlebar?
        [[self window] requestMove:event];
    else if([[self window] isMovableByWindowBackground])
        [[self window] requestMove:event];
}

/* Acting on press would hide this window while the button is still down, and the
 * window underneath would take the same press. SkyLightServer does the minimize. */
-(void)mouseUp:(NSEvent *)event {
    [self _updateWindowControlRects];
    NSPoint pos = [event locationInWindow];

    if(NSPointInRect(_pressedPoint, _closeButtonRect) && NSPointInRect(pos, _closeButtonRect))
        [[self window] performClose:self];
    else if(NSPointInRect(_pressedPoint, _zoomButtonRect) && NSPointInRect(pos, _zoomButtonRect))
        [[self window] performZoom:self];
}

@end
